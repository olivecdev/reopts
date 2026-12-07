#include <boost/ut.hpp>
#include <optional>
#include <reopts/annotations.hpp>
#include <reopts/help.hpp>
#include <reopts/style.hpp>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <variant>
#include <vector>

namespace {
    struct[[= reopts::Help{"Copy files around."}]] HelpTool {
        [[= reopts::Help{"Be loud."}]][[= reopts::Short{'v'}]] bool                verbose = false;
        [[= reopts::Help{"How many."}]][[= reopts::Short{'n'}]] int                count   = 0;
        [[= reopts::Help{
            "Where to."
        }]][[= reopts::Short{'o'}]][[= reopts::Alternate{"out-file"}]] std::string output;
        [[= reopts::Help{"Flip it."}]][[= reopts::No]] bool                        sync = true;
        [[= reopts::Help{"Tags."}]][[= reopts::Short{'t'}]] std::vector<std::string> tags;
        [[= reopts::Pos]][[= reopts::Help{"What."}]] std::string                     input;
        std::span<char const* const>                                                 rest;
    };

    struct Bare {
        bool flag = false;
    };

    struct PsHelpTool {
        bool                  verbose = false;
        [[= reopts::No]] bool sync    = true;
        std::string           outFile;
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

    struct BareKVTool {
        std::string priority;
        bool        verbose = false;
    };

    struct GlobalWithRemainder {
        [[= reopts::Help{"Repo name"}]] std::optional<std::string> repo;
        [[= reopts::Remainder]] std::span<char const* const>       rest;
    };

    struct[[= reopts::Help{"Stage things."}]] Stage {
        [[= reopts::Pos]] std::string file = {};
    };

    struct[[= reopts::Help{"Drop things."}]] Drop {
        [[= reopts::Pos]] std::string file = {};
    };

    struct[[= reopts::Help{"Wipe things."}]][[= reopts::Alternate{"rm"}]] Wipe {
        [[= reopts::Pos]] std::string file = {};
    };

    using AliasedVerbs = std::variant<Stage, Wipe>;

    using Verbs = std::variant<Stage, Drop>;

    bool contains(std::string_view hay, std::string_view needle) {
        return hay.find(needle) != std::string_view::npos;
    }
} // namespace

int main() {
    using namespace boost::ut;

    "help_usage_and_sections_bare_span_no_description_no_padding"_test = [] {
        std::string m     = reopts::help_message<HelpTool>("tool");
        std::string first = m.substr(0, m.find('\n'));
        expect(first == "Usage: tool [options] <input> [-- args...]");
        expect(contains(m, "Copy files around.\n"));
        expect(contains(m, "Options:\n"));
        expect(contains(m, "Arguments:\n"));
        expect(contains(m, "-v, --verbose"));
        expect(contains(m, "-o <value>, --output <value>, --out-file <value>"));
        expect(contains(m, "--sync, --no-sync"));
        expect(contains(m, "How many. (required)"));
        expect(contains(m, "Tags. (repeatable)"));
        expect(contains(m, "What. (required)"));
        expect(contains(m, "  [-- args...]\n"));
    };

    "help_translator_sees_only_human_text"_test = [] {
        auto        bracket = [](std::string_view s) { return "[" + std::string{s} + "]"; };
        std::string m       = reopts::help_message<HelpTool>("tool", bracket);
        expect(contains(m, "[Be loud.]"));
        expect(contains(m, "[Options:]"));
        expect(contains(m, "[Usage:]"));
        expect(contains(m, "[(required)]"));
        expect(contains(m, "[Copy files around.]"));
        expect(contains(m, "--verbose") && !contains(m, "[--verbose]"));
        expect(contains(m, "--out-file <value>") && !contains(m, "[--out-file"));
        expect(contains(m, "<input>") && !contains(m, "[<input>]"));
        expect(contains(m, "tool [options]"));
        expect(contains(m, "<value>") && !contains(m, "[<value>]"));
    };

    "help_translator_may_return_c_string"_test = [] {
        auto gettext_like_returns_c_string = [](std::string_view) -> char const* { return "X"; };
        std::string m = reopts::help_message<HelpTool>("tool", gettext_like_returns_c_string);
        expect(contains(m, "X"));
        expect(!contains(m, "Be loud."));
        expect(contains(m, "--verbose"));
    };

    "help_minimal_renders_exact"_test = [] {
        std::string m = reopts::help_message<Bare>("bare");
        expect(m == "Usage: bare [options]\nOptions:\n  --flag\n");
    };

    "help_powershell_renders_single_dash_longs"_test = [] {
        std::string m     = reopts::help_message<PsHelpTool, reopts::PowerShellStyle>("tool");
        std::string first = m.substr(0, m.find('\n'));
        expect(first == "Usage: tool [options]");
        expect(contains(m, "-Verbose"));
        expect(contains(m, "-Sync, -NoSync"));
        expect(contains(m, "-OutFile <value>"));
        expect(!contains(m, "--"));
    };

    "help_bare_kv_separator_in_value_spelling"_test = [] {
        std::string m = reopts::help_message<BareKVTool, BareKVStyle>("tool");
        expect(contains(m, "priority=<value>"));
        expect(!contains(m, "priority <value>"));
        expect(!contains(m, "= <value>"));
        expect(contains(m, "verbose"));
    };

    "help_global_with_subcommands_renders_index_without_remainder_leak"_test = [] {
        std::string m = reopts::help_global_with_subcommands<GlobalWithRemainder, Verbs>("tool");
        std::string first = m.substr(0, m.find('\n'));
        expect(first == "Usage: tool [options] [<stage|drop>]");
        expect(contains(m, "Options:\n"));
        expect(contains(m, "--repo <value>"));
        expect(!contains(m, "[<args...>]"));
        expect(contains(m, "Commands:\n"));
        expect(contains(m, "stage"));
        expect(contains(m, "drop"));
        expect(contains(m, "Stage things."));
        expect(contains(m, "Drop things."));
    };

    "help_global_with_subcommands_translates_human_text"_test = [] {
        auto        bracket = [](std::string_view s) { return "[" + std::string{s} + "]"; };
        std::string m =
            reopts::help_global_with_subcommands<GlobalWithRemainder, Verbs>("tool", bracket);
        expect(contains(m, "[Usage:]"));
        expect(contains(m, "[Options:]"));
        expect(contains(m, "[Commands:]"));
        expect(contains(m, "[Repo name]"));
        expect(contains(m, "--repo <value>") && !contains(m, "[--repo"));
        expect(!contains(m, "[<args...>]"));
    };

    "subcommand_help_for_primary_renders_prog_spelling"_test = [] {
        std::optional<std::string> m = reopts::subcommand_help_for<Verbs>("tool", "stage");
        expect(m.has_value());
        expect(m->substr(0, m->find('\n')) == "Usage: tool stage <file>");
        expect(contains(*m, "Stage things."));
        expect(contains(*m, "<file>"));
    };

    "subcommand_help_for_alias_renders_primary_spelling"_test = [] {
        std::optional<std::string> m = reopts::subcommand_help_for<AliasedVerbs>("tool", "rm");
        expect(m.has_value());
        expect(m->substr(0, m->find('\n')) == "Usage: tool wipe <file>");
        expect(contains(*m, "Wipe things."));
    };

    "subcommand_help_for_unknown_is_nullopt"_test = [] {
        expect(!reopts::subcommand_help_for<Verbs>("tool", "frobnicate").has_value());
    };

    "subcommand_help_for_empty_is_nullopt"_test = [] {
        expect(!reopts::subcommand_help_for<Verbs>("tool", "").has_value());
    };

    "subcommand_help_for_optional_variant"_test = [] {
        std::optional<std::string> m =
            reopts::subcommand_help_for<std::optional<Verbs>>("tool", "drop");
        expect(m.has_value());
        expect(m->substr(0, m->find('\n')) == "Usage: tool drop <file>");
        expect(contains(*m, "Drop things."));
    };

    "subcommand_help_for_matching_is_style_decided"_test = [] {
        expect(!reopts::subcommand_help_for<Verbs>("tool", "STAGE").has_value());
        std::optional<std::string> folded =
            reopts::subcommand_help_for<Verbs, reopts::PowerShellStyle>("tool", "STAGE");
        expect(folded.has_value());
        expect(contains(*folded, "Stage things."));
    };

    "subcommand_help_for_translates_human_text"_test = [] {
        auto bracket = [](std::string_view s) { return "[" + std::string{s} + "]"; };
        std::optional<std::string> m = reopts::subcommand_help_for<Verbs>("tool", "stage", bracket);
        expect(m.has_value());
        expect(contains(*m, "[Stage things.]"));
        expect(contains(*m, "tool stage"));
    };
}
