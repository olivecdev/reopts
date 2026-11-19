// Help-only TU (M7): includes just <reopts/help.hpp> — no
// <reopts/reopts.hpp>, no <reopts/chrono.hpp>. A struct with chrono
// members must still build and render (help never instantiates
// setters, so the parse_value wall is out of reach).
#include <boost/ut.hpp>
#include <chrono>
#include <reopts/help.hpp>
#include <string>

namespace {
    struct DateTool {
        std::chrono::sys_days date;
        std::chrono::seconds  timeout = std::chrono::seconds{0};
    };
} // namespace

int main() {
    using namespace boost::ut;

    "help_only_chrono_renders"_test = [] {
        std::string m = reopts::help_message<DateTool>("tool");
        expect(m.find("--date <value>") != std::string::npos);
        expect(m.find("--timeout <value>") != std::string::npos);
        expect(m.find("(required)") != std::string::npos);
    };
}
