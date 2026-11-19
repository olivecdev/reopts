// TU 2 of the L6 two-TU ODR proof: parses the same shared schema,
// then drives both TUs and requires identical results.
#include "odr_args.hpp"

#include <boost/ut.hpp>

namespace reopts_odr {
    std::expected<reopts::Parsed<OdrArgs, char>, reopts::BasicParseError<char>>
    parse_in_b(std::span<char const* const> args) {
        return reopts::parse<OdrArgs>(args);
    }
} // namespace reopts_odr

int main() {
    using namespace boost::ut;

    "odr_two_tus_agree"_test = [] {
        char const* argv[] = {
            "odr",    "--count", "3",         "--name", "x",  "--tags", "1",
            "--tags", "2",       "--timeout", "250ms",  "--", "a",      "b",
        };
        constexpr std::size_t n = sizeof(argv) / sizeof(argv[0]);
        auto                  a = reopts_odr::parse_in_a({argv, n});
        auto                  b = reopts_odr::parse_in_b({argv, n});
        expect(a.has_value());
        expect(b.has_value());
        expect(a->value.count == b->value.count);
        expect(a->value.name == b->value.name);
        expect(a->value.tags == b->value.tags);
        expect(a->value.timeout == b->value.timeout);
        expect(a->value.rest.size() == b->value.rest.size());
        for (std::size_t i = 0; i < a->value.rest.size(); ++i) {
            expect(std::string_view{a->value.rest[i]} == std::string_view{b->value.rest[i]});
        }
        expect(a->value.count == 3);
        expect(a->value.name == "x");
        expect(a->value.timeout == std::chrono::milliseconds{250});
        expect(a->value.rest.size() == 2u);
    };
}
