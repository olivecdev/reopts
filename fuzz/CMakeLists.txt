include("${reopts_SOURCE_DIR}/cmake/ReoptsDevWarnings.cmake")
# Fuzzer tiers, invariants, and usage live in docs/fuzzing.md.
option(REOPTS_FUZZ_ENGINE "Build the full-engine harness (needs GCC -freflection; pairs with AFL++)" OFF)

if(REOPTS_FUZZ_ENGINE)
    if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        message(FATAL_ERROR "REOPTS_FUZZ_ENGINE needs GCC (-freflection is unimplemented in Clang)")
    endif()

    if(CMAKE_CXX_COMPILER_VERSION VERSION_LESS 16)
        message(FATAL_ERROR
            "REOPTS_FUZZ_ENGINE needs GCC 16+ (-freflection, P2996); "
            "got ${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}")
    endif()

    add_executable(fuzz_parse fuzz_parse.cpp)
    target_link_libraries(fuzz_parse PRIVATE reopts::reopts reopts_dev_warnings)
    target_compile_features(fuzz_parse PRIVATE cxx_std_26)
    # -freflection for the engine; sanitizers always on, coverage comes
    # from the compiler wrapper (afl-g++-fast) when used.
    target_compile_options(fuzz_parse PRIVATE
        -g -fno-omit-frame-pointer -freflection -fsanitize=address,undefined
    )
    target_link_options(fuzz_parse PRIVATE -fsanitize=address,undefined)
else()
    if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
        message(FATAL_ERROR "REOPTS_FUZZ requires Clang (libFuzzer has no GCC driver)")
    endif()

    function(add_fuzz_harness name)
        add_executable(${name} ${name}.cpp)
        target_link_libraries(${name} PRIVATE reopts::reopts reopts_dev_warnings)
        target_compile_features(${name} PRIVATE cxx_std_26)
        target_compile_options(${name} PRIVATE
            -g -fno-omit-frame-pointer -fsanitize=fuzzer,address,undefined
        )
        target_link_options(${name} PRIVATE -fsanitize=fuzzer,address,undefined)
    endfunction()

    add_fuzz_harness(fuzz_chunk_words)
    add_fuzz_harness(fuzz_lexer)
    add_fuzz_harness(fuzz_cmdline)
    add_fuzz_harness(fuzz_style)
endif()
