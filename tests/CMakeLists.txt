# Test build of e384commLib: compiles the whole library on Linux without the vendor SDKs.
#
#   cmake -S tests -B build-tests && cmake --build build-tests -j && ctest --test-dir build-tests
#   (or simply scripts/check)
#
# FrontPanel, FTD2XX and libMPSSE are replaced by the declarations in tests/stubs: every call fails,
# so no test can talk to real hardware. toml++, ftdi_utils and GoogleTest are fetched from GitHub.

cmake_minimum_required(VERSION 3.24)

project(e384commlib_tests LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(E384COMMLIB_COVERAGE "Instrument the build for coverage (gcc/clang)" OFF)

get_filename_component(E384COMMLIB_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)

# Dependencies ---------------------------------------------------------------------------------------

include(FetchContent)

FetchContent_Declare(tomlplusplus
    GIT_REPOSITORY https://github.com/marzer/tomlplusplus.git
    GIT_TAG v3.4.0
    GIT_SHALLOW TRUE
)

# Only the sources are needed: its own CMakeLists looks for libMPSSE, which the stubs replace.
FetchContent_Declare(ftdi_utils
    GIT_REPOSITORY https://github.com/Elements-SRL/ftdi_utils.git
    GIT_TAG 8d5f994ae6b80e3dd7c7559da6f5786afcf4bbc5
    SOURCE_SUBDIR do-not-configure
)

FetchContent_Declare(googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG v1.14.0
    GIT_SHALLOW TRUE
)
set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)

FetchContent_MakeAvailable(tomlplusplus ftdi_utils googletest)

# The library, with stubbed vendor SDKs -----------------------------------------------------------------

include(${E384COMMLIB_ROOT}/cmake/sources.cmake)
list(TRANSFORM LIB_SOURCES PREPEND "${E384COMMLIB_ROOT}/")

add_library(e384commlib_testable STATIC
    ${LIB_SOURCES}
    ${ftdi_utils_SOURCE_DIR}/src/ftd2xxwrapper.cpp
    ${ftdi_utils_SOURCE_DIR}/src/internal/ftdilibraries.cpp
    ${ftdi_utils_SOURCE_DIR}/src/internal/handleregistry.cpp
    ${ftdi_utils_SOURCE_DIR}/src/internal/sharedlibrary.cpp
    ${ftdi_utils_SOURCE_DIR}/src/internal/usbdevicepresence.cpp
    ${ftdi_utils_SOURCE_DIR}/src/ftdicalibrationeeprom.cpp
    ${ftdi_utils_SOURCE_DIR}/src/ftdieeprom.cpp
    ${ftdi_utils_SOURCE_DIR}/src/ftdieeprom56.cpp
    ${ftdi_utils_SOURCE_DIR}/src/ftdieepromdemo.cpp
)

target_include_directories(e384commlib_testable
    PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/stubs
    ${E384COMMLIB_ROOT}/src
    ${E384COMMLIB_ROOT}/src/calibration
    ${E384COMMLIB_ROOT}/src/devices
    ${E384COMMLIB_ROOT}/src/model
    ${E384COMMLIB_ROOT}/src/peripherals
    ${E384COMMLIB_ROOT}/include
    ${ftdi_utils_SOURCE_DIR}/src
    ${tomlplusplus_SOURCE_DIR}
)

target_compile_definitions(e384commlib_testable
    PUBLIC
    E384COMMLIB_STATIC
    FTDI_UTILS_STATIC
    FTDIUTILS_VER_MAJOR=1 FTDIUTILS_VER_MINOR=6 FTDIUTILS_VER_PATCH=1
    COMMLIB_MAJOR=0 COMMLIB_MINOR=0 COMMLIB_PATCH=0
    TOML_EXCEPTIONS=0
)

# The library is built with MSVC: see stubs/test_compat.h.
target_compile_options(e384commlib_testable PUBLIC
    "$<$<COMPILE_LANG_AND_ID:CXX,GNU,Clang>:SHELL:-include ${CMAKE_CURRENT_SOURCE_DIR}/stubs/test_compat.h>"
    "$<$<COMPILE_LANG_AND_ID:CXX,GNU,Clang>:-w>"
)

find_package(Threads REQUIRED)
target_link_libraries(e384commlib_testable PUBLIC Threads::Threads ${CMAKE_DL_LIBS})

if(E384COMMLIB_COVERAGE)
    target_compile_options(e384commlib_testable PUBLIC --coverage -O0)
    target_link_options(e384commlib_testable PUBLIC --coverage)
endif()

# Tests ------------------------------------------------------------------------------------------------

# Shared test support: device catalogue, inspector, scenario corpus.
add_library(e384commlib_testsupport STATIC
    deviceinspector.cpp
    devicecatalogue.cpp
    scenarios.cpp
)
target_link_libraries(e384commlib_testsupport PUBLIC e384commlib_testable)
target_include_directories(e384commlib_testsupport PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

# Runs one (device, scenario) in a fresh process; used by test_command_traces.cpp.
# instantclock.cpp is compiled into each executable (not the archive) so its sleep functions always win.
add_executable(e384commlib_trace_runner tracerunner.cpp instantclock.cpp)
target_link_libraries(e384commlib_trace_runner PRIVATE e384commlib_testsupport)

add_executable(e384commlib_tests
    goldenfile.cpp
    test_device_snapshot.cpp
    test_factory.cpp
    test_command_traces.cpp
    instantclock.cpp
)
add_dependencies(e384commlib_tests e384commlib_trace_runner)

target_link_libraries(e384commlib_tests PRIVATE e384commlib_testsupport GTest::gtest_main)
target_compile_definitions(e384commlib_tests PRIVATE
    E384COMMLIB_GOLDEN_DIR="${CMAKE_CURRENT_SOURCE_DIR}/golden"
    E384COMMLIB_TRACE_RUNNER="$<TARGET_FILE:e384commlib_trace_runner>"
)
target_include_directories(e384commlib_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}
)

enable_testing()
include(GoogleTest)
gtest_discover_tests(e384commlib_tests DISCOVERY_TIMEOUT 60)
