# libFuzzer harnesses: lexer / chunk-words / raw-cmdline / style tiers.
# parse_struct and the value layer are not fuzzable here: they need
# -freflection, which Clang does not implement (stays on GCC + unit
# tests; the engine/value harnesses want AFL++ instead). Harness inputs
# are the committed seed corpus plus whatever libFuzzer writes back
# (git-ignored).
if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    message(FATAL_ERROR "REOPTS_FUZZ requires Clang (libFuzzer has no GCC driver)")
endif()

function(add_fuzz_harness name)
    add_executable(${name} ${name}.cpp)
    target_link_libraries(${name} PRIVATE reopts::reopts)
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
