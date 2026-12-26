cmake_minimum_required(VERSION 3.20)
project(RemoteControl VERSION 0.8 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets Network)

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
    src/StreamClient.h
    src/StreamClient.cpp
    src/InputServer.h
    src/InputServer.cpp
    src/InputClient.h
    src/InputClient.cpp
    src/ControlOverlay.h
    src/ControlOverlay.cpp
)

target_include_directories(RemoteControl PRIVATE src)
target_link_libraries(RemoteControl PRIVATE Qt6::Widgets Qt6::Network)

set_target_properties(RemoteControl PROPERTIES
    WIN32_EXECUTABLE TRUE
)
