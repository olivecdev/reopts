#include <array>
#include <boost/ut.hpp>
#include <concepts>
#include <cstddef>
#include <iterator>
#include <ranges>
#include <reopts/detail/chunk_words_view.hpp>
#include <string_view>
#include <vector>

namespace {
    using reopts::detail::chunk_words;
    using reopts::detail::ChunkWordsView;

    [[nodiscard]]
    std::vector<std::string_view> collect(std::string_view id) {
        std::vector<std::string_view> out;
        for (auto word : ChunkWordsView{id}) {
            out.push_back(word);
        }
        return out;
    }

    [[nodiscard]]
    bool words_alias_source(std::string_view id) {
        auto in_source = [&id](std::string_view word) {
            return word.data() >= id.data() && word.data() + word.size() <= id.data() + id.size() &&
                   !word.empty();
        };
        return std::ranges::all_of(ChunkWordsView{id}, in_source);
    }
} // namespace

int main() {
    using namespace boost::ut;
    using namespace boost::ut::literals;
    using V = std::vector<std::string_view>;

    "empty"_test = [] {
        expect(collect("").empty());
        expect(collect("_").empty());
        expect(collect("__").empty());
        expect(collect("___").empty());
        expect(ChunkWordsView{""}.begin() == ChunkWordsView{""}.end());
    };

    "snake"_test = [] {
        expect(collect("foo") == V{"foo"});
        expect(collect("foo_bar") == V{"foo", "bar"});
        expect(collect("foo__bar") == V{"foo", "bar"});
        expect(collect("_foo") == V{"foo"});
        expect(collect("foo_") == V{"foo"});
        expect(collect("_foo_") == V{"foo"});
        expect(collect("_foo__bar_") == V{"foo", "bar"});
        expect(collect("__foo__bar__") == V{"foo", "bar"});
        expect(collect("FOO_BAR") == V{"FOO", "BAR"});
        expect(collect("Foo_Bar") == V{"Foo", "Bar"});
        expect(collect("a_b_c") == V{"a", "b", "c"});
    };

    "camel"_test = [] {
        expect(collect("fooBar") == V{"foo", "Bar"});
        expect(collect("fooBarBaz") == V{"foo", "Bar", "Baz"});
        expect(collect("FooBar") == V{"Foo", "Bar"});
        expect(collect("fooBAR") == V{"foo", "BAR"});
        expect(collect("aB") == V{"a", "B"});
        expect(collect("aBcDe") == V{"a", "Bc", "De"});
    };

    "acronym"_test = [] {
        expect(collect("HTMLParser") == V{"HTML", "Parser"});
        expect(collect("parseHTML") == V{"parse", "HTML"});
        expect(collect("parseHTMLParser") == V{"parse", "HTML", "Parser"});
        expect(collect("PDFFile") == V{"PDF", "File"});
        expect(collect("IOError") == V{"IO", "Error"});
        expect(collect("getHTTPResponseCode") == V{"get", "HTTP", "Response", "Code"});
        expect(collect("simpleXMLParser") == V{"simple", "XML", "Parser"});
    };

    "acronym_trailing_stays_glued_without_lowercase_lookahead"_test = [] {
        expect(collect("parseHTMLPARSER") == V{"parse", "HTMLPARSER"});
    };

    "digits_basic"_test = [] {
        expect(collect("foo2") == V{"foo", "2"});
        expect(collect("foo123") == V{"foo", "123"});
        expect(collect("foo2bar") == V{"foo", "2", "bar"});
        expect(collect("foo123bar") == V{"foo", "123", "bar"});
        expect(collect("a1B2c3") == V{"a", "1", "B", "2", "c", "3"});
        expect(collect("v2") == V{"v", "2"});
        expect(collect("arg10Name") == V{"arg", "10", "Name"});
        expect(collect("test123Test456") == V{"test", "123", "Test", "456"});
    };

    "digits_basic_runs_stay_together_no_per_digit_split"_test = [] {
        expect(collect("a12b34") == V{"a", "12", "b", "34"});
    };

    "digits_camel_acronym"_test = [] {
        expect(collect("UTF8Parser") == V{"UTF", "8", "Parser"});
        expect(collect("h264Decoder") == V{"h", "264", "Decoder"});
        expect(collect("mp3Player") == V{"mp", "3", "Player"});
        expect(collect("sha256sum") == V{"sha", "256", "sum"});
        expect(collect("version2Number") == V{"version", "2", "Number"});
        expect(collect("foo2Bar") == V{"foo", "2", "Bar"});
        expect(collect("fooBar2") == V{"foo", "Bar", "2"});
        expect(collect("BAR2BAZ") == V{"BAR", "2", "BAZ"});
        expect(collect("HTML5Parser") == V{"HTML", "5", "Parser"});
        expect(collect("A1") == V{"A", "1"});
        expect(collect("a1") == V{"a", "1"});
    };

    "digits_snake_mixed"_test = [] {
        expect(collect("foo_2") == V{"foo", "2"});
        expect(collect("foo_2bar") == V{"foo", "2", "bar"});
        expect(collect("foo_2Bar") == V{"foo", "2", "Bar"});
        expect(collect("foo2_bar") == V{"foo", "2", "bar"});
        expect(collect("version_2_number") == V{"version", "2", "number"});
        expect(collect("UTF8_parser") == V{"UTF", "8", "parser"});
        expect(collect("my_URL2Parser") == V{"my", "URL", "2", "Parser"});
        expect(collect("1_2") == V{"1", "2"});
        expect(collect("_foo2_") == V{"foo", "2"});
        expect(collect("__foo2__bar3__") == V{"foo", "2", "bar", "3"});
    };

    "single_chars"_test = [] {
        expect(collect("a") == V{"a"});
        expect(collect("A") == V{"A"});
        expect(collect("1") == V{"1"});
        expect(collect("12") == V{"12"});
        expect(collect("1a") == V{"1", "a"});
        expect(collect("a1") == V{"a", "1"});
        expect(collect("_1_") == V{"1"});
    };

    "iterator_empty_range_begin_equals_end"_test = [] {
        expect(ChunkWordsView{""}.begin() == ChunkWordsView{""}.end());
        expect(ChunkWordsView{"___"}.begin() == ChunkWordsView{"___"}.end());
    };

    "iterator_multi_pass_independent_begins_stay_equal_through_increments"_test = [] {
        ChunkWordsView view{"fooBarBaz"};
        auto           b1 = view.begin();
        auto           b2 = view.begin();
        expect(b1 == b2);
        expect(*b1 == std::string_view{"foo"});
        ++b1;
        ++b2;
        expect(b1 == b2);
        expect(*b1 == std::string_view{"Bar"});
    };

    "iterator_post_increment_yields_old_element"_test = [] {
        ChunkWordsView view{"fooBarBaz"};
        auto           it  = view.begin();
        auto           old = it++;
        expect(*old == std::string_view{"foo"});
        expect(*it == std::string_view{"Bar"});
    };

    "iterator_range_for_repeatable_lazy_non_consuming"_test = [] {
        ChunkWordsView view{"fooBarBaz"};
        std::size_t    n1 = 0;
        std::size_t    n2 = 0;
        for ([[maybe_unused]]
             auto word : view) {
            ++n1;
        }
        for ([[maybe_unused]]
             auto word : view) {
            ++n2;
        }
        expect(n1 == 3UL);
        expect(n2 == 3UL);
    };

    "iterator_zero_copy_words_point_into_source_identifier"_test = [] {
        expect(words_alias_source("fooBar2Baz"));
        expect(words_alias_source("my_URL2Parser"));
    };

    "ranges_concepts_pipe_composes_view_laziness_with_adaptors"_test = [] {
        static_assert(std::ranges::view<ChunkWordsView>);
        static_assert(std::ranges::forward_range<ChunkWordsView>);
        static_assert(std::forward_iterator<ChunkWordsView::iterator>);
        static_assert(std::same_as<std::ranges::range_value_t<ChunkWordsView>, std::string_view>);

        constexpr std::string_view id{"fooBar2"};
        auto piped = id | chunk_words |
                     std::views::transform([](std::string_view word) { return word.size(); });
        expect(
            std::vector<std::size_t>{piped.begin(), piped.end()} ==
            std::vector<std::size_t>{3, 3, 1}
        );
    };

    "factory_adaptor_direct_call"_test = [] {
        expect(collect("fooBar2") == V{"foo", "Bar", "2"});
        {
            auto view = reopts::detail::chunk_words("fooBar2");
            static_assert(std::same_as<decltype(view), ChunkWordsView>);
            expect(std::vector<std::string_view>{view.begin(), view.end()} == V{"foo", "Bar", "2"});
        }
        {
            auto view = chunk_words(std::string_view{"UTF8Parser"});
            expect(
                std::vector<std::string_view>{view.begin(), view.end()} == V{"UTF", "8", "Parser"}
            );
        }
    };

    "factory_adaptor_piped_call"_test = [] {
        constexpr std::string_view id{"fooBar2"};
        auto                       view = id | chunk_words;
        static_assert(std::same_as<decltype(view), ChunkWordsView>);
        expect(std::vector<std::string_view>{view.begin(), view.end()} == V{"foo", "Bar", "2"});
    };

    "factory_constexpr_factory_iteration_works_at_compile_time"_test = [] {
        static_assert([] {
            auto view = chunk_words(std::string_view{"a1B2"});
            auto it   = view.begin();
            for (auto exp : std::array<std::string_view, 4>{"a", "1", "B", "2"}) {
                if (it == view.end() || *it != exp) {
                    return false;
                }
                ++it;
            }
            return it == view.end();
        }());
    };

    return 0;
}
