#pragma once

//   SPDX-FileCopyrightText: 2026 Carlos Nihelton <cn@olivec.dev>
//   SPDX-License-Identifier: Apache-2.0
//

// Chrono support: `[[=Format{"..."}]]` members of
// `std::chrono::from_stream`-parseable types (durations, time points like
// `sys_days`, calendrical types). Include this header when a CLI struct has
// date/time members; <reopts/parser.hpp> alone leaves them unparseable
// (its error hints back here). Pulls <chrono> + <spanstream> (~0.7s of
// compile time in a full TU), so it stays out of the default include path;
// the <reopts/reopts.hpp> facade includes it.

#include "reopts/parser.hpp"

#include <chrono>
#include <spanstream>

namespace reopts {
    namespace detail {
        template <typename T>
        concept is_chrono_parseable = requires(std::ispanstream& is, char const* fmt, T& value) {
            { std::chrono::from_stream(is, fmt, value) } -> std::same_as<std::istream&>;
        };

        // Format string carried by a `[[=Format{...}]]` annotation, as
        // immortal storage. Must live in template-parameter context (like
        // `cli_name_of`): reflection queries on function parameters are not
        // constant expressions, and annotation infos must be read via
        // `extract` — splicing them is rejected.
        template <std::meta::info Member>
        consteval std::string_view format_of() {
            constexpr auto found =
                std::define_static_array(std::meta::annotations_of_with_type(Member, ^^Format));
            if constexpr (found.size() == 0) {
                return {};
            } else {
                constexpr std::size_t n =
                    std::string_view{std::meta::extract<Format>(found[0]).fmt}.size();
                return std::string_view{
                    std::define_static_string(
                        std::string{std::meta::extract<Format>(found[0]).fmt}
                    ),
                    n
                };
            }
        }

        // Opt-ins for `is_chrono_v` (false by default in parser.hpp):
        // exactly the types this toolchain's `from_stream` accepts, so the
        // gate matches the concept above. A future/unsupported type stays
        // false and fails loudly in `parse_value` instead of silently
        // falling back to scalar parsing.
        template <typename Rep, typename Period>
        constexpr bool is_chrono_v<std::chrono::duration<Rep, Period>> = true;
        template <typename Clock, typename Duration>
        constexpr bool is_chrono_v<std::chrono::time_point<Clock, Duration>> = true;
        template <>
        constexpr bool is_chrono_v<std::chrono::day> = true;
        template <>
        constexpr bool is_chrono_v<std::chrono::month> = true;
        template <>
        constexpr bool is_chrono_v<std::chrono::year> = true;
        template <>
        constexpr bool is_chrono_v<std::chrono::weekday> = true;
        template <>
        constexpr bool is_chrono_v<std::chrono::month_day> = true;
        template <>
        constexpr bool is_chrono_v<std::chrono::year_month> = true;
        template <>
        constexpr bool is_chrono_v<std::chrono::year_month_day> = true;
    } // namespace detail

    template <detail::is_chrono_parseable T, typename Char>
    constexpr std::expected<T, ParseErrc> parse_value(
        std::basic_string_view<Char> str, std::basic_string_view<Char> fmt
    ) {
        // `from_stream` takes a null-terminated format and happily stops
        // early, so: terminate a stack copy of the format and require full
        // consumption afterwards (trailing junk is an error, like `42abc`).
        if constexpr (std::is_same_v<Char, char>) {
            char fbuf[64] = {};
            if (fmt.size() >= sizeof(fbuf)) {
                return std::unexpected(ParseErrc::InvalidFormat);
            }
            for (std::size_t i = 0; i < fmt.size(); ++i) {
                fbuf[i] = fmt[i];
            }
            T                value{};
            std::ispanstream is(str);
            std::chrono::from_stream(is, fbuf, value);
            if (is.fail()) {
                return std::unexpected(ParseErrc::InvalidFormat);
            }
            is >> std::ws;
            if (is.peek() != std::char_traits<char>::eof()) {
                return std::unexpected(ParseErrc::InvalidFormat);
            }
            return value;
        } else {
            // Wide chrono: ASCII-only stack transcode of both value and format.
            char        sbuf[128] = {};
            char        fbuf[64]  = {};
            std::size_t sn = 0, fn = 0;
            if (!detail::narrow_copy(str, sbuf, sn) || !detail::narrow_copy(fmt, fbuf, fn)) {
                return std::unexpected(ParseErrc::InvalidFormat);
            }
            T                value{};
            std::ispanstream is(std::string_view{sbuf, sn});
            std::chrono::from_stream(is, fbuf, value);
            if (is.fail()) {
                return std::unexpected(ParseErrc::InvalidFormat);
            }
            is >> std::ws;
            if (is.peek() != std::char_traits<char>::eof()) {
                return std::unexpected(ParseErrc::InvalidFormat);
            }
            return value;
        }
    }

    namespace detail {
        // Chrono member with `[[=Format{"..."}]]`: the format is read
        // constevally from the annotation (no spec/signature change needed
        // — `Member` is a template parameter here); values parse via the
        // two-arg `parse_value` above.
        template <typename Struct, std::meta::info Member, typename Char>
        ParseErrc assign_chrono(
            void* aggregate, std::basic_string_view<Char> value, bool /*negated*/
        ) {
            using T                          = typename[:type_of(Member):];
            constexpr std::string_view fmtv = format_of<Member>();
            if constexpr (std::is_same_v<Char, char>) {
                auto result = parse_value<T, char>(value, fmtv);
                if (!result) {
                    return result.error();
                }
                static_cast<Struct*>(aggregate)->[:Member:] = std::move(result.value());
                return ParseErrc{};
            } else {
                // Widen the ASCII format onto the stack; the two-arg wide
                // path transcodes back to narrow itself. `fmtv` fits: the
                // annotation array holds at most 63 chars plus terminator.
                wchar_t wfmt[64] = {};
                for (std::size_t i = 0; i < fmtv.size(); ++i) {
                    wfmt[i] = static_cast<wchar_t>(fmtv[i]);
                }
                auto result =
                    parse_value<T, wchar_t>(value, std::wstring_view{wfmt, fmtv.size()});
                if (!result) {
                    return result.error();
                }
                static_cast<Struct*>(aggregate)->[:Member:] = std::move(result.value());
                return ParseErrc{};
            }
        }
    } // namespace detail
} // namespace reopts
