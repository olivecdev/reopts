#pragma once

//   SPDX-FileCopyrightText: 2026 Carlos Nihelton <cn@olivec.dev>
//   SPDX-License-Identifier: Apache-2.0
//

#include "reopts/annotations.hpp"
#include "reopts/detail/chunk_words_view.hpp"
#include "reopts/detail/lexer.hpp"
#include "reopts/detail/reflection.hpp"
#include "reopts/style.hpp"

#include <array>
#include <charconv>
#include <concepts>
#include <cstdint>
#include <expected>
#include <limits>
#include <meta>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace reopts {
    enum class ParseErrc {
        NoArguments,
        EmptyValue,
        InvalidFormat,
        InvalidChoice,
        NoKVSeparator,
        InvalidParam,
        MissingParamPrefix,
        MissingRequiredParam,
        TrailingArgsNotSupported,
        // Unknown subcommand name (exact primary-or-alias match failed).
        // Kept distinct from `InvalidChoice` (reserved for value choices)
        // so callers can distinguish "bad subcommand" from "bad value".
        InvalidSubcommand,
    };

    template <typename Char>
    struct BasicParseError {
        ParseErrc                    code;
        std::basic_string_view<Char> argv;

        explicit BasicParseError(ParseErrc c, std::basic_string_view<Char> argument = {}) :
            code(c), argv(argument) {}
    };

    using ParseError  = BasicParseError<char>;
    using WParseError = BasicParseError<wchar_t>;

    /// Human-readable rendering of a parse error: a short phrase plus the
    /// offending text when there is one. The only error-path API that
    /// allocates (like `help_message`, a documented cold-path exception
    /// to zero-alloc); success paths and `code`/`argv` stay borrow-only.
    template <typename Char>
    std::basic_string<Char> message(BasicParseError<Char> const& err) {
        std::string_view phrase;
        switch (err.code) {
            case ParseErrc::NoArguments:               phrase = "no arguments provided"; break;
            case ParseErrc::MissingRequiredParam:     phrase = "missing required parameter"; break;
            case ParseErrc::InvalidParam:             phrase = "unknown parameter"; break;
            case ParseErrc::InvalidSubcommand:        phrase = "unknown subcommand"; break;
            case ParseErrc::InvalidFormat:            phrase = "invalid value for"; break;
            case ParseErrc::InvalidChoice:            phrase = "invalid choice for"; break;
            case ParseErrc::EmptyValue:               phrase = "empty value for"; break;
            case ParseErrc::TrailingArgsNotSupported: phrase = "trailing arguments not supported"; break;
            case ParseErrc::NoKVSeparator:       phrase = "missing key/value separator"; break;
            case ParseErrc::MissingParamPrefix:     phrase = "missing parameter prefix"; break;
            // Conservative default for a fabricated out-of-range code. Note:
            // adding `default` silences `-Wswitch` exhaustiveness checking,
            // so new enumerators will not warn here — accepted tradeoff so
            // `message()` never renders an empty phrase.
            default:                                phrase = "error"; break;
        }
        std::basic_string<Char> out;
        out.reserve(phrase.size() + err.argv.size() + 3);
        for (char c : phrase) {
            out += static_cast<Char>(c);
        }
        if (!err.argv.empty()) {
            out += static_cast<Char>(' ');
            out += static_cast<Char>('\'');
            out.append(err.argv.data(), err.argv.size());
            out += static_cast<Char>('\'');
        }
        return out;
    }

    /// Result of the top-level `parse()`: the value plus the program name
    /// (`argv[0]` / first cmdline token) it was invoked as. Both borrow
    /// from the input; still zero-alloc. Errors carry no prog — the caller
    /// already holds `argv[0]` at the call site.
    template <typename T, typename Char>
    struct Parsed {
        T                                value;
        std::basic_string_view<Char> prog;
    };

    namespace detail {
        template <typename T>
        struct is_vector : std::false_type {};

        // Any allocator (M2): `std::pmr::vector<T>` and custom
        // allocators route, repeat, and require exactly like
        // `std::vector<T>`. Chrono's `unwrap_vector`/`is_chrono_v`
        // already match `<T, Alloc>`, so chrono pmr vectors follow.
        template <typename T, typename Alloc>
        struct is_vector<std::vector<T, Alloc>> : std::true_type {};

        /// Trailing-args capture: exactly `std::span<Char const* const>`
        /// (dynamic extent — fixed extents cannot be assigned a
        /// borrowed remainder and are rejected by the span-shape
        /// assert in `make_spec`).
        /// Pure partial-matching on the resolved member type: no `requires`,
        /// no `::element_type` naming. (Those forms mis-evaluate to false for
        /// span members inside the describe/make_spec consteval cascade — a
        /// GCC reflection quirk — while plain specialization matching, like
        /// `is_vector`/`is_optional` above, evaluates correctly.)
        template <typename T, typename Char>
        struct is_trailing_span : std::false_type {};

        template <typename Char>
        struct is_trailing_span<std::span<Char const* const>, Char> : std::true_type {};

        /// Any `std::span` shape (any element type, any extent): the M3
        /// span-shape assert in `make_spec` decides per parse width
        /// whether it is a usable trailing span. Same pure
        /// partial-matching as above (no `requires` naming).
        template <typename T>
        struct is_span_like : std::false_type {};

        template <typename T, std::size_t Extent>
        struct is_span_like<std::span<T, Extent>> : std::true_type {};

        // M3 message: names the span-shaped member and states the exact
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

        // M3/M7 span routing per caller: the parse path uses the
        // instantiated width (a wrong-width or fixed-extent span falls
        // to the named arm and trips the span-shape assert in
        // `make_spec`); help renders width-agnostically (`Char=char`
        // always) so it accepts either width and never asserts a shape
        // it will not assign.
        template <std::meta::info Member, typename Char, bool ForHelp>
        consteval bool span_member_for() {
            if constexpr (ForHelp) {
                return member_is_trailing_span<Member, char>() ||
                       member_is_trailing_span<Member, wchar_t>();
            } else {
                return member_is_trailing_span<Member, Char>();
            }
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

        // Chrono opt-in, defined in <reopts/chrono.hpp>: true for the
        // `std::chrono::from_stream`-parseable types (durations, time
        // points, calendrical). False by default so this header needs
        // neither <chrono> nor <spanstream>; including <reopts/chrono.hpp>
        // opts the chrono types in. Read by `select_setter` below.
        template <typename T>
        constexpr inline bool is_chrono_v = false;

        // Defined in <reopts/chrono.hpp>; declared here so `select_setter`
        // can name it without the include. The chrono member's format is
        // read constevally from its annotation (no signature change).
        template <typename Struct, std::meta::info Member, typename Char>
        std::optional<ParseErrc> assign_chrono(
            void* aggregate, std::basic_string_view<Char> value, bool negated
        );

        /// ASCII-only equality between a narrow spec name and a (possibly
        /// wide) token. CLI names derive from C++ identifiers, so they are
        /// ASCII by construction; this keeps wide matching zero-alloc with no
        /// transcoding tables and no wide immortal storage.
        template <typename Char>
        static constexpr bool ascii_equal(
            std::string_view sv, std::basic_string_view<Char> wide
        ) {
            if (sv.size() != wide.size()) {
                return false;
            }
            for (std::size_t i = 0; i < sv.size(); ++i) {
                if (static_cast<Char>(sv[i]) != wide[i]) {
                    return false;
                }
            }
            return true;
        }

        template <typename Char>
        static constexpr bool ascii_equal_cstr(
            char const* narrow, std::basic_string_view<Char> wide
        ) {
            return ascii_equal(std::string_view{narrow}, wide);
        }

        /// Copy ASCII-only wide text into a narrow stack buffer (no heap).
        /// Returns false when any char is non-ASCII or the buffer is too small.
        template <typename Char, std::size_t N>
        static constexpr bool narrow_copy(
            std::basic_string_view<Char> src, char (&dst)[N], std::size_t& out_len
        ) {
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
    /// check (so `optional<T>` still clears on empty without calling you)
    /// — which makes it work for plain, `optional`, and `vector` members
    /// alike. Failures surface as your returned `ParseErrc`
    /// (`InvalidFormat` for a bad ULID, usually). Specializing is the
    /// opt-in; unspecialized, `has_custom_parser` is false and parsing
    /// falls through to the built-ins below.
    template <typename T, typename Char>
    struct value_parser;

    template <typename T, typename Char>
    concept has_custom_parser = requires(std::basic_string_view<Char> text) {
        { value_parser<T, Char>::parse(text) } -> std::same_as<std::expected<T, ParseErrc>>;
    };

    /// Generic value parser over `basic_string_view<C>`. Narrow (`char`)
    /// uses `from_chars` directly; wide (`wchar_t`) transcodes ASCII through
    /// a stack buffer (no heap) and reuses the narrow path for arithmetic,
    /// while string-like/bool/enum compare natively.
    template <typename T, typename Char>
    constexpr std::expected<T, ParseErrc> parse_value(std::basic_string_view<Char> str) {
        if (str.empty()) {
            if constexpr (detail::is_optional<T>::value) {
                return std::nullopt;
            } else {
                return std::unexpected(ParseErrc::EmptyValue);
            }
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
                return detail::ascii_equal_cstr(b, a);
            };
            if (eq(str, "true") || eq(str, "1") || eq(str, "yes") || eq(str, "on") || eq(str, "y")) {
                return true;
            } else if (
                eq(str, "false") || eq(str, "0") || eq(str, "no") || eq(str, "off") ||
                eq(str, "n")) {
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
                if (detail::ascii_equal(std::meta::identifier_of(e), str)) {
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

    // Narrow convenience: keeps `parse_value<T>("...")` working with literals.
    template <typename T>
    constexpr std::expected<T, ParseErrc> parse_value(std::string_view str) {
        return parse_value<T, char>(str);
    }

    namespace detail {
        // Member predicates: one annotation probe each. The struct-level
        // queries shared with help live in `detail/reflection.hpp`.
        consteval bool is_positional(std::meta::info member) {
            return std::meta::annotations_of_with_type(member, ^^Positional).size() > 0;
        }

        consteval bool is_counter(std::meta::info member) {
            return std::meta::annotations_of_with_type(member, ^^Counter).size() > 0;
        }

        consteval bool has_explicit_value(std::meta::info member) {
            return std::meta::annotations_of_with_type(member, ^^ExplicitValue).size() > 0;
        }

        consteval bool is_negatable(std::meta::info member) {
            return std::meta::annotations_of_with_type(member, ^^Negatable).size() > 0;
        }

        consteval bool has_format(std::meta::info member) {
            return std::meta::annotations_of_with_type(member, ^^Format).size() > 0;
        }

        consteval bool has_short_names(std::meta::info member) {
            return std::meta::annotations_of_with_type(member, ^^Short).size() > 0;
        }

        consteval bool has_alt_names(std::meta::info member) {
            return std::meta::annotations_of_with_type(member, ^^Alternate).size() > 0;
        }

        template <typename T>
        constexpr inline bool is_required_member_v =
            !is_optional<T>::value && !std::is_same_v<T, bool> && !is_vector<T>::value;

        /// A description of a member for the runtime parser to evaluate.
        /// `name` borrows narrow immortal storage (CLI names are ASCII by
        /// construction); wide tokens match via ASCII widening, so no wide
        /// immortal storage is needed and matching stays allocation-free.
        /// `func` is per-`Char` since it consumes `basic_string_view<Char>`.
        template <typename Char>
        struct BasicParamSpec {
            std::string_view            name;
            // Short option chars (`-abc`) packed into one immortal string;
            // empty when the member declares no `[[=Short]]`. Single-dash
            // namespace: matched one char at a time, wide tokens via ASCII
            // widening of the narrow char.
            std::string_view            short_names;
            // Alternate long spellings (`--verbose`), each borrowing immortal
            // storage; empty when no `[[=Alternate]]`.
            std::span<std::string_view const> alt_names;
            bool                        is_required;
            bool                        is_counter;
            // False for presence-only params (plain bool flags, counters):
            // bare presence carries the value, `=value` is rejected, and the
            // parser never consumes a following argument as the value.
            bool                        takes_value;
            // True for `[[=Explicit]]` bools: singles/longs accept values, but
            // in short clusters they behave as presence-only (bundles stay
            // bundles; use `-s=false` or the long form for explicit values).
            bool                        explicit_bool;
            // Synthesized negated spelling (`no-<name>`) for
            // `[[=Negatable]]` bools; empty when N/A. Narrow immortal
            // storage like `name`; wide tokens match via ASCII widening.
            std::string_view            negated_name;
            // True for span members capturing the `--` remainder. Such specs
            // never match (empty name, skipped in positional fill); the span
            // is assigned directly post-parse.
            bool                        is_span;
            // True for the subcommand slot (`std::variant<...>` member). Such
            // specs never match a flag (the slot has no spellings of its own);
            // the first positional token dispatches instead, and the remainder
            // is parsed recursively as the alternative.
            bool                        is_subcommand;
            // True for vector specs: each occurrence appends instead of
            // overwriting. Named repeats accumulate across matches; a
            // positional vector is never marked seen, so it keeps consuming
            // every positional from its declaration order onward (strict
            // order: positionals must appear in struct order).
            bool                        repeating;
            // Display label for positional members (the cli-case identifier),
            // kept separate from `name`: `is_positional()` depends on `name`
            // being empty, so the label must not reuse it.
            // Borrowed in the narrow `MissingRequiredParam` error; the wide
            // path stays empty by design (nothing to borrow from).
            std::string_view            positional_label;
            std::optional<ParseErrc> (*func)(
                void* aggregate, std::basic_string_view<Char> value, bool negated
            ) = nullptr;

            constexpr bool is_positional() const {
                return name.empty() && short_names.empty() && alt_names.empty();
            }
        };

        using ParamSpec  = BasicParamSpec<char>;
        using WParamSpec = BasicParamSpec<wchar_t>;

        template <typename Struct, std::meta::info Member, typename Char>
        std::optional<ParseErrc> assign_named(
            void* aggregate, std::basic_string_view<Char> value, bool /*negated*/
        ) {
            using MemberType = typename[:type_of(Member):];
            auto result      = parse_value<MemberType, Char>(value);
            if (!result) {
                return result.error();
            }
            static_cast<Struct*>(aggregate)->[:Member:] = result.value();
            return std::nullopt;
        }

        template <typename Struct, std::meta::info Member, typename Char>
        std::optional<ParseErrc> assign_counter(
            void* aggregate, std::basic_string_view<Char>, bool /*negated*/
        ) {
            auto& counter = static_cast<Struct*>(aggregate)->[:Member:];
            using Counter = std::remove_cvref_t<decltype(counter)>;
            // Saturating increment: a signed `++` past max is UB, an
            // unsigned one wraps. Clamp at max instead; documented in
            // `docs/api.md`. Practically unreachable via real argv (needs
            // 2^31+ repetitions), but unit-testable at the setter level.
            if (counter == std::numeric_limits<Counter>::max()) {
                return std::nullopt;
            }
            ++counter;
            return std::nullopt;
        }

        // Repeated named option (`--inc=a --inc b`): parse one element and
        // append. Each occurrence behaves like a scalar (attached or spaced
        // value); repeats accumulate instead of overwriting. Never required,
        // never negatable, never positional-multi (one fill like scalars).
        template <typename Struct, std::meta::info Member, typename Char>
        std::optional<ParseErrc> assign_append(
            void* aggregate, std::basic_string_view<Char> value, bool /*negated*/
        ) {
            using Vec    = typename[:type_of(Member):];
            using Elem   = typename Vec::value_type;
            auto result  = parse_value<Elem, Char>(value);
            if (!result) {
                return result.error();
            }
            static_cast<Struct*>(aggregate)->[:Member:].push_back(std::move(result.value()));
            return std::nullopt;
        }

        // Defensive only: span specs never match (empty name, skipped in
        // positional fill); the `--` remainder is assigned directly.
        template <typename Struct, std::meta::info Member, typename Char>
        std::optional<ParseErrc> assign_span_capture(
            void*, std::basic_string_view<Char>, bool /*negated*/
        ) {
            return ParseErrc::InvalidFormat;
        }

        // Presence-only bool flag: the parser rejects inline `=value`
        // before calling, so bare presence carries the value — `true` for
        // the plain spelling, `false` for the negated one. The match site
        // decides; this one func serves both. Works for `bool` and
        // `std::optional<bool>` (engages with the decided value).
        template <typename Struct, std::meta::info Member, typename Char>
        std::optional<ParseErrc> assign_flag(
            void* aggregate, std::basic_string_view<Char>, bool negated
        ) {
            static_cast<Struct*>(aggregate)->[:Member:] = !negated;
            return std::nullopt;
        }

        // Bool with [[=ExplicitValue]]: bare presence means `true` (or
        // `false` when negated), an attached or spaced value parses as a
        // bool literal.
        template <typename Struct, std::meta::info Member, typename Char>
        std::optional<ParseErrc> assign_explicit_bool(
            void* aggregate, std::basic_string_view<Char> value, bool negated
        ) {
            if (value.empty()) {
                return assign_flag<Struct, Member, Char>(aggregate, value, negated);
            }
            return assign_named<Struct, Member, Char>(aggregate, value, negated);
        }

        // Setter dispatch. Separate function (not inline in `make_spec`)
        // because forming `&assign_named<T>` instantiates it: defaulting the
        // pointer to `assign_named` and overwriting would hard-error for
        // member types `assign_named` cannot compile (vectors, chrono).
        // Non-taken `if constexpr` branches are discarded, never
        // instantiated. Positional bools are NOT flags (they parse the
        // literal), hence the `!is_positional` on the flag arm.
        template <typename Struct, std::meta::info Member, typename Char>
        consteval auto select_setter() {
            using MemberType = typename[:type_of(Member):];
            if constexpr (is_counter(Member)) {
                return &assign_counter<Struct, Member, Char>;
            } else if constexpr (
                is_bool_flag<MemberType>::value && !has_explicit_value(Member) &&
                !is_positional(Member)) {
                return &assign_flag<Struct, Member, Char>;
            } else if constexpr (has_explicit_value(Member)) {
                return &assign_explicit_bool<Struct, Member, Char>;
            } else if constexpr (
                is_vector<MemberType>::value && !is_chrono_v<MemberType>
            ) {
                return &assign_append<Struct, Member, Char>;
            } else if constexpr (is_chrono_v<MemberType>) {
                return &assign_chrono<Struct, Member, Char>;
            } else {
                return &assign_named<Struct, Member, Char>;
            }
        }

        // Style-decided name comparator for the erased loop: the loop is
        // shared across all structs in the TU, so the Style-specific
        // spelling match travels as a function pointer (like the
        // subcommand hook), chosen constevally per parse. Shorts and
        // enum values stay exact by design (see `CliStyle`).
        template <typename Style, typename Char>
        consteval auto select_names_equal() {
            return &Style::template names_equal<Char>;
        }

        // Synthesized `--<negation_prefix><name>` spelling for
        // `[[=Negatable]]` bools. Narrow immortal storage like `cli_name_of`
        // (the prefix is ASCII by construction); wide tokens match via
        // ASCII widening. The concatenated string is only ever a temporary
        // feeding `define_static_string` — never a named constexpr
        // variable, since `std::string` is not a literal type.
        template <typename Style, std::meta::info Member>
        consteval std::string_view negated_cli_name_of() {
            require_identifier<Member>();
            constexpr std::string_view prefix = Style::template negation_prefix<char>();
            constexpr std::string_view id     = std::meta::identifier_of(Member);
            constexpr std::size_t      n =
                prefix.size() + Style::convert_identifier_to_cli_case(id).size();
            return std::string_view{
                std::define_static_string(
                    std::string{prefix} + Style::convert_identifier_to_cli_case(id)
                ),
                n
            };
        }

        // Concatenated `[[=Short{'x'}]]` chars as one immortal string (one
        // entry per member, not per char). Multiple annotations
        // concatenate; duplicates within a member are harmless (`find`
        // returns the same spec either way). Same immortal pattern as
        // `cli_name_of` (reflection reads only via `extract` in
        // template-parameter context).
        template <std::meta::info Member>
        consteval std::string_view short_names_of() {
            static constexpr auto found =
                std::define_static_array(std::meta::annotations_of_with_type(Member, ^^Short));
            if constexpr (found.size() == 0) {
                return {};
            } else {
                std::string pack;
                template for (constexpr auto a : found) {
                    pack += std::meta::extract<Short>(a).name;
                }
                return std::string_view{std::define_static_string(pack), found.size()};
            }
        }

        // Short chars must survive the lexer round-trip as letters: a
        // standalone `-5` lexes as a positional number (numbers first), so
        // digit shorts only half-work (clusters/`=` only) and are rejected
        // here; use a long option for numeric flags.
        template <std::meta::info Member>
        consteval bool short_chars_valid() {
            static constexpr auto found =
                std::define_static_array(std::meta::annotations_of_with_type(Member, ^^Short));
            bool ok = true;
            template for (constexpr auto a : found) {
                char c         = std::meta::extract<Short>(a).name;
                bool alpha     = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
                ok             = ok && alpha;
            }
            return ok;
        }

        // Span arm of `make_spec`, selected by overload resolution on the
        // tag (not by `if constexpr`): the named arm below is then never
        // even instantiated for span members. An `if constexpr` here
        // miscompiles on first cascade use — GCC instantiates the discarded
        // `else` arm for the first span member seen, hitting the
        // `parse_value` static_assert — even though the condition itself
        // evaluates true (verified: the taken arm's `is_span` reaches the
        // output when the assert is neutralized).
        template <
            typename Struct, typename Style, std::meta::info Member, typename Char,
            bool ForHelp = false>
        consteval BasicParamSpec<Char> make_spec_for(std::true_type /*is_span*/) {
            static_assert(
                Style::template lexer_config<Char>().allow_trailing_args(),
                "span members capture the `--` remainder, which needs a trailing "
                "delimiter; this CLI style offers none"
            );
            static_assert(
                !is_positional(Member) && !is_counter(Member) &&
                    !has_explicit_value(Member) && !is_negatable(Member) &&
                    !has_short_names(Member) && !has_alt_names(Member),
                "span members capture the `--` remainder and take no annotations"
            );
            return BasicParamSpec<Char>{
                .name         = std::string_view{},
                .short_names  = std::string_view{},
                .alt_names    = {},
                .is_required  = false,
                .is_counter   = false,
                .takes_value  = false,
                .explicit_bool = false,
                .negated_name = std::string_view{},
                .is_span      = true,
                .is_subcommand = false,
                .repeating    = false,
                .positional_label = std::string_view{},
                .func         = &assign_span_capture<Struct, Member, Char>,
            };
        }

        template <
            typename Struct, typename Style, std::meta::info Member, typename Char,
            bool ForHelp = false>
        consteval BasicParamSpec<Char> make_spec_for(std::false_type /*is_span*/) {
            using MemberType       = typename[:type_of(Member):];
            constexpr bool counter = is_counter(Member);
            // M7: help renders from the same fields but never calls the
            // setter, so it must not instantiate `select_setter` (naming
            // e.g. `assign_named<sys_days>` would pull in `parse_value`
            // and its static_assert without <reopts/chrono.hpp>).
            using Func = std::optional<ParseErrc> (*)(void*, std::basic_string_view<Char>, bool);
            Func func  = nullptr;
            if constexpr (!ForHelp) {
                func = select_setter<Struct, Member, Char>();
            }
            constexpr bool boolean = is_bool_flag<MemberType>::value;
            constexpr bool explicit_value = has_explicit_value(Member);
            constexpr bool negatable = is_negatable(Member);
            if constexpr (is_positional(Member)) {
                static_assert(!counter, "A member cannot be both Positional and Counter");
                static_assert(
                    !explicit_value,
                    "Positional bools already take values; ExplicitValue is meaningless"
                );
                static_assert(
                    !negatable, "Positional params have no name to negate"
                );
                static_assert(
                    !has_short_names(Member) && !has_alt_names(Member),
                    "Positional params have no name to shorten or alias"
                );
                return BasicParamSpec<Char>{
                    .name        = std::string_view{},
                    .short_names = std::string_view{},
                    .alt_names = {},
                    .is_required = is_required_member_v<MemberType>,
                    .is_counter  = false,
                    .takes_value = true,
                    .explicit_bool = false,
                    .negated_name = std::string_view{},
                    .is_span     = false,
                    .is_subcommand = false,
                    .repeating    = is_vector<MemberType>::value,
                    .positional_label = cli_name_of<Style, Member>(),
                    .func        = func,
                };
            } else {
                if constexpr (counter) {
                    static_assert(
                        std::is_integral_v<MemberType> && !std::is_same_v<MemberType, bool>,
                        "Counter members must have a non-bool integral type"
                    );
                }
                // Plain bool: presence-only flag. ExplicitValue bool:
                // presence means true, values parse as bool literals.
                // Either kind may additionally offer `--no-<name>`.
                // Vectors: repeated named options accumulate.
                constexpr bool flag = boolean && !explicit_value;
                return BasicParamSpec<Char>{
                    .name        = cli_name_of<Style, Member>(),
                    .short_names = short_names_of<Member>(),
                    .alt_names = alt_names_of<Member>(),
                    .is_required = is_required_member_v<MemberType> && !counter,
                    .is_counter  = counter,
                    .takes_value = !flag && !counter,
                    .explicit_bool = explicit_value,
                    .negated_name =
                        negatable ? negated_cli_name_of<Style, Member>() : std::string_view{},
                    .is_span = false,
                    .is_subcommand = false,
                    .repeating = is_vector<MemberType>::value,
                    .positional_label = std::string_view{},
                    .func = func,
                };
            }
        }

        // Subcommand arm of `make_spec`, selected by overload resolution on
        // the tag (same GCC discard-arm quirk as the span arm: an `if
        // constexpr` here would instantiate `select_setter` for the variant
        // member, hitting the `parse_value` static_assert). The false arm
        // continues into the existing span routing above.
        template <
            typename Struct, typename Style, std::meta::info Member, typename Char,
            bool ForHelp = false>
        consteval BasicParamSpec<Char> make_spec_sub(std::true_type /*is_subcommand*/) {
            static_assert(
                !is_positional(Member) && !is_counter(Member) &&
                    !has_explicit_value(Member) && !is_negatable(Member) &&
                    !has_short_names(Member) && !has_alt_names(Member) &&
                    !has_format(Member),
                "subcommand variants take no param annotations; annotate the alternative structs instead"
            );
            static_assert(
                subcommand_slot_names_valid<Style, Member>(), subcommand_slot_msg<Style, Member>()
            );
            using MemberType = typename[:type_of(Member):];
            // The member name borrows narrowly so a missing required
            // subcommand reports it, exactly like missing required params.
            // The spec never matches a flag (all matching skips it); the
            // first positional token dispatches instead.
            return BasicParamSpec<Char>{
                .name         = cli_name_of<Style, Member>(),
                .short_names  = std::string_view{},
                .alt_names    = {},
                .is_required  = is_required_member_v<MemberType>,
                .is_counter   = false,
                .takes_value  = false,
                .explicit_bool = false,
                .negated_name = std::string_view{},
                .is_span      = false,
                .is_subcommand = true,
                .repeating    = false,
                .positional_label = std::string_view{},
                .func         = nullptr,
            };
        }

        template <
            typename Struct, typename Style, std::meta::info Member, typename Char,
            bool ForHelp = false>
        consteval BasicParamSpec<Char> make_spec_sub(std::false_type /*is_subcommand*/) {
            constexpr bool span_member = span_member_for<Member, Char, ForHelp>();
            return make_spec_for<Struct, Style, Member, Char, ForHelp>(
                std::bool_constant<span_member>{}
            );
        }

        template <
            typename Struct, typename Style, std::meta::info Member, typename Char,
            bool ForHelp = false>
        consteval BasicParamSpec<Char> make_spec() {
            using MemberType       = typename[:type_of(Member):];
            constexpr bool boolean = is_bool_flag<MemberType>::value;
            constexpr bool explicit_value = has_explicit_value(Member);
            constexpr bool negatable = is_negatable(Member);
            constexpr bool chrono_member = is_chrono_v<MemberType>;
            // Schema validation first (session 03): identifier, spellings,
            // annotation payloads — so a broken schema reports the schema
            // defect, not a downstream routing assert. Messages are P2741
            // consteval-built strings naming the offender.
            static_assert(
                std::meta::has_identifier(Member), anonymous_member_msg<Struct>()
            );
            // L3 schema scope: only accessible direct non-static data
            // members form the schema (base-class and static members are
            // ignored, likewise). A hidden member would otherwise vanish
            // silently — fail the build naming the struct instead. In
            // `make_spec` so both the parse and help paths enforce it.
            static_assert(
                !struct_has_inaccessible_members<Struct>(), inaccessible_member_msg<Struct>()
            );
            // M6 ASCII-only: CLI names derive from identifiers, but
            // identifiers may carry non-ASCII bytes — reject at the schema,
            // keeping the runtime widening compares valid.
            static_assert(
                is_ascii(cli_name_of<Style, Member>()), non_ascii_name_msg<Style, Member>()
            );
            static_assert(
                !negatable || is_ascii(negated_cli_name_of<Style, Member>()),
                std::string("reopts: member '") + target_tag<Member>() +
                    std::string("' has a non-ASCII negated CLI name '") +
                    std::string(negated_cli_name_of<Style, Member>()) +
                    std::string("'; rename the member (CLI matching is ASCII-only)")
            );
            // M1 empty spellings are unrepresentable: a non-positional
            // member with an empty cli-case name (e.g. `_`) is a build
            // error, not a silent positional. `BasicParamSpec::is_positional()`
            // (empty name) is then reachable only through the explicit
            // `[[=Pos]]` arm below — no separate bit needed.
            static_assert(
                !std::meta::has_identifier(Member) || is_positional(Member) ||
                    !cli_name_of<Style, Member>().empty(),
                empty_name_msg<Member>()
            );
            // M1/M6/L1 per Alternate spelling (member aliases).
            static_assert(
                member_alt_spellings_valid<Style, Member>(), bad_member_alt_msg<Style, Member>()
            );
            // L1 annotation payloads: at most one, no embedded NUL.
            static_assert(
                format_annotations_valid<Member>(), format_msg<Member>()
            );
            static_assert(
                help_annotations_valid<Member>(), help_msg<Member>()
            );
            static_assert(
                !explicit_value || boolean,
                "ExplicitValue applies only to bool (or optional<bool>) members"
            );
            // No "chrono needs Format" assert: non-duration chrono types
            // fall back to per-type default formats (explicit Format wins),
            // and durations parse suffix syntax with no Format at all (an
            // explicit Format on a duration fails in `assign_chrono`).
            static_assert(
                !has_format(Member) || chrono_member,
                "Format applies only to chrono types (for std::chrono members "
                "include <reopts/chrono.hpp>)"
            );
            static_assert(
                !negatable || boolean,
                "Negatable applies only to bool (or optional<bool>) members"
            );
            static_assert(
                !negatable || !Style::template negation_prefix<char>().empty(),
                "This CLI style offers no negation (empty negation_prefix); "
                "Negatable cannot be used with it"
            );
            // Shorts need a style that can actually deliver them: a short
            // prefix plus clustering (without clustering, `-ab` lexes as a
            // long name, so shorts would be silently dead). Same coherence
            // rule as the negation-prefix assert above.
            static_assert(
                !has_short_names(Member) ||
                    (Style::template lexer_config<char>().allow_short_names() &&
                     Style::template lexer_config<char>().allow_short_clustering()),
                "Short options need a style with a short prefix and clustering enabled"
            );
            // Alternates are long spellings: they need a long prefix.
            static_assert(
                !has_alt_names(Member) ||
                    !Style::template lexer_config<char>().long_prefix.empty(),
                "Alternate spellings are long options and need a style with a long prefix"
            );
            static_assert(
                !has_short_names(Member) || short_chars_valid<Member>(),
                "Short option chars must be ASCII letters (digits never match standalone; use a long option)"
            );
            // M3 span shape: a span-typed member must be a usable
            // trailing span for this caller (parse width, or either
            // width for help) — a fixed extent or wrong width fails
            // here, naming the member, instead of the `operator=` wall
            // at assignment or the `parse_value` wall in the named arm.
            static_assert(
                !is_span_like<MemberType>::value || span_member_for<Member, Char, ForHelp>(),
                span_shape_msg<Member>()
            );
            // Span capture is structural (which member, which width), not a
            // value annotation: route to the span arm before the
            // positional/named split. The subcommand slot routes first
            // (same discarded-arm quirk as the span: tag dispatch, not `if
            // constexpr`, keeps `select_setter` uninstantiated for it).
            return make_spec_sub<Struct, Style, Member, Char, ForHelp>(
                std::bool_constant<member_is_subcommand<Member>()>{}
            );
        }

        template <typename Struct, typename Style, typename Char>
        consteval auto describe_params() {
            static constexpr auto ctx = std::meta::access_context::current();
            static constexpr auto members =
                std::define_static_array(std::meta::nonstatic_data_members_of(^^Struct, ctx));
            constexpr std::size_t         N = members.size();
            std::array<BasicParamSpec<Char>, N> specs{};
            std::size_t                   i = 0;
            template for (constexpr auto member : members) {
                specs[i++] = make_spec<Struct, Style, member, Char>();
            }
            return specs;
        }

        // Whether `Struct` captures the `--` remainder into a span member
        // for the width being parsed. Gates all span handling (including
        // the extra argv pre-scan), so structs without one pay nothing.
        // Width-specific (M3): a wrong-width or fixed-extent span is not
        // a trailing span here — it falls to the named arm and trips
        // the span-shape assert in `make_spec` instead of the
        // `operator=` wall at the assignment below.
        template <typename Struct, typename Char>
        consteval bool has_span_member() {
            static constexpr auto ctx = std::meta::access_context::current();
            static constexpr auto members =
                std::define_static_array(std::meta::nonstatic_data_members_of(^^Struct, ctx));
            bool found = false;
            template for (constexpr auto m : members) {
                if constexpr (member_is_trailing_span<m, Char>()) {
                    found = true;
                }
            }
            return found;
        }

        // The span member's reflection info for the post-parse direct
        // assignment. Self-enforcing: two `--` remainders cannot exist.
        template <typename Struct, typename Char>
        consteval std::meta::info span_member_of() {
            static constexpr auto ctx = std::meta::access_context::current();
            static constexpr auto members =
                std::define_static_array(std::meta::nonstatic_data_members_of(^^Struct, ctx));
            std::size_t count = 0;
            template for (constexpr auto m : members) {
                if constexpr (member_is_trailing_span<m, Char>()) {
                    ++count;
                }
            }
            if (count != 1) {
                throw "reopts structs support at most one span member";
            }
            template for (constexpr auto m : members) {
                if constexpr (member_is_trailing_span<m, Char>()) {
                    return m;
                }
            }
            throw "unreachable: span member counted but not found";
        }

        // Span members model trailing CLI order, so the span must be the
        // last member of the struct. Vacuous without a span member.
        template <typename Struct, typename Char>
        consteval bool span_member_is_last() {
            static constexpr auto ctx = std::meta::access_context::current();
            static constexpr auto members =
                std::define_static_array(std::meta::nonstatic_data_members_of(^^Struct, ctx));
            std::size_t span_idx = 0;
            bool        any      = false;
            std::size_t i        = 0;
            template for (constexpr auto m : members) {
                if constexpr (member_is_trailing_span<m, Char>()) {
                    span_idx = i;
                    any      = true;
                }
                ++i;
            }
            return !any || span_idx + 1 == members.size();
        }

        // True when two specs claim the same spelling through any of
        // their names, aliases, or synthesized negated names, compared
        // with the Style's matcher (so a case-only collision under a
        // folding style still fails the build). Empty spellings (e.g.
        // positional specs' names) never collide. Shorts live in their
        // own single-char namespace: only short-vs-short collisions
        // matter (`-v` vs `--v` are different spellings), matched exactly.
        template <typename Style, typename Char>
        consteval bool spec_spellings_overlap(
            BasicParamSpec<Char> const& a, BasicParamSpec<Char> const& b
        ) {
            auto eq = [](std::string_view x, std::string_view y) constexpr {
                return !x.empty() && Style::template names_equal<char>(x, y);
            };
            if (eq(a.name, b.name) || eq(a.name, b.negated_name) ||
                eq(a.negated_name, b.name) || eq(a.negated_name, b.negated_name)) {
                return true;
            }
            for (char c : a.short_names) {
                if (b.short_names.find(c) != std::string_view::npos) {
                    return true;
                }
            }
            for (std::string_view alt : a.alt_names) {
                if (eq(alt, b.name) || eq(alt, b.negated_name)) {
                    return true;
                }
                for (std::string_view balt : b.alt_names) {
                    if (eq(alt, balt)) {
                        return true;
                    }
                }
            }
            for (std::string_view balt : b.alt_names) {
                if (eq(balt, a.name) || eq(balt, a.negated_name)) {
                    return true;
                }
            }
            return false;
        }

        template <typename Char, std::size_t N>
        consteval bool has_shadowed_positional(
            std::array<BasicParamSpec<Char>, N> const& specs
        ) {
            // A repeating positional consumes every positional from its
            // order onward, so any fillable positional after one (span
            // members excluded — they capture the `--` remainder, never
            // the positional fill) could never receive a value.
            bool repeating_seen = false;
            for (std::size_t i = 0; i < N; ++i) {
                bool fillable = specs[i].is_positional() && !specs[i].is_span;
                if (fillable && repeating_seen) {
                    return true;
                }
                if (fillable && specs[i].repeating) {
                    repeating_seen = true;
                }
            }
            return false;
        }

        // Any positional a fill could consume (span excluded: it captures
        // the `--` remainder, never the positional fill). Used to forbid
        // top-level positionals alongside a subcommand variant.
        template <typename Char, std::size_t N>
        consteval bool has_fillable_positional(
            std::array<BasicParamSpec<Char>, N> const& specs
        ) {
            for (std::size_t i = 0; i < N; ++i) {
                if (specs[i].is_positional() && !specs[i].is_span) {
                    return true;
                }
            }
            return false;
        }

        template <typename Style, typename Char, std::size_t N>
        consteval bool has_duplicate_spellings(
            std::array<BasicParamSpec<Char>, N> const& specs
        ) {
            // Subcommand slots carry the member name for missing-required
            // errors but own no spellings; dispatch matches alternatives,
            // never the slot itself.
            for (std::size_t i = 0; i < N; ++i) {
                if (specs[i].is_subcommand) {
                    continue;
                }
                for (std::size_t j = i + 1; j < N; ++j) {
                    if (specs[j].is_subcommand) {
                        continue;
                    }
                    if (spec_spellings_overlap<Style>(specs[i], specs[j])) {
                        return true;
                    }
                }
            }
            return false;
        }

        // Shared subcommand match+parse (defined after the engine entries
        // it recurses through). Declared here so slot dispatch — which runs
        // inside `parse_struct_impl` — can name it.
        template <typename V, typename Style, typename Char>
        std::expected<V, BasicParseError<Char>> parse_variant_alt(
            std::basic_string_view<Char> tok,
            std::span<Char const* const> rest,
            BasicLexerConfig<Char> cfg
        );

        template <typename V, typename Style, typename Char>
        std::expected<V, BasicParseError<Char>> parse_variant_alt(
            std::basic_string_view<Char> tok,
            std::basic_string_view<Char> rest,
            BasicLexerConfig<Char> cfg
        );

        // Subcommand remainder, normalized across lexer kinds: the argv
        // path borrows the remaining argv span, the raw-cmdline path the
        // remaining command-line view. Exactly one side is live per call;
        // the dispatch hook reads it back through the matching
        // `parse_variant_alt` overload. Lets the erased loop below stay
        // lexer-agnostic past this point.
        template <typename Char>
        struct SubcommandRemainder {
            std::span<Char const* const>   args{};
            std::basic_string_view<Char> cmdline{};
            bool                         from_cmdline = false;
        };

        template <typename Char>
        using SubcommandDispatch = std::optional<BasicParseError<Char>> (*)(
            void*,
            std::basic_string_view<Char>,
            SubcommandRemainder<Char>,
            BasicLexerConfig<Char>
        );

        // Per-struct subcommand glue, called at most once per parse
        // (dispatch breaks the token loop): match the token against the
        // variant's alternatives and assign the winner to the slot. One
        // thin instantiation per (Struct, Style, Char) instead of the
        // whole token loop.
        template <typename Struct, typename Style, typename Char>
        std::optional<BasicParseError<Char>> dispatch_subcommand_slot(
            void* aggregate,
            std::basic_string_view<Char> name,
            SubcommandRemainder<Char> remainder,
            BasicLexerConfig<Char> cfg
        ) {
            constexpr auto slot = detail::subcommand_member_of<Struct>();
            using Variant =
                typename detail::subcommand_variant_of<typename[:type_of(slot):]>::
                    type;
            auto sub = remainder.from_cmdline
                ? detail::parse_variant_alt<Variant, Style, Char>(
                      name, remainder.cmdline, cfg
                  )
                : detail::parse_variant_alt<Variant, Style, Char>(
                      name, remainder.args, cfg
                  );
            if (!sub) {
                return BasicParseError<Char>{sub.error().code, sub.error().argv};
            }
            static_cast<Struct*>(aggregate)->[:slot:] = std::move(*sub);
            return std::nullopt;
        }

        // Type-erased token loop: per (Char, Lex) — four instantiations per
        // TU, shared by all structs — instead of per (Struct, Style, Char,
        // Lex). The wrapper supplies the consteval specs table, the
        // aggregate as `void*`, the seen array, the subcommand hook
        // (null when the struct declares no variant member), and the
        // Style's name comparator (a function pointer, chosen constevally
        // per parse); per-member stores still run through each spec's own
        // `func`, instantiated per member as before. Match scans are raw
        // index loops, so the loop instantiates no ranges machinery either.
        template <typename Char, typename Lex>
        std::optional<BasicParseError<Char>> parse_loop(
            Lex lexer,
            std::span<detail::BasicParamSpec<Char> const> specs,
            void* aggregate,
            std::span<bool> seen,
            BasicLexerConfig<Char> cfg,
            std::size_t arg_count,
            bool require_args,
            bool has_span,
            detail::SubcommandDispatch<Char> dispatch_subcommand,
            bool (*names_equal)(std::string_view, std::basic_string_view<Char>)
        ) {
            // The top-level invocation needs at least the program name, but
            // a dispatched subcommand may legitimately carry zero further
            // args (`tool add` with all-defaulted `Add`): recursion passes
            // false.
            if (require_args && arg_count == 0) {
                return BasicParseError<Char>{
                    ParseErrc::NoArguments, std::basic_string_view<Char>{}
                };
            }

            // Match helpers, loop-invariant (capture only the specs table
            // and the Style comparator): built once per parse, not once
            // per token. Shorts match exactly (single-char namespace);
            // names, aliases, and negated spellings use the Style hook.
            auto match_named = [&](std::basic_string_view<Char> name) -> std::size_t {
                // M1 defense in depth: empty spellings are unrepresentable
                // (compile-time rejected), so an empty token name never
                // matches and empty spec spellings are skipped outright.
                if (name.empty()) {
                    return specs.size();
                }
                for (std::size_t i = 0; i < specs.size(); ++i) {
                    auto const& s = specs[i];
                    if (s.is_positional() || s.is_subcommand) {
                        continue;
                    }
                    if (names_equal(s.name, name)) {
                        return i;
                    }
                    for (std::string_view alt : s.alt_names) {
                        if (!alt.empty() && names_equal(alt, name)) {
                            return i;
                        }
                    }
                }
                return specs.size();
            };
            // Second pass: negated spelling (`--no-sync`) of a
            // `[[=Negatable]]` bool. Explicit members always win because
            // the first pass runs first.
            auto match_negated = [&](std::basic_string_view<Char> name) -> std::size_t {
                if (name.empty()) {
                    return specs.size();
                }
                for (std::size_t i = 0; i < specs.size(); ++i) {
                    auto const& s = specs[i];
                    if (!s.is_subcommand && !s.negated_name.empty() &&
                        names_equal(s.negated_name, name)) {
                        return i;
                    }
                }
                return specs.size();
            };
            // Short namespace: single chars, matched one at a time.
            auto match_short = [&](Char ch) -> std::size_t {
                for (std::size_t i = 0; i < specs.size(); ++i) {
                    auto const& s = specs[i];
                    if (s.is_subcommand || s.is_positional()) {
                        continue;
                    }
                    for (char c : s.short_names) {
                        if (static_cast<Char>(c) == ch) {
                            return i;
                        }
                    }
                }
                return specs.size();
            };
            for (auto it = lexer.begin(); it != lexer.end(); ++it) {
                detail::BasicToken<Char> token = *it;
                // Cmdline tokens may alias the iterator's dequote buffer,
                // which the spaced-value lookahead below reuses. Stabilize
                // the short name/value here so the loop body (and `err`
                // attribution after a consuming lookahead) never observes
                // clobbered views. Fast-path tokens borrowing the cmdline
                // can exceed the cap; those views are already stable and
                // are kept as-is (overflow errors likewise borrow raw).
                std::array<Char, detail::kWinTokenMax> tok_buf{};
                if constexpr (std::is_same_v<Lex, detail::BasicCmdlineLexer<Char>>) {
                    if (!(token.kind == detail::BasicToken<Char>::Kind::Error &&
                          token.has_value) &&
                        token.name.size() + token.value.size() <= tok_buf.size()) {
                        std::size_t n = 0;
                        auto        copy_into =
                            [&](std::basic_string_view<Char> v) {
                                std::size_t off = n;
                                for (Char c : v) {
                                    tok_buf[n++] = c;
                                }
                                return std::basic_string_view<Char>{
                                    tok_buf.data() + off, v.size()};
                            };
                        auto name_copy  = copy_into(token.name);
                        auto value_copy = copy_into(token.value);
                        token.name      = name_copy;
                        token.value     = value_copy;
                    }
                }
                // Shared delivery for long and short named matches: negated
                // `=value` rejection, presence-vs-value dispatch,
                // spaced-value lookahead, func call, seen marking. Single
                // shorts reuse it with negated=false; cluster chars call it
                // per char (bare presence) or with the rest-of-token as the
                // value. `has_val` and `err` let clusters override the
                // token's own flags/views. Returns the error to propagate,
                // if any (else the caller `continue`s the outer token loop).
                auto deliver = [&](std::size_t idx,
                                    bool negated,
                                    std::basic_string_view<Char> val,
                                    bool has_val,
                                    std::basic_string_view<Char> err)
                    -> std::optional<BasicParseError<Char>> {
                    // Lookahead value staging for the cmdline path (see
                    // below): survives adopting the probe iterator.
                    std::array<Char, detail::kWinTokenMax> val_buf{};
                    // The negated form never takes a value (`--no-sync=x`
                    // is not double negation, it is an error).
                    if (negated && has_val) {
                        return BasicParseError<Char>{ParseErrc::InvalidFormat, err};
                    }
                    // Presence-only params (counters, plain bool flags):
                    // bare presence carries the value, `=value` is rejected,
                    // and the next argument is never consumed. The lexer
                    // stays type-ignorant; the spec decides here in the
                    // parser. The same func delivers true/false via the
                    // `negated` bit.
                    auto const& spec = specs[idx];
                    if (spec.is_counter || !spec.takes_value) {
                        if (has_val) {
                            return BasicParseError<Char>{ParseErrc::InvalidFormat, err};
                        }
                        if (auto errc = spec.func(aggregate, val, negated);
                            errc.has_value()) {
                            return BasicParseError<Char>{*errc, err};
                        }
                        seen[idx] = true;
                        return std::nullopt;
                    }
                    // Negated value-taking bools (`[[=Explicit]] [[=No]]`)
                    // behave like bare presence: no lookahead theft.
                    // Probe-and-adopt (not advance-and-restore): the probe
                    // has its own dequote buffer, so the current token's
                    // (stabilized) views are never clobbered; on a miss
                    // `it` is untouched. `val` is copied into this frame
                    // so adopting the probe afterwards cannot move it.
                    if (!has_val && !negated) {
                        auto probe = it;
                        ++probe;
                        if (probe != lexer.end() &&
                            probe->kind == detail::BasicToken<Char>::Kind::Positional &&
                            !probe.in_trailing()) {
                            if constexpr (std::is_same_v<
                                              Lex, detail::BasicCmdlineLexer<Char>>) {
                                std::basic_string_view<Char> pv = probe->value;
                                if (pv.size() <= val_buf.size()) {
                                    for (std::size_t i = 0; i < pv.size(); ++i) {
                                        val_buf[i] = pv[i];
                                    }
                                    val = std::basic_string_view<Char>{
                                        val_buf.data(), pv.size()};
                                } else {
                                    // Overlong fast-path view: already stable,
                                    // borrows the cmdline directly.
                                    val = pv;
                                }
                            } else {
                                val = probe->value;
                            }
                            it = std::move(probe);
                        }
                    }
                    if (auto errc = spec.func(aggregate, val, negated);
                        errc.has_value()) {
                        return BasicParseError<Char>{*errc, err};
                    }
                    seen[idx] = true;
                    return std::nullopt;
                };
                if (token.kind == detail::BasicToken<Char>::Kind::NamedParam) {
                    std::size_t idx = match_named(token.name);
                    bool        negated = false;
                    if (idx == specs.size()) {
                        idx     = match_negated(token.name);
                        negated = (idx != specs.size());
                    }
                    if (idx == specs.size()) {
                        return BasicParseError<Char>{ParseErrc::InvalidParam, token.name};
                    }
                    if (auto err = deliver(
                            idx, negated, token.value, token.has_value, token.name
                        )) {
                        return err;
                    }
                    continue;
                }
                if (token.kind == detail::BasicToken<Char>::Kind::ShortNamedParam) {
                    // Single shorts reuse the long path verbatim (negation
                    // stays long-only: a 1-char name can never equal a
                    // `no-` spelling, so no second pass). Alternate
                    // spellings are long-only and do not match here, even
                    // 1-char ones (`-v` needs Short).
                    std::size_t idx = specs.size();
                    if (token.name.size() == 1) {
                        idx = match_short(token.name[0]);
                    }
                    if (idx == specs.size()) {
                        return BasicParseError<Char>{ParseErrc::InvalidParam, token.name};
                    }
                    if (auto err = deliver(
                            idx, false, token.value, token.has_value, token.name
                        )) {
                        return err;
                    }
                    continue;
                }
                if (token.kind == detail::BasicToken<Char>::Kind::LikelyClusteredShortParam) {
                    // Flag bundles (`-abc`) with an optional trailing value
                    // (`-aIx` → `a`, `I="x"`). `=` binds to exactly one
                    // short, so a multi-char cluster carrying one is rejected
                    // (`-n=5` is fine; `-an=5` is not).
                    if (token.has_value) {
                        return BasicParseError<Char>{ParseErrc::InvalidFormat, token.name};
                    }
                    for (std::size_t i = 0; i < token.name.size(); ++i) {
                        Char ch = token.name[i];
                        // Borrow the single char for error attribution: it
                        // still aliases argv, like every other error view.
                        std::basic_string_view<Char> charview = token.name.substr(i, 1);
                        std::size_t                  idx     = match_short(ch);
                        if (idx == specs.size()) {
                            return BasicParseError<Char>{ParseErrc::InvalidParam, charview};
                        }
                        std::optional<BasicParseError<Char>> err;
                        if (specs[idx].takes_value && !specs[idx].explicit_bool) {
                            // The first value-taking short ends the cluster,
                            // consuming the rest of the token; as the last
                            // char with nothing attached it falls back to
                            // the spaced lookahead inside `deliver`.
                            auto rest = token.name.substr(i + 1);
                            if (!rest.empty()) {
                                err = deliver(idx, false, rest, true, charview);
                            } else {
                                err = deliver(idx, false, {}, false, charview);
                            }
                            if (err) {
                                return err;
                            }
                            break;
                        }
                        // Flags, counters, and Explicit bools (presence-only
                        // in bundles: `-vsx` means three trues). The Explicit
                        // case passes has_val with an empty value to suppress
                        // the spaced lookahead — bundles don't steal
                        // arguments.
                        err = deliver(idx, false, {}, specs[idx].explicit_bool, charview);
                        if (err) {
                            return err;
                        }
                    }
                    continue;
                }
                if (token.kind == detail::BasicToken<Char>::Kind::Positional) {
                    // Subcommand dispatch. Top-level positionals are
                    // forbidden alongside a variant (asserted in the
                    // wrapper), so the first positional token is the
                    // subcommand name: exact match against primary cli-case
                    // type names and type-level `Alternate` aliases, then
                    // the remainder parses recursively as the alternative.
                    // The overall consumption afterwards belongs to the
                    // subcommand, so the outer loop ends here.
                    if (dispatch_subcommand != nullptr) {
                        detail::SubcommandRemainder<Char> remainder{};
                        if constexpr (std::is_same_v<Lex, detail::BasicLexer<Char>>) {
                            remainder.args = it.remaining_args();
                        } else {
                            remainder.cmdline       = it.remaining();
                            remainder.from_cmdline = true;
                        }
                        if (auto err = dispatch_subcommand(
                                aggregate, token.value, remainder, cfg
                            )) {
                            return err;
                        }
                        for (std::size_t i = 0; i < specs.size(); ++i) {
                            if (specs[i].is_subcommand) {
                                seen[i] = true;
                            }
                        }
                        break;
                    }
                    if (has_span) {
                        // The `--` remainder belongs to the span member,
                        // borrowed as one contiguous subspan post-parse. The
                        // argv path skips these tokens; the raw-cmdline path
                        // has no argv to borrow from, so they stay errors
                        // there (loud, not a silent empty span).
                        if (it.in_trailing()) {
                            if constexpr (std::is_same_v<Lex, detail::BasicLexer<Char>>) {
                                continue;
                            }
                            return BasicParseError<Char>{
                                ParseErrc::TrailingArgsNotSupported, token.value
                            };
                        }
                    }
                    std::size_t idx = specs.size();
                    for (std::size_t i = 0; i < specs.size(); ++i) {
                        if (specs[i].is_positional() && !specs[i].is_span && !seen[i]) {
                            idx = i;
                            break;
                        }
                    }
                    if (idx == specs.size()) {
                        return BasicParseError<Char>{
                            ParseErrc::TrailingArgsNotSupported, token.value
                        };
                    }
                    if (auto errc = specs[idx].func(aggregate, token.value, false);
                        errc.has_value()) {
                        return BasicParseError<Char>{*errc, token.value};
                    }
                    // Repeating (vector) specs accumulate: never marked
                    // seen, so a positional vector keeps consuming every
                    // positional from its order onward. Named repeats are
                    // unaffected (name matching never consults `seen`).
                    if (!specs[idx].repeating) {
                        seen[idx] = true;
                    }
                    continue;
                }
                // Dequote-overflow errors from the cmdline lexer carry
                // `has_value` as a marker (plain lexer errors never do):
                // report `InvalidFormat`, not `InvalidParam`.
                if (token.kind == detail::BasicToken<Char>::Kind::Error && token.has_value) {
                    return BasicParseError<Char>{ParseErrc::InvalidFormat, token.name};
                }
                return BasicParseError<Char>{ParseErrc::InvalidParam, token.name};
            }

            for (std::size_t i = 0; i < specs.size(); ++i) {
                if (specs[i].is_required && !seen[i]) {
                    // Spec names are narrow immortal; for the wide error
                    // borrow the spec text is ASCII so widening is trivial
                    // — but ParseError must borrow from argv. Fall back to
                    // the first argv element is wrong; instead borrow an
                    // empty view with the right code. (Narrow path borrows
                    // the spec name directly; positionals borrow
                    // `positional_label` since `name` is empty for them.)
                    // Wide stays empty by design (documented in api.md).
                    if constexpr (std::is_same_v<Char, char>) {
                        std::string_view label = specs[i].name.empty()
                            ? specs[i].positional_label
                            : specs[i].name;
                        return BasicParseError<Char>{
                            ParseErrc::MissingRequiredParam,
                            std::basic_string_view<Char>{
                                label.data(), label.size()
                            }
                        };
                    } else {
                        return BasicParseError<Char>{
                            ParseErrc::MissingRequiredParam,
                            std::basic_string_view<Char>{}
                        };
                    }
                }
            }
            return std::nullopt;
        }

        template <typename Struct, typename Style, typename Char, typename Lex>
        std::expected<Struct, BasicParseError<Char>> parse_struct_impl(
        Lex lexer, std::size_t arg_count, BasicLexerConfig<Char> cfg, bool require_args
    ) {
        static constexpr auto specs = detail::describe_params<Struct, Style, Char>();
        // L4 requirements: the schema struct is value-initialized below
        // (`Struct result{}`), and every parsed member is assigned
        // through a splice — so the struct must be
        // default-constructible. Name it instead of leaking the
        // value-init error. (Member assignability — no const/reference
        // members — and default-constructible variant alternatives are
        // documented in `docs/api.md`; their errors already point at
        // the member or alternative.)
        static_assert(
            std::is_default_constructible_v<Struct>,
            detail::not_default_constructible_msg<Struct>()
        );
        // L1 struct blurb: at most one Help, no embedded NUL (member
        // payloads are checked in make_spec above).
        static_assert(
            detail::help_annotations_valid<^^Struct>(), detail::help_msg<^^Struct>()
        );
        // Negation synthesizes spellings (`no-<name>`), so collisions that
        // used to be merely unlikely (e.g. `no_cache` vs. negatable
        // `cache`) are now reachable: fail the build instead of routing
        // by match order.
            static_assert(
                !detail::has_duplicate_spellings<Style>(specs),
            "Duplicate CLI spelling across params: names, shorts, aliases, and "
            "negated names must be unique"
        );
        // Span members model trailing CLI order: the span must be last.
        static_assert(
            detail::span_member_is_last<Struct, Char>(),
            "Span members capture the trailing `--` remainder and must be "
            "the last member of the struct"
        );
        // A repeating positional consumes every positional from its order
        // onward, so anything fillable after one could never receive a
        // value: declare the list last (span members excluded, they
        // capture the `--` remainder instead of the positional fill).
        static_assert(
            !detail::has_shadowed_positional(specs),
            "No positional param may follow a repeating (vector) positional: it "
            "would never receive a value"
        );
        // The subcommand slot owns the trailing argv remainder (dispatch
        // consumes everything from the subcommand token on), so like the
        // span it must come last — and it crowds out anything else that
        // owns trailing tokens: no span member, and no top-level
        // positionals (the first positional token IS the subcommand name).
        static_assert(
            !detail::has_subcommand_member<Struct>() ||
                detail::subcommand_member_is_last<Struct>(),
            "Subcommand variants capture the trailing argv remainder and must be "
            "the last member of the struct"
        );
        static_assert(
            !detail::has_subcommand_member<Struct>() ||
                (!detail::has_span_member<Struct, Char>() &&
                 !detail::has_fillable_positional(specs)),
            "A subcommand variant owns the trailing remainder: no span member and "
            "no top-level positionals alongside it (the first positional token is "
            "the subcommand name)"
        );
        // Per-struct remainder after erasure: the specs table (consteval
        // above), the aggregate, and the subcommand hook when the struct
        // declares a variant member (null otherwise — dispatch never runs
        // then). The token loop itself is shared across all structs.
        Struct                         result{};
        std::array<bool, specs.size()> seen{};
        detail::SubcommandDispatch<Char> dispatch = nullptr;
        if constexpr (detail::has_subcommand_member<Struct>()) {
            dispatch = &detail::dispatch_subcommand_slot<Struct, Style, Char>;
        }
            if (auto err = detail::parse_loop<Char, Lex>(
                    lexer,
                    std::span<detail::BasicParamSpec<Char> const>{
                        specs.data(), specs.size()
                    },
                    &result,
                    std::span<bool>{seen.data(), seen.size()},
                    cfg,
                    arg_count,
                    require_args,
                    detail::has_span_member<Struct, Char>(),
                    dispatch,
                    detail::select_names_equal<Style, Char>()
                )) {
            return std::expected<Struct, BasicParseError<Char>>(
                std::unexpect, err->code, err->argv
            );
        }
        return result;
    }

    /// Engine entry: parses argv (no prog stripping; `parse()` owns that)
    /// into Struct. Zero heap allocation on the success path for non-owning
    /// members; errors borrow the offending argv element (narrow path also
    /// borrows spec names for missing-required).
    /// A `std::span<Char const* const>` member captures the whole `--`
    /// remainder as one contiguous borrow (no allocation); without `--` it
    /// is empty. Under `parse_cmdline` there is no argv to borrow from: a
    /// span member stays empty, and any `--` remainder is
    /// `TrailingArgsNotSupported`.
    /// `require_args=false` skips the empty-invocation check: a dispatched
    /// subcommand may legitimately carry zero further args.
    template <typename Struct, typename Style = GNUStyle, typename Char>
    std::expected<Struct, BasicParseError<Char>> parse_struct(
        std::span<Char const* const> args,
        BasicLexerConfig<Char> cfg = Style::template lexer_config<Char>(),
        bool require_args           = true
    ) {
        // Locate the `--` remainder for span capture using the same rule as
        // the lexer: the first argv element equal to the trailing delimiter.
        // Gated on `has_span_member` so structs without one pay nothing.
        std::span<Char const* const> trailing{};
        if constexpr (detail::has_span_member<Struct, Char>()) {
            if (!cfg.trailing_delimiter.empty()) {
                for (std::size_t i = 0; i < args.size(); ++i) {
                    if (std::basic_string_view<Char>{args[i]} == cfg.trailing_delimiter) {
                        trailing = args.subspan(i + 1);
                        break;
                    }
                }
            }
        }
        auto result = detail::parse_struct_impl<Struct, Style, Char>(
            detail::BasicLexer<Char>{args, cfg}, args.size(), cfg, require_args
        );
        if (result.has_value()) {
            if constexpr (detail::has_span_member<Struct, Char>()) {
                result->[:detail::span_member_of<Struct, Char>():] = trailing;
            }
        }
        return result;
    }

    /// Engine entry: parses a raw command line (`GetCommandLineW()` style)
    /// with no argv array and no vector: splits and lexes in one pass,
    /// still zero-copy. No prog stripping; `parse()` owns that.
    template <typename Struct, typename Style = GNUStyle, typename Char>
    std::expected<Struct, BasicParseError<Char>> parse_cmdline(
        std::basic_string_view<Char> cmdline,
        BasicLexerConfig<Char> cfg = Style::template lexer_config<Char>(),
        bool require_args           = true
    ) {
        // arg_count: count lazily without materializing (empty counts as 0).
        std::size_t n = 0;
        for ([[maybe_unused]] auto arg : detail::BasicWinArgvView<Char>{cmdline}) {
            ++n;
        }
        return detail::parse_struct_impl<Struct, Style, Char>(
            detail::BasicCmdlineLexer<Char>{cmdline, cfg}, n, cfg, require_args
        );
    }

        // Shared subcommand match+parse: Style-decided match of `tok`
        // against the primary cli-case type names and type-level
        // `Alternate` aliases of V's alternatives, then the remainder
        // parses recursively as the alternative. Single implementation
        // for slot dispatch and bare variants; the caller decides what
        // to do with the alternative.
        // `require_args=false`: a bare subcommand token may carry zero args.
        template <typename V, typename Style, typename Char>
        std::expected<V, BasicParseError<Char>> parse_variant_alt(
            std::basic_string_view<Char> tok,
            std::span<Char const* const> rest,
            BasicLexerConfig<Char> cfg
        ) {
            // H7: bare top-level variants get the same name-validity check
            // as member subcommand slots — an unroutable alternative is a
            // build error, not a silent first-match.
            static_assert(
                detail::variant_names_valid<Style, V>(), detail::variant_names_msg<Style, V>()
            );
            // M1: an empty token (explicit `""` argv element) never matches
            // a spelling — it is InvalidSubcommand, not a dispatch.
            if (tok.empty()) {
                return std::expected<V, BasicParseError<Char>>(
                    std::unexpect, ParseErrc::InvalidSubcommand, tok
                );
            }
            static constexpr auto alts = variant_alternatives<V>::infos();
            template for (constexpr auto a : alts) {
                bool named = Style::template names_equal<Char>(
                    subcommand_primary_name<Style, a>(), tok
                );
                if (!named) {
                    for (std::string_view alias : alt_names_of<a>()) {
                        if (Style::template names_equal<Char>(alias, tok)) {
                            named = true;
                            break;
                        }
                    }
                }
            if (named) {
                auto sub = parse_struct<typename[:a:], Style, Char>(rest, cfg, false);
                if (!sub) {
                    return std::expected<V, BasicParseError<Char>>(
                        std::unexpect, sub.error().code, sub.error().argv
                    );
                }
                return V{std::move(*sub)};
            }
        }
        return std::expected<V, BasicParseError<Char>>(
            std::unexpect, ParseErrc::InvalidSubcommand, tok
        );
    }

        template <typename V, typename Style, typename Char>
        std::expected<V, BasicParseError<Char>> parse_variant_alt(
            std::basic_string_view<Char> tok,
            std::basic_string_view<Char> rest,
            BasicLexerConfig<Char> cfg
        ) {
            static_assert(
                detail::variant_names_valid<Style, V>(), detail::variant_names_msg<Style, V>()
            );
            if (tok.empty()) {
                return std::expected<V, BasicParseError<Char>>(
                    std::unexpect, ParseErrc::InvalidSubcommand, tok
                );
            }
            static constexpr auto alts = variant_alternatives<V>::infos();
            template for (constexpr auto a : alts) {
                bool named = Style::template names_equal<Char>(
                    subcommand_primary_name<Style, a>(), tok
                );
                if (!named) {
                    for (std::string_view alias : alt_names_of<a>()) {
                        if (Style::template names_equal<Char>(alias, tok)) {
                            named = true;
                            break;
                        }
                    }
                }
                if (named) {
                    auto sub = parse_cmdline<typename[:a:], Style, Char>(rest, cfg, false);
                if (!sub) {
                    return std::expected<V, BasicParseError<Char>>(
                        std::unexpect, sub.error().code, sub.error().argv
                    );
                }
                return V{std::move(*sub)};
            }
        }
        return std::expected<V, BasicParseError<Char>>(
            std::unexpect, ParseErrc::InvalidSubcommand, tok
        );
    }

    // Bare-variant parse (top-level `std::variant`, no globals): the first
    // token dispatches, the rest parses as the alternative. T is the
    // declared type (`V` or `optional<V>`); V is the unwrapped variant.
    template <typename T, typename V, typename Style, typename Char>
    std::expected<Parsed<T, Char>, BasicParseError<Char>> parse_bare_span(
        std::span<Char const* const> rest,
        std::basic_string_view<Char> prog,
        BasicLexerConfig<Char> cfg
    ) {
        if (rest.empty()) {
            if constexpr (is_optional<T>::value) {
                return Parsed<T, Char>{T{}, prog};
            }
            return std::expected<Parsed<T, Char>, BasicParseError<Char>>(
                std::unexpect, ParseErrc::MissingRequiredParam,
                std::basic_string_view<Char>{}
            );
        }
        auto matched = parse_variant_alt<V, Style, Char>(
            std::basic_string_view<Char>{rest[0]}, rest.subspan(1), cfg
        );
        if (!matched) {
            return std::expected<Parsed<T, Char>, BasicParseError<Char>>(
                std::unexpect, matched.error().code, matched.error().argv
            );
        }
        if constexpr (is_optional<T>::value) {
            return Parsed<T, Char>{T{std::move(*matched)}, prog};
        } else {
            return Parsed<T, Char>{std::move(*matched), prog};
        }
    }

    template <typename T, typename V, typename Style, typename Char>
    std::expected<Parsed<T, Char>, BasicParseError<Char>> parse_bare_cmdline(
        typename detail::BasicWinArgvView<Char>::iterator it,
        bool has_token,
        std::basic_string_view<Char> prog,
        BasicLexerConfig<Char> cfg
    ) {
        if (!has_token) {
            if constexpr (is_optional<T>::value) {
                return Parsed<T, Char>{T{}, prog};
            }
            return std::expected<Parsed<T, Char>, BasicParseError<Char>>(
                std::unexpect, ParseErrc::MissingRequiredParam,
                std::basic_string_view<Char>{}
            );
        }
        // `it` points at the subcommand token itself (no lexer has consumed
        // ahead of us, unlike member dispatch): step past it so the
        // remainder starts at the subcommand's first arg. Safe at the end
        // (yields empty, which `require_args=false` accepts).
        if (it.overflow()) {
            return std::expected<Parsed<T, Char>, BasicParseError<Char>>(
                std::unexpect, ParseErrc::InvalidFormat, it.raw()
            );
        }
        std::basic_string_view<Char> tok = *it;
        ++it;
        auto matched = parse_variant_alt<V, Style, Char>(tok, it.remaining(), cfg);
        if (!matched) {
            return std::expected<Parsed<T, Char>, BasicParseError<Char>>(
                std::unexpect, matched.error().code, matched.error().argv
            );
        }
        if constexpr (is_optional<T>::value) {
            return Parsed<T, Char>{T{std::move(*matched)}, prog};
        } else {
            return Parsed<T, Char>{std::move(*matched), prog};
        }
    }

    } // namespace detail

    /// Top-level entry point: strips the program name (`argv[0]` / first
    /// cmdline token, borrowed into the response) and parses the rest.
    /// `T` is a struct (plain, or holding the subcommand variant) or a
    /// bare `std::variant<...>` — optionally `optional` — dispatching on
    /// the first token with no globals. One rule everywhere: `parse()`
    /// owns prog handling; the engine underneath never sees it.
    template <typename T, typename Style = GNUStyle, typename Char>
    std::expected<Parsed<T, Char>, BasicParseError<Char>> parse(
        std::span<Char const* const> args,
        BasicLexerConfig<Char> cfg = Style::template lexer_config<Char>()
    ) {
        static_assert(std::is_class_v<T>, "parse() takes a struct or a variant");
        if (args.empty() || args.front() == nullptr) {
            return std::expected<Parsed<T, Char>, BasicParseError<Char>>(
                std::unexpect, ParseErrc::NoArguments, std::basic_string_view<Char>{}
            );
        }
        std::basic_string_view<Char> prog{args[0]};
        std::span<Char const* const> rest = args.subspan(1);
        using V = typename detail::subcommand_variant_of<T>::type;
        if constexpr (detail::is_variant<V>::value) {
            return detail::parse_bare_span<T, V, Style, Char>(rest, prog, cfg);
        } else {
            auto result = detail::parse_struct<T, Style, Char>(rest, cfg);
            if (!result) {
                return std::expected<Parsed<T, Char>, BasicParseError<Char>>(
                    std::unexpect, result.error().code, result.error().argv
                );
            }
            return Parsed<T, Char>{std::move(*result), prog};
        }
    }

    /// `main`/`wmain` form: `parse<T>(argc, argv)`. `Char` deduces from
    /// `argv`; `prog` borrows `argv[0]`.
    template <typename T, typename Style = GNUStyle, typename Char>
    std::expected<Parsed<T, Char>, BasicParseError<Char>> parse(
        int argc,
        Char const* const* argv,
        BasicLexerConfig<Char> cfg = Style::template lexer_config<Char>()
    ) {
        if (argc <= 0 || argv == nullptr) {
            return std::expected<Parsed<T, Char>, BasicParseError<Char>>(
                std::unexpect, ParseErrc::NoArguments, std::basic_string_view<Char>{}
            );
        }
        return parse<T, Style, Char>(
            std::span<Char const* const>{argv, static_cast<std::size_t>(argc)}, cfg
        );
    }

    /// Raw-command-line form (`GetCommandLineW()` style): the first token
    /// is `prog`, the rest parses (and dispatches) as usual.
    template <typename T, typename Style = GNUStyle, typename Char>
    std::expected<Parsed<T, Char>, BasicParseError<Char>> parse(
        std::basic_string_view<Char> cmdline,
        BasicLexerConfig<Char> cfg = Style::template lexer_config<Char>()
    ) {
        static_assert(std::is_class_v<T>, "parse() takes a struct or a variant");
        detail::BasicWinArgvView<Char> view{cmdline};
        auto                   it = view.begin();
        if (it == std::default_sentinel) {
            return std::expected<Parsed<T, Char>, BasicParseError<Char>>(
                std::unexpect, ParseErrc::NoArguments, std::basic_string_view<Char>{}
            );
        }
        if (it.overflow()) {
            return std::expected<Parsed<T, Char>, BasicParseError<Char>>(
                std::unexpect, ParseErrc::InvalidFormat, it.raw()
            );
        }
        std::basic_string_view<Char> prog = *it;
        ++it;
        using V = typename detail::subcommand_variant_of<T>::type;
        if constexpr (detail::is_variant<V>::value) {
            return detail::parse_bare_cmdline<T, V, Style, Char>(
                it, it != std::default_sentinel, prog, cfg
            );
        } else {
            auto result = detail::parse_cmdline<T, Style, Char>(it.remaining(), cfg);
            if (!result) {
                return std::expected<Parsed<T, Char>, BasicParseError<Char>>(
                    std::unexpect, result.error().code, result.error().argv
                );
            }
            return Parsed<T, Char>{std::move(*result), prog};
        }
    }
} // namespace reopts
