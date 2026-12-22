#include <array>
#include <boost/ut.hpp>
#include <optional>
#include <reopts/annotations.hpp>
#include <reopts/help.hpp>
#include <reopts/parser.hpp>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <variant>
#include <vector>

namespace {
    struct Add {
        [[= reopts::Pos]] std::string file  = {};
        int                           count = 0;
    };

    struct[[= reopts::Alternate{"rm"}]][[= reopts::Help{"Remove things."}]] Remove {
        [[= reopts::Pos]] std::string file  = {};
        bool                          force = false;
    };

    struct[[= reopts::Help{"Manage files."}]] Tool {
        [[= reopts::Short{'v'}]] bool verbose = false;
        std::variant<Add, Remove>     cmd;
    };

    struct OptTool {
        bool                                     verbose = false;
        std::optional<std::variant<Add, Remove>> cmd;
    };

    struct ValTool {
        std::string               out;
        std::variant<Add, Remove> cmd;
    };

    enum class Wipe { Fast, Full };

    struct Scrub {
        std::optional<Wipe> mode;
    };

    struct Put {
        [[= reopts::Pos]] std::wstring file = {};
    };

    struct Drop {
        [[= reopts::Pos]] std::wstring file = {};
    };

    struct WTool {
        bool                    verbose = false;
        std::variant<Put, Drop> cmd;
    };

    struct HelpWordStyle {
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
            return reopts::GNUStyle::convert_identifier_to_cli_case(id);
        }

        static constexpr std::wstring convert_identifier_to_cli_case(std::wstring_view id) {
            return reopts::GNUStyle::convert_identifier_to_cli_case(id);
        }

        template <typename C>
        static constexpr std::basic_string_view<C> negation_prefix() {
            return {};
        }

        template <typename C>
        static constexpr bool names_equal(std::string_view spec, std::basic_string_view<C> token) {
            return reopts::GNUStyle::template names_equal<C>(spec, token);
        }

        static constexpr std::array<std::string_view, 2> help_request_spellings() {
            return {"--help", "-h"};
        }
    };

    static_assert(reopts::CliStyle<HelpWordStyle, char>);
    static_assert(reopts::CliStyle<HelpWordStyle, wchar_t>);

    struct HelpWordOut {
        std::string output;
    };

    struct HelpWordNotes {
        [[= reopts::Pos]] std::vector<std::string> words;
    };

    struct HelpWordTool {
        bool                      verbose = false;
        std::variant<Add, Remove> cmd;
    };

    struct Leaf {
        [[= reopts::Pos]] std::string file = {};
    };

    struct Group {
        std::variant<Leaf> sub{};
    };

    struct Nested {
        std::variant<Group> cmd{};
    };

    template <typename Struct>
    [[nodiscard]]
    std::expected<Struct, reopts::ParseError> parse(std::initializer_list<char const*> argv) {
        std::vector<char const*>     storage{argv};
        std::span<char const* const> span{storage.data(), storage.size()};
        return reopts::detail::parse_struct<Struct>(span);
    }

    using Cmds    = std::variant<Add, Remove>;
    using OptCmds = std::optional<Cmds>;

    template <typename T>
    [[nodiscard]]
    std::expected<reopts::Parsed<T, char>, reopts::ParseError>
    parse_span_carrying_prog_at_zero(std::initializer_list<char const*> argv) {
        std::vector<char const*>     storage{argv};
        std::span<char const* const> span{storage.data(), storage.size()};
        return reopts::parse<T>(span);
    }

    bool contains(std::string_view hay, std::string_view needle) {
        return hay.find(needle) != std::string_view::npos;
    }

    std::span<char const* const> argv_anchor(reopts::ParseError const& err) {
        return std::visit(
            [](auto const& r) -> std::span<char const* const> {
                using R = std::remove_cvref_t<decltype(r)>;
                if constexpr (std::is_same_v<R, std::span<char const* const>>) {
                    return r;
                } else {
                    return {};
                }
            },
            err.remainder
        );
    }

    std::string_view argv_token(std::span<char const* const> anchor, std::size_t at) {
        return at < anchor.size() ? std::string_view{anchor[at]} : std::string_view{};
    }

    std::string_view
    parent_arg(std::span<char const* const> anchor, std::span<char const* const> whole) {
        if (anchor.empty() || anchor.data() == nullptr) {
            return {};
        }
        auto offset = static_cast<std::size_t>(anchor.data() - whole.data());
        return offset > 0 && offset <= whole.size() ? std::string_view{anchor.data()[-1]} :
                                                      std::string_view{};
    }

    std::string_view cmdline_anchor(reopts::ParseError const& err) {
        return std::visit(
            [](auto const& r) -> std::string_view {
                using R = std::remove_cvref_t<decltype(r)>;
                if constexpr (std::is_same_v<R, std::string_view>) {
                    return r;
                } else {
                    return {};
                }
            },
            err.remainder
        );
    }
} // namespace

int main() {
    using namespace boost::ut;

    "subcommand_dispatch_with_globals"_test = [] {
        auto res = parse<Tool>({"--verbose", "add", "--count", "3", "f.txt"});
        expect(res.has_value());
        expect(res->verbose == true);
        expect(std::holds_alternative<Add>(res->cmd));
        auto const& a = std::get<Add>(res->cmd);
        expect(a.file == "f.txt");
        expect(a.count == 3);
    };

    "subcommand_alias_dispatch"_test = [] {
        auto res = parse<Tool>({"rm", "gone"});
        expect(res.has_value());
        expect(std::holds_alternative<Remove>(res->cmd));
        expect(std::get<Remove>(res->cmd).file == "gone");
    };

    "unknown_subcommand"_test = [] {
        auto res = parse<Tool>({"frobnicate"});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::InvalidSubcommand);
        expect(res.error().argv == "frobnicate");
    };

    "bare_variant_value_failure_names_value"_test = [] {
        std::vector<char const*>     storage{"scrub", "--mode=steam"};
        std::span<char const* const> span{storage.data(), storage.size()};
        auto                         res = reopts::parse_args<std::variant<Scrub, Remove>>(span);
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::InvalidChoice);
        expect(res.error().argv == "mode");
        expect(res.error().value == "steam");
        expect(reopts::message(res.error()) == "invalid choice 'steam' for 'mode'");
    };

    "missing_required_subcommand"_test = [] {
        auto res = parse<Tool>({"--verbose"});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::MissingRequiredParam);
    };

    "optional_subcommand_absent"_test = [] {
        auto res = parse<OptTool>({"--verbose"});
        expect(res.has_value());
        expect(!res->cmd.has_value());
    };

    "optional_subcommand_present"_test = [] {
        auto res = parse<OptTool>({"add", "--count", "1", "f.txt"});
        expect(res.has_value());
        expect(res->cmd.has_value());
        expect(std::holds_alternative<Add>(res->cmd.value()));
    };

    "subcommand_inner_invalid_format_surfaces_verbatim"_test = [] {
        auto res = parse<Tool>({"add", "--count=xx", "f.txt"});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::InvalidFormat);
        expect(res.error().argv == "count");
    };

    "flag_after_subcommand_belongs_to_it_outer_flag_out_of_scope"_test = [] {
        auto res = parse<Tool>({"add", "--verbose", "f.txt"});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::InvalidParam);
        expect(res.error().argv == "verbose");
    };

    "greedy_valued_global_consumes_subcommand_spelling_as_value"_test = [] {
        auto res = parse<ValTool>({"--out", "add", "--count", "1", "f.txt"});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::InvalidParam);
        expect(res.error().argv == "count");
        auto res2 = parse<ValTool>({"--out=x", "add", "--count", "1", "f.txt"});
        expect(res2.has_value());
        expect(res2->out == "x");
        expect(std::holds_alternative<Add>(res2->cmd));
    };

    "subcommand_empty_args_means_defaults_only_truly_required_fail"_test = [] {
        auto res = parse<Tool>({"remove", "f.txt"});
        expect(res.has_value());
        expect(std::holds_alternative<Remove>(res->cmd));
        auto res2 = parse<Tool>({"add"});
        expect(!res2.has_value());
        expect(res2.error().code == reopts::ParseErrc::MissingRequiredParam);
    };

    "subcommand_cmdline_path"_test = [] {
        auto res =
            reopts::detail::parse_cmdline<Tool>(std::string_view{"--verbose add --count 3 f.txt"});
        expect(res.has_value());
        expect(res->verbose == true);
        expect(std::get<Add>(res->cmd).file == "f.txt");
        auto res2 = reopts::detail::parse_cmdline<Tool>(std::string_view{"frobnicate"});
        expect(!res2.has_value());
        expect(res2.error().code == reopts::ParseErrc::InvalidSubcommand);
    };

    "subcommand_cmdline_quoted_token"_test = [] {
        auto res = reopts::parse<Tool>(std::string_view{R"(tool "add" --count 3 f.txt)"});
        expect(res.has_value());
        expect(std::holds_alternative<Add>(res->value.cmd));
        expect(std::get<Add>(res->value.cmd).file == "f.txt");
        expect(std::get<Add>(res->value.cmd).count == 3);
    };

    "bare_variant_cmdline_quoted_token"_test = [] {
        auto res = reopts::parse<Cmds>(std::string_view{R"(tool "add" --count 2 x.txt)"});
        expect(res.has_value());
        expect(std::holds_alternative<Add>(res->value));
        expect(std::get<Add>(res->value).file == "x.txt");
        expect(std::get<Add>(res->value).count == 2);
    };

    "bare_variant_cmdline_unknown_borrows_raw"_test = [] {
        std::string_view cmdline{R"(tool "frobnicate")"};
        auto             res = reopts::parse<Cmds>(cmdline);
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::InvalidSubcommand);
        expect(res.error().argv == "frobnicate");
        auto offset = static_cast<std::size_t>(res.error().argv.data() - cmdline.data());
        expect(offset + res.error().argv.size() <= cmdline.size());
    };

    "error_context_defaults"_test = [] {
        constexpr reopts::ParseError err{reopts::ParseErrc::InvalidParam, "x"};
        static_assert(err.depth == 0);
        static_assert(err.remainder.index() == 0);
    };

    "subcommand_matched_context"_test = [] {
        std::vector<char const*>     storage{"add"};
        std::span<char const* const> span{storage.data(), storage.size()};
        auto                         res = reopts::detail::parse_struct<Tool>(span);
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::MissingRequiredParam);
        expect(res.error().depth == 1u);
        auto anchor = argv_anchor(res.error());
        expect(anchor.size() == 1u);
        expect(argv_token(anchor, 0) == "add");
    };

    "subcommand_unknown_top_level_context"_test = [] {
        std::vector<char const*>     storage{"frobnicate"};
        std::span<char const* const> span{storage.data(), storage.size()};
        auto                         res = reopts::detail::parse_struct<Tool>(span);
        expect(!res.has_value());
        expect(res.error().depth == 0u);
        auto anchor = argv_anchor(res.error());
        expect(anchor.size() == 1u);
        expect(argv_token(anchor, 0) == "frobnicate");
    };

    "subcommand_unknown_inner_context"_test = [] {
        std::vector<char const*>     storage{"group", "frobnicate"};
        std::span<char const* const> span{storage.data(), storage.size()};
        auto                         res = reopts::detail::parse_struct<Nested>(span);
        expect(!res.has_value());
        expect(res.error().depth == 1u);
        auto anchor = argv_anchor(res.error());
        expect(anchor.size() == 1u);
        expect(argv_token(anchor, 0) == "frobnicate");
        expect(parent_arg(anchor, span) == "group");
    };

    "subcommand_leaf_context_is_innermost"_test = [] {
        std::vector<char const*>     storage{"group", "leaf"};
        std::span<char const* const> span{storage.data(), storage.size()};
        auto                         res = reopts::detail::parse_struct<Nested>(span);
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::MissingRequiredParam);
        expect(res.error().depth == 2u);
        auto anchor = argv_anchor(res.error());
        expect(anchor.size() == 1u);
        expect(argv_token(anchor, 0) == "leaf");
        expect(parent_arg(anchor, span) == "group");
    };

    "subcommand_explicit_empty_token_context"_test = [] {
        std::vector<char const*>     storage{""};
        std::span<char const* const> span{storage.data(), storage.size()};
        auto                         res = reopts::detail::parse_struct<Tool>(span);
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::InvalidSubcommand);
        expect(res.error().depth == 0u);
        auto anchor = argv_anchor(res.error());
        expect(anchor.size() == 1u);
        expect(argv_token(anchor, 0).empty());
    };

    "subcommand_cmdline_context_borrows_raw"_test = [] {
        std::string_view input{"tool frobnicate"};
        auto             res = reopts::parse<Tool>(input);
        expect(!res.has_value());
        expect(res.error().depth == 0u);
        auto anchor = cmdline_anchor(res.error());
        expect(anchor == "frobnicate");
        expect(anchor.data() >= input.data() && anchor.data() < input.data() + input.size());
    };

    "subcommand_cmdline_quoted_context_is_raw"_test = [] {
        std::string_view input{R"(tool "add")"};
        auto             res = reopts::parse<Tool>(input);
        expect(!res.has_value());
        expect(res.error().depth == 1u);
        auto anchor = cmdline_anchor(res.error());
        expect(anchor.size() == 5u);
        if (!anchor.empty()) {
            expect(anchor.front() == '"');
        }
        expect(anchor.data() >= input.data() && anchor.data() < input.data() + input.size());
    };

    "subcommand_cmdline_nested_depth"_test = [] {
        std::string_view input{"tool group leaf"};
        auto             res = reopts::parse<Nested>(input);
        expect(!res.has_value());
        expect(res.error().depth == 2u);
        expect(cmdline_anchor(res.error()) == "leaf");
    };

    "subcommand_wide"_test = [] {
        wchar_t const*                  wargv[] = {L"put", L"f.txt"};
        std::span<wchar_t const* const> span{wargv, 2};
        auto                            res = reopts::detail::parse_struct<WTool>(span);
        expect(res.has_value());
        expect(std::holds_alternative<Put>(res->cmd));
        expect(std::get<Put>(res->cmd).file == L"f.txt");
    };

    "subcommand_help_lists_commands"_test = [] {
        std::string m     = reopts::help_message<Tool>("tool");
        std::string first = m.substr(0, m.find('\n'));
        expect(first == "Usage: tool [options] <add|remove>");
        expect(contains(m, "Manage files.\n"));
        expect(contains(m, "Commands:\n"));
        expect(contains(m, "remove, rm"));
        expect(contains(m, "Remove things."));
    };

    "subcommand_help_recursion_renders_each_alternative_as_own_program"_test = [] {
        std::string s = reopts::help_message<Add>("tool add");
        expect(s.substr(0, s.find('\n')) == "Usage: tool add [options] <file>");
    };

    "parse_argv_strips_prog"_test = [] {
        char const* argv[] = {"tool", "--verbose", "add", "--count", "3", "f.txt"};
        auto        res    = reopts::parse<Tool>(6, argv);
        expect(res.has_value());
        expect(res->prog == "tool");
        expect(res->value.verbose == true);
        expect(std::holds_alternative<Add>(res->value.cmd));
        expect(std::get<Add>(res->value.cmd).file == "f.txt");
    };

    "parse_argv_empty"_test = [] {
        auto res = reopts::parse<Tool>(0, static_cast<char const* const*>(nullptr));
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::NoArguments);
    };

    "parse_span_strips_prog"_test = [] {
        auto res = parse_span_carrying_prog_at_zero<Tool>({"tool", "rm", "gone"});
        expect(res.has_value());
        expect(res->prog == "tool");
        expect(std::holds_alternative<Remove>(res->value.cmd));
    };

    "parse_span_empty"_test = [] {
        auto res = parse_span_carrying_prog_at_zero<Tool>({});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::NoArguments);
    };

    "parse_span_unknown_subcommand"_test = [] {
        auto res = parse_span_carrying_prog_at_zero<Tool>({"tool", "nope"});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::InvalidSubcommand);
        expect(res.error().argv == "nope");
    };

    "empty_token_positional_value_never_dispatches_subcommand_or_bare_variant"_test = [] {
        auto res = parse<Tool>({""});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::InvalidSubcommand);
        expect(res.error().argv == "");
        auto bare = parse_span_carrying_prog_at_zero<Cmds>({"tool", ""});
        expect(!bare.has_value());
        expect(bare.error().code == reopts::ParseErrc::InvalidSubcommand);
    };

    "parse_bare_variant"_test = [] {
        auto res = parse_span_carrying_prog_at_zero<Cmds>({"tool", "add", "--count", "2", "x.txt"});
        expect(res.has_value());
        expect(res->prog == "tool");
        expect(std::holds_alternative<Add>(res->value));
        expect(std::get<Add>(res->value).count == 2);
    };

    "parse_bare_variant_missing"_test = [] {
        auto res = parse_span_carrying_prog_at_zero<Cmds>({"tool"});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::MissingRequiredParam);
    };

    "parse_bare_optional_absent"_test = [] {
        auto res = parse_span_carrying_prog_at_zero<OptCmds>({"tool"});
        expect(res.has_value());
        expect(res->prog == "tool");
        expect(!res->value.has_value());
    };

    "parse_bare_optional_present"_test = [] {
        auto res = parse_span_carrying_prog_at_zero<OptCmds>({"tool", "rm", "gone"});
        expect(res.has_value());
        expect(res->value.has_value());
        expect(std::holds_alternative<Remove>(res->value.value()));
    };

    "parse_cmdline_strips_prog"_test = [] {
        auto res = reopts::parse<Tool>(std::string_view{"tool --verbose add --count 3 f.txt"});
        expect(res.has_value());
        expect(res->prog == "tool");
        expect(res->value.verbose == true);
        expect(std::get<Add>(res->value.cmd).file == "f.txt");
    };

    "parse_cmdline_bare_variant"_test = [] {
        auto res = reopts::parse<Cmds>(std::string_view{"tool rm gone"});
        expect(res.has_value());
        expect(res->prog == "tool");
        expect(std::holds_alternative<Remove>(res->value));
    };

    "parse_wide_argv"_test = [] {
        wchar_t const* wargv[] = {L"tool", L"put", L"f.txt"};
        auto           res     = reopts::parse<WTool>(3, wargv);
        expect(res.has_value());
        expect(res->prog == L"tool");
        expect(std::holds_alternative<Put>(res->value.cmd));
    };

    "bare_variant_help_lists_commands"_test = [] {
        std::string m     = reopts::help_message<Cmds>("tool");
        std::string first = m.substr(0, m.find('\n'));
        expect(first == "Usage: tool <add|remove>");
        expect(contains(m, "Commands:\n"));
        expect(contains(m, "remove, rm"));
        expect(contains(m, "Remove things."));
    };

    "bare_optional_variant_help_brackets_usage"_test = [] {
        std::string m     = reopts::help_message<OptCmds>("tool");
        std::string first = m.substr(0, m.find('\n'));
        expect(first == "Usage: tool [<add|remove>]");
        expect(contains(m, "Commands:\n"));
    };

    "help_request_after_dispatch_reports_token"_test = [] {
        char const*                  argv[] = {"add", "--help"};
        std::span<char const* const> span{argv, 2};
        auto                         res = reopts::parse_args<Cmds, HelpWordStyle>(span);
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::HelpRequested);
        expect(res.error().argv == "--help");
    };

    "help_request_short_spelling_via_alias"_test = [] {
        char const*                  argv[] = {"rm", "-h"};
        std::span<char const* const> span{argv, 2};
        auto                         res = reopts::parse_args<Cmds, HelpWordStyle>(span);
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::HelpRequested);
        expect(res.error().argv == "-h");
    };

    "help_request_in_member_slot"_test = [] {
        char const*                  argv[] = {"add", "--help"};
        std::span<char const* const> span{argv, 2};
        auto                         res = reopts::parse_args<HelpWordTool, HelpWordStyle>(span);
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::HelpRequested);
    };

    "help_request_plain_struct_leading"_test = [] {
        char const*                  argv[] = {"--help"};
        std::span<char const* const> span{argv, 1};
        auto                         res = reopts::parse_args<HelpWordNotes, HelpWordStyle>(span);
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::HelpRequested);
    };

    "help_request_unknown_verb_stays_invalid"_test = [] {
        char const*                  argv[] = {"bogus", "--help"};
        std::span<char const* const> span{argv, 2};
        auto                         res = reopts::parse_args<Cmds, HelpWordStyle>(span);
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::InvalidSubcommand);
        expect(res.error().argv == "bogus");
    };

    "help_request_absent_payload_reports_missing_not_help"_test = [] {
        std::span<char const* const> empty_span{};
        auto empty = reopts::parse_args<HelpWordNotes, HelpWordStyle>(empty_span);
        expect(empty.has_value());
        expect(empty->words.empty());
        char const*                  argv[] = {"rm"};
        std::span<char const* const> span{argv, 1};
        auto                         bare = reopts::parse_args<Cmds, HelpWordStyle>(span);
        expect(!bare.has_value());
        expect(bare.error().code == reopts::ParseErrc::MissingRequiredParam);
    };

    "help_request_non_leading_binds"_test = [] {
        char const*                  argv[] = {"x", "--help"};
        std::span<char const* const> span{argv, 2};
        auto                         res = reopts::parse_args<HelpWordNotes, HelpWordStyle>(span);
        expect(res.has_value());
        expect(res->words == std::vector<std::string>{"x", "--help"});
    };

    "help_request_value_position_binds"_test = [] {
        char const*                  argv[] = {"output=--help"};
        std::span<char const* const> span{argv, 1};
        auto                         res = reopts::parse_args<HelpWordOut, HelpWordStyle>(span);
        expect(res.has_value());
        expect(res->output == "--help");
    };

    "help_request_after_delimiter_is_data"_test = [] {
        char const*                  argv[] = {"--", "--help"};
        std::span<char const* const> span{argv, 2};
        auto                         res = reopts::parse_args<HelpWordNotes, HelpWordStyle>(span);
        expect(res.has_value());
        expect(res->words == std::vector<std::string>{"--help"});
    };

    "help_request_opt_in_only"_test = [] {
        char const*                  argv[] = {"add", "--help"};
        std::span<char const* const> span{argv, 2};
        auto                         res = reopts::parse_args<Cmds>(span);
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::InvalidParam);
        char const*                  bare[] = {"--help"};
        std::span<char const* const> bspan{bare, 1};
        auto                         plain = reopts::parse_args<HelpWordOut>(bspan);
        expect(!plain.has_value());
        expect(plain.error().code == reopts::ParseErrc::InvalidParam);
    };

    "help_request_cmdline_parity"_test = [] {
        auto res = reopts::parse<Cmds, HelpWordStyle>(std::string_view{"prog add --help"});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::HelpRequested);
        expect(res.error().argv == "--help");
        auto quoted = reopts::parse<Cmds, HelpWordStyle>(std::string_view{"prog add \"--help\""});
        expect(!quoted.has_value());
        expect(quoted.error().code == reopts::ParseErrc::HelpRequested);
    };

    "help_request_wide"_test = [] {
        wchar_t const*                  wargv[] = {L"put", L"--help"};
        std::span<wchar_t const* const> span{wargv, 2};
        auto res = reopts::parse_args<std::variant<Put, Drop>, HelpWordStyle>(span);
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::HelpRequested);
    };

    "is_help_spelling_matches_declared_only"_test = [] {
        expect(reopts::is_help_spelling<HelpWordStyle>("--help"));
        expect(reopts::is_help_spelling<HelpWordStyle>("-h"));
        expect(!reopts::is_help_spelling<HelpWordStyle>("help"));
        expect(!reopts::is_help_spelling<HelpWordStyle>(""));
        expect(!reopts::is_help_spelling<HelpWordStyle>("--hel"));
    };
}
