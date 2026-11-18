find_package(ut REQUIRED)

# One stanza per suite: reflection TUs (parse/help/subcommand) need
# -freflection, the lexer TUs stay reflection-free. Requirement is explicit
# per target instead of per directory, so a future non-reflection suite
# cannot silently inherit the flag (or miss it).
function(add_reopts_test name source)
    cmake_parse_arguments(ARG "REFLECTION" "" "" ${ARGN})
    add_executable(${name} ${source})
    target_link_libraries(${name} PRIVATE Boost::ut reopts::reopts reopts_dev_warnings)
    target_compile_features(${name} PRIVATE cxx_std_26)
    if(ARG_REFLECTION)
        target_compile_options(${name} PRIVATE -freflection)
    endif()
    add_test(NAME ${name} COMMAND ${name})
endfunction()

add_reopts_test(reopts_chunk_words_tests test_chunk_words.cpp)
add_reopts_test(reopts_lexer_tests test_lexer.cpp)
add_reopts_test(reopts_parse_struct_tests test_parse_struct.cpp REFLECTION)
add_reopts_test(reopts_help_tests test_help.cpp REFLECTION)
add_reopts_test(reopts_subcommand_tests test_subcommand.cpp REFLECTION)
