#include <boost/ut.hpp>
#include <initializer_list>
#include <iterator>
#include <ostream>
#include <ranges>
#include <reopts/detail/lexer.hpp>
#include <reopts/style.hpp>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace {
    using reopts::BasicLexerConfig;
    using reopts::detail::Token;

    template <typename C>
    constexpr BasicLexerConfig<C> gnu_cfg() {
        if constexpr (std::is_same_v<C, char>) {
            return {
                .long_prefix           = "--",
                .short_prefix          = '-',
                .param_value_separator = '=',
                .trailing_delimiter    = "--"
            };
        } else {
            return {
                .long_prefix           = L"--",
                .short_prefix          = L'-',
                .param_value_separator = L'=',
                .trailing_delimiter    = L"--"
            };
        }
    }

    template <typename C>
    constexpr std::basic_string_view<C> no_prefix() {
        if constexpr (std::is_same_v<C, char>) {
            return std::string_view{"no-"};
        } else {
            return std::wstring_view{L"no-"};
        }
    }

    struct GnuStyle {
        template <typename C>
        static constexpr BasicLexerConfig<C> lexer_config() {
            return gnu_cfg<C>();
        }

        static constexpr std::string convert_identifier_to_cli_case(std::string_view id) {
            return std::string(id);
        }

        static constexpr std::wstring convert_identifier_to_cli_case(std::wstring_view id) {
            return std::wstring(id);
        }

        template <typename C>
        static constexpr std::basic_string_view<C> negation_prefix() {
            return no_prefix<C>();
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

    struct NoTrailingStyle {
        template <typename C>
        static constexpr BasicLexerConfig<C> lexer_config() {
            if constexpr (std::is_same_v<C, char>) {
                return {
                    .long_prefix           = "--",
                    .short_prefix          = '-',
                    .param_value_separator = '=',
                    .trailing_delimiter    = ""
                };
            } else {
                return {
                    .long_prefix           = L"--",
                    .short_prefix          = L'-',
                    .param_value_separator = L'=',
                    .trailing_delimiter    = L""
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
            return no_prefix<C>();
        }
    };

    struct NoShortStyle {
        template <typename C>
        static constexpr BasicLexerConfig<C> lexer_config() {
            if constexpr (std::is_same_v<C, char>) {
                return {
                    .long_prefix           = "--",
                    .short_prefix          = '\0',
                    .param_value_separator = '=',
                    .trailing_delimiter    = "--"
                };
            } else {
                return {
                    .long_prefix           = L"--",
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
            return no_prefix<C>();
        }
    };

    struct NoSepStyle {
        template <typename C>
        static constexpr BasicLexerConfig<C> lexer_config() {
            if constexpr (std::is_same_v<C, char>) {
                return {
                    .long_prefix           = "--",
                    .short_prefix          = '-',
                    .param_value_separator = '\0',
                    .trailing_delimiter    = "--"
                };
            } else {
                return {
                    .long_prefix           = L"--",
                    .short_prefix          = L'-',
                    .param_value_separator = L'\0',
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
            return no_prefix<C>();
        }
    };

    struct SlashStyle {
        template <typename C>
        static constexpr BasicLexerConfig<C> lexer_config() {
            if constexpr (std::is_same_v<C, char>) {
                return {
                    .long_prefix           = "++",
                    .short_prefix          = '+',
                    .param_value_separator = '=',
                    .trailing_delimiter    = ""
                };
            } else {
                return {
                    .long_prefix           = L"++",
                    .short_prefix          = L'+',
                    .param_value_separator = L'=',
                    .trailing_delimiter    = L""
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
            return no_prefix<C>();
        }
    };

    struct EmptyLongStyle {
        template <typename C>
        static constexpr BasicLexerConfig<C> lexer_config() {
            if constexpr (std::is_same_v<C, char>) {
                return {
                    .long_prefix           = "",
                    .short_prefix          = '-',
                    .param_value_separator = '=',
                    .trailing_delimiter    = ""
                };
            } else {
                return {
                    .long_prefix           = L"",
                    .short_prefix          = L'-',
                    .param_value_separator = L'=',
                    .trailing_delimiter    = L""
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
            return no_prefix<C>();
        }
    };

    struct PowerShellStyle {
        template <typename C>
        static constexpr BasicLexerConfig<C> lexer_config() {
            if constexpr (std::is_same_v<C, char>) {
                return {
                    .long_prefix           = "-",
                    .short_prefix          = '\0',
                    .param_value_separator = ':',
                    .trailing_delimiter    = "--"
                };
            } else {
                return {
                    .long_prefix           = L"-",
                    .short_prefix          = L'\0',
                    .param_value_separator = L':',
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
            return no_prefix<C>();
        }
    };

    struct TaskwarriorStyle {
        template <typename C>
        static constexpr BasicLexerConfig<C> lexer_config() {
            if constexpr (std::is_same_v<C, char>) {
                return {
                    .long_prefix           = "",
                    .short_prefix          = '\0',
                    .param_value_separator = ':',
                    .trailing_delimiter    = "--"
                };
            } else {
                return {
                    .long_prefix           = L"",
                    .short_prefix          = L'\0',
                    .param_value_separator = L':',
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
            return no_prefix<C>();
        }
    };

    struct Got {
        Token::Kind      kind;
        std::string_view name;
        std::string_view value;
        bool             has_value = false;

        friend bool operator==(Got const&, Got const&) = default;

        friend std::ostream& operator<<(std::ostream& os, Got const& got) {
            return os << "{kind=" << static_cast<int>(got.kind) << " name=" << got.name
                      << " value=" << got.value << " has_value=" << got.has_value << "}";
        }
    };

    template <typename Style>
    [[nodiscard]]
    std::vector<Got> collect(std::initializer_list<char const*> argv) {
        std::vector<char const*>               storage{argv};
        std::span<char const* const> const     span{storage.data(), storage.size()};
        reopts::detail::BasicLexer<char> const lexer{span, Style::template lexer_config<char>()};
        std::vector<Got>                       out;
        for (auto const& tok : lexer) {
            out.push_back(Got{tok.kind, tok.name, tok.value, tok.has_value});
        }
        return out;
    }

    [[nodiscard]]
    bool tokens_alias_argv(std::vector<char const*> const& argv, std::vector<Got> const& toks) {
        for (auto const& tok : toks) {
            for (auto sv : {tok.name, tok.value}) {
                if (sv.empty()) {
                    continue;
                }
                bool found = false;
                for (auto arg : argv) {
                    std::string_view const view{arg};
                    if (!view.empty() && sv.data() >= view.data() &&
                        sv.data() + sv.size() <= view.data() + view.size()) {
                        found = true;
                        break;
                    }
                }
                if (!found) {
                    return false;
                }
            }
        }
        return true;
    }
} // namespace

// NOLINTNEXTLINE(readability-function-cognitive-complexity)
int main() {
    using namespace boost::ut;
    using namespace boost::ut::literals;
    using K = Token::Kind;
    using V = std::vector<Got>;

    "empty"_test = [] {
        expect(collect<GnuStyle>({}).empty());
        expect(
            collect<GnuStyle>({
                ""
        }) == V{Got{K::Positional, "", ""}}
        );
        reopts::detail::BasicLexer<char> const lexer{
            std::span<char const* const>{}, GnuStyle::lexer_config<char>()
        };
        expect(lexer.begin() == std::default_sentinel);
    };

    "long_eq"_test = [] {
        expect(
            collect<GnuStyle>({
                "--name=foo"
        }) == V{Got{K::NamedParam, "name", "foo", true}}
        );
        expect(
            collect<GnuStyle>({
                "--name="
        }) == V{Got{K::NamedParam, "name", "", true}}
        );
        expect(
            collect<GnuStyle>({
                "--a=b=c"
        }) == V{Got{K::NamedParam, "a", "b=c", true}}
        );
    };

    "long_eq_empty_long_name_malformed_even_with_inline_value"_test = [] {
        expect(
            collect<GnuStyle>({
                "--=foo"
        }) == V{Got{K::Error, "--=foo", ""}}
        );
    };

    "long_eq_no_cross_argv_consumption_value_stays_separate_token"_test = [] {
        expect(
            collect<GnuStyle>({
                "--name", "foo"
        }) == V{Got{K::NamedParam, "name", ""}, Got{K::Positional, "", "foo"}}
        );
        expect(
            collect<GnuStyle>({
                "--name", "42"
        }) == V{Got{K::NamedParam, "name", ""}, Got{K::Positional, "", "42"}}
        );
    };

    "long_space_value_no_lookahead_next_argv_is_separate_token_parser_decides"_test = [] {
        expect(
            collect<GnuStyle>({
                "--name", "foo"
        }) == V{Got{K::NamedParam, "name", ""}, Got{K::Positional, "", "foo"}}
        );
        expect(
            collect<GnuStyle>({
                "--flag", "--other"
        }) == V{Got{K::NamedParam, "flag", ""}, Got{K::NamedParam, "other", ""}}
        );
        expect(
            collect<GnuStyle>({
                "--name", "--other"
        }) == V{Got{K::NamedParam, "name", ""}, Got{K::NamedParam, "other", ""}}
        );
        expect(
            collect<GnuStyle>({
                "--name", ""
        }) == V{Got{K::NamedParam, "name", ""}, Got{K::Positional, "", ""}}
        );
    };

    "long_space_value_negative_numbers_stay_separate_positionals_for_parser"_test = [] {
        expect(
            collect<GnuStyle>({
                "--count", "-5"
        }) == V{Got{K::NamedParam, "count", ""}, Got{K::Positional, "", "-5"}}
        );
    };

    "long_space_value_dangling_value_at_end_stays_flag_like_token"_test = [] {
        expect(
            collect<GnuStyle>({
                "--flag"
        }) == V{Got{K::NamedParam, "flag", ""}}
        );
    };

    "short_single"_test = [] {
        expect(
            collect<GnuStyle>({
                "-v"
        }) == V{Got{K::ShortNamedParam, "v", ""}}
        );
        expect(
            collect<GnuStyle>({
                "-v", "foo"
        }) == V{Got{K::ShortNamedParam, "v", ""}, Got{K::Positional, "", "foo"}}
        );
        expect(
            collect<GnuStyle>({
                "-v", "--other"
        }) == V{Got{K::ShortNamedParam, "v", ""}, Got{K::NamedParam, "other", ""}}
        );
        expect(
            collect<GnuStyle>({
                "-p=value"
        }) == V{Got{K::ShortNamedParam, "p", "value", true}}
        );
        expect(
            collect<GnuStyle>({
                "-a=b=c"
        }) == V{Got{K::ShortNamedParam, "a", "b=c", true}}
        );
    };

    "short_single_lone_dash_is_positional_not_option"_test = [] {
        expect(
            collect<GnuStyle>({
                "-"
        }) == V{Got{K::Positional, "", "-"}}
        );
    };

    "short_space_value"_test = [] {
        expect(
            collect<GnuStyle>({
                "-v", "foo"
        }) == V{Got{K::ShortNamedParam, "v", ""}, Got{K::Positional, "", "foo"}}
        );
        expect(
            collect<GnuStyle>({
                "-v", "--other"
        }) == V{Got{K::ShortNamedParam, "v", ""}, Got{K::NamedParam, "other", ""}}
        );
        expect(
            collect<GnuStyle>({
                "-v"
        }) == V{Got{K::ShortNamedParam, "v", ""}}
        );
    };

    "clusters_bare_without_value"_test = [] {
        expect(
            collect<GnuStyle>({
                "-abc"
        }) == V{Got{K::LikelyClusteredShortParam, "abc", ""}}
        );
    };

    "clusters_never_consume_following_argv_parser_claims_it"_test = [] {
        expect(
            collect<GnuStyle>({
                "-abc", "val"
        }) == V{Got{K::LikelyClusteredShortParam, "abc", ""}, Got{K::Positional, "", "val"}}
        );
    };

    "clusters_inline_eq_value"_test = [] {
        expect(
            collect<GnuStyle>({
                "-abc=value"
        }) == V{Got{K::LikelyClusteredShortParam, "abc", "value", true}}
        );
    };

    "clusters_attached_value_without_eq_still_reported_as_cluster"_test = [] {
        expect(
            collect<GnuStyle>({
                "-ofile.txt"
        }) == V{Got{K::LikelyClusteredShortParam, "ofile.txt", ""}}
        );
    };

    "clusters_following_flag_not_consumed_as_cluster_value"_test = [] {
        expect(
            collect<GnuStyle>({
                "-abc", "--flag"
        }) == V{Got{K::LikelyClusteredShortParam, "abc", ""}, Got{K::NamedParam, "flag", ""}}
        );
    };

    "positional_and_numbers"_test = [] {
        expect(
            collect<GnuStyle>({
                "pos"
        }) == V{Got{K::Positional, "", "pos"}}
        );
        expect(
            collect<GnuStyle>({
                "42"
        }) == V{Got{K::Positional, "", "42"}}
        );
        expect(
            collect<GnuStyle>({
                "-3"
        }) == V{Got{K::Positional, "", "-3"}}
        );
        expect(
            collect<GnuStyle>({
                "3.14"
        }) == V{Got{K::Positional, "", "3.14"}}
        );
        expect(
            collect<GnuStyle>({
                "pos1", "pos2"
        }) == V{Got{K::Positional, "", "pos1"}, Got{K::Positional, "", "pos2"}}
        );
        expect(
            collect<GnuStyle>({
                "", "foo"
        }) == V{Got{K::Positional, "", ""}, Got{K::Positional, "", "foo"}}
        );
    };

    "trailing_delimiter_swallowed_and_poisons_rest"_test = [] {
        expect(collect<GnuStyle>({"--"}).empty());
        expect(
            collect<GnuStyle>({
                "--", "pos1", "--flag"
        }) == V{
                      Got{K::Positional, "", "pos1"},
                      Got{K::Positional, "", "--flag"},
                  }
        );
        expect(
            collect<GnuStyle>({
                "pos1", "--", "pos2"
        }) == V{
                      Got{K::Positional, "", "pos1"},
                      Got{K::Positional, "", "pos2"},
                  }
        );
    };

    "trailing_delimiter_second_after_first_is_positional_value"_test = [] {
        expect(
            collect<GnuStyle>({
                "--", "--"
        }) == V{Got{K::Positional, "", "--"}}
        );
    };

    "trailing_delimiter_without_support_is_empty_long_name_error"_test = [] {
        expect(
            collect<NoTrailingStyle>({
                "--", "pos1"
        }) == V{Got{K::Error, "--", ""}, Got{K::Positional, "", "pos1"}}
        );
        expect(
            collect<NoTrailingStyle>({
                "--"
        }) == V{Got{K::Error, "--", ""}}
        );
        expect(
            collect<NoTrailingStyle>({
                "--flag"
        }) == V{Got{K::NamedParam, "flag", ""}}
        );
    };

    "no_short_style_short_looking_argv_degrades_to_positional_when_disabled"_test = [] {
        expect(
            collect<NoShortStyle>({
                "-v"
        }) == V{Got{K::Positional, "", "-v"}}
        );
        expect(
            collect<NoShortStyle>({
                "--flag", "x"
        }) == V{Got{K::NamedParam, "flag", ""}, Got{K::Positional, "", "x"}}
        );
        expect(
            collect<NoShortStyle>({
                "--flag"
        }) == V{Got{K::NamedParam, "flag", ""}}
        );
    };

    "no_separator_style_eq_stays_inside_name_nothing_splits_without_separator"_test = [] {
        expect(
            collect<NoSepStyle>({
                "--name=foo"
        }) == V{Got{K::NamedParam, "name=foo", ""}}
        );
        expect(
            collect<NoSepStyle>({
                "-p=value"
        }) == V{Got{K::LikelyClusteredShortParam, "p=value", ""}}
        );
        expect(
            collect<NoSepStyle>({
                "--name", "foo"
        }) == V{Got{K::NamedParam, "name", ""}, Got{K::Positional, "", "foo"}}
        );
    };

    "custom_prefix_style"_test = [] {
        expect(
            collect<SlashStyle>({
                "++foo=bar"
        }) == V{Got{K::NamedParam, "foo", "bar", true}}
        );
        expect(
            collect<SlashStyle>({
                "++foo", "bar"
        }) == V{Got{K::NamedParam, "foo", ""}, Got{K::Positional, "", "bar"}}
        );
        expect(
            collect<SlashStyle>({
                "+abc"
        }) == V{Got{K::LikelyClusteredShortParam, "abc", ""}}
        );
        expect(
            collect<SlashStyle>({
                "+a=value"
        }) == V{Got{K::ShortNamedParam, "a", "value", true}}
        );
    };

    "mixed_sequence"_test = [] {
        expect(
            collect<GnuStyle>({
                "--name=foo", "--count", "42", "-v", "-abc", "--", "pos1"
        }) == V{
                      Got{K::NamedParam, "name", "foo", true},
                      Got{K::NamedParam, "count", ""},
                      Got{K::Positional, "", "42"},
                      Got{K::ShortNamedParam, "v", ""},
                      Got{K::LikelyClusteredShortParam, "abc", ""},
                      Got{K::Positional, "", "pos1"},
                  }
        );
    };

    "powershell_long_single_dash_names_no_shorts_v_is_long_not_cluster"_test = [] {
        static_assert(!PowerShellStyle::lexer_config<char>().allow_short_names());
        static_assert(!PowerShellStyle::lexer_config<char>().allow_short_clustering());
        static_assert(PowerShellStyle::lexer_config<char>().allow_trailing_args());
        expect(
            collect<PowerShellStyle>({
                "-NoProfile"
        }) == V{Got{K::NamedParam, "NoProfile", ""}}
        );
        expect(
            collect<PowerShellStyle>({
                "-v"
        }) == V{Got{K::NamedParam, "v", ""}}
        );
        expect(
            collect<PowerShellStyle>({
                "-abc"
        }) == V{Got{K::NamedParam, "abc", ""}}
        );
    };

    "powershell_long_case_preserved_folding_is_parser_job"_test = [] {
        expect(
            collect<PowerShellStyle>({
                "-NOPROFILE"
        }) == V{Got{K::NamedParam, "NOPROFILE", ""}}
        );
    };

    "powershell_long_no_cross_argv_consumption_spaced_values_stay_positionals"_test = [] {
        expect(
            collect<PowerShellStyle>({
                "-Command", "Get-Date"
        }) == V{Got{K::NamedParam, "Command", ""}, Got{K::Positional, "", "Get-Date"}}
        );
        expect(
            collect<PowerShellStyle>({
                "-File", "./run.ps1", "-ExecutionPolicy", "Bypass"
        }) == V{
                      Got{K::NamedParam, "File", ""},
                      Got{K::Positional, "", "./run.ps1"},
                      Got{K::NamedParam, "ExecutionPolicy", ""},
                      Got{K::Positional, "", "Bypass"},
                  }
        );
    };

    "powershell_separator_colon_attaches_value_only_first_splits"_test = [] {
        expect(
            collect<PowerShellStyle>({
                "-ForegroundColor:Red"
        }) == V{Got{K::NamedParam, "ForegroundColor", "Red", true}}
        );
        expect(
            collect<PowerShellStyle>({
                R"(-Path:C:\Temp)"
        }) == V{Got{K::NamedParam, "Path", R"(C:\Temp)", true}}
        );
        expect(
            collect<PowerShellStyle>({
                "-ab:cd"
        }) == V{Got{K::NamedParam, "ab", "cd", true}}
        );
    };

    "powershell_separator_explicit_empty_vs_missing_like_eq"_test = [] {
        expect(
            collect<PowerShellStyle>({
                "-Name:"
        }) == V{Got{K::NamedParam, "Name", "", true}}
        );
        expect(
            collect<PowerShellStyle>({
                "-Name"
        }) == V{Got{K::NamedParam, "Name", "", false}}
        );
    };

    "powershell_separator_eq_is_literal_not_separator"_test = [] {
        expect(
            collect<PowerShellStyle>({
                "-a=b"
        }) == V{Got{K::NamedParam, "a=b", ""}}
        );
    };

    "powershell_trailing"_test = [] {
        expect(collect<PowerShellStyle>({"--"}).empty());
        expect(
            collect<PowerShellStyle>({
                "--", "-weird", "pos"
        }) == V{Got{K::Positional, "", "-weird"}, Got{K::Positional, "", "pos"}}
        );
        expect(
            collect<PowerShellStyle>({
                "-Command", "--", "-weird"
        }) == V{
                      Got{K::NamedParam, "Command", ""},
                      Got{K::Positional, "", "-weird"},
                  }
        );
    };

    "powershell_misc_lone_dash_and_empty_names_are_errors_like_gnu"_test = [] {
        expect(
            collect<PowerShellStyle>({
                "-"
        }) == V{Got{K::Error, "-", ""}}
        );
        expect(
            collect<PowerShellStyle>({
                "-:foo"
        }) == V{Got{K::Error, "-:foo", ""}}
        );
    };

    "powershell_misc_slash_alias_out_of_scope_single_prefix_stays_positional"_test = [] {
        expect(
            collect<PowerShellStyle>({
                "/NoProfile"
        }) == V{Got{K::Positional, "", "/NoProfile"}}
        );
    };

    "powershell_misc_numbers_stay_positional_partial_numbers_are_names"_test = [] {
        expect(
            collect<PowerShellStyle>({
                "-3"
        }) == V{Got{K::Positional, "", "-3"}}
        );
        expect(
            collect<PowerShellStyle>({
                "-42abc"
        }) == V{Got{K::NamedParam, "42abc", ""}}
        );
        expect(
            collect<PowerShellStyle>({
                "pos"
        }) == V{Got{K::Positional, "", "pos"}}
        );
        expect(
            collect<PowerShellStyle>({
                "-NoProfile", "-Command", "Get-Date", "--", "-weird"
        }) == V{
                      Got{K::NamedParam, "NoProfile", ""},
                      Got{K::NamedParam, "Command", ""},
                      Got{K::Positional, "", "Get-Date"},
                      Got{K::Positional, "", "-weird"},
                  }
        );
    };

    "taskwarrior_words_commands_ids_tags_are_bare_positionals_no_prefixes"_test = [] {
        static_assert(!TaskwarriorStyle::lexer_config<char>().allow_short_names());
        static_assert(!TaskwarriorStyle::lexer_config<char>().allow_short_clustering());
        static_assert(TaskwarriorStyle::lexer_config<char>().allow_trailing_args());
        expect(
            collect<TaskwarriorStyle>({
                "add"
        }) == V{Got{K::Positional, "", "add"}}
        );
        expect(
            collect<TaskwarriorStyle>({
                "1", "2"
        }) == V{Got{K::Positional, "", "1"}, Got{K::Positional, "", "2"}}
        );
        expect(
            collect<TaskwarriorStyle>({
                "+urgent"
        }) == V{Got{K::Positional, "", "+urgent"}}
        );
        expect(
            collect<TaskwarriorStyle>({
                "-home"
        }) == V{Got{K::Positional, "", "-home"}}
        );
    };

    "taskwarrior_words_signs_literal_not_prefixes_numbers_stay_positional"_test = [] {
        expect(
            collect<TaskwarriorStyle>({
                "-3"
        }) == V{Got{K::Positional, "", "-3"}}
        );
        expect(
            collect<TaskwarriorStyle>({
                "+3"
        }) == V{Got{K::Positional, "", "+3"}}
        );
        expect(
            collect<TaskwarriorStyle>({
                ""
        }) == V{Got{K::Positional, "", ""}}
        );
    };

    "taskwarrior_colon_split_no_prefixes_separator_alone_tokenizes_bare_pairs"_test = [] {
        expect(
            collect<TaskwarriorStyle>({
                "proj:Home"
        }) == V{Got{K::NamedParam, "proj", "Home", true}}
        );
        expect(
            collect<TaskwarriorStyle>({
                "tag:urgent"
        }) == V{Got{K::NamedParam, "tag", "urgent", true}}
        );
    };

    "taskwarrior_colon_split_only_first_separator_splits"_test = [] {
        expect(
            collect<TaskwarriorStyle>({
                "a:b:c"
        }) == V{Got{K::NamedParam, "a", "b:c", true}}
        );
    };

    "taskwarrior_colon_split_explicit_empty_value_like_name_eq"_test = [] {
        expect(
            collect<TaskwarriorStyle>({
                "proj:"
        }) == V{Got{K::NamedParam, "proj", "", true}}
        );
    };

    "taskwarrior_colon_split_empty_names_are_errors_like_long_eq"_test = [] {
        expect(
            collect<TaskwarriorStyle>({
                ":Home"
        }) == V{Got{K::Error, ":Home", ""}}
        );
        expect(
            collect<TaskwarriorStyle>({
                ":"
        }) == V{Got{K::Error, ":", ""}}
        );
    };

    "taskwarrior_colon_split_spaces_arrive_inside_one_argv_shell_quoting_job"_test = [] {
        expect(
            collect<TaskwarriorStyle>({
                "description:Fix the bug"
        }) == V{Got{K::NamedParam, "description", "Fix the bug", true}}
        );
    };

    "taskwarrior_trailing"_test = [] {
        expect(collect<TaskwarriorStyle>({"--"}).empty());
        expect(
            collect<TaskwarriorStyle>({
                "--", "notes"
        }) == V{Got{K::Positional, "", "notes"}}
        );
        expect(
            collect<TaskwarriorStyle>({
                "add", "--", "weird:value"
        }) == V{Got{K::Positional, "", "add"}, Got{K::Positional, "", "weird:value"}}
        );
    };

    "taskwarrior_mixed_filter_command_modification_tag_sequence"_test = [] {
        expect(
            collect<TaskwarriorStyle>({
                "1", "modify", "proj:Home", "+urgent"
        }) == V{
                      Got{K::Positional, "", "1"},
                      Got{K::Positional, "", "modify"},
                      Got{K::NamedParam, "proj", "Home", true},
                      Got{K::Positional, "", "+urgent"},
                  }
        );
        expect(tokens_alias_argv(
            std::vector<char const*>{"proj:Home", "+urgent"},
            collect<TaskwarriorStyle>({"proj:Home", "+urgent"})
        ));
    };

    "numbers_strict_partial_numbers_must_not_count_whole_argv_must_parse"_test = [] {
        expect(
            collect<GnuStyle>({
                "-42abc"
        }) == V{Got{K::LikelyClusteredShortParam, "42abc", ""}}
        );
        expect(
            collect<GnuStyle>({
                "-1.5x"
        }) == V{Got{K::LikelyClusteredShortParam, "1.5x", ""}}
        );
    };

    "numbers_strict_full_numbers_stay_positional"_test = [] {
        expect(
            collect<GnuStyle>({
                "-3"
        }) == V{Got{K::Positional, "", "-3"}}
        );
        expect(
            collect<GnuStyle>({
                "42abc"
        }) == V{Got{K::Positional, "", "42abc"}}
        );
    };

    "empty_long_prefix_disabled_means_no_long_options_plain_words_positional"_test = [] {
        expect(
            collect<EmptyLongStyle>({
                "foo"
        }) == V{Got{K::Positional, "", "foo"}}
        );
        expect(
            collect<EmptyLongStyle>({
                "-v"
        }) == V{Got{K::ShortNamedParam, "v", ""}}
        );
        expect(
            collect<EmptyLongStyle>({
                "42"
        }) == V{Got{K::Positional, "", "42"}}
        );
    };

    "explicit_empty_vs_missing_eq_present_sets_has_value_bare_name_does_not"_test = [] {
        expect(
            collect<GnuStyle>({
                "--name="
        }) == V{Got{K::NamedParam, "name", "", true}}
        );
        expect(
            collect<GnuStyle>({
                "--name"
        }) == V{Got{K::NamedParam, "name", "", false}}
        );
        expect(
            collect<GnuStyle>({
                "-p="
        }) == V{Got{K::ShortNamedParam, "p", "", true}}
        );
        expect(
            collect<GnuStyle>({
                "-p"
        }) == V{Got{K::ShortNamedParam, "p", "", false}}
        );
        expect(
            collect<GnuStyle>({
                "--name=foo"
        }) == V{Got{K::NamedParam, "name", "foo", true}}
        );
    };

    "clustering_invariant_short_prefix_enabled_means_clustering_on_multi_char_shorts_are_clusters"_test =
        [] {
            static_assert(GnuStyle::lexer_config<char>().allow_short_clustering());
            static_assert(SlashStyle::lexer_config<char>().allow_short_clustering());
            static_assert(NoSepStyle::lexer_config<char>().allow_short_clustering());
            expect(
                collect<GnuStyle>({
                    "-abc"
            }) == V{Got{K::LikelyClusteredShortParam, "abc", ""}}
            );
        };

    "clustering_invariant_malformed_short_empty_name_before_eq_is_error_holding_argv"_test = [] {
        expect(
            collect<GnuStyle>({
                "-=foo"
        }) == V{Got{K::Error, "-=foo", ""}}
        );
    };

    "no_overrun_at_end_single_trailing_option_terminates_cleanly_at_end_of_range"_test = [] {
        {
            char const*                            argv[] = {"--flag"};
            reopts::detail::BasicLexer<char> const lexer{
                std::span(argv), GnuStyle::lexer_config<char>()
            };
            auto it = lexer.begin();
            expect(it != std::default_sentinel);
            ++it;
            expect(it == std::default_sentinel);
        }
        {
            char const*                            argv[] = {"-abc"};
            reopts::detail::BasicLexer<char> const lexer{
                std::span(argv), GnuStyle::lexer_config<char>()
            };
            expect(std::ranges::distance(lexer) == 1);
        }
    };

    "no_overrun_at_end_swallowed_delimiter_at_end_yields_no_tokens_not_dangling"_test = [] {
        expect(collect<GnuStyle>({"--"}).empty());
        expect(
            collect<GnuStyle>({
                "pos", "--"
        }) == V{Got{K::Positional, "", "pos"}}
        );
    };

    "config"_test = [] {
        static_assert(GnuStyle::lexer_config<char>().allow_short_names());
        static_assert(GnuStyle::lexer_config<char>().allow_short_clustering());
        static_assert(GnuStyle::lexer_config<char>().allow_trailing_args());
        static_assert(!NoTrailingStyle::lexer_config<char>().allow_trailing_args());
        static_assert(!NoShortStyle::lexer_config<char>().allow_short_names());
        static_assert(NoSepStyle::lexer_config<char>().allow_trailing_args());
        expect(!reopts::detail::is_sv_single_char(std::string_view{"--"}, '-'));
        expect(reopts::detail::is_sv_single_char(std::string_view{"-"}, '-'));
        expect(!reopts::detail::is_sv_single_char(std::string_view{""}, '-'));
    };

    "token_factories"_test = [] {
        constexpr auto pos = Token::positional("hi");
        static_assert(pos.kind == Token::Kind::Positional);
        static_assert(pos.name.empty());
        static_assert(pos.value == "hi");
        static_assert(!pos.has_value);
        constexpr auto err = Token::error("--bad");
        static_assert(err.kind == Token::Kind::Error);
        static_assert(err.name == "--bad");
        static_assert(err.value.empty());
        static_assert(!err.has_value);
        expect(pos.value == std::string_view{"hi"});
        expect(err.name == std::string_view{"--bad"});
        expect(!pos.has_value);
        expect(!err.has_value);
    };

    "iterator_semantics_empty_range_begin_eq_end"_test = [] {
        {
            std::span<char const* const> const     empty;
            reopts::detail::BasicLexer<char> const lexer{empty, GnuStyle::lexer_config<char>()};
            expect(lexer.begin() == std::default_sentinel);
        }
    };

    "iterator_semantics_single_pass_dereference_arrow_pre_and_post_increment"_test = [] {
        {
            char const*                            argv[] = {"--name=foo", "pos"};
            reopts::detail::BasicLexer<char> const lexer{
                std::span(argv), GnuStyle::lexer_config<char>()
            };
            auto it = lexer.begin();
            expect(it != std::default_sentinel);
            expect(it->kind == K::NamedParam);
            expect((*it).name == std::string_view{"name"});
            auto old = it++;
            expect(old->kind == K::NamedParam);
            expect((*old).name == std::string_view{"name"});
            expect(it->kind == K::Positional);
            expect(it->value == std::string_view{"pos"});
            ++it;
            expect(it == std::default_sentinel);
        }
    };

    "iterator_semantics_no_lookahead_two_argv_yield_two_tokens_parser_joins"_test = [] {
        {
            char const*                            argv[] = {"--name", "foo"};
            reopts::detail::BasicLexer<char> const lexer{
                std::span(argv), GnuStyle::lexer_config<char>()
            };
            auto it = lexer.begin();
            expect(it->kind == K::NamedParam);
            expect(it->name == std::string_view{"name"});
            expect(it->value == std::string_view{""});
            ++it;
            expect(it != std::default_sentinel);
            expect(it->kind == K::Positional);
            expect(it->value == std::string_view{"foo"});
            ++it;
            expect(it == std::default_sentinel);
        }
    };

    "iterator_semantics_range_for_repeatable_fresh_begin_relexes_from_scratch"_test = [] {
        {
            char const*                            argv[] = {"-abc", "--flag"};
            reopts::detail::BasicLexer<char> const lexer{
                std::span(argv), GnuStyle::lexer_config<char>()
            };
            std::size_t n1 = 0;
            std::size_t n2 = 0;
            for ([[maybe_unused]]
                 auto const& tok : lexer) {
                ++n1;
            }
            for ([[maybe_unused]]
                 auto const& tok : lexer) {
                ++n2;
            }
            expect(n1 == 2UL);
            expect(n2 == 2UL);
        }
    };

    "iterator_semantics_zero_copy_names_and_values_point_into_argv_storage"_test = [] {
        {
            std::vector<char const*> const argv{"--name=foo", "-v", "pos"};
            expect(tokens_alias_argv(argv, collect<GnuStyle>({"--name=foo", "-v", "pos"})));
        }
    };

    "wide_and_cmdline_wargv_span_path_wmain_zero_copy_same_rules_as_narrow"_test = [] {
        using reopts::detail::BasicLexer;
        using WC = wchar_t;

        {
            wchar_t const*       wargv[] = {L"--name=foo", L"-v", L"pos", L"--", L"-weird"};
            BasicLexer<WC> const lexer{std::span(wargv), GnuStyle::lexer_config<WC>()};
            std::vector<std::wstring_view> names;
            std::size_t                    n = 0;
            for (auto const& tok : lexer) {
                ++n;
                names.push_back(tok.name);
            }
            expect(n == 4UL);
            expect(names[0] == L"name");
        }
    };

    "wide_and_cmdline_raw_splitter_view_no_vector_no_allocation"_test = [] {
        using reopts::detail::BasicWinArgvView;

        {
            BasicWinArgvView<wchar_t> const view{std::wstring_view{L"--a=1 \"b c\" d"}};
            std::vector<std::wstring_view>  parts;
            for (auto p : view) {
                parts.push_back(p);
            }
            expect(parts == std::vector<std::wstring_view>{L"--a=1", L"b c", L"d"});
        }
    };

    "wide_and_cmdline_raw_cmdline_lexer_split_classify_in_one_pass"_test = [] {
        using reopts::detail::BasicCmdlineLexer;
        using reopts::detail::WToken;

        {
            BasicCmdlineLexer<wchar_t> const lexer{
                std::wstring_view{L"--name=foo \"b c\""}, GnuStyle::lexer_config<wchar_t>()
            };
            expect(std::ranges::distance(lexer) == 2);
            auto it = lexer.begin();
            expect(it->kind == WToken::Kind::NamedParam);
            expect(it->name == L"name");
            ++it;
            expect(it->kind == WToken::Kind::Positional);
            expect(it->value == L"b c");
        }
    };

    "wide_and_cmdline_narrow_raw_path_works_too"_test = [] {
        {
            reopts::detail::CmdlineLexer const lexer{
                std::string_view{"--name=foo bar"}, GnuStyle::lexer_config<char>()
            };
            expect(std::ranges::distance(lexer) == 2);
        }
    };

    "ranges_concepts_generic_algorithms_work_over_single_pass_range"_test = [] {
        static_assert(reopts::CliStyle<GnuStyle, char>);
        static_assert(std::input_or_output_iterator<reopts::detail::BasicLexer<char>::iterator>);
        static_assert(
            std::sentinel_for<std::default_sentinel_t, reopts::detail::BasicLexer<char>::iterator>
        );
        static_assert(std::ranges::input_range<reopts::detail::BasicLexer<char>>);
        static_assert(!std::ranges::forward_range<reopts::detail::BasicLexer<char>>);

        char const*                            argv[] = {"--a=1", "--b=2"};
        reopts::detail::BasicLexer<char> const lexer{
            std::span(argv), GnuStyle::lexer_config<char>()
        };
        expect(std::ranges::distance(lexer) == 2);
    };

    "cmdline_dequote_attached_value_with_spaces_quotes_removed_space_kept"_test = [] {
        using reopts::detail::BasicCmdlineLexer;
        using reopts::detail::BasicWinArgvView;
        auto split = [](std::string_view cmd) {
            std::vector<std::string> out;
            for (auto p : BasicWinArgvView<char>{cmd}) {
                out.emplace_back(p);
            }
            return out;
        };
        expect(split("--opt=\"a b\"") == std::vector<std::string>{"--opt=a b"});
    };

    "cmdline_dequote_mid_token_quotes_merge_no_delimiter_inside_quotes"_test = [] {
        using reopts::detail::BasicCmdlineLexer;
        using reopts::detail::BasicWinArgvView;
        auto split = [](std::string_view cmd) {
            std::vector<std::string> out;
            for (auto p : BasicWinArgvView<char>{cmd}) {
                out.emplace_back(p);
            }
            return out;
        };
        expect(split("a\"b c\"d") == std::vector<std::string>{"ab cd"});
    };

    "cmdline_dequote_escaped_quote_odd_backslashes_yield_literal_quote"_test = [] {
        using reopts::detail::BasicCmdlineLexer;
        using reopts::detail::BasicWinArgvView;
        auto split = [](std::string_view cmd) {
            std::vector<std::string> out;
            for (auto p : BasicWinArgvView<char>{cmd}) {
                out.emplace_back(p);
            }
            return out;
        };
        expect(split("a\\\"b") == std::vector<std::string>{"a\"b"});
    };

    "cmdline_dequote_empty_quoted_arg_is_one_empty_token_not_zero"_test = [] {
        using reopts::detail::BasicWinArgvView;
        {
            std::vector<std::string> parts;
            for (auto p : BasicWinArgvView<char>{"\"\""}) {
                parts.emplace_back(p);
            }
            expect(parts.size() == 1UL);
            expect(parts[0].empty());
        }
    };

    "cmdline_dequote_unterminated_quote_treated_as_closed_at_end"_test = [] {
        using reopts::detail::BasicCmdlineLexer;
        using reopts::detail::BasicWinArgvView;
        auto split = [](std::string_view cmd) {
            std::vector<std::string> out;
            for (auto p : BasicWinArgvView<char>{cmd}) {
                out.emplace_back(p);
            }
            return out;
        };
        expect(split("\"abc") == std::vector<std::string>{"abc"});
        expect(split("--opt=\"abc") == std::vector<std::string>{"--opt=abc"});
    };

    "cmdline_dequote_doubled_quotes_inside_quotes_are_literal_quote"_test = [] {
        using reopts::detail::BasicCmdlineLexer;
        using reopts::detail::BasicWinArgvView;
        auto split = [](std::string_view cmd) {
            std::vector<std::string> out;
            for (auto p : BasicWinArgvView<char>{cmd}) {
                out.emplace_back(p);
            }
            return out;
        };
        expect(split(R"("a""b")") == std::vector<std::string>{"a\"b"});
    };

    "cmdline_dequote_backslash_runs_collapse_and_escape_quote"_test = [] {
        using reopts::detail::BasicCmdlineLexer;
        using reopts::detail::BasicWinArgvView;
        auto split = [](std::string_view cmd) {
            std::vector<std::string> out;
            for (auto p : BasicWinArgvView<char>{cmd}) {
                out.emplace_back(p);
            }
            return out;
        };
        expect(split("a\\\\b") == std::vector<std::string>{"a\\\\b"});
    };

    "cmdline_dequote_classification_sees_dequoted_text"_test = [] {
        using reopts::detail::BasicCmdlineLexer;
        {
            BasicCmdlineLexer<char> const lexer{
                std::string_view{"--opt=\"a b\""}, GnuStyle::lexer_config<char>()
            };
            auto it = lexer.begin();
            expect(it != std::default_sentinel);
            expect(it->kind == K::NamedParam);
            expect(it->name == std::string_view{"opt"});
            expect(it->value == std::string_view{"a b"});
            expect(it->has_value);
        }
        {
            BasicCmdlineLexer<char> const lexer{
                std::string_view{"a\"b c\"d"}, GnuStyle::lexer_config<char>()
            };
            auto it = lexer.begin();
            expect(it != std::default_sentinel);
            expect(it->kind == K::Positional);
            expect(it->value == std::string_view{"ab cd"});
        }
    };

    "cmdline_dequote_quoted_trailing_delimiter_still_delimits_argv_parity"_test = [] {
        using reopts::detail::BasicCmdlineLexer;
        {
            BasicCmdlineLexer<char> const lexer{
                std::string_view{"-- \"--\" a"}, GnuStyle::lexer_config<char>()
            };
            auto it = lexer.begin();
            expect(it != std::default_sentinel);
            expect(it->kind == K::Positional);
            expect(it->value == std::string_view{"--"});
            ++it;
            expect(it != std::default_sentinel);
            expect(it->kind == K::Positional);
            expect(it->value == std::string_view{"a"});
        }
    };

    "cmdline_dequote_iterator_copies_keep_dequoted_views_valid_for_lookahead"_test = [] {
        using reopts::detail::BasicCmdlineLexer;
        {
            BasicCmdlineLexer<char> const lexer{
                std::string_view{"--opt=\"a b\" --flag"}, GnuStyle::lexer_config<char>()
            };
            auto it    = lexer.begin();
            auto saved = it;
            ++it;
            expect(saved->kind == K::NamedParam);
            expect(saved->name == std::string_view{"opt"});
            expect(saved->value == std::string_view{"a b"});
            expect(it->kind == K::NamedParam);
            expect(it->name == std::string_view{"flag"});
        }
    };

    "cmdline_dequote_overlong_quoted_tokens_are_explicit_errors_not_truncation"_test = [] {
        using reopts::detail::BasicCmdlineLexer;
        using reopts::detail::BasicWinArgvView;
        {
            std::string const big =
                "\"" + std::string(reopts::detail::kWinTokenMax + 1, 'a') + "\"";
            BasicWinArgvView<char> const view{std::string_view{big}};
            auto                         vit = view.begin();
            expect(vit != std::default_sentinel);
            expect(vit.overflow());
            BasicCmdlineLexer<char> const lexer{
                std::string_view{big}, GnuStyle::lexer_config<char>()
            };
            auto it = lexer.begin();
            expect(it != std::default_sentinel);
            expect(it->kind == K::Error);
            expect(it->has_value);
        }
    };

    "plus_and_digit_policy_plus_42_stays_positional_number_never_cluster_like_minus_5"_test = [] {
        expect(
            collect<GnuStyle>({
                "+42"
        }) == V{Got{K::Positional, "", "+42"}}
        );
        expect(
            collect<GnuStyle>({
                "-5x"
        }) == V{Got{K::LikelyClusteredShortParam, "5x", ""}}
        );
    };

    return 0;
}
