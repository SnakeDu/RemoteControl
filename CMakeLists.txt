cmake_minimum_required(VERSION 3.20)
project(RemoteControl VERSION 0.9 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets Network)

# ---------------------------------------------------------------------------
# FFmpeg（shared build）
# ---------------------------------------------------------------------------
set(FFMPEG_ROOT "" CACHE PATH "Root of FFmpeg shared build (contains bin/ lib/ include/)")

if(NOT FFMPEG_ROOT AND DEFINED ENV{FFMPEG_ROOT})
    set(FFMPEG_ROOT "$ENV{FFMPEG_ROOT}")
endif()

unset(FFMPEG_INCLUDE_DIR CACHE)
foreach(_l IN ITEMS avcodec avformat avutil swscale swresample)
    unset(FFMPEG_LIB_${_l} CACHE)
endforeach()

find_path(FFMPEG_INCLUDE_DIR
    NAMES libavcodec/avcodec.h
    HINTS ${FFMPEG_ROOT}
    PATH_SUFFIXES include
)

set(FFMPEG_LIB_NAMES avcodec avformat avutil swscale swresample)
set(FFMPEG_LIBS "")
set(FFMPEG_MISSING "")

foreach(_l IN LISTS FFMPEG_LIB_NAMES)
    find_library(FFMPEG_LIB_${_l}
        NAMES ${_l}
        HINTS ${FFMPEG_ROOT}
        PATH_SUFFIXES lib
    )
    if(FFMPEG_LIB_${_l})
        list(APPEND FFMPEG_LIBS ${FFMPEG_LIB_${_l}})
    else()
        list(APPEND FFMPEG_MISSING ${_l})
    endif()
endforeach()

if(FFMPEG_INCLUDE_DIR AND NOT FFMPEG_MISSING)
    set(RC_WITH_FFMPEG ON)

    add_library(FFmpeg::FFmpeg INTERFACE IMPORTED)
    set_target_properties(FFmpeg::FFmpeg PROPERTIES
        INTERFACE_INCLUDE_DIRECTORIES "${FFMPEG_INCLUDE_DIR}"
        INTERFACE_LINK_LIBRARIES "${FFMPEG_LIBS}"
    )

    message(STATUS "----------------------------------------------------")
    message(STATUS "FFmpeg FOUND")
    message(STATUS "  root    : ${FFMPEG_ROOT}")
    message(STATUS "  include : ${FFMPEG_INCLUDE_DIR}")
    message(STATUS "  libs    : ${FFMPEG_LIBS}")
    message(STATUS "----------------------------------------------------")
else()
    set(RC_WITH_FFMPEG OFF)

    message(WARNING "====================================================")
    message(WARNING "FFmpeg NOT found - will fall back to JPEG only")
    message(WARNING "  FFMPEG_ROOT : ${FFMPEG_ROOT}")
    message(WARNING "  include     : ${FFMPEG_INCLUDE_DIR}")
    message(WARNING "  missing libs: ${FFMPEG_MISSING}")
    message(WARNING "====================================================")
endif()

# ---------------------------------------------------------------------------
add_executable(RemoteControl WIN32
    src/main.cpp
    src/MainWindow.h
    src/MainWindow.cpp
    src/DiscoveryManager.h
    src/DiscoveryManager.cpp
    src/SettingsManager.h
    src/SettingsManager.cpp
    src/LanguageManager.h
    src/LanguageManager.cpp
    src/HostInfo.h
    src/Version.h
    src/EncoderDetector.h
    src/EncoderDetector.cpp
    src/SessionWindow.h
    src/SessionWindow.cpp
    src/SessionManager.h
    src/SessionManager.cpp
    src/StreamServer.h
    src/StreamServer.cpp
    src/H264Encoder.h
    src/H264Encoder.cpp
    src/H264StreamServer.h
    src/H264StreamServer.cpp
    src/StreamClient.h
    src/StreamClient.cpp
    src/H264StreamClient.h
    src/H264StreamClient.cpp
    src/InputServer.h
    src/InputServer.cpp
    src/InputClient.h
    src/InputClient.cpp
    src/ControlOverlay.h
    src/ControlOverlay.cpp
)

target_include_directories(RemoteControl PRIVATE src)
target_link_libraries(RemoteControl PRIVATE Qt6::Widgets Qt6::Network)

if(RC_WITH_FFMPEG)
    target_link_libraries(RemoteControl PRIVATE FFmpeg::FFmpeg)
    target_compile_definitions(RemoteControl PRIVATE RC_WITH_FFMPEG=1)
else()
    target_compile_definitions(RemoteControl PRIVATE RC_WITH_FFMPEG=0)
endif()

set_target_properties(RemoteControl PROPERTIES
    WIN32_EXECUTABLE TRUE
)
