cmake_minimum_required(VERSION 3.20)
project(veux-fprint-status-plugin VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core DBus Qml)

add_library(veuxfingerprintplugin MODULE
    plugin.cpp
    fprintstatus.cpp
    fprintstatus.h
)

target_link_libraries(veuxfingerprintplugin PRIVATE
    Qt6::Core
    Qt6::DBus
    Qt6::Qml
)

set_target_properties(veuxfingerprintplugin PROPERTIES
    OUTPUT_NAME veuxfingerprintplugin
)

include(GNUInstallDirs)
install(TARGETS veuxfingerprintplugin
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/qt6/qml/org/kde/veux/fingerprint
)
install(FILES qmldir
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/qt6/qml/org/kde/veux/fingerprint
)
