// TU 1 of the L6 two-TU ODR proof: parses the shared schema.
#include "odr_args.hpp"

namespace reopts_odr {
    std::expected<reopts::Parsed<OdrArgs, char>, reopts::BasicParseError<char>>
    parse_in_a(std::span<char const* const> args) {
        return reopts::parse<OdrArgs>(args);
    }
} // namespace reopts_odr
