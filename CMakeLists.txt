cmake_minimum_required(VERSION 3.20)
project(SyError VERSION 1.0 LANGUAGES CXX)

include(GNUInstallDirs)

add_library(SyError INTERFACE)
add_library(SyError::SyError ALIAS SyError)
target_compile_features(SyError INTERFACE cxx_std_20)
target_include_directories(SyError INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)

# Test dependencies are defined in deps.cmake and resolved by JoToth/cppdeps.
# The default test workflow bootstraps cppdeps automatically if necessary.
set(SYERROR_CPPDEPS_CMAKE_DIR "" CACHE PATH "Optional path to JoToth/cppdeps/cmake")
option(SYERROR_USE_CPPDEPS "Use JoToth/cppdeps to obtain test dependencies" ON)

include(CTest)
# Examples participate in CTest only when explicitly enabled. Default stays one CTest test.
option(SYERROR_BUILD_EXAMPLES "Build standalone SyError examples" OFF)
if(SYERROR_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()
option(SYERROR_ENABLE_COVERAGE "Instrument tests for GCC gcov diagnostics" OFF)
if(SYERROR_ENABLE_COVERAGE)
    if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        message(FATAL_ERROR "SYERROR_ENABLE_COVERAGE requires GCC/g++ for gcov")
    endif()
    if(NOT BUILD_TESTING)
        message(FATAL_ERROR "SYERROR_ENABLE_COVERAGE requires BUILD_TESTING=ON")
    endif()
endif()
if(BUILD_TESTING)
    if(SYERROR_USE_CPPDEPS)
        if(SYERROR_CPPDEPS_CMAKE_DIR)
            # Compatibility with existing SyError users who supply a local module.
            set(_cppdeps_module "${SYERROR_CPPDEPS_CMAKE_DIR}/CppDepsBootstrap.cmake")
            if(NOT EXISTS "${_cppdeps_module}")
                message(FATAL_ERROR "cppdeps bootstrap module not found: ${_cppdeps_module}")
            endif()
            include("${_cppdeps_module}")
        else()
            # Official JoToth/cppdeps aligned standalone bootstrapper (v1.1.0 selected by presets).
            # It resolves the latest stable release, caches that choice and
            # handles source overrides / offline dependencies itself.
            set(CPPDEPS_BOOTSTRAP_URL
                "https://raw.githubusercontent.com/JoToth/cppdeps/main/bootstrap/cppdeps-bootstrap.cmake"
                CACHE STRING "CppDeps bootstrap URL")
            set(_cppdeps_bootstrap "${CMAKE_BINARY_DIR}/_cppdeps/cppdeps-bootstrap.cmake")
            file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/_cppdeps")
            file(DOWNLOAD "${CPPDEPS_BOOTSTRAP_URL}" "${_cppdeps_bootstrap}"
                TLS_VERIFY ON STATUS _cppdeps_download_status)
            list(GET _cppdeps_download_status 0 _cppdeps_download_code)
            if(NOT _cppdeps_download_code EQUAL 0)
                message(FATAL_ERROR
                    "Could not download official cppdeps bootstrapper: ${_cppdeps_download_status}. "
                    "For offline builds set CPPDEPS_BOOTSTRAP_SOURCE_DIR and use "
                    "CPPDEPS_BOOTSTRAP_URL=file:///path/to/cppdeps-bootstrap.cmake, "
                    "or set SYERROR_CPPDEPS_CMAKE_DIR to a local cppdeps/cmake directory.")
            endif()
            include("${_cppdeps_bootstrap}")
        endif()
        include("${CMAKE_CURRENT_SOURCE_DIR}/deps.cmake")
        cppdeps_install_all(WRITE_LOCKFILE)
    endif()
    # Tests must use genuine Catch2. Never report an adapter run as a test pass.
    if(NOT TARGET Catch2::Catch2WithMain)
        find_package(Catch2 3 CONFIG QUIET)
    endif()
    if(NOT TARGET Catch2::Catch2WithMain)
        message(FATAL_ERROR
            "Catch2 v3 is required for SyError tests. Install Catch2 v3 and set "
            "CMAKE_PREFIX_PATH or Catch2_DIR, or set SYERROR_CPPDEPS_CMAKE_DIR to a local cppdeps/cmake checkout. "
            "No standalone-adapter fallback is permitted.")
    endif()
    add_executable(syerror_tests tests/test_syerror.cpp tests/test_syerror_edge.cpp tests/test_delegate_pointer.cpp tests/test_allocation_failures.cpp
        tests/test_converter.cpp tests/test_noncopyable_copy_policy.cpp)
    target_link_libraries(syerror_tests PRIVATE SyError::SyError Catch2::Catch2WithMain)
    # Linux/GNU CTest only: intercept pthread_mutex_lock at the linker boundary
    # to simulate documented std::mutex::lock failures without invalid mutexes.
    # The wrapper and its tests are never included in the production interface.
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        target_sources(syerror_tests PRIVATE tests/test_mutex_failures.cpp)
        target_link_options(syerror_tests PRIVATE "LINKER:--wrap=pthread_mutex_lock")
    endif()
    # A single CTest entry runs the full Catch2 executable; works with installed
    # packages without depending on a separately installed Catch.cmake script.
    add_test(NAME syerror_tests COMMAND syerror_tests)
endif()

if(BUILD_TESTING AND SYERROR_ENABLE_COVERAGE)
    target_compile_options(syerror_tests PRIVATE --coverage -O0 -g)
    target_link_options(syerror_tests PRIVATE --coverage)
endif()

# Installable, relocatable CMake package for header-only downstream consumers.
# Neither Catch2 nor cppdeps is a transitive consumer dependency.
include(CMakePackageConfigHelpers)

set(SYERROR_CMAKE_INSTALL_DIR "${CMAKE_INSTALL_LIBDIR}/cmake/SyError")
configure_package_config_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/SyErrorConfig.cmake.in"
    "${CMAKE_CURRENT_BINARY_DIR}/SyErrorConfig.cmake"
    INSTALL_DESTINATION "${SYERROR_CMAKE_INSTALL_DIR}"
)
write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/SyErrorConfigVersion.cmake"
    VERSION "${PROJECT_VERSION}"
    COMPATIBILITY SameMajorVersion
    ARCH_INDEPENDENT
)
install(TARGETS SyError EXPORT SyErrorTargets)
install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/include/"
        DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}")
install(EXPORT SyErrorTargets
        FILE SyErrorTargets.cmake
        NAMESPACE SyError::
        DESTINATION "${SYERROR_CMAKE_INSTALL_DIR}")
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/SyErrorConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/SyErrorConfigVersion.cmake"
    DESTINATION "${SYERROR_CMAKE_INSTALL_DIR}")

# Ship the license with relocatable binary/source installations.
install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE"
        DESTINATION "${CMAKE_INSTALL_DATADIR}/licenses/SyError")
