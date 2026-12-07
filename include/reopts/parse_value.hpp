#pragma once

//   SPDX-FileCopyrightText: 2026 Carlos Nihelton <cn@olivec.dev>
//   SPDX-License-Identifier: Apache-2.0
//

#include "reopts/annotations.hpp"
#include "reopts/detail/reflection.hpp"
#include "reopts/parse_error.hpp"
#include "reopts/style.hpp"

#include <charconv>
#include <concepts>
#include <cstdint>
#include <expected>
#include <meta>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace reopts {
    namespace detail {
        template <typename T>
        struct is_vector : std::false_type {};

        // Any allocator: `std::pmr::vector<T>` and custom
        // allocators route, repeat, and require exactly like
        // `std::vector<T>`. Chrono's `unwrap_vector`/`is_chrono_v`
        // already match `<T, Alloc>`, so chrono pmr vectors follow.
        template <typename T, typename Alloc>
        struct is_vector<std::vector<T, Alloc>> : std::true_type {};

        /// Trailing capture: exactly `std::span<Char const* const>`; fixed
        /// extents fail the span-shape assert.
        // constraints: GCC 16 P2996 cannot use a `requires`/`::value_type`
        // formulation for this reflection query, so match by partial
        // specialization. Remove when the simpler formulation compiles.
        template <typename T, typename Char>
        struct is_trailing_span : std::false_type {};

        template <typename Char>
        struct is_trailing_span<std::span<Char const* const>, Char> : std::true_type {};

        /// Any span shape; `make_spec` decides whether it is usable for the
        /// parse width.
        template <typename T>
        struct is_span_like : std::false_type {};

        template <typename T, std::size_t Extent>
        struct is_span_like<std::span<T, Extent>> : std::true_type {};

        /// Borrowed-view members cannot survive `parse_cmdline` dequoting.
        template <typename T, typename Char>
        struct is_borrowed_view : std::false_type {};

        template <typename Char>
        struct is_borrowed_view<std::basic_string_view<Char>, Char> : std::true_type {};

        template <typename T, typename Char>
        struct is_borrowed_view<std::optional<T>, Char> : is_borrowed_view<T, Char> {};

        template <typename T, typename Alloc, typename Char>
        struct is_borrowed_view<std::vector<T, Alloc>, Char> : is_borrowed_view<T, Char> {};

        // Span-shape message: names the span-shaped member and states the exact
        // rule (dynamic extent, matching width) it violates.
        template <std::meta::info Member>
        consteval std::string span_shape_msg() {
            return std::string("reopts: member '") + target_tag<Member>() +
                   std::string(
                       "' cannot capture the `--` remainder: use exactly "
                       "`std::span<char const* const>` (dynamic extent) for "
                       "char parsing or `std::span<wchar_t const* const>` for "
                       "wchar_t parsing"
                   );
        }

        /// Trailing-args capture: does the member borrow the contiguous `--`
        /// remainder, i.e. is it exactly `std::span<Char const* const>`?
        /// Takes the member's reflection info; detection itself is pure
        /// partial-matching on the resolved type (see `is_trailing_span`).
        template <std::meta::info Member, typename Char>
        consteval bool member_is_trailing_span() {
            return is_trailing_span<typename[:type_of(Member):], Char>::value;
        }

        // Parse routes by the instantiated width; help accepts either width.
        template <std::meta::info Member, typename Char, bool ForHelp>
        consteval bool span_member_for() {
            if constexpr (ForHelp) {
                return member_is_trailing_span<Member, char>() ||
                       member_is_trailing_span<Member, wchar_t>();
            } else {
                return member_is_trailing_span<Member, Char>();
            }
        }

        consteval bool is_remainder_annotation(std::meta::info member) {
            return std::meta::annotations_of_with_type(member, ^^RemainderTag).size() > 0;
        }

        template <std::meta::info Member, typename Char>
        consteval bool member_is_remainder_span() {
            return is_remainder_annotation(Member) &&
                   is_trailing_span<typename[:type_of(Member):], Char>::value;
        }

        template <std::meta::info Member, typename Char, bool ForHelp>
        consteval bool remainder_member_for() {
            if constexpr (ForHelp) {
                return member_is_remainder_span<Member, char>() ||
                       member_is_remainder_span<Member, wchar_t>();
            } else {
                return member_is_remainder_span<Member, Char>();
            }
        }

        template <std::meta::info Member, typename Char>
        consteval bool member_is_plain_span() {
            return member_is_trailing_span<Member, Char>() && !is_remainder_annotation(Member);
        }

        template <std::meta::info Member>
        consteval std::string remainder_shape_msg() {
            return std::string("reopts: member '") + target_tag<Member>() +
                   std::string(
                       "' cannot capture the remainder: annotate exactly one member with "
                       "`[[=reopts::Remainder]]` of type `std::span<char const* const>` "
                       "(dynamic extent) for char parsing or "
                       "`std::span<wchar_t const* const>` for wchar_t parsing"
                   );
        }

        /// Presence-only flag detection: plain `bool` or `std::optional<bool>`.
        /// Other types (including `std::vector<bool>`) are value params.
        template <typename T>
        struct is_bool_flag : std::is_same<T, bool> {};

        template <typename T>
        struct is_bool_flag<std::optional<T>> : std::is_same<T, bool> {};

        template <typename T>
        concept parseable_from_chars = requires(std::string_view str, T& value) {
            {
                std::from_chars(str.data(), str.data() + str.size(), value)
            } -> std::same_as<std::from_chars_result>;
        };

        // Chrono opt-in from <reopts/chrono.hpp>; false here keeps <chrono>
        // and <spanstream> out. Read by `select_setter` (ADR-006).
        template <typename T>
        constexpr inline bool is_chrono_v = false;

        // Defined in <reopts/chrono.hpp>; declared here so `select_setter`
        // can name it without the include. The chrono member's format is
        // read constevally from its annotation (no signature change).
        template <typename Struct, std::meta::info Member, typename Char>
        std::optional<ParseErrc>
        assign_chrono(void* aggregate, std::basic_string_view<Char> value, bool negated);

        /// Copy ASCII-only wide text into a narrow stack buffer (no heap).
        /// Returns false when any char is non-ASCII or the buffer is too small.
        template <typename Char, std::size_t N>
        static constexpr bool
        narrow_copy(std::basic_string_view<Char> src, char (&dst)[N], std::size_t& out_len) {
            if (src.size() >= N) {
                return false;
            }
            for (std::size_t i = 0; i < src.size(); ++i) {
                // int32_t (not Char): covers 16/32-bit wchar_t with no
                // -Wtype-limits risk on unsigned platforms, and rejects
                // negatives (sign-extended UTF-8 bytes) on signed ones.
                std::int32_t v = src[i];
                if (v < 0 || v > 127) {
                    return false;
                }
                dst[i] = static_cast<char>(v);
            }
            out_len = src.size();
            return true;
        }
    } // namespace detail

    /// Customization point for user-defined scalar types (e.g. a ULID):
    /// specialize `reopts::value_parser<T, Char>` for your type and each
    /// character width you parse from. The library calls it from
    /// `parse_value` — ahead of every built-in rule, but after the empty
    /// check (so empty never reaches you: it is `EmptyValue` unless the
    /// member opts into `AllowEmpty`, which short-circuits before calling
    /// you)
    /// — which makes it work for plain, `optional`, and `vector` members
    /// alike. Failures surface as your returned `ParseErrc`
    /// (`InvalidFormat` for a bad ULID, usually). Specialize at namespace
    /// scope next to your type, before the first `parse<T>` use; narrow
    /// and wide are independent specializations. The parser extends no
    /// lifetime to a custom result, so a borrowing `T` must only return
    /// storage the caller already owns.
    template <typename T, typename Char>
    struct value_parser;

    /// True when `value_parser<T, Char>::parse(text)` has the accepted
    /// custom-parser signature: `static std::expected<T, ParseErrc>`.
    template <typename T, typename Char>
    concept has_custom_parser = requires(std::basic_string_view<Char> text) {
        { value_parser<T, Char>::parse(text) } -> std::same_as<std::expected<T, ParseErrc>>;
    };

    /// Generic value parser over `basic_string_view<C>`. Empty is always
    /// `EmptyValue` (strict by default; `AllowEmpty` is handled by the
    /// `assign_*` setters, which short-circuit before calling here); a custom parser
    /// runs before every built-in. The built-ins are: same-width
    /// `string_view` borrows the input view; owning string/path types copy
    /// it; lowercase bool literals (`true/false/1/0/yes/no/on/off/y/n`)
    /// parse exactly; arithmetic consumes the whole text (`from_chars`,
    /// with one leading `+` normalized away and non-ASCII wide text
    /// rejected through a stack buffer); enums match an enumerator name
    /// exactly (`InvalidChoice` on mismatch); `optional` recurses.
    /// `std::chrono` members are not parsed here: include
    /// `<reopts/chrono.hpp>`. Anything else fails loudly at the use site.
    template <typename T, typename Char>
    constexpr std::expected<T, ParseErrc> parse_value(std::basic_string_view<Char> str) {
        if (str.empty()) {
            return std::unexpected(ParseErrc::EmptyValue);
        }
        // User extension point first: a `value_parser<T, Char>`
        // specialization wins over every built-in rule below.
        if constexpr (has_custom_parser<T, Char>) {
            return value_parser<T, Char>::parse(str);
        } else if constexpr (std::is_same_v<T, std::basic_string_view<Char>>) {
            return str;
        } else if constexpr (std::is_constructible_v<T, std::basic_string_view<Char>>) {
            return T{str};
        } else if constexpr (std::is_same_v<T, bool>) {
            auto eq = [](std::basic_string_view<Char> a, char const* b) constexpr {
                return detail::names_equal_exact<Char>(b, a);
            };
            if (eq(str, "true") || eq(str, "1") || eq(str, "yes") || eq(str, "on") ||
                eq(str, "y")) {
                return true;
            } else if (
                eq(str, "false") || eq(str, "0") || eq(str, "no") || eq(str, "off") || eq(str, "n")
            ) {
                return false;
            } else {
                return std::unexpected(ParseErrc::InvalidFormat);
            }
        } else if constexpr (detail::parseable_from_chars<T>) {
            // Leading `+` is normalized away: `is_number_str` classifies
            // `+42` as a positional so it can be claimed as a value, but
            // integer `from_chars` rejects `+`. Stripping one `+` here makes
            // `--count +42` parse as 42 (floats accept it either way).
            std::basic_string_view<Char> text = str;
            if (!text.empty() && text[0] == static_cast<Char>('+')) {
                text = text.substr(1);
            }
            if constexpr (std::is_same_v<Char, char>) {
                T value{};
                auto [ptr, ec] = std::from_chars(text.data(), text.data() + text.size(), value);
                if (ec == std::errc{} && ptr == text.data() + text.size()) {
                    return value;
                } else {
                    return std::unexpected(ParseErrc::InvalidFormat);
                }
            } else {
                // Wide arithmetic: ASCII-only stack transcode, then from_chars.
                char        buf[64] = {};
                std::size_t n       = 0;
                if (!detail::narrow_copy(text, buf, n)) {
                    return std::unexpected(ParseErrc::InvalidFormat);
                }
                T value{};
                auto [ptr, ec] = std::from_chars(buf, buf + n, value);
                if (ec == std::errc{} && ptr == buf + n) {
                    return value;
                } else {
                    return std::unexpected(ParseErrc::InvalidFormat);
                }
            }
        } else if constexpr (std::is_enum_v<T>) {
            template for (constexpr auto e :
                          std::define_static_array(std::meta::enumerators_of(^^T))) {
                if (detail::names_equal_exact(std::meta::identifier_of(e), str)) {
                    return [:e:];
                }
            }
            return std::unexpected(ParseErrc::InvalidChoice);
        } else if constexpr (detail::is_optional<T>::value) {
            using U  = typename T::value_type;
            auto res = parse_value<U, Char>(str);
            if (res) {
                return res.value();
            } else {
                return std::unexpected(res.error());
            }
        } else {
            static_assert(
                std::is_same_v<T, void>,
                "Type is not parseable from argv of this character width: narrow string "
                "types need char parsing, wide string types need wchar_t parsing "
                "(for std::chrono members include <reopts/chrono.hpp>; for your own "
                "types specialize reopts::value_parser<T, Char>)"
            );
        }
    }

    /// Narrow convenience: `parse_value<T>("...")` parses from `char`.
    template <typename T>
    constexpr std::expected<T, ParseErrc> parse_value(std::string_view str) {
        return parse_value<T, char>(str);
    }
} // namespace reopts
