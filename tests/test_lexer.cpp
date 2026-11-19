#include <boost/ut.hpp>
#include <initializer_list>
#include <ostream>
#include <ranges>
#include <reopts/detail/lexer.hpp>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace {
    using reopts::BasicLexerConfig;
    using reopts::detail::Token;

    template <typename C>
    static constexpr BasicLexerConfig<C> gnu_cfg() {
        if constexpr (std::is_same_v<C, char>) {
            return {.long_prefix = "--", .short_prefix = '-', .param_value_separator = '=', .trailing_delimiter = "--"};
        } else {
            return {.long_prefix = L"--", .short_prefix = L'-', .param_value_separator = L'=', .trailing_delimiter = L"--"};
        }
    }

    template <typename C>
    static constexpr std::basic_string_view<C> no_prefix() {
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
        static constexpr bool names_equal(
            std::string_view spec, std::basic_string_view<C> token
        ) {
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
                return {.long_prefix = "--", .short_prefix = '-', .param_value_separator = '=', .trailing_delimiter = ""};
            } else {
                return {.long_prefix = L"--", .short_prefix = L'-', .param_value_separator = L'=', .trailing_delimiter = L""};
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
                return {.long_prefix = "--", .short_prefix = '\0', .param_value_separator = '=', .trailing_delimiter = "--"};
            } else {
                return {.long_prefix = L"--", .short_prefix = L'\0', .param_value_separator = L'=', .trailing_delimiter = L"--"};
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
                return {.long_prefix = "--", .short_prefix = '-', .param_value_separator = '\0', .trailing_delimiter = "--"};
            } else {
                return {.long_prefix = L"--", .short_prefix = L'-', .param_value_separator = L'\0', .trailing_delimiter = L"--"};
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
                return {.long_prefix = "++", .short_prefix = '+', .param_value_separator = '=', .trailing_delimiter = ""};
            } else {
                return {.long_prefix = L"++", .short_prefix = L'+', .param_value_separator = L'=', .trailing_delimiter = L""};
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
                return {.long_prefix = "", .short_prefix = '-', .param_value_separator = '=', .trailing_delimiter = ""};
            } else {
                return {.long_prefix = L"", .short_prefix = L'-', .param_value_separator = L'=', .trailing_delimiter = L""};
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

    // PowerShell conventions: single-dash long names (`-NoProfile`), no short
    // names or clustering, `:` separator, `--` trailing delimiter. The lexer
    // models one long prefix; the `/` alias and case-insensitivity are the
    // parser's job; here `/NoProfile` stays positional and case is preserved.
    struct PowerShellStyle {
        template <typename C>
        static constexpr BasicLexerConfig<C> lexer_config() {
            if constexpr (std::is_same_v<C, char>) {
                return {.long_prefix = "-", .short_prefix = '\0', .param_value_separator = ':', .trailing_delimiter = "--"};
            } else {
                return {.long_prefix = L"-", .short_prefix = L'\0', .param_value_separator = L':', .trailing_delimiter = L"--"};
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

    // Limited Taskwarrior surface: bare words (`add`, `modify`), ID filters
    // (`1`), `+`/`-` tags, and `attribute:value` modifications with no prefix
    // at all. With no prefixes set, the separator alone tokenizes pairs:
    // `proj:Home` splits, bare words stay positional for the parser (which
    // knows the attribute names) to classify later.
    struct TaskwarriorStyle {
        template <typename C>
        static constexpr BasicLexerConfig<C> lexer_config() {
            if constexpr (std::is_same_v<C, char>) {
                return {.long_prefix = "", .short_prefix = '\0', .param_value_separator = ':', .trailing_delimiter = "--"};
            } else {
                return {.long_prefix = L"", .short_prefix = L'\0', .param_value_separator = L':', .trailing_delimiter = L"--"};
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
        std::vector<char const*>     storage{argv};
        std::span<char const* const> span{storage.data(), storage.size()};
        reopts::detail::BasicLexer<char>     lexer{span, Style::template lexer_config<char>()};
        std::vector<Got>             out;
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
                    std::string_view view{arg};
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

int main() {
    using namespace boost::ut;
    using namespace boost::ut::literals;
    using K = Token::Kind;
    using V = std::vector<Got>;

    "empty"_test = [] {
        expect(collect<GnuStyle>({}) == V{});
        expect(
            collect<GnuStyle>({
                ""
        }) == V{Got{K::Positional, "", ""}}
        );
        reopts::detail::BasicLexer<char> lexer{
            std::span<char const* const>{}, GnuStyle::lexer_config<char>()};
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
        // Empty long name is malformed, even with an inline value.
        expect(
            collect<GnuStyle>({
                "--=foo"
        }) == V{Got{K::Error, "--=foo", ""}}
        );
        expect(
            collect<GnuStyle>({
                "--a=b=c"
        }) == V{Got{K::NamedParam, "a", "b=c", true}}
        );
        // No cross-argv consumption: value stays a separate token.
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

    "long_space_value"_test = [] {
        // No lookahead consumption: the next argv is always a separate token,
        // the parser decides whether it is a value.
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
        // Negative numbers stay separate positionals for the parser to claim.
        expect(
            collect<GnuStyle>({
                "--count", "-5"
        }) == V{Got{K::NamedParam, "count", ""}, Got{K::Positional, "", "-5"}}
        );
        expect(
            collect<GnuStyle>({
                "--name", ""
        }) == V{Got{K::NamedParam, "name", ""}, Got{K::Positional, "", ""}}
        );
        // Dangling value at the end stays a flag-like token.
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
        // Lone dash is not an option, it is positional.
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

    "clusters"_test = [] {
        // Bare cluster without a value.
        expect(
            collect<GnuStyle>({
                "-abc"
        }) == V{Got{K::LikelyClusteredShortParam, "abc", ""}}
        );
        // Clusters never consume the following argv; the parser claims it.
        expect(
            collect<GnuStyle>({
                "-abc", "val"
        }) == V{Got{K::LikelyClusteredShortParam, "abc", ""}, Got{K::Positional, "", "val"}}
        );
        // Cluster with an inline `=` value.
        expect(
            collect<GnuStyle>({
                "-abc=value"
        }) == V{Got{K::LikelyClusteredShortParam, "abc", "value", true}}
        );
        // Attached value without `=` is still reported as a cluster.
        expect(
            collect<GnuStyle>({
                "-ofile.txt"
        }) == V{Got{K::LikelyClusteredShortParam, "ofile.txt", ""}}
        );
        // A following flag is not consumed as the cluster value.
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

    "trailing_delimiter"_test = [] {
        // The delimiter itself is swallowed and poisons the rest.
        expect(collect<GnuStyle>({"--"}) == V{});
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
        // A second delimiter after the first is just a positional value.
        expect(
            collect<GnuStyle>({
                "--", "--"
        }) == V{Got{K::Positional, "", "--"}}
        );
        // Without trailing support `--` is an empty long name, hence an error.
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

    "no_short_style"_test = [] {
        // Short-looking argv degrades to positional when short names are disabled.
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

    "no_separator_style"_test = [] {
        // Without a separator, `=` stays inside the name and nothing splits.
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

    "powershell_long"_test = [] {
        static_assert(!PowerShellStyle::lexer_config<char>().allow_short_names());
        static_assert(!PowerShellStyle::lexer_config<char>().allow_short_clustering());
        static_assert(PowerShellStyle::lexer_config<char>().allow_trailing_args());
        // Single-dash long names; no shorts, so `-v` is a long name, not a cluster.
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
        // Case is preserved by the lexer; folding is the parser's job.
        expect(
            collect<PowerShellStyle>({
                "-NOPROFILE"
        }) == V{Got{K::NamedParam, "NOPROFILE", ""}}
        );
        // No cross-argv consumption: spaced values stay separate positionals.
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

    "powershell_separator"_test = [] {
        // `:` attaches the value; only the first one splits.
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
        // Explicit-empty vs missing, as with `=`.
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
        // `=` is literal here, not a separator.
        expect(
            collect<PowerShellStyle>({
                "-a=b"
        }) == V{Got{K::NamedParam, "a=b", ""}}
        );
    };

    "powershell_trailing"_test = [] {
        expect(collect<PowerShellStyle>({"--"}) == V{});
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

    "powershell_misc"_test = [] {
        // Lone `-` and empty names are errors, like in the GNU style.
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
        // The `/` alias is out of scope for the single-prefix lexer: positional.
        expect(
            collect<PowerShellStyle>({
                "/NoProfile"
        }) == V{Got{K::Positional, "", "/NoProfile"}}
        );
        // Numbers (including negative) stay positional; partial numbers are names.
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

    "taskwarrior_words"_test = [] {
        static_assert(!TaskwarriorStyle::lexer_config<char>().allow_short_names());
        static_assert(!TaskwarriorStyle::lexer_config<char>().allow_short_clustering());
        static_assert(TaskwarriorStyle::lexer_config<char>().allow_trailing_args());
        // Commands, IDs, and tags are all bare positionals: no prefixes enabled.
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
        // Signs are literal here, not prefixes; numbers stay positional too.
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

    "taskwarrior_colon_split"_test = [] {
        // No prefixes set: the separator alone tokenizes bare pairs.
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
        // Only the first separator splits.
        expect(
            collect<TaskwarriorStyle>({
                "a:b:c"
        }) == V{Got{K::NamedParam, "a", "b:c", true}}
        );
        // Explicit-empty value, like `--name=`.
        expect(
            collect<TaskwarriorStyle>({
                "proj:"
        }) == V{Got{K::NamedParam, "proj", "", true}}
        );
        // Empty names are errors, like `--=foo`.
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
        // Quoting is the shell's job: spaces arrive inside one argv element.
        expect(
            collect<TaskwarriorStyle>({
                "description:Fix the bug"
        }) == V{Got{K::NamedParam, "description", "Fix the bug", true}}
        );
    };

    "taskwarrior_trailing"_test = [] {
        expect(collect<TaskwarriorStyle>({"--"}) == V{});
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

    "taskwarrior_mixed"_test = [] {
        // `task 1 modify proj:Home +urgent`: filter, command, modification, tag.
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

    "numbers_strict"_test = [] {
        // Partial numbers must not count as numbers: the whole argv must parse.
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
        // Full numbers stay positional.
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

    "empty_long_prefix"_test = [] {
        // Disabled long prefix means no long options: plain words are positional.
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

    "explicit_empty_vs_missing"_test = [] {
        // `=` present (even with empty value) sets has_value; bare name does not.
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

    "clustering_invariant"_test = [] {
        // With a short prefix enabled, clustering is always on (prefixes differ
        // by static_assert), so multi-char shorts are clusters, never errors.
        static_assert(GnuStyle::lexer_config<char>().allow_short_clustering());
        static_assert(SlashStyle::lexer_config<char>().allow_short_clustering());
        static_assert(NoSepStyle::lexer_config<char>().allow_short_clustering());
        expect(
            collect<GnuStyle>({
                "-abc"
        }) == V{Got{K::LikelyClusteredShortParam, "abc", ""}}
        );
        // Malformed short with empty name before `=` is an error holding argv.
        expect(
            collect<GnuStyle>({
                "-=foo"
        }) == V{Got{K::Error, "-=foo", ""}}
        );
    };

    "no_overrun_at_end"_test = [] {
        // Single trailing option terminates cleanly at end-of-range.
        {
            char const*             argv[] = {"--flag"};
            reopts::detail::BasicLexer<char> lexer{std::span(argv), GnuStyle::lexer_config<char>()};
            auto                    it = lexer.begin();
            expect(it != std::default_sentinel);
            ++it;
            expect(it == std::default_sentinel);
        }
        {
            char const*             argv[] = {"-abc"};
            reopts::detail::BasicLexer<char> lexer{std::span(argv), GnuStyle::lexer_config<char>()};
            expect(std::ranges::distance(lexer) == 1);
        }
        // Swallowed delimiter at end yields no tokens, not a dangling token.
        expect(collect<GnuStyle>({"--"}) == V{});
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
        expect(reopts::detail::is_sv_single_char(std::string_view{"--"}, '-') == false);
        expect(reopts::detail::is_sv_single_char(std::string_view{"-"}, '-') == true);
        expect(reopts::detail::is_sv_single_char(std::string_view{""}, '-') == false);
    };

    "token_factories"_test = [] {
        constexpr auto pos = Token::positional("hi");
        static_assert(pos.kind == Token::Kind::Positional);
        static_assert(pos.name == "");
        static_assert(pos.value == "hi");
        static_assert(!pos.has_value);
        constexpr auto err = Token::error("--bad");
        static_assert(err.kind == Token::Kind::Error);
        static_assert(err.name == "--bad");
        static_assert(err.value == "");
        static_assert(!err.has_value);
        expect(pos.value == std::string_view{"hi"});
        expect(err.name == std::string_view{"--bad"});
        expect(!pos.has_value);
        expect(!err.has_value);
    };

    "iterator_semantics"_test = [] {
        // Empty range: begin == end.
        {
            std::span<char const* const> empty;
            reopts::detail::BasicLexer<char>      lexer{empty, GnuStyle::lexer_config<char>()};
            expect(lexer.begin() == std::default_sentinel);
        }
        // Single-pass: dereference, arrow, pre- and post-increment.
        {
            char const*             argv[] = {"--name=foo", "pos"};
            reopts::detail::BasicLexer<char> lexer{std::span(argv), GnuStyle::lexer_config<char>()};
            auto                    it = lexer.begin();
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
        // No lookahead: two argv always yield two tokens, the parser joins them.
        {
            char const*             argv[] = {"--name", "foo"};
            reopts::detail::BasicLexer<char> lexer{std::span(argv), GnuStyle::lexer_config<char>()};
            auto                    it = lexer.begin();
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
        // Range-for is repeatable: a fresh begin() re-lexes from scratch.
        {
            char const*             argv[] = {"-abc", "--flag"};
            reopts::detail::BasicLexer<char> lexer{std::span(argv), GnuStyle::lexer_config<char>()};
            std::size_t             n1 = 0, n2 = 0;
            for ([[maybe_unused]]
                 auto const& tok : lexer) {
                ++n1;
            }
            for ([[maybe_unused]]
                 auto const& tok : lexer) {
                ++n2;
            }
            expect(n1 == 2ul);
            expect(n2 == 2ul);
        }
        // Zero-copy: names and values point into the argv storage.
        {
            std::vector<char const*> argv{"--name=foo", "-v", "pos"};
            expect(tokens_alias_argv(argv, collect<GnuStyle>({"--name=foo", "-v", "pos"})));
        }
    };

    "wide_and_cmdline"_test = [] {
        using reopts::detail::BasicCmdlineLexer;
        using reopts::detail::BasicLexer;
        using reopts::detail::BasicWinArgvView;
        using reopts::detail::WToken;
        using WC = wchar_t;

        // wargv span path (wmain style): zero-copy, same rules as narrow.
        {
            wchar_t const*                 wargv[] = {L"--name=foo", L"-v", L"pos", L"--", L"-weird"};
            BasicLexer<WC>                 lexer{std::span(wargv), GnuStyle::lexer_config<WC>()};
            std::vector<std::wstring_view> names;
            std::size_t                    n = 0;
            for (auto const& tok : lexer) {
                ++n;
                names.push_back(tok.name);
            }
            expect(n == 4ul);
            expect(names[0] == L"name");
        }
        // Raw splitter view: no vector, no allocation.
        {
            BasicWinArgvView<wchar_t>        view{std::wstring_view{L"--a=1 \"b c\" d"}};
            std::vector<std::wstring_view> parts;
            for (auto p : view) {
                parts.push_back(p);
            }
            expect(parts == std::vector<std::wstring_view>{L"--a=1", L"b c", L"d"});
        }
        // Raw cmdline lexer: split + classify in one pass, reuses rules.
        {
            BasicCmdlineLexer<wchar_t> lexer{
                std::wstring_view{L"--name=foo \"b c\""}, GnuStyle::lexer_config<wchar_t>()};
            expect(std::ranges::distance(lexer) == 2);
            auto it = lexer.begin();
            expect(it->kind == WToken::Kind::NamedParam);
            expect(it->name == L"name");
            ++it;
            expect(it->kind == WToken::Kind::Positional);
            expect(it->value == L"b c");
        }
        // Narrow raw path works too.
        {
            reopts::detail::CmdlineLexer lexer{
                std::string_view{"--name=foo bar"}, GnuStyle::lexer_config<char>()};
            expect(std::ranges::distance(lexer) == 2);
        }
    };

    "ranges_concepts"_test = [] {
        static_assert(reopts::CliStyle<GnuStyle, char>);
        static_assert(std::input_or_output_iterator<reopts::detail::BasicLexer<char>::iterator>);
        static_assert(
            std::sentinel_for<std::default_sentinel_t, reopts::detail::BasicLexer<char>::iterator>
        );
        static_assert(std::ranges::input_range<reopts::detail::BasicLexer<char>>);
        static_assert(!std::ranges::forward_range<reopts::detail::BasicLexer<char>>);

        // Generic algorithms work over the single-pass range.
        char const*             argv[] = {"--a=1", "--b=2"};
        reopts::detail::BasicLexer<char> lexer{std::span(argv), GnuStyle::lexer_config<char>()};
        expect(std::ranges::distance(lexer) == 2);
    };

    "cmdline_dequote"_test = [] {
        using reopts::detail::BasicCmdlineLexer;
        using reopts::detail::BasicWinArgvView;
        auto split = [](std::string_view cmd) {
            std::vector<std::string> out;
            for (auto p : BasicWinArgvView<char>{cmd}) {
                out.emplace_back(p);
            }
            return out;
        };
        // Attached value with spaces: quotes removed, space kept.
        expect(split("--opt=\"a b\"") == std::vector<std::string>{"--opt=a b"});
        // Mid-token quotes merge: no delimiter inside quotes.
        expect(split("a\"b c\"d") == std::vector<std::string>{"ab cd"});
        // Escaped quote: odd backslashes yield a literal quote.
        expect(split("a\\\"b") == std::vector<std::string>{"a\"b"});
        // Empty quoted arg is one empty token, not zero tokens.
        {
            std::vector<std::string> parts;
            for (auto p : BasicWinArgvView<char>{"\"\""}) {
                parts.emplace_back(p);
            }
            expect(parts.size() == 1ul);
            expect(parts[0].empty());
        }
        // Unterminated quote is treated as closed at the end.
        expect(split("\"abc") == std::vector<std::string>{"abc"});
        expect(split("--opt=\"abc") == std::vector<std::string>{"--opt=abc"});
        // Doubled quotes inside quotes are a literal quote.
        expect(split("\"a\"\"b\"") == std::vector<std::string>{"a\"b"});
        // Backslash runs: 2n collapse, 2n+1 escapes the quote.
        expect(split("a\\\\b") == std::vector<std::string>{"a\\\\b"});
        // Classification sees the dequoted text.
        {
            BasicCmdlineLexer<char> lexer{
                std::string_view{"--opt=\"a b\""}, GnuStyle::lexer_config<char>()};
            auto                    it = lexer.begin();
            expect(it != std::default_sentinel);
            expect(it->kind == K::NamedParam);
            expect(it->name == std::string_view{"opt"});
            expect(it->value == std::string_view{"a b"});
            expect(it->has_value);
        }
        {
            BasicCmdlineLexer<char> lexer{
                std::string_view{"a\"b c\"d"}, GnuStyle::lexer_config<char>()};
            auto                    it = lexer.begin();
            expect(it != std::default_sentinel);
            expect(it->kind == K::Positional);
            expect(it->value == std::string_view{"ab cd"});
        }
        // Quoted trailing delimiter still delimits (argv parity).
        {
            BasicCmdlineLexer<char> lexer{
                std::string_view{"-- \"--\" a"}, GnuStyle::lexer_config<char>()};
            auto                    it = lexer.begin();
            expect(it != std::default_sentinel);
            expect(it->kind == K::Positional);
            expect(it->value == std::string_view{"--"});
            ++it;
            expect(it != std::default_sentinel);
            expect(it->kind == K::Positional);
            expect(it->value == std::string_view{"a"});
        }
        // Iterator copies keep dequoted views valid (parser lookahead).
        {
            BasicCmdlineLexer<char> lexer{
                std::string_view{"--opt=\"a b\" --flag"}, GnuStyle::lexer_config<char>()};
            auto                    it = lexer.begin();
            auto                    saved = it;
            ++it;
            expect(saved->kind == K::NamedParam);
            expect(saved->name == std::string_view{"opt"});
            expect(saved->value == std::string_view{"a b"});
            expect(it->kind == K::NamedParam);
            expect(it->name == std::string_view{"flag"});
        }
        // Overlong quoted tokens are explicit errors, not truncation.
        {
            std::string big = "\"" + std::string(2000, 'a') + "\"";
            BasicWinArgvView<char> view{std::string_view{big}};
            auto                   vit = view.begin();
            expect(vit != std::default_sentinel);
            expect(vit.overflow());
            BasicCmdlineLexer<char> lexer{std::string_view{big}, GnuStyle::lexer_config<char>()};
            auto                    it = lexer.begin();
            expect(it != std::default_sentinel);
            expect(it->kind == K::Error);
            expect(it->has_value);
        }
    };

    "plus_and_digit_policy"_test = [] {
        // `+42` stays a positional number (never a cluster), like `-5`.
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
