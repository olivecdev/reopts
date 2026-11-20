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
add_reopts_test(reopts_help_chrono_tests test_help_chrono.cpp REFLECTION)
add_reopts_test(reopts_subcommand_tests test_subcommand.cpp REFLECTION)

# Two-TU ODR proof: no manual -freflection, so the flag must arrive via
# reopts::reopts; a propagation regression fails this target.
add_executable(reopts_odr_tests test_odr_a.cpp test_odr_b.cpp)
target_link_libraries(reopts_odr_tests PRIVATE Boost::ut reopts::reopts reopts_dev_warnings)
target_compile_features(reopts_odr_tests PRIVATE cxx_std_26)
add_test(NAME reopts_odr_tests COMMAND reopts_odr_tests)

# Compile-fail tests: each neg/ TU must not compile. One inverted
# `try_compile` mechanism; do not add a second.
function(add_reopts_neg_test name)
    cmake_parse_arguments(ARG "" "EXPECTED_DIAGNOSTIC;FORBIDDEN_DIAGNOSTIC" "" ${ARGN})
    try_compile(OK
        ${CMAKE_CURRENT_BINARY_DIR}/neg/${name}
        SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/neg/${name}.cpp
        CMAKE_FLAGS "-DCMAKE_CXX_STANDARD=26"
                    "-DINCLUDE_DIRECTORIES=${PROJECT_SOURCE_DIR}/include"
        COMPILE_DEFINITIONS -freflection
        OUTPUT_VARIABLE OUT)
    if(OK)
        message(FATAL_ERROR "neg test '${name}' unexpectedly compiled:\n${OUT}")
    endif()
    if(ARG_EXPECTED_DIAGNOSTIC)
        string(FIND "${OUT}" "${ARG_EXPECTED_DIAGNOSTIC}" POS)
        if(POS EQUAL -1)
            message(FATAL_ERROR
                "neg test '${name}' did not report '${ARG_EXPECTED_DIAGNOSTIC}':\n${OUT}")
        endif()
    endif()
    if(ARG_FORBIDDEN_DIAGNOSTIC)
        string(FIND "${OUT}" "${ARG_FORBIDDEN_DIAGNOSTIC}" POS)
        if(NOT POS EQUAL -1)
            message(FATAL_ERROR
                "neg test '${name}' unexpectedly reported '${ARG_FORBIDDEN_DIAGNOSTIC}':\n${OUT}")
        endif()
    endif()
endfunction()

add_reopts_neg_test(neg_anonymous_union
    EXPECTED_DIAGNOSTIC "reopts: struct 'Bad' has an anonymous union/unnamed member"
    FORBIDDEN_DIAGNOSTIC "std::meta::exception")
add_reopts_neg_test(neg_bare_variant_collision)
add_reopts_neg_test(neg_variant_alias_collision)
add_reopts_neg_test(neg_empty_alternate)
add_reopts_neg_test(neg_underscore_member)
add_reopts_neg_test(neg_empty_subcommand_alias)
add_reopts_neg_test(neg_non_ascii_member)
add_reopts_neg_test(neg_non_ascii_alias)
add_reopts_neg_test(neg_duplicate_format)
add_reopts_neg_test(neg_nul_format)
add_reopts_neg_test(neg_separator_alias)
add_reopts_neg_test(neg_dash_subcommand_alias)
add_reopts_neg_test(neg_unsupported_clock)
add_reopts_neg_test(neg_custom_clock)
add_reopts_neg_test(neg_nested_chrono)
add_reopts_neg_test(neg_fixed_span)
add_reopts_neg_test(neg_wrong_width_span)
add_reopts_neg_test(neg_cmdline_borrowed_view
    EXPECTED_DIAGNOSTIC "parse_cmdline cannot store std::basic_string_view members")
add_reopts_neg_test(neg_private_member)
add_reopts_neg_test(neg_non_default_constructible)
