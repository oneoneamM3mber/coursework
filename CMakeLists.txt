cmake_minimum_required(VERSION 3.16)
project(StegoLab VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

# ── Find Qt (Qt6 first, fallback Qt5) ──
find_package(Qt6 QUIET COMPONENTS Widgets Core Gui Sql)
if(Qt6_FOUND)
    set(QT_LIBS Qt6::Widgets Qt6::Core Qt6::Gui Qt6::Sql)
    message(STATUS "Using Qt6")
else()
    find_package(Qt5 REQUIRED COMPONENTS Widgets Core Gui Sql)
    set(QT_LIBS Qt5::Widgets Qt5::Core Qt5::Gui Qt5::Sql)
    message(STATUS "Using Qt5")
endif()

set(SOURCES
    src/main.cpp
    src/mainwindow.cpp
    src/steganography.cpp
    src/database.cpp
)

set(HEADERS
    include/mainwindow.h
    include/steganography.h
    include/database.h
)

add_executable(StegoLab ${SOURCES} ${HEADERS})

if(MINGW)
    target_link_options(StegoLab PRIVATE -mwindows)
elseif(WIN32)
    set_target_properties(StegoLab PROPERTIES WIN32_EXECUTABLE TRUE)
endif()

target_include_directories(StegoLab PRIVATE ${CMAKE_SOURCE_DIR}/include)

target_link_libraries(StegoLab PRIVATE ${QT_LIBS})

if(MINGW)
    target_link_libraries(StegoLab PRIVATE
        ws2_32 winmm imm32 ole32 oleaut32 uuid gdi32 comdlg32 winspool
    )
endif()

install(TARGETS StegoLab DESTINATION bin)
