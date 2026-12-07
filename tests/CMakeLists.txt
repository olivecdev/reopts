include("${reopts_SOURCE_DIR}/cmake/ReoptsDevWarnings.cmake")
find_package(ut QUIET)
if(NOT TARGET Boost::ut)
    set(UT_VERSION v2.3.1)
    set(UT_HEADER_DIR "${CMAKE_BINARY_DIR}/_deps/ut-${UT_VERSION}")
    set(UT_HEADER "${UT_HEADER_DIR}/boost/ut.hpp")
    if(NOT EXISTS "${UT_HEADER}")
        file(
            DOWNLOAD
                https://raw.githubusercontent.com/boost-ext/ut/${UT_VERSION}/include/boost/ut.hpp
                "${UT_HEADER}"
            EXPECTED_HASH SHA256=5be9e228ba9055917e5c98a042858ae624ca9285e985b8297bd3ac2e2e49967d
            TLS_VERIFY ON
            TIMEOUT 60
        )
    endif()
    add_library(ut INTERFACE)
    target_include_directories(ut SYSTEM INTERFACE "${UT_HEADER_DIR}")
    add_library(Boost::ut ALIAS ut)
endif()

#Per - target - freflection : reflection TUs opt in, lexer TUs stay free.
function(add_reopts_test name source)
    add_executable(${name} ${source})
    target_link_libraries(${name} PRIVATE Boost::ut reopts::reopts reopts_dev_warnings)
    target_compile_features(${name} PRIVATE cxx_std_26)
    if("REFLECTION" IN_LIST ARGN)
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
add_reopts_test(reopts_remainder_tests test_remainder.cpp REFLECTION)
add_reopts_test(reopts_rename_tests test_rename.cpp REFLECTION)

#Two - TU ODR proof : the flag must arrive via reopts::reopts.
add_executable(reopts_odr_tests test_odr_a.cpp test_odr_b.cpp)
target_link_libraries(reopts_odr_tests PRIVATE Boost::ut reopts::reopts reopts_dev_warnings)
target_compile_features(reopts_odr_tests PRIVATE cxx_std_26)
add_test(NAME reopts_odr_tests COMMAND reopts_odr_tests)

#Compile - fail tests : each neg / TU must not compile(single try_compile mechanism).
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
add_reopts_neg_test(neg_remainder_wrong_type)
add_reopts_neg_test(neg_remainder_two)
add_reopts_neg_test(neg_remainder_not_last)
add_reopts_neg_test(neg_remainder_with_subcommand)
add_reopts_neg_test(neg_remainder_with_positional)
add_reopts_neg_test(neg_remainder_with_span)
add_reopts_neg_test(neg_cmdline_borrowed_view
    EXPECTED_DIAGNOSTIC "parse_cmdline cannot store std::basic_string_view members")
add_reopts_neg_test(neg_private_member)
add_reopts_neg_test(neg_non_default_constructible)
add_reopts_neg_test(neg_empty_struct
    EXPECTED_DIAGNOSTIC "empty structs have nothing to parse")
add_reopts_neg_test(neg_empty_help
    EXPECTED_DIAGNOSTIC "empty structs have nothing to parse")
add_reopts_neg_test(neg_allow_empty_counter
    EXPECTED_DIAGNOSTIC "AllowEmpty needs a valued member")
add_reopts_neg_test(neg_allow_empty_positional
    EXPECTED_DIAGNOSTIC "AllowEmpty applies to named values")
add_reopts_neg_test(neg_allow_empty_required_int
    EXPECTED_DIAGNOSTIC "AllowEmpty needs an optional or string-like")
add_reopts_neg_test(neg_once_positional
    EXPECTED_DIAGNOSTIC "Once applies to named members")
add_reopts_neg_test(neg_once_span
    EXPECTED_DIAGNOSTIC "take no annotations")
add_reopts_neg_test(neg_once_remainder
    EXPECTED_DIAGNOSTIC "take no annotations")
add_reopts_neg_test(neg_once_subcommand
    EXPECTED_DIAGNOSTIC "take no param annotations")
add_reopts_neg_test(neg_rename_positional
    EXPECTED_DIAGNOSTIC "Rename applies only to named members")
add_reopts_neg_test(neg_rename_duplicate
    EXPECTED_DIAGNOSTIC "more than one Rename annotation")
add_reopts_neg_test(neg_rename_empty
    EXPECTED_DIAGNOSTIC "invalid Rename spelling")
add_reopts_neg_test(neg_rename_with_alternate
    EXPECTED_DIAGNOSTIC "cannot combine with Alternate")
add_reopts_neg_test(neg_rename_negatable
    EXPECTED_DIAGNOSTIC "cannot combine with Negatable")
add_reopts_neg_test(neg_rename_separator
    EXPECTED_DIAGNOSTIC "invalid Rename spelling")
add_reopts_neg_test(neg_rename_collision
    EXPECTED_DIAGNOSTIC "Duplicate CLI spelling")
add_reopts_neg_test(neg_rename_remainder
    EXPECTED_DIAGNOSTIC "Rename applies only to named members")
add_reopts_neg_test(neg_rename_subcommand
    EXPECTED_DIAGNOSTIC "Rename applies only to named members")
add_reopts_neg_test(neg_rename_subcommand_alt
    EXPECTED_DIAGNOSTIC "rename the type itself")
