#
#                                                             ░██               
#                                                             ░██               
#                ░██░████  ░███████   ░███████  ░████████  ░████████  ░███████  
#░██████ ░██████ ░███     ░██    ░██ ░██    ░██ ░██    ░██    ░██    ░██        
#                ░██      ░█████████ ░██    ░██ ░██    ░██    ░██     ░███████  
#                ░██      ░██        ░██    ░██ ░███   ░██    ░██           ░██ 
#                ░██       ░███████   ░███████  ░██░█████      ░████  ░███████  
#                                               ░██                             
#                                               ░██                             
#
#   SPDX-FileCopyrightText: 2026 Carlos Nihelton <cn@olivec.dev>
#   SPDX-License-Identifier: Apache-2.0
#
# CMakeLists.txt optimized for a single-header-only-library project.
cmake_minimum_required(VERSION 3.26)
project(reopts VERSION 0.0.1
    DESCRIPTION "C++26 static-reflection command line parser"
    LANGUAGES CXX)

option(REOPTS_BUILD_TESTS "Build reopts tests" ${PROJECT_IS_TOP_LEVEL})
option(REOPTS_FUZZ "Build fuzzing harnesses (Clang libFuzzer tiers, or the GNU engine tier with REOPTS_FUZZ_ENGINE)" OFF)
add_library(reopts INTERFACE)
add_library(reopts::reopts ALIAS reopts)

target_sources(reopts INTERFACE
    FILE_SET HEADERS
    BASE_DIRS include
    FILES include/reopts/reopts.hpp
          include/reopts/annotations.hpp
          include/reopts/chrono.hpp
          include/reopts/help.hpp
          include/reopts/parser.hpp
          include/reopts/style.hpp
          include/reopts/detail/chunk_words_view.hpp
          include/reopts/detail/lexer.hpp
          include/reopts/detail/reflection.hpp
)
target_compile_features(reopts INTERFACE cxx_std_26)

include(GNUInstallDirs)

install(TARGETS reopts
    EXPORT reoptsTargets
    FILE_SET HEADERS DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)

install(EXPORT reoptsTargets
    FILE reoptsConfig.cmake
    NAMESPACE reopts::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/reopts
)

# CPS package export (Common Package Specification): describes the installed
# target so non-CMake consumers — and CMake >= 4.3 `find_package` — can read
# the package without evaluating CMake script. `install(PACKAGE_INFO)` is
# new in CMake 4.3, so this is guarded: older CMake still gets the classic
# `reoptsConfig.cmake` above. The package name matches `PROJECT_NAME`, so
# version/description metadata is inherited from `project()`; targets import
# as `reopts::reopts`, same as the CMake-script export.
if(CMAKE_VERSION VERSION_GREATER_EQUAL "4.3")
    install(PACKAGE_INFO reopts
        EXPORT reoptsTargets
        VERSION ${PROJECT_VERSION}
        COMPAT_VERSION ${PROJECT_VERSION}
        DEFAULT_TARGETS reopts
        LICENSE "Apache-2.0"
    )
endif()

if(REOPTS_BUILD_TESTS)
    include(CTest)
    enable_testing()
    add_subdirectory(tests)
endif()

if(REOPTS_FUZZ)
    add_subdirectory(fuzz)
endif()
