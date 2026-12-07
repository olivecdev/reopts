#pragma once

//   SPDX-FileCopyrightText: 2026 Carlos Nihelton <cn@olivec.dev>
//   SPDX-License-Identifier: Apache-2.0
//

// Chrono support: durations parse unit suffixes; date/time types use
// `from_stream` with per-type defaults (explicit `[[=Format{...}]]`
// overrides). Include this header for chrono members; it keeps <chrono> and
// <spanstream> out of the default include path (ADR-006).

#include "reopts/parse_spec.hpp"

#include <chrono>
#include <cstdint>
#include <limits>
#include <locale>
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

        // `is_chrono_v` opt-ins, explicitly `inline` for the two-TU ODR test.
        // Routing is broad; `assign_chrono` rejects unparseable payloads
        // (ADR-006).
        template <typename Rep, typename Period>
        constexpr inline bool is_chrono_v<std::chrono::duration<Rep, Period>> = true;
        template <typename Clock, typename Duration>
        constexpr inline bool is_chrono_v<std::chrono::time_point<Clock, Duration>> = true;
        // Wrappers recurse to the plain chrono routing; without this header
        // the primary stays false and `parse_value` reports the include hint.
        template <typename T>
        constexpr inline bool is_chrono_v<std::optional<T>> = is_chrono_v<T>;
        template <typename T, typename Alloc>
        constexpr inline bool is_chrono_v<std::vector<T, Alloc>> = is_chrono_v<T>;
        template <>
        constexpr inline bool is_chrono_v<std::chrono::day> = true;
        template <>
        constexpr inline bool is_chrono_v<std::chrono::month> = true;
        template <>
        constexpr inline bool is_chrono_v<std::chrono::year> = true;
        template <>
        constexpr inline bool is_chrono_v<std::chrono::weekday> = true;
        template <>
        constexpr inline bool is_chrono_v<std::chrono::month_day> = true;
        template <>
        constexpr inline bool is_chrono_v<std::chrono::year_month> = true;
        template <>
        constexpr inline bool is_chrono_v<std::chrono::year_month_day> = true;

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

        struct u128 {
            std::uint64_t  hi                             = 0;
            std::uint64_t  lo                             = 0;
            constexpr bool operator==(u128 const&) const  = default;
            constexpr auto operator<=>(u128 const&) const = default;
        };

        constexpr u128 u128_add(u128 a, u128 b) {
            u128 r{};
            r.lo = a.lo + b.lo;
            r.hi = a.hi + b.hi + (r.lo < a.lo ? std::uint64_t{1} : std::uint64_t{0});
            return r;
        }

        constexpr u128 u128_sub_ge(u128 a, u128 b) {
            u128 r{};
            r.lo = a.lo - b.lo;
            r.hi = a.hi - b.hi - (a.lo < b.lo ? std::uint64_t{1} : std::uint64_t{0});
            return r;
        }

        constexpr u128 u128_shl1(u128 v) { return u128{(v.hi << 1u) | (v.lo >> 63u), v.lo << 1u}; }

        constexpr u128 u128_shr1(u128 v) {
            return u128{v.hi >> 1u, (v.lo >> 1u) | ((v.hi & std::uint64_t{1}) << 63u)};
        }

        constexpr unsigned u128_clz64(std::uint64_t x) {
            unsigned n = 0u;
            if (x <= 0x00000000FFFFFFFFULL) {
                n  += 32u;
                x <<= 32u;
            }
            if (x <= 0x0000FFFFFFFFFFFFULL) {
                n  += 16u;
                x <<= 16u;
            }
            if (x <= 0x00FFFFFFFFFFFFFFULL) {
                n  += 8u;
                x <<= 8u;
            }
            if (x <= 0x0FFFFFFFFFFFFFFFULL) {
                n  += 4u;
                x <<= 4u;
            }
            if (x <= 0x3FFFFFFFFFFFFFFFULL) {
                n  += 2u;
                x <<= 2u;
            }
            if (x <= 0x7FFFFFFFFFFFFFFFULL) {
                n += 1u;
            }
            return n;
        }

        constexpr unsigned u128_bitlen(u128 v) {
            if (v.hi != std::uint64_t{0}) {
                return 128u - u128_clz64(v.hi);
            }
            if (v.lo != std::uint64_t{0}) {
                return 64u - u128_clz64(v.lo);
            }
            return 0u;
        }

        constexpr u128 u128_div_q(u128 n, u128 d) {
            if (d > n) {
                return u128{};
            }
            if (d.hi == std::uint64_t{0} && d.lo == std::uint64_t{1}) {
                return n;
            }
            unsigned shift   = u128_bitlen(n) - u128_bitlen(d);
            u128     aligned = d;
            for (unsigned i = 0u; i < shift; ++i) {
                aligned = u128_shl1(aligned);
            }
            u128 q{};
            u128 rem = n;
            for (unsigned i = 0u;; ++i) {
                q = u128_add(q, q);
                if (rem >= aligned) {
                    rem   = u128_sub_ge(rem, aligned);
                    q.lo |= std::uint64_t{1};
                }
                if (i == shift) {
                    break;
                }
                aligned = u128_shr1(aligned);
            }
            return q;
        }

        constexpr u128 u128_widen_mul(std::uint64_t x, std::uint64_t y) {
            std::uint64_t x0 = x & 0xFFFFFFFFULL;
            std::uint64_t x1 = x >> 32u;
            std::uint64_t y0 = y & 0xFFFFFFFFULL;
            std::uint64_t y1 = y >> 32u;
            std::uint64_t w0 = x0 * y0;
            std::uint64_t t  = x1 * y0 + (w0 >> 32u);
            std::uint64_t w1 = (t & 0xFFFFFFFFULL) + x0 * y1;
            return u128{
                x1 * y1 + (t >> 32u) + (w1 >> 32u),
                (w0 & 0xFFFFFFFFULL) | ((w1 & 0xFFFFFFFFULL) << 32u)
            };
        }

        constexpr u128 u128_mul_u64(u128 a, std::uint64_t m) {
            u128 p0 = u128_widen_mul(a.lo, m);
            u128 p1 = u128_widen_mul(a.hi, m);
            return u128_add(p0, u128{p1.lo, std::uint64_t{0}});
        }

        constexpr u128 u128_from_u64(std::uint64_t v) { return u128{std::uint64_t{0}, v}; }

        constexpr long double u128_to_ld(u128 v) {
            return static_cast<long double>(v.hi) * 0x1p64L + static_cast<long double>(v.lo);
        }

        template <typename R>
        constexpr u128 u128_from_rep_max() {
            if constexpr (sizeof(R) <= 8) {
                return u128_from_u64(static_cast<std::uint64_t>(std::numeric_limits<R>::max()));
            } else {
                R base                  = static_cast<R>(~std::uint64_t{0});
                base                   += R{1};
                R             m         = std::numeric_limits<R>::max();
                std::uint64_t limbs[2]  = {};
                for (unsigned i = 0u; i < 2u && m != R{0}; ++i) {
                    limbs[i]  = static_cast<std::uint64_t>(m % base);
                    m        /= base;
                }
                return u128{limbs[1], limbs[0]};
            }
        }

        template <typename R>
        constexpr R u128_to_rep(u128 v) {
            if constexpr (sizeof(R) <= 8) {
                return static_cast<R>(v.lo);
            } else {
                R r  = static_cast<R>(v.hi);
                r   *= static_cast<R>(~std::uint64_t{0}) + R{1};
                r   += static_cast<R>(v.lo);
                return r;
            }
        }

        // Suffix-syntax number as an exact integer rational:
        // `[+-]?digits[.digits][unit]`. Strict (like `from_chars` + full
        // consumption): at least one integer digit, a `.` needs following
        // digits, the unit (when present) is ASCII letters only and must
        // match the table. A bare number carries no unit (`bare` set — the
        // caller counts it in the target period). At most 19 fraction
        // digits are significant; extras are consumed but dropped
        // (consistent with toward-zero truncation). The magnitude is
        // `int_part * 10^k + frac` with `int_part <= ULL_MAX` and `k <=
        // 19`, so `<= ~1.9e38 < 2^128` — it cannot overflow.
        struct suffix_number {
            u128      num; // magnitude numerator
            u128      den; // magnitude denominator (10^k, k <= 19)
            bool      neg;
            long long unit_num;
            long long unit_den;
            bool      bare;
        };

        // Checked widening multiply for the tick computation: an
        // intermediate overflow means the unit-scaled input is
        // astronomically out of range, so bail to `InvalidFormat` (no UB,
        // no silent wrap). This can only trigger past ~39 significant
        // digits combined with extreme unit/period ratios — unreachable
        // from sane CLI input.
        constexpr bool mul_u128_checked(u128 a, u128 b, u128& out) {
            u128 p0 = u128_widen_mul(a.lo, b.lo);
            u128 p1 = u128_widen_mul(a.lo, b.hi);
            u128 p2 = u128_widen_mul(a.hi, b.lo);
            u128 p3 = u128_widen_mul(a.hi, b.hi);
            if ((p1.hi | p2.hi | p3.hi | p3.lo) != std::uint64_t{0}) {
                return false;
            }
            u128 s1  = u128{p1.lo, std::uint64_t{0}};
            u128 mid = u128_add(s1, u128{p2.lo, std::uint64_t{0}});
            if (mid < s1) {
                return false;
            }
            u128 r = u128_add(p0, mid);
            if (r < p0) {
                return false;
            }
            out = r;
            return true;
        }

        constexpr std::expected<suffix_number, ParseErrc>
        parse_suffix_number(std::string_view str) {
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
                if (int_part > (std::numeric_limits<unsigned long long>::max() - digit) / 10) {
                    return std::unexpected(ParseErrc::InvalidFormat);
                }
                int_part = int_part * 10 + digit;
                ++i;
                ++int_digits;
            }
            unsigned long long frac = 0;
            unsigned           kept = 0; // significant fraction digits (<= 19)
            if (i < str.size() && str[i] == '.') {
                ++i;
                std::size_t frac_digits = 0;
                while (i < str.size() && str[i] >= '0' && str[i] <= '9') {
                    if (kept < 19) {
                        frac = frac * 10 + static_cast<unsigned>(str[i] - '0');
                        ++kept;
                    }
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
            while (i < str.size() &&
                   ((str[i] >= 'a' && str[i] <= 'z') || (str[i] >= 'A' && str[i] <= 'Z'))) {
                ++i;
            }
            if (i != str.size()) {
                return std::unexpected(ParseErrc::InvalidFormat);
            }
            // Magnitude as int_part * 10^kept + frac over 10^kept. Cannot
            // overflow: int_part <= ULL_MAX and kept <= 19 give a numerator
            // <= ~1.9e38 < 2^128.
            u128 num = u128_from_u64(int_part);
            u128 den = u128_from_u64(std::uint64_t{1});
            for (unsigned j = 0; j < kept; ++j) {
                num = u128_mul_u64(num, 10u);
                den = u128_mul_u64(den, 10u);
            }
            num = u128_add(num, u128_from_u64(frac));
            if (str.substr(unit_begin).empty()) {
                return suffix_number{num, den, neg, 1, 1, true};
            }
            unit_ratio unit = unit_in_seconds(str.substr(unit_begin));
            if (unit.den == 0) {
                return std::unexpected(ParseErrc::InvalidFormat);
            }
            return suffix_number{num, den, neg, unit.num, unit.den, false};
        }

        // Magnitude + sign fold for a (possibly negative) scaling factor:
        // an exotic negative period flips the overall sign, like a
        // leading `-` (two's complement magnitude — no UB for INTMAX_MIN).
        constexpr u128 fold_factor(long long v, bool& neg) {
            std::uint64_t u = static_cast<std::uint64_t>(v);
            if (v < 0) {
                neg = !neg;
                u   = ~u + 1ULL;
            }
            return u128_from_u64(u);
        }

        // Suffix syntax into the target duration as an exact integer
        // rational: ticks = value * unit / period, truncated toward zero
        // like every other `duration_cast`. The range check is an integer
        // comparison against `lowest()`/`max()`, so no float→integer
        // out-of-range conversion exists on any `long double` width
        // (unsigned reps reject negatives via `lowest() == 0`; a zero
        // magnitude with `-` is still zero). Only floating `Rep` uses the
        // `long double` path, documented as approximate.
        template <typename T>
        constexpr std::expected<T, ParseErrc> parse_suffix_duration(std::string_view str) {
            using Rep   = typename T::rep;
            auto parsed = parse_suffix_number(str);
            if (!parsed) {
                return std::unexpected(parsed.error());
            }
            // Period/unit factors are non-negative in practice; an exotic
            // negative period flips the overall sign via `fold_factor`.
            bool neg        = parsed->neg;
            u128 unit_num   = fold_factor(parsed->unit_num, neg);
            u128 unit_den   = fold_factor(parsed->unit_den, neg);
            u128 period_num = fold_factor(T::period::num, neg);
            u128 period_den = fold_factor(T::period::den, neg);
            u128 ticks_num  = parsed->num;
            u128 ticks_den  = parsed->den;
            if (!parsed->bare) {
                if (!mul_u128_checked(ticks_num, unit_num, ticks_num) ||
                    !mul_u128_checked(ticks_num, period_den, ticks_num) ||
                    !mul_u128_checked(ticks_den, unit_den, ticks_den) ||
                    !mul_u128_checked(ticks_den, period_num, ticks_den)) {
                    return std::unexpected(ParseErrc::InvalidFormat);
                }
            }
            if constexpr (std::is_floating_point_v<Rep>) {
                long double count = u128_to_ld(ticks_num) / u128_to_ld(ticks_den);
                if (neg) {
                    count = -count;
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
            } else {
                if (neg && ticks_num != u128{} && std::numeric_limits<Rep>::lowest() == 0) {
                    return std::unexpected(ParseErrc::InvalidFormat);
                }
                static_assert(
                    sizeof(Rep) <= 16, "reopts: duration Rep wider than 128 bits is not supported"
                );
                u128 q = u128_div_q(ticks_num, ticks_den);
                if (q == u128{}) {
                    return T{Rep{0}};
                }
                constexpr u128 rep_max = u128_from_rep_max<Rep>();
                if (neg) {
                    if (std::numeric_limits<Rep>::lowest() == 0) {
                        return std::unexpected(ParseErrc::InvalidFormat);
                    }
                    // Two's-complement bound (max + 1); fits: a signed Rep
                    // has max <= 2^127 - 1.
                    u128 bound = u128_add(rep_max, u128_from_u64(std::uint64_t{1}));
                    if (q > bound) {
                        return std::unexpected(ParseErrc::InvalidFormat);
                    }
                    return T{
                        std::numeric_limits<Rep>::lowest() + u128_to_rep<Rep>(u128_sub_ge(bound, q))
                    };
                }
                if (q > rep_max) {
                    return std::unexpected(ParseErrc::InvalidFormat);
                }
                return T{u128_to_rep<Rep>(q)};
            }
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
        consteval std::string_view
        default_chrono_format_for(std::type_identity<std::chrono::time_point<Clock, Duration>>) {
            if constexpr (std::is_same_v<Duration, std::chrono::days>) {
                return "%Y-%m-%d";
            } else if constexpr (std::is_same_v<Duration, std::chrono::hours>) {
                return "%Y-%m-%dT%H";
            } else if constexpr (std::is_same_v<Duration, std::chrono::minutes>) {
                return "%Y-%m-%dT%H:%M";
            } else if constexpr (
                std::is_same_v<Duration, std::chrono::seconds> ||
                std::is_same_v<Duration, std::chrono::milliseconds> ||
                std::is_same_v<Duration, std::chrono::microseconds> ||
                std::is_same_v<Duration, std::chrono::nanoseconds>
            ) {
                // Sub-second inputs need an explicit Format with fraction
                // handling; without one only whole seconds parse here.
                return "%Y-%m-%dT%H:%M:%S";
            } else {
                return {};
            }
        }

        consteval std::string_view
        default_chrono_format_for(std::type_identity<std::chrono::year_month_day>) {
            return "%Y-%m-%d";
        }

        consteval std::string_view
        default_chrono_format_for(std::type_identity<std::chrono::year_month>) {
            return "%Y-%m";
        }

        consteval std::string_view
        default_chrono_format_for(std::type_identity<std::chrono::month_day>) {
            return "%m-%d";
        }

        consteval std::string_view
        default_chrono_format_for(std::type_identity<std::chrono::year>) {
            return "%Y";
        }

        consteval std::string_view
        default_chrono_format_for(std::type_identity<std::chrono::month>) {
            return "%m";
        }

        consteval std::string_view default_chrono_format_for(std::type_identity<std::chrono::day>) {
            return "%d";
        }

        consteval std::string_view
        default_chrono_format_for(std::type_identity<std::chrono::weekday>) {
            return "%a";
        }

        template <typename T>
        consteval std::string_view default_chrono_format() {
            return default_chrono_format_for(std::type_identity<T>{});
        }

        // One member-shape layer; non-matching shapes unwrap to `void`.
        // constraints: GCC 16 P2996 hard-errors if an `if constexpr`
        // condition names `::value_type` on a non-wrapper, so keep the
        // `void` fallback. Remove when the direct naming compiles.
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

    /// Date/time grammar: parses with the member's effective format (an
    /// explicit `Format` wins, otherwise the per-type default below), then
    /// requires full consumption; trailing junk is `InvalidFormat`.
    /// Defaults: `sys_days`, `local_days`, any `time_point<days>`, and
    /// `year_month_day` use `%Y-%m-%d`; sub-day time points use
    /// `%Y-%m-%dT%H:%M:%S` (`minutes`/`hours` periods use `%H:%M`/`%H`);
    /// `year_month`, `month_day`, `year`, `month`, `day`, and `weekday` use
    /// `%Y-%m`, `%m-%d`, `%Y`, `%m`, `%d`, and `%a`. Sub-second inputs need
    /// an explicit `Format` with fraction handling; without one only whole
    /// seconds parse. Supported payloads are `system_clock`/`local_time`
    /// time points, durations, and the calendrical types above; other clocks
    /// are build errors naming the member, as are nested wrappers.
    /// Parsing uses the classic locale (English names, ASCII whitespace).
    /// Wide inputs transcode value and format through ASCII-only stack
    /// buffers; non-ASCII or overlong formats are `InvalidFormat`.
    template <detail::is_chrono_parseable T, typename Char>
    constexpr std::expected<T, ParseErrc>
    parse_value(std::basic_string_view<Char> str, std::basic_string_view<Char> fmt) {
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
            // Classic locale: weekday/month names and whitespace are
            // locale-independent (English names, C whitespace) no matter
            // what the application installed globally.
            is.imbue(std::locale::classic());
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
            // Classic locale, like the narrow path above.
            is.imbue(std::locale::classic());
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
    /// Duration grammar: `[+-]?digits[.digits][unit]` (at least one integer
    /// digit; a `.` needs following digits; full consumption required).
    /// Units are lowercase ASCII (`ns us ms s m min h d w`; `m` is
    /// minutes); a bare number counts in the target period and fractions
    /// truncate toward zero. Counts compute as exact integer ticks (no
    /// floating point): out-of-range counts and negatives into unsigned
    /// reps are `InvalidFormat` (`-0` is still zero); up to 19 fraction
    /// digits are significant, extras are consumed but dropped before
    /// truncation. Floating reps keep the approximate `long double` path.
    /// An empty value is `EmptyValue`; wide inputs use an ASCII-only stack
    /// transcode, and non-ASCII is `InvalidFormat`.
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
        // Unsupported-payload gate: is this payload actually parseable — a duration, or a
        // `from_stream`-supported type — through any wrapper nesting?
        // Decides between the "unsupported clock" diagnostic and the
        // nested-wrapper one: `optional<vector<steady>>` reports the
        // clock, `optional<vector<sys_seconds>>` reports the nesting.
        template <typename T>
        struct chrono_payload_ok :
            std::bool_constant<is_duration<T>::value || is_chrono_parseable<T>> {};

        template <typename T>
        struct chrono_payload_ok<std::optional<T>> : chrono_payload_ok<T> {};

        template <typename T, typename Alloc>
        struct chrono_payload_ok<std::vector<T, Alloc>> : chrono_payload_ok<T> {};

        template <typename T>
        constexpr bool chrono_payload_ok_v = chrono_payload_ok<T>::value;

        // Unsupported-payload message: names the member and the supported set.
        template <std::meta::info Member>
        consteval std::string unsupported_chrono_msg() {
            return std::string("reopts: member '") + target_tag<Member>() +
                   std::string(
                       "' has a chrono type this toolchain's from_stream cannot "
                       "parse (steady_clock, file_clock, and custom clocks are "
                       "unsupported; use system_clock/local_time time points, "
                       "durations, or day/month/year/weekday/month_day/"
                       "year_month/year_month_day)"
                   );
        }

        // One `from_stream` value with the member's effective format
        // (explicit `Format` wins, per-type default otherwise). The wide
        // path widens the ASCII format onto the stack first; the value
        // transcodes inside the two-arg `parse_value`.
        template <std::meta::info Member, typename U, typename Char>
        constexpr std::expected<U, ParseErrc>
        parse_member_chrono(std::basic_string_view<Char> value) {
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
                return parse_value<U, wchar_t>(value, std::wstring_view{wfmt, fmtv.size()});
            }
        }

        // Assign across plain, `optional` (empty clears with
        // `AllowEmpty`, errors otherwise), and `vector`
        // (appends) shapes. Durations take no Format; other chrono types use
        // the effective format. Nested wrappers fail loudly (ADR-006).
        template <typename Struct, std::meta::info Member, typename Char>
        std::optional<ParseErrc> assign_chrono(
            void* aggregate, std::basic_string_view<Char> value, bool /*negated*/
        ) {
            using T = typename[:type_of(Member):];
            if (value.empty()) {
                if constexpr (allows_empty(Member)) {
                    if constexpr (detail::is_optional<T>::value) {
                        static_cast<Struct*>(aggregate)->[:Member:] = std::nullopt;
                        return std::nullopt;
                    } else {
                        return ParseErrc::EmptyValue;
                    }
                } else {
                    return ParseErrc::EmptyValue;
                }
            }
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
                static_cast<Struct*>(aggregate)->[:Member:].push_back(std::move(result.value()));
                return std::nullopt;
            } else if constexpr (is_chrono_v<T> && !chrono_payload_ok_v<T>) {
                // The payload is a time point `from_stream` cannot
                // parse (steady/file/custom clock, through any wrapper
                // nesting). Fail here with the supported set — not in the
                // overload wall inside `parse_member_chrono`. Sits ahead
                // of the optional/vector arms so wrapper-of-unsupported
                // never reaches them.
                static_assert(!sizeof(T), unsupported_chrono_msg<Member>());
                return ParseErrc::InvalidFormat;
            } else if constexpr (
                detail::is_optional<T>::value && is_chrono_v<OptInner> &&
                !detail::is_optional<OptInner>::value && !detail::is_vector<OptInner>::value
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
                !detail::is_optional<VecElem>::value && !detail::is_vector<VecElem>::value
            ) {
                auto result = parse_member_chrono<Member, VecElem, Char>(value);
                if (!result) {
                    return result.error();
                }
                static_cast<Struct*>(aggregate)->[:Member:].push_back(std::move(result.value()));
                return std::nullopt;
            } else if constexpr (
                is_chrono_v<T> && !detail::is_optional<T>::value && !detail::is_vector<T>::value
            ) {
                // Plain supported chrono (the gate above already rejected
                // unparseable payloads; the nesting constraint keeps
                // nested wrappers out of this arm).
                auto result = parse_member_chrono<Member, T, Char>(value);
                if (!result) {
                    return result.error();
                }
                static_cast<Struct*>(aggregate)->[:Member:] = std::move(result.value());
                return std::nullopt;
            } else {
                static_assert(
                    !sizeof(T), "assign_chrono selected for a non-chrono member shape: nested "
                                "wrappers like optional<vector<...>> are not supported member "
                                "shapes for any type"
                );
                return ParseErrc::InvalidFormat;
            }
        }
    } // namespace detail
} // namespace reopts
