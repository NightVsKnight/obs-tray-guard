cmake_minimum_required(VERSION 3.22)
project(obs_tray_guard VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 6.5 COMPONENTS Core Gui Widgets WebSockets REQUIRED)

add_executable(obs_tray_guard
    src/main.cpp
    src/TrayApp.h
    src/TrayApp.cpp
    src/ObsClient.h
    src/ObsClient.cpp
    #resources.qrc
)

target_link_libraries(obs_tray_guard
    PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::WebSockets
)

# macOS: build as app bundle & use Info.plist so it’s tray-only (LSUIElement)
if(APPLE)
    set_target_properties(obs_tray_guard PROPERTIES
        MACOSX_BUNDLE ON
        MACOSX_BUNDLE_INFO_PLIST ${CMAKE_SOURCE_DIR}/Info.plist
    )
endif()
