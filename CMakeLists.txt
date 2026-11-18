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
project(reopts VERSION 0.0.1 LANGUAGES CXX)

option(REOPTS_BUILD_TESTS "Build reopts tests" ${PROJECT_IS_TOP_LEVEL})
option(REOPTS_FUZZ "Build fuzzing harnesses (Clang libFuzzer tiers, or the GNU engine tier with REOPTS_FUZZ_ENGINE)" OFF)
add_library(reopts INTERFACE)
add_library(reopts::reopts ALIAS reopts)

target_sources(reopts INTERFACE
    FILE_SET HEADERS
    BASE_DIRS include
    FILES include/reopts/reopts.hpp
          include/reopts/lexer.hpp
          include/reopts/parser.hpp
          include/reopts/detail/chunk_words_view.hpp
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

if(REOPTS_BUILD_TESTS)
    include(CTest)
    enable_testing()
    add_subdirectory(tests)
endif()

if(REOPTS_FUZZ)
    add_subdirectory(fuzz)
endif()
