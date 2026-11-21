#include <boost/ut.hpp>
#include <reopts/annotations.hpp>
#include <reopts/help.hpp>
#include <reopts/style.hpp>
#include <span>
#include <string>
#include <string_view>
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
}
