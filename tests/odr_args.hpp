// Shared schema for the L6 two-TU ODR proof: the same struct is parsed
// in test_odr_a.cpp and test_odr_b.cpp, linked into one executable.
// The members deliberately exercise the cross-TU-sensitive machinery:
// a chrono member (the `is_chrono_v` specializations), a vector (the
// `is_vector` partial specialization), and a trailing span (the
// consteval specs tables holding `std::meta::info` NTTPs).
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
} // namespace reopts_odr
