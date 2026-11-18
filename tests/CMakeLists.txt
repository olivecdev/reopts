find_package(ut REQUIRED)

add_executable(reopts_chunk_words_tests test_chunk_words.cpp)
target_link_libraries(reopts_chunk_words_tests PRIVATE Boost::ut reopts::reopts)
target_compile_features(reopts_chunk_words_tests PRIVATE cxx_std_26)
add_test(NAME reopts_chunk_words_tests COMMAND reopts_chunk_words_tests)

add_executable(reopts_lexer_tests test_lexer.cpp)
target_link_libraries(reopts_lexer_tests PRIVATE Boost::ut reopts::reopts)
target_compile_features(reopts_lexer_tests PRIVATE cxx_std_26)
add_test(NAME reopts_lexer_tests COMMAND reopts_lexer_tests)

add_executable(reopts_parse_struct_tests test_parse_struct.cpp)
target_link_libraries(reopts_parse_struct_tests PRIVATE Boost::ut reopts::reopts)
target_compile_features(reopts_parse_struct_tests PRIVATE cxx_std_26)
target_compile_options(reopts_parse_struct_tests PRIVATE -freflection)
add_test(NAME reopts_parse_struct_tests COMMAND reopts_parse_struct_tests)

add_executable(reopts_help_tests test_help.cpp)
target_link_libraries(reopts_help_tests PRIVATE Boost::ut reopts::reopts)
target_compile_features(reopts_help_tests PRIVATE cxx_std_26)
target_compile_options(reopts_help_tests PRIVATE -freflection)
add_test(NAME reopts_help_tests COMMAND reopts_help_tests)
