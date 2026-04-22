#include "steganography.h"
#include <fstream>
#include <cmath>
#include <stdexcept>
#include <cstring>
#include <algorithm>

// ============================================================
// BMP I/O
// ============================================================
bool Steganography::readBMP(const std::string& path,
                             BMPFileHeader& fh, BMPInfoHeader& ih,
                             std::vector<uint8_t>& pixels)
{
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    f.read(reinterpret_cast<char*>(&fh), sizeof(fh));
    f.read(reinterpret_cast<char*>(&ih), sizeof(ih));
    if (fh.bfType != 0x4D42) return false; // not BMP
    f.seekg(fh.bfOffBits, std::ios::beg);
    size_t pixSize = fh.bfSize - fh.bfOffBits;
    pixels.resize(pixSize);
    f.read(reinterpret_cast<char*>(pixels.data()), pixSize);
    return true;
}

bool Steganography::writeBMP(const std::string& path,
                              const BMPFileHeader& fh, const BMPInfoHeader& ih,
                              const std::vector<uint8_t>& pixels)
{
    std::ofstream f(path, std::ios::binary);
    if (!f) return false;
    f.write(reinterpret_cast<const char*>(&fh), sizeof(fh));
    f.write(reinterpret_cast<const char*>(&ih), sizeof(ih));
    // Write any extra header bytes between BMPInfoHeader and pixel data
    size_t extraBytes = fh.bfOffBits - sizeof(fh) - sizeof(ih);
    if (extraBytes > 0) {
        std::vector<char> extra(extraBytes, 0);
        f.write(extra.data(), extraBytes);
    }
    f.write(reinterpret_cast<const char*>(pixels.data()), pixels.size());
    return true;
}

std::vector<uint8_t> Steganography::readFile(const std::string& path)
{
    std::ifstream f(path, std::ios::binary);
    if (!f) return {};
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)),
                                 std::istreambuf_iterator<char>());
}

bool Steganography::writeFile(const std::string& path, const std::vector<uint8_t>& data)
{
    std::ofstream f(path, std::ios::binary);
    if (!f) return false;
    f.write(reinterpret_cast<const char*>(data.data()), data.size());
    return true;
}

// ============================================================
// LSB EMBED
// ============================================================
bool Steganography::embedLSB(const std::string& srcPath,
                               const std::string& dstPath,
                               const std::string& message,
                               int lsbBits)
{
    if (lsbBits < 1 || lsbBits > 4) return false;

    BMPFileHeader fh;
    BMPInfoHeader ih;
    std::vector<uint8_t> pixels;
    if (!readBMP(srcPath, fh, ih, pixels)) return false;

    // Encode: 4 bytes length + message bytes
    uint32_t msgLen = static_cast<uint32_t>(message.size());
    std::vector<uint8_t> payload(4 + msgLen);
    payload[0] = (msgLen >> 24) & 0xFF;
    payload[1] = (msgLen >> 16) & 0xFF;
    payload[2] = (msgLen >> 8)  & 0xFF;
    payload[3] = (msgLen)       & 0xFF;
    for (size_t i = 0; i < msgLen; ++i)
        payload[4 + i] = static_cast<uint8_t>(message[i]);

    // Check capacity
    size_t totalBits = pixels.size() * lsbBits;
    size_t neededBits = payload.size() * 8;
    if (neededBits > totalBits) return false;

    uint8_t mask = static_cast<uint8_t>((1 << lsbBits) - 1);
    size_t pixIdx = 0;
    int bitBuf = 0;
    int bitsLeft = 0;

    for (size_t byteIdx = 0; byteIdx < payload.size(); ++byteIdx) {
        bitBuf = (bitBuf << 8) | payload[byteIdx];
        bitsLeft += 8;
        while (bitsLeft >= lsbBits && pixIdx < pixels.size()) {
            bitsLeft -= lsbBits;
            uint8_t chunk = static_cast<uint8_t>((bitBuf >> bitsLeft) & mask);
            pixels[pixIdx] = (pixels[pixIdx] & ~mask) | chunk;
            ++pixIdx;
        }
    }
    // flush remaining bits
    if (bitsLeft > 0 && pixIdx < pixels.size()) {
        int pad = lsbBits - bitsLeft;
        uint8_t chunk = static_cast<uint8_t>((bitBuf << pad) & mask);
        pixels[pixIdx] = (pixels[pixIdx] & ~mask) | chunk;
    }

    return writeBMP(dstPath, fh, ih, pixels);
}

// ============================================================
// LSB EXTRACT
// ============================================================
std::string Steganography::extractLSB(const std::string& srcPath, int lsbBits)
{
    if (lsbBits < 1 || lsbBits > 4) return "";

    BMPFileHeader fh;
    BMPInfoHeader ih;
    std::vector<uint8_t> pixels;
    if (!readBMP(srcPath, fh, ih, pixels)) return "";

    uint8_t mask = static_cast<uint8_t>((1 << lsbBits) - 1);

    auto extractBytes = [&](size_t count, size_t& pixIdx) -> std::vector<uint8_t> {
        std::vector<uint8_t> result;
        int bitBuf = 0;
        int bitsAccum = 0;
        while (result.size() < count && pixIdx < pixels.size()) {
            bitBuf = (bitBuf << lsbBits) | (pixels[pixIdx] & mask);
            bitsAccum += lsbBits;
            ++pixIdx;
            if (bitsAccum >= 8) {
                bitsAccum -= 8;
                result.push_back(static_cast<uint8_t>((bitBuf >> bitsAccum) & 0xFF));
            }
        }
        return result;
    };

    size_t pixIdx = 0;
    auto lenBytes = extractBytes(4, pixIdx);
    if (lenBytes.size() < 4) return "";

    uint32_t msgLen = ((uint32_t)lenBytes[0] << 24) |
                      ((uint32_t)lenBytes[1] << 16) |
                      ((uint32_t)lenBytes[2] << 8)  |
                      ((uint32_t)lenBytes[3]);

    // Sanity check
    if (msgLen > pixels.size() / 2) return "";

    auto msgBytes = extractBytes(msgLen, pixIdx);
    if (msgBytes.size() < msgLen) return "";

    return std::string(msgBytes.begin(), msgBytes.end());
}

// ============================================================
// CONTAINER EMBED (append ZIP to BMP)
// ============================================================
bool Steganography::embedContainer(const std::string& imagePath,
                                    const std::string& archivePath,
                                    const std::string& dstPath)
{
    auto imgData = readFile(imagePath);
    auto arcData = readFile(archivePath);
    if (imgData.empty() || arcData.empty()) return false;

    // Marker: "STEG_CONTAINER" + 8-byte archive size
    const std::string marker = "STEG_CONTAINER";
    uint64_t arcSize = arcData.size();

    std::vector<uint8_t> combined;
    combined.insert(combined.end(), imgData.begin(), imgData.end());
    combined.insert(combined.end(), marker.begin(), marker.end());
    // Write size as little-endian 8 bytes
    for (int i = 0; i < 8; ++i)
        combined.push_back(static_cast<uint8_t>((arcSize >> (8 * i)) & 0xFF));
    combined.insert(combined.end(), arcData.begin(), arcData.end());

    return writeFile(dstPath, combined);
}

// ============================================================
// CONTAINER EXTRACT
// ============================================================
bool Steganography::extractContainer(const std::string& imagePath,
                                      const std::string& outArchivePath)
{
    auto data = readFile(imagePath);
    if (data.empty()) return false;

    const std::string marker = "STEG_CONTAINER";
    // Search for marker from end
    if (data.size() < marker.size() + 8) return false;

    size_t markerPos = std::string::npos;
    // Search backwards
    for (size_t i = data.size() - marker.size() - 8; i != (size_t)-1; --i) {
        if (std::memcmp(data.data() + i, marker.data(), marker.size()) == 0) {
            markerPos = i;
            break;
        }
    }
    if (markerPos == std::string::npos) return false;

    size_t sizePos = markerPos + marker.size();
    if (sizePos + 8 > data.size()) return false;

    uint64_t arcSize = 0;
    for (int i = 0; i < 8; ++i)
        arcSize |= (uint64_t)data[sizePos + i] << (8 * i);

    size_t arcStart = sizePos + 8;
    if (arcStart + arcSize > data.size()) return false;

    std::vector<uint8_t> arcData(data.begin() + arcStart,
                                  data.begin() + arcStart + arcSize);
    return writeFile(outArchivePath, arcData);
}

// ============================================================
// METRICS
// ============================================================
StegMetrics Steganography::calcMetrics(const std::string& origPath,
                                        const std::string& stegPath)
{
    StegMetrics m{};
    m.filePath = stegPath;

    BMPFileHeader fh1, fh2;
    BMPInfoHeader ih1, ih2;
    std::vector<uint8_t> p1, p2;

    if (!readBMP(origPath, fh1, ih1, p1)) return m;
    if (!readBMP(stegPath, fh2, ih2, p2)) return m;

    m.width    = ih2.biWidth;
    m.height   = std::abs(ih2.biHeight);
    m.bitDepth = ih2.biBitCount;

    size_t n = std::min(p1.size(), p2.size());
    double sumSq = 0.0;
    for (size_t i = 0; i < n; ++i) {
        double diff = (double)p1[i] - (double)p2[i];
        sumSq += diff * diff;
    }
    m.mse = sumSq / (double)n;
    if (m.mse > 0.0)
        m.psnr = 10.0 * std::log10(255.0 * 255.0 / m.mse);
    else
        m.psnr = 100.0; // identical

    m.maxCapacityBytes = getCapacity(stegPath, 1);
    return m;
}

long Steganography::getCapacity(const std::string& imagePath, int lsbBits)
{
    BMPFileHeader fh;
    BMPInfoHeader ih;
    std::vector<uint8_t> pixels;
    if (!readBMP(imagePath, fh, ih, pixels)) return 0;
    return static_cast<long>((pixels.size() * lsbBits) / 8) - 4;
}
