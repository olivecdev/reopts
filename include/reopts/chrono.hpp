#pragma once

//   SPDX-FileCopyrightText: 2026 Carlos Nihelton <cn@olivec.dev>
//   SPDX-License-Identifier: Apache-2.0
//

// Chrono support: date/time members of `std::chrono::from_stream`-parseable
// types (time points like `sys_days`, calendrical) parse with per-type
// default formats (explicit `[[=Format{...}]]` overrides); durations parse
// unit-suffix syntax (`500ms`, `2s`, `1min`) and take no Format. Include
// this header when a CLI struct has date/time/duration members;
// <reopts/parser.hpp> alone leaves them unparseable (its error hints back
// here). Pulls <chrono> + <spanstream> (~0.7s of compile time in a full
// TU), so it stays out of the default include path; the
// <reopts/reopts.hpp> facade includes it.

#include "reopts/parser.hpp"

#include <chrono>
#include <limits>
#include <optional>
#include <spanstream>
#include <vector>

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
        // Chrono works through the member wrappers: `optional`/`vector`
        // of a chrono type routes to `assign_chrono` like the plain type
        // (durations parse suffix syntax, the rest `from_stream`). Without
        // this header the primary stays false and members fail loudly in
        // `parse_value` with the include hint, as before.
        template <typename T>
        constexpr bool is_chrono_v<std::optional<T>> = is_chrono_v<T>;
        template <typename T, typename Alloc>
        constexpr bool is_chrono_v<std::vector<T, Alloc>> = is_chrono_v<T>;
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

        template <typename T>
        struct is_duration : std::false_type {};

        template <typename Rep, typename Period>
        struct is_duration<std::chrono::duration<Rep, Period>> : std::true_type {};

        // Seconds per unit as an exact integer ratio. Lowercase ASCII
        // only (`m` = minutes — durations have no months); anything else,
        // including uppercase, is rejected by the caller.
        struct unit_ratio {
            long long num;
            long long den;
        };

        constexpr unit_ratio unit_in_seconds(std::string_view unit) {
            if (unit == "ns") {
                return {1, 1000000000LL};
            }
            if (unit == "us") {
                return {1, 1000000LL};
            }
            if (unit == "ms") {
                return {1, 1000LL};
            }
            if (unit == "s") {
                return {1, 1};
            }
            if (unit == "m" || unit == "min") {
                return {60, 1};
            }
            if (unit == "h") {
                return {3600, 1};
            }
            if (unit == "d") {
                return {86400, 1};
            }
            if (unit == "w") {
                return {604800, 1};
            }
            return {0, 0};
        }

        // Suffix-syntax number: `[+-]?digits[.digits][unit]`. Strict (like
        // `from_chars` + full consumption): at least one integer digit, a
        // `.` needs following digits, the unit (when present) is ASCII
        // letters only and must match the table. A bare number carries no
        // unit (`bare` set — the caller counts it in the target period).
        struct suffix_number {
            long double value;
            long long   unit_num;
            long long   unit_den;
            bool        bare;
        };

        constexpr std::expected<suffix_number, ParseErrc> parse_suffix_number(
            std::string_view str
        ) {
            std::size_t i   = 0;
            bool        neg = false;
            if (i < str.size() && (str[i] == '+' || str[i] == '-')) {
                neg = (str[i] == '-');
                ++i;
            }
            unsigned long long int_part   = 0;
            std::size_t        int_digits = 0;
            while (i < str.size() && str[i] >= '0' && str[i] <= '9') {
                unsigned digit = static_cast<unsigned>(str[i] - '0');
                if (int_part >
                    (std::numeric_limits<unsigned long long>::max() - digit) / 10) {
                    return std::unexpected(ParseErrc::InvalidFormat);
                }
                int_part = int_part * 10 + digit;
                ++i;
                ++int_digits;
            }
            long double frac  = 0.0L;
            long double scale = 1.0L;
            if (i < str.size() && str[i] == '.') {
                ++i;
                std::size_t frac_digits = 0;
                while (i < str.size() && str[i] >= '0' && str[i] <= '9') {
                    frac = frac * 10.0L + static_cast<long double>(str[i] - '0');
                    scale *= 10.0L;
                    ++i;
                    ++frac_digits;
                }
                if (frac_digits == 0) {
                    return std::unexpected(ParseErrc::InvalidFormat);
                }
            }
            if (int_digits == 0) {
                return std::unexpected(ParseErrc::InvalidFormat);
            }
            std::size_t unit_begin = i;
            while (i < str.size() && ((str[i] >= 'a' && str[i] <= 'z') ||
                                      (str[i] >= 'A' && str[i] <= 'Z'))) {
                ++i;
            }
            if (i != str.size()) {
                return std::unexpected(ParseErrc::InvalidFormat);
            }
            long double value = static_cast<long double>(int_part) + frac / scale;
            if (str.substr(unit_begin).empty()) {
                return suffix_number{neg ? -value : value, 1, 1, true};
            }
            unit_ratio unit = unit_in_seconds(str.substr(unit_begin));
            if (unit.den == 0) {
                return std::unexpected(ParseErrc::InvalidFormat);
            }
            return suffix_number{neg ? -value : value, unit.num, unit.den, false};
        }

        // Suffix syntax into the target duration. The unit conversion is a
        // single integer-ratio division (`500ms` is exact — no decimal
        // round-trip through seconds); the range guard precedes the cast
        // (a float `duration_cast` from out-of-range is UB — unsigned reps
        // reject negatives via `lowest() == 0`), then truncation toward
        // zero like every other `duration_cast`.
        template <typename T>
        constexpr std::expected<T, ParseErrc> parse_suffix_duration(std::string_view str) {
            using Rep = typename T::rep;
            auto parsed = parse_suffix_number(str);
            if (!parsed) {
                return std::unexpected(parsed.error());
            }
            long double count;
            if (parsed->bare) {
                count = parsed->value;
            } else {
                long double num = (parsed->value * static_cast<long double>(parsed->unit_num)) *
                                  static_cast<long double>(T::period::den);
                long double den = static_cast<long double>(parsed->unit_den) *
                                  static_cast<long double>(T::period::num);
                count = num / den;
            }
            constexpr long double lo =
                static_cast<long double>(std::numeric_limits<Rep>::lowest());
            constexpr long double hi =
                static_cast<long double>(std::numeric_limits<Rep>::max());
            if (!(count >= lo && count <= hi)) {
                return std::unexpected(ParseErrc::InvalidFormat);
            }
            return std::chrono::duration_cast<T>(
                std::chrono::duration<long double, typename T::period>(count)
            );
        }

        // Default `from_stream` formats per chrono type; an explicit
        // `Format` annotation wins. Durations have none (they parse
        // suffix syntax instead); unknown granularities stay empty and
        // fail at runtime like before. Literals have static storage, so
        // the views need no immortal machinery.
        template <typename T>
        consteval std::string_view default_chrono_format_for(std::type_identity<T>) {
            return {};
        }

        template <typename Clock, typename Duration>
        consteval std::string_view default_chrono_format_for(
            std::type_identity<std::chrono::time_point<Clock, Duration>>
        ) {
            if constexpr (std::is_same_v<Duration, std::chrono::days>) {
                return "%Y-%m-%d";
            } else if constexpr (std::is_same_v<Duration, std::chrono::hours>) {
                return "%Y-%m-%dT%H";
            } else if constexpr (std::is_same_v<Duration, std::chrono::minutes>) {
                return "%Y-%m-%dT%H:%M";
            } else if constexpr (std::is_same_v<Duration, std::chrono::seconds> ||
                                  std::is_same_v<Duration, std::chrono::milliseconds> ||
                                  std::is_same_v<Duration, std::chrono::microseconds> ||
                                  std::is_same_v<Duration, std::chrono::nanoseconds>) {
                // Sub-second inputs need an explicit Format with fraction
                // handling; without one only whole seconds parse here.
                return "%Y-%m-%dT%H:%M:%S";
            } else {
                return {};
            }
        }

        consteval std::string_view default_chrono_format_for(
            std::type_identity<std::chrono::year_month_day>
        ) {
            return "%Y-%m-%d";
        }

        consteval std::string_view default_chrono_format_for(
            std::type_identity<std::chrono::year_month>
        ) {
            return "%Y-%m";
        }

        consteval std::string_view default_chrono_format_for(
            std::type_identity<std::chrono::month_day>
        ) {
            return "%m-%d";
        }

        consteval std::string_view default_chrono_format_for(
            std::type_identity<std::chrono::year>
        ) {
            return "%Y";
        }

        consteval std::string_view default_chrono_format_for(
            std::type_identity<std::chrono::month>
        ) {
            return "%m";
        }

        consteval std::string_view default_chrono_format_for(
            std::type_identity<std::chrono::day>
        ) {
            return "%d";
        }

        consteval std::string_view default_chrono_format_for(
            std::type_identity<std::chrono::weekday>
        ) {
            return "%a";
        }

        template <typename T>
        consteval std::string_view default_chrono_format() {
            return default_chrono_format_for(std::type_identity<T>{});
        }

        // One member-shape layer, safely: non-matching shapes unwrap to
        // `void` (never a hard error in `if constexpr` conditions, unlike
        // naming `::value_type` on a non-wrapper).
        template <typename T>
        struct unwrap_optional {
            using type = void;
        };

        template <typename T>
        struct unwrap_optional<std::optional<T>> {
            using type = T;
        };

        template <typename T>
        struct unwrap_vector {
            using type = void;
        };

        template <typename T, typename Alloc>
        struct unwrap_vector<std::vector<T, Alloc>> {
            using type = T;
        };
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

    // Unit-suffix durations (`500ms`, `2s`, `1min`, bare numbers in the
    // target period): the duration grammar, no Format needed. More
    // constrained than the generic 1-arg `parse_value`, so overload
    // resolution prefers it for durations; everything else is untouched.
    template <typename T, typename Char>
        requires(detail::is_duration<T>::value)
    constexpr std::expected<T, ParseErrc> parse_value(std::basic_string_view<Char> str) {
        if (str.empty()) {
            return std::unexpected(ParseErrc::EmptyValue);
        }
        if constexpr (std::is_same_v<Char, char>) {
            return detail::parse_suffix_duration<T>(str);
        } else {
            // Wide durations: ASCII-only stack transcode (units and
            // digits are ASCII by construction), then the narrow path.
            char        buf[64] = {};
            std::size_t n       = 0;
            if (!detail::narrow_copy(str, buf, n)) {
                return std::unexpected(ParseErrc::InvalidFormat);
            }
            return detail::parse_suffix_duration<T>(std::string_view{buf, n});
        }
    }

    // Narrow convenience for durations: keeps `parse_value<ms>("500ms")`
    // working with literals. (It cannot route through parser.hpp's
    // convenience overload: its inner call is defined before this header,
    // so the constrained overload above would be invisible there.)
    template <typename T>
        requires(detail::is_duration<T>::value)
    constexpr std::expected<T, ParseErrc> parse_value(std::string_view str) {
        return parse_value<T, char>(str);
    }

    namespace detail {
        // One `from_stream` value with the member's effective format
        // (explicit `Format` wins, per-type default otherwise). The wide
        // path widens the ASCII format onto the stack first; the value
        // transcodes inside the two-arg `parse_value`.
        template <std::meta::info Member, typename U, typename Char>
        constexpr std::expected<U, ParseErrc> parse_member_chrono(
            std::basic_string_view<Char> value
        ) {
            constexpr std::string_view explicit_fmt = format_of<Member>();
            constexpr std::string_view fmtv =
                explicit_fmt.empty() ? default_chrono_format<U>() : explicit_fmt;
            if constexpr (std::is_same_v<Char, char>) {
                return parse_value<U, char>(value, fmtv);
            } else {
                wchar_t wfmt[64] = {};
                for (std::size_t i = 0; i < fmtv.size(); ++i) {
                    wfmt[i] = static_cast<wchar_t>(fmtv[i]);
                }
                return parse_value<U, wchar_t>(
                    value, std::wstring_view{wfmt, fmtv.size()}
                );
            }
        }

        // Chrono member assignment across the three supported shapes —
        // plain, `optional` (empty clears), `vector` (appends) — for both
        // grammars: durations parse suffix syntax and take no Format (an
        // explicit one fails the build — it would be silently dead), the
        // rest reads `from_stream` with the effective format. Nested
        // wrappers (`optional<vector<...>>`) were never supported member
        // shapes for any type and fail loudly here too.
        template <typename Struct, std::meta::info Member, typename Char>
        std::optional<ParseErrc> assign_chrono(
            void* aggregate, std::basic_string_view<Char> value, bool /*negated*/
        ) {
            using T        = typename[:type_of(Member):];
            using OptInner = typename detail::unwrap_optional<T>::type;
            using VecElem  = typename detail::unwrap_vector<T>::type;
            if constexpr (detail::is_duration<T>::value) {
                static_assert(
                    format_of<Member>().empty(),
                    "Duration members parse unit-suffix syntax (500ms, 2s, 1min) "
                    "and take no Format; Format is for from_stream types "
                    "(dates, times, calendrical)"
                );
                auto result = parse_value<T, Char>(value);
                if (!result) {
                    return result.error();
                }
                static_cast<Struct*>(aggregate)->[:Member:] = std::move(result.value());
                return std::nullopt;
            } else if constexpr (
                detail::is_optional<T>::value && detail::is_duration<OptInner>::value
            ) {
                static_assert(
                    format_of<Member>().empty(),
                    "Duration members parse unit-suffix syntax (500ms, 2s, 1min) "
                    "and take no Format; Format is for from_stream types "
                    "(dates, times, calendrical)"
                );
                if (value.empty()) {
                    static_cast<Struct*>(aggregate)->[:Member:] = std::nullopt;
                    return std::nullopt;
                }
                auto result = parse_value<OptInner, Char>(value);
                if (!result) {
                    return result.error();
                }
                static_cast<Struct*>(aggregate)->[:Member:] = std::move(result.value());
                return std::nullopt;
            } else if constexpr (
                detail::is_vector<T>::value && detail::is_duration<VecElem>::value
            ) {
                static_assert(
                    format_of<Member>().empty(),
                    "Duration members parse unit-suffix syntax (500ms, 2s, 1min) "
                    "and take no Format; Format is for from_stream types "
                    "(dates, times, calendrical)"
                );
                auto result = parse_value<VecElem, Char>(value);
                if (!result) {
                    return result.error();
                }
                static_cast<Struct*>(aggregate)->[:Member:].push_back(
                    std::move(result.value())
                );
                return std::nullopt;
            } else if constexpr (
                detail::is_optional<T>::value && is_chrono_v<OptInner> &&
                !detail::is_optional<OptInner>::value &&
                !detail::is_vector<OptInner>::value
            ) {
                if (value.empty()) {
                    static_cast<Struct*>(aggregate)->[:Member:] = std::nullopt;
                    return std::nullopt;
                }
                auto result = parse_member_chrono<Member, OptInner, Char>(value);
                if (!result) {
                    return result.error();
                }
                static_cast<Struct*>(aggregate)->[:Member:] = std::move(result.value());
                return std::nullopt;
            } else if constexpr (
                detail::is_vector<T>::value && is_chrono_v<VecElem> &&
                !detail::is_optional<VecElem>::value &&
                !detail::is_vector<VecElem>::value
            ) {
                auto result = parse_member_chrono<Member, VecElem, Char>(value);
                if (!result) {
                    return result.error();
                }
                static_cast<Struct*>(aggregate)->[:Member:].push_back(
                    std::move(result.value())
                );
                return std::nullopt;
            } else if constexpr (is_chrono_v<T>) {
                auto result = parse_member_chrono<Member, T, Char>(value);
                if (!result) {
                    return result.error();
                }
                static_cast<Struct*>(aggregate)->[:Member:] = std::move(result.value());
                return std::nullopt;
            } else {
                static_assert(
                    !sizeof(T),
                    "assign_chrono selected for a non-chrono member shape: nested "
                    "wrappers like optional<vector<...>> are not supported member "
                    "shapes for any type"
                );
                return ParseErrc::InvalidFormat;
            }
        }
    } // namespace detail
} // namespace reopts
