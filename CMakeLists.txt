cmake_minimum_required(VERSION 3.27) # ftdi_utils >= 1.6 exports $<COMPILE_ONLY:...>

project(e384commlib
    VERSION 0.50.1
    LANGUAGES CXX
)

include(CMakePackageConfigHelpers)
include(GNUInstallDirs)

option(BUILD_FOR_LABVIEW "Build the library as a DLL wrapper for LabVIEW" OFF)

# Library

set(E384COMMLIB_ROOT ${CMAKE_CURRENT_SOURCE_DIR})
include(cmake/sources.cmake)

if(BUILD_FOR_LABVIEW)
    set(TARGET_NAME "e384commlib_labview")

    list(APPEND LIB_SOURCES src/e384commlib_labview.cpp)
    set(LIB_HEADERS include/e384commlib_labview.h)

    add_library(${TARGET_NAME} SHARED ${LIB_SOURCES} ${LIB_HEADERS})
    add_library(e384commlib::e384commlib ALIAS ${TARGET_NAME})

    target_compile_definitions(${TARGET_NAME} PRIVATE
        E384COMMLIB_LIBRARY
    )

    target_compile_definitions(${TARGET_NAME} PUBLIC
        E384COMMLIB_LABVIEW_WRAPPER
    )

    cmake_path(SET LABVIEW_TO_C_PATH_CMAKE "$ENV{LABVIEW_TO_C_PATH}")
	include(${LABVIEW_TO_C_PATH_CMAKE}cmake/Findlabview2c.cmake)

	target_link_libraries(${TARGET_NAME}
		PUBLIC
		labview2c::labview2c
	)

else()
    set(TARGET_NAME "e384commlib")

    add_library(${TARGET_NAME} STATIC ${LIB_SOURCES})
    add_library(e384commlib::e384commlib ALIAS ${TARGET_NAME})

    target_compile_definitions(${TARGET_NAME} PUBLIC E384COMMLIB_STATIC)

endif()

# Device database (embedded SQL + SQLite)

include(cmake/devicedb.cmake)
e384commlib_add_device_db(${TARGET_NAME} ${CMAKE_CURRENT_SOURCE_DIR})

# C standard

set_target_properties(${TARGET_NAME} PROPERTIES
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS OFF
)

# Include directories

target_include_directories(${TARGET_NAME}
    PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src/calibration>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src/devices>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src/model>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src/peripherals>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)

# Defines

target_compile_definitions(${TARGET_NAME}
    PUBLIC
    COMMLIB_MAJOR=${PROJECT_VERSION_MAJOR}
    COMMLIB_MINOR=${PROJECT_VERSION_MINOR}
    COMMLIB_PATCH=${PROJECT_VERSION_PATCH}
)

# Transitive dependency

cmake_path(SET FRONT_PANEL_PATH_CMAKE "$ENV{FRONT_PANEL_PATH}")
include(${FRONT_PANEL_PATH_CMAKE}/cmake/FindFrontPanel.cmake)

cmake_path(SET TOML_PP_PATH_CMAKE "$ENV{TOML_PP_PATH}")
include(${TOML_PP_PATH_CMAKE}/cmake/Findtomlpp.cmake)

cmake_path(SET FTDI_UTILS_PATH_CMAKE "$ENV{FTDI_UTILS_PATH}")
list(APPEND CMAKE_PREFIX_PATH "${FTDI_UTILS_PATH_CMAKE}")

find_package(ftdi_utils 1.6.1 REQUIRED CONFIG)

target_link_libraries(${TARGET_NAME}
    PUBLIC
    FrontPanel::FrontPanel
    tomlpp::tomlpp
    ftdi_utils::ftdi_utils
)

# CyAPI (Cypress FX3 SDK) is no longer linked: the UDB devices use e384_cyusb.dll, loaded at
# runtime (src/peripherals/cyusbwrapper.cpp). cfgmgr32 is the Windows API used to check whether
# a UDB device is plugged in before loading the DLL.
target_link_libraries(${TARGET_NAME}
    PRIVATE
    $<$<PLATFORM_ID:Windows>:cfgmgr32>
)

# FrontPanel (okFrontPanel.dll) is delay-loaded with MSVC: Windows does not load it when the program
# starts, e384commLib loads it only when an Opal Kelly device is used (src/peripherals/okfrontpanelwrapper.cpp).
# PUBLIC: /DELAYLOAD is an option of the final link, so it must reach the executable or DLL that links
# e384commLib (EMCR.exe, e384commlib_labview.dll), also through the installed package.
# The import library (okFrontPanel.lib) stays linked through FrontPanel::FrontPanel above.
target_link_options(${TARGET_NAME}
    PUBLIC
    $<$<CXX_COMPILER_ID:MSVC>:/DELAYLOAD:okFrontPanel.dll>
)
target_link_libraries(${TARGET_NAME}
    PUBLIC
    $<$<CXX_COMPILER_ID:MSVC>:delayimp>
)

# target name debug/release

set_target_properties(${TARGET_NAME} PROPERTIES
    DEBUG_POSTFIX d
)

# Install

cmake_path(SET E384COMMLIB_PATH_CMAKE "$ENV{E384COMMLIB_PATH}")
if(CMAKE_INSTALL_PREFIX_INITIALIZED_TO_DEFAULT)
    set(CMAKE_INSTALL_PREFIX ${E384COMMLIB_PATH_CMAKE} CACHE PATH "Install path" FORCE)
endif()

install(TARGETS ${TARGET_NAME}
    EXPORT e384commlibTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

# Install header

install(DIRECTORY include/
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
    FILES_MATCHING
    PATTERN "*.h"
    PATTERN "*.hpp"
)

# Export target

install(EXPORT e384commlibTargets
    FILE e384commlibTargets.cmake
    NAMESPACE e384commlib::
    DESTINATION "${CMAKE_INSTALL_PREFIX}/cmake"
)

# Config package

configure_package_config_file(
    cmake/e384commlibConfig.cmake.in
    ${CMAKE_CURRENT_BINARY_DIR}/e384commlibConfig.cmake
    INSTALL_DESTINATION ${CMAKE_INSTALL_PREFIX}/cmake
)

write_basic_package_version_file(
    ${CMAKE_CURRENT_BINARY_DIR}/e384commlibConfigVersion.cmake
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion
)

install(FILES
    ${CMAKE_CURRENT_BINARY_DIR}/e384commlibConfig.cmake
    ${CMAKE_CURRENT_BINARY_DIR}/e384commlibConfigVersion.cmake
    DESTINATION ${CMAKE_INSTALL_PREFIX}/cmake
)
