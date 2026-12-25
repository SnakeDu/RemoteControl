cmake_minimum_required(VERSION 3.28)
project(RemoteControl VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets Network)

add_executable(RemoteControl WIN32
    src/main.cpp
    src/MainWindow.cpp
    src/SessionWindow.cpp
    src/PasswordDialog.cpp
    src/LanguageManager.cpp
    src/SettingsManager.cpp
    src/Utils.cpp
    src/NetworkDetector.cpp
    src/Discovery.cpp
)

target_include_directories(RemoteControl PRIVATE src)

target_link_libraries(RemoteControl PRIVATE
    Qt6::Widgets
    Qt6::Network
    crypt32
    iphlpapi
    ws2_32
)
