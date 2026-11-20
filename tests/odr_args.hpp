#pragma once

#include <chrono>
#include <expected>
#include <reopts/reopts.hpp>
#include <span>
#include <string>
#include <vector>

namespace reopts_odr {
    struct OdrArgs {
        int                          count = 0;
        std::string                  name;
        std::vector<int>             tags;
        std::chrono::milliseconds    timeout = std::chrono::milliseconds{0};
        std::span<char const* const> rest;
    };

    std::expected<reopts::Parsed<OdrArgs, char>, reopts::BasicParseError<char>>
    parse_in_a(std::span<char const* const> args);
    std::expected<reopts::Parsed<OdrArgs, char>, reopts::BasicParseError<char>>
    parse_in_b(std::span<char const* const> args);
}
