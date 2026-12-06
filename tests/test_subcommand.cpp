#include <boost/ut.hpp>
#include <optional>
#include <reopts/annotations.hpp>
#include <reopts/help.hpp>
#include <reopts/parser.hpp>
#include <span>
#include <string>
#include <string_view>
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
}
