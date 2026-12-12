cmake_minimum_required(VERSION 3.20)
project(veux-fingerprint-kcm-qml VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(ECM 6.0 REQUIRED NO_MODULE)
set(CMAKE_MODULE_PATH ${ECM_MODULE_PATH} ${CMAKE_MODULE_PATH})
include(KDEInstallDirs)
include(KDECMakeSettings)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core DBus Qml Quick)
find_package(KF6 6.0 REQUIRED COMPONENTS CoreAddons Config I18n KCMUtils WidgetsAddons)

add_library(kcm_veux_fingerprint MODULE
    src/veuxfingerprintkcm.cpp
    src/veuxfingerprintkcm.h
    src/veuxfingerprintkcm.json
)
set_source_files_properties(src/veuxfingerprintkcm.json PROPERTIES HEADER_FILE_ONLY TRUE)

# The target distribution ships KCMUtilsQuick headers/library but no separate
# KF6KCMUtilsQuickConfig.cmake, so link the private Quick library explicitly.
target_include_directories(kcm_veux_fingerprint PRIVATE
    /usr/include/KF6/KCMUtilsQuick
    /usr/include/KF6/KCMUtilsCore
)

target_link_libraries(kcm_veux_fingerprint PRIVATE
    Qt6::DBus
    Qt6::Qml
    Qt6::Quick
    KF6::CoreAddons
    KF6::ConfigCore
    KF6::ConfigGui
    KF6::I18n
    KF6::KCMUtils
    KF6::WidgetsAddons
    /usr/lib/libKF6KCMUtilsCore.so
    /usr/lib/libKF6KCMUtilsQuick.so
)

set_target_properties(kcm_veux_fingerprint PROPERTIES
    PREFIX ""
    OUTPUT_NAME kcm_veux_fingerprint
)

# KQuickConfigModule loads its main UI from a resource baked into the plugin.
# The expected path is :/kcm/<plugin-id>/main.qml.
qt_add_resources(kcm_veux_fingerprint veux_kcm_qml
    PREFIX "/kcm/kcm_veux_fingerprint"
    BASE "package/contents/ui"
    FILES package/contents/ui/main.qml
)

install(TARGETS kcm_veux_fingerprint
    DESTINATION ${KDE_INSTALL_LIBDIR}/qt6/plugins/plasma/kcms/systemsettings
)

# KPackage layout used by KQuickConfigModuleLoader.
install(DIRECTORY package/
    DESTINATION ${KDE_INSTALL_DATADIR}/kpackage/kcms/kcm_veux_fingerprint
)
