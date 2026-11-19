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
cmake_minimum_required(VERSION 3.30)
project(reopts VERSION 0.0.1
    DESCRIPTION "C++26 static-reflection command line parser"
    LANGUAGES CXX)

option(REOPTS_BUILD_TESTS "Build reopts tests" ${PROJECT_IS_TOP_LEVEL})
option(REOPTS_FUZZ "Build fuzzing harnesses (Clang libFuzzer tiers, or the GNU engine tier with REOPTS_FUZZ_ENGINE)" OFF)
option(REOPTS_WERROR "Treat warnings as errors in reopts' own targets (tests, fuzz harnesses)" OFF)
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

# P2996 reflection for consumers (L6): the headers need `-freflection`
# to parse, so propagate it automatically — `find_package` consumers
# never pass it by hand. A plain option under a configure-time
# compiler check, not a genex: the CPS `install(PACKAGE_INFO)` export
# cannot represent generator expressions, and any toolchain able to
# consume the library is GCC 16+ (reflection is a hard requirement —
# other compilers fail at the headers regardless). The configure-time
# FATAL_ERROR below stays as backstop for direct configures on
# toolchains without reflection.
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION VERSION_GREATER_EQUAL 16)
    target_compile_options(reopts INTERFACE -freflection)
endif()

# Private warning set for our own targets (tests, fuzz harnesses) — never
# linked to the INTERFACE target, so consumers are unaffected.
add_library(reopts_dev_warnings INTERFACE)
target_compile_options(reopts_dev_warnings INTERFACE
    $<$<OR:$<CXX_COMPILER_ID:GNU>,$<CXX_COMPILER_ID:Clang>>:-Wall;-Wextra>
    $<$<CXX_COMPILER_ID:MSVC>:/W4>
    $<$<AND:$<BOOL:${REOPTS_WERROR}>,$<OR:$<CXX_COMPILER_ID:GNU>,$<CXX_COMPILER_ID:Clang>>>:-Werror>
    $<$<AND:$<BOOL:${REOPTS_WERROR}>,$<CXX_COMPILER_ID:MSVC>>:/WX>
)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

install(TARGETS reopts
    EXPORT reoptsTargets
    FILE_SET HEADERS DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)

install(EXPORT reoptsTargets
    FILE reoptsConfig.cmake
    NAMESPACE reopts::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/reopts
)

# Version file so `find_package(reopts <version> CONFIG)` resolves.
# Header-only: ARCH_INDEPENDENT is correct (and avoids multiarch mismatch).
write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/reoptsConfigVersion.cmake"
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY AnyNewerVersion
    ARCH_INDEPENDENT
)
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/reoptsConfigVersion.cmake"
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

# The engine is P2996 throughout: without reflection the test TUs fail
# with pages of template errors (Clang rejects even the `-freflection`
# flag outright). Fail here, in one sentence, instead.
if(REOPTS_BUILD_TESTS)
    if(NOT (CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND
            CMAKE_CXX_COMPILER_VERSION VERSION_GREATER_EQUAL 16))
        message(FATAL_ERROR
            "REOPTS_BUILD_TESTS needs GCC 16+ (-freflection, P2996); "
            "got ${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}")
    endif()
    include(CTest)
    add_subdirectory(tests)
endif()

if(REOPTS_FUZZ)
    add_subdirectory(fuzz)
endif()
