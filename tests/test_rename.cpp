#include <boost/ut.hpp>
#include <optional>
#include <reopts/reopts.hpp>
#include <string>
#include <string_view>
#include <vector>

namespace {
    struct GnuArgs {
        [[= reopts::Rename{"input-file"}]] std::string input;
        int                                            count = 0;
    };

    struct GnuShortArgs {
        [[= reopts::Short{'i'}]][[= reopts::Rename{"input-file"}]] std::string input;
    };

    struct GnuFlagArgs {
        [[= reopts::Rename{"dry-run"}]] bool dry = false;
    };

    struct GnuCountArgs {
        [[= reopts::Rename{"loud"}]][[= reopts::Count]] int verbosity = 0;
    };

    struct GnuVecArgs {
        [[= reopts::Rename{"include"}]] std::vector<std::string> includes;
        std::string                                              input;
    };

    struct BareKVStyle {
        template <typename C>
        static constexpr reopts::BasicLexerConfig<C> lexer_config() {
            if constexpr (std::is_same_v<C, char>) {
                return {
                    .long_prefix           = "",
                    .short_prefix          = '\0',
                    .param_value_separator = '=',
                    .trailing_delimiter    = "--"
                };
            } else {
                return {
                    .long_prefix           = L"",
                    .short_prefix          = L'\0',
                    .param_value_separator = L'=',
                    .trailing_delimiter    = L"--"
                };
            }
        }

        static constexpr std::string convert_identifier_to_cli_case(std::string_view id) {
            return std::string(id);
        }

        static constexpr std::wstring convert_identifier_to_cli_case(std::wstring_view id) {
            return std::wstring(id);
        }

        template <typename C>
        static constexpr std::basic_string_view<C> negation_prefix() {
            if constexpr (std::is_same_v<C, char>) {
                return std::string_view{"no-"};
            } else {
                return std::wstring_view{L"no-"};
            }
        }

        template <typename C>
        static constexpr bool names_equal(std::string_view spec, std::basic_string_view<C> token) {
            if (spec.size() != token.size()) {
                return false;
            }
            for (std::size_t i = 0; i < spec.size(); ++i) {
                if (static_cast<C>(spec[i]) != token[i]) {
                    return false;
                }
            }
            return true;
        }
    };

    struct BareArgs {
        [[= reopts::Rename{"+context"}]] std::vector<std::string> filter_context;
        [[= reopts::Rename{"-tag"}]] std::optional<std::string>   tag;
    };

    bool contains(std::string_view hay, std::string_view needle) {
        return hay.find(needle) != std::string_view::npos;
    }
} // namespace

int main() {
    using namespace boost::ut;

    "rename_replaces_primary_spelling"_test = [] {
        char const* argv[] = {"prog", "--input-file=x", "--count=2"};
        auto        res    = reopts::parse<GnuArgs>(3, argv);
        expect(res.has_value());
        expect(res->value.input == "x");
        expect(res->value.count == 2);
    };

    "rename_old_spelling_is_unknown"_test = [] {
        char const* argv[] = {"prog", "--input=x", "--count=1"};
        auto        res    = reopts::parse<GnuArgs>(3, argv);
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::InvalidParam);
        expect(res.error().argv == "input");
    };

    "rename_spaced_value"_test = [] {
        char const* argv[] = {"prog", "--input-file", "x", "--count=1"};
        auto        res    = reopts::parse<GnuArgs>(4, argv);
        expect(res.has_value());
        expect(res->value.input == "x");
    };

    "rename_missing_required_names_rename"_test = [] {
        char const* argv[] = {"prog", "--count=1"};
        auto        res    = reopts::parse<GnuArgs>(2, argv);
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::MissingRequiredParam);
        expect(res.error().argv == "input-file");
    };

    "rename_keeps_short_option"_test = [] {
        char const* argv[] = {"prog", "-i", "x"};
        auto        res    = reopts::parse<GnuShortArgs>(3, argv);
        expect(res.has_value());
        expect(res->value.input == "x");
        char const* argv2[] = {"prog", "--input-file=y"};
        auto        res2    = reopts::parse<GnuShortArgs>(2, argv2);
        expect(res2.has_value());
        expect(res2->value.input == "y");
    };

    "rename_bool_flag"_test = [] {
        char const* argv[] = {"prog", "--dry-run"};
        auto        res    = reopts::parse<GnuFlagArgs>(2, argv);
        expect(res.has_value());
        expect(res->value.dry == true);
        char const* argv2[] = {"prog"};
        auto        res2    = reopts::parse<GnuFlagArgs>(1, argv2);
        expect(res2.has_value());
        expect(res2->value.dry == false);
    };

    "rename_counter"_test = [] {
        char const* argv[] = {"prog", "--loud", "--loud"};
        auto        res    = reopts::parse<GnuCountArgs>(3, argv);
        expect(res.has_value());
        expect(res->value.verbosity == 2);
    };

    "rename_repeating_vector"_test = [] {
        char const* argv[] = {"prog", "--input=a", "--include=x", "--include", "y"};
        auto        res    = reopts::parse<GnuVecArgs>(5, argv);
        expect(res.has_value());
        expect(res->value.includes == std::vector<std::string>{"x", "y"});
    };

    "rename_bare_plus_spelling_repeats"_test = [] {
        char const* argv[] = {"prog", "+context=@home", "+context=@work"};
        auto        res    = reopts::parse<BareArgs, BareKVStyle>(3, argv);
        expect(res.has_value());
        expect(res->value.filter_context == std::vector<std::string>{"@home", "@work"});
        expect(!res->value.tag.has_value());
    };

    "rename_bare_old_spelling_is_unknown"_test = [] {
        char const* argv[] = {"prog", "filter_context=@home"};
        auto        res    = reopts::parse<BareArgs, BareKVStyle>(2, argv);
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::InvalidParam);
    };

    "rename_bare_dash_spelling"_test = [] {
        char const* argv[] = {"prog", "-tag=beta", "+context=@home"};
        auto        res    = reopts::parse<BareArgs, BareKVStyle>(3, argv);
        expect(res.has_value());
        expect(res->value.tag.value() == "beta");
    };

    "rename_help_shows_rename_not_identifier"_test = [] {
        std::string m = reopts::help_message<GnuArgs>("tool");
        expect(contains(m, "--input-file <value>"));
        expect(!contains(m, "--input <value>"));
    };

    "rename_help_bare_shows_separator_spelling"_test = [] {
        std::string m = reopts::help_message<BareArgs, BareKVStyle>("tool");
        expect(contains(m, "+context=<value>"));
        expect(contains(m, "-tag=<value>"));
        expect(!contains(m, "filter_context"));
    };
}
