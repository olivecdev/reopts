#pragma once

//   SPDX-FileCopyrightText: 2026 Carlos Nihelton <cn@olivec.dev>
//   SPDX-License-Identifier: Apache-2.0
//

#include "reopts/detail/chunk_words_view.hpp"
#include "reopts/lexer.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <concepts>
#include <expected>
#include <meta>
#include <optional>
#include <ranges>
#include <spanstream>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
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

    template <typename T>
    struct is_vector : std::false_type {};

    template <typename T>
    struct is_vector<std::vector<T>> : std::true_type {};

    /// Trailing-args capture: exactly `std::span<Char const* const>`.
    /// Pure partial-matching on the resolved member type: no `requires`,
    /// no `::element_type` naming. (Those forms mis-evaluate to false for
    /// span members inside the describe/make_spec consteval cascade — a
    /// GCC reflection quirk — while plain specialization matching, like
    /// `is_vector`/`is_optional` above, evaluates correctly.)
    template <typename T, typename Char>
    struct is_trailing_span : std::false_type {};

    template <typename Char, std::size_t Extent>
    struct is_trailing_span<std::span<Char const* const, Extent>, Char> : std::true_type {};

    /// Trailing-args capture: does the member borrow the contiguous `--`
    /// remainder, i.e. is it exactly `std::span<Char const* const>`?
    /// Takes the member's reflection info; detection itself is pure
    /// partial-matching on the resolved type (see `is_trailing_span`).
    template <std::meta::info Member, typename Char>
    consteval bool member_is_trailing_span() {
        return is_trailing_span<typename[:type_of(Member):], Char>::value;
    }

    template <typename T>
    struct is_optional : std::false_type {};

    template <typename T>
    struct is_optional<std::optional<T>> : std::true_type {};

    /// Presence-only flag detection: plain `bool` or `std::optional<bool>`.
    /// Other types (including `std::vector<bool>`) are value params.
    template <typename T>
    struct is_bool_flag : std::is_same<T, bool> {};

    template <typename T>
    struct is_bool_flag<std::optional<T>> : std::is_same<T, bool> {};

    template <typename T>
    struct is_variant : std::false_type {};

    template <typename... Ts>
    struct is_variant<std::variant<Ts...>> : std::true_type {};

    // Subcommand slots may be optional (`std::optional<std::variant<...>>`
    // makes the subcommand itself optional); unwrap one optional layer to
    // reach the variant for alternative enumeration.
    template <typename T>
    struct subcommand_variant_of {
        using type = T;
    };

    template <typename T>
    struct subcommand_variant_of<std::optional<T>> {
        using type = T;
    };

    template <typename V>
    struct variant_alternatives;

    template <typename... Ts>
    struct variant_alternatives<std::variant<Ts...>> {
        static consteval auto infos() {
            return std::array<std::meta::info, sizeof...(Ts)>{^^Ts...};
        }
    };

    template <typename T>
    concept parseable_from_chars = requires(std::string_view str, T& value) {
        {
            std::from_chars(str.data(), str.data() + str.size(), value)
        } -> std::same_as<std::from_chars_result>;
    };

    namespace detail {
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
                if (src[i] > static_cast<Char>(127)) {
                    return false;
                }
                dst[i] = static_cast<char>(src[i]);
            }
            out_len = src.size();
            return true;
        }
    } // namespace detail

    /// Generic value parser over `basic_string_view<C>`. Narrow (`char`)
    /// uses `from_chars` directly; wide (`wchar_t`) transcodes ASCII through
    /// a stack buffer (no heap) and reuses the narrow path for arithmetic,
    /// while string-like/bool/enum compare natively.
    template <typename T, typename Char>
    constexpr std::expected<T, ParseErrc> parse_value(std::basic_string_view<Char> str) {
        if (str.empty()) {
            if constexpr (is_optional<T>::value) {
                return std::nullopt;
            } else {
                return std::unexpected(ParseErrc::EmptyValue);
            }
        }
        // Transparent borrow for the matching view type.
        if constexpr (std::is_same_v<T, std::basic_string_view<Char>>) {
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
        } else if constexpr (parseable_from_chars<T>) {
            if constexpr (std::is_same_v<Char, char>) {
                T value{};
                auto [ptr, ec] = std::from_chars(str.data(), str.data() + str.size(), value);
                if (ec == std::errc{} && ptr == str.data() + str.size()) {
                    return value;
                } else {
                    return std::unexpected(ParseErrc::InvalidFormat);
                }
            } else {
                // Wide arithmetic: ASCII-only stack transcode, then from_chars.
                char        buf[64] = {};
                std::size_t n       = 0;
                if (!detail::narrow_copy(str, buf, n)) {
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
        } else if constexpr (is_optional<T>::value) {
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
                "types need char parsing, wide string types need wchar_t parsing"
            );
        }
    }

    // Narrow convenience: keeps `parse_value<T>("...")` working with literals.
    template <typename T>
    constexpr std::expected<T, ParseErrc> parse_value(std::string_view str) {
        return parse_value<T, char>(str);
    }

    template <typename T>
    concept is_chrono_parseable = requires(std::ispanstream& is, char const* fmt, T& value) {
        { std::chrono::from_stream(is, fmt, value) } -> std::same_as<std::istream&>;
    };

    template <is_chrono_parseable T, typename Char>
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

    /// GNU-style CLI: `--long`/`-s`, `=` separator, `--` trailing.
    /// Models `CliStyle` for both `char` and `wchar_t` (narrow specs are
    /// ASCII; wide tokens match via widening, still allocation-free).
    struct GNUStyle {
        template <typename Char>
        static constexpr BasicLexerConfig<Char> lexer_config() {
            if constexpr (std::is_same_v<Char, char>) {
                return BasicLexerConfig<Char>{
                    .long_prefix           = "--",
                    .short_prefix          = '-',
                    .param_value_separator = '=',
                    .trailing_delimiter    = "--",
                };
            } else {
                return BasicLexerConfig<Char>{
                    .long_prefix           = L"--",
                    .short_prefix          = L'-',
                    .param_value_separator = L'=',
                    .trailing_delimiter    = L"--",
                };
            }
        }

        static constexpr std::string convert_identifier_to_cli_case(std::string_view identifier) {
            std::string out;
            bool        first = true;
            for (auto word : identifier | detail::chunk_words) {
                if (!first) {
                    out += '-';
                }
                first = false;
                for (char c : word) {
                    out += (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
                }
            }
            return out;
        }

        static constexpr std::wstring convert_identifier_to_cli_case(std::wstring_view identifier) {
            std::wstring out;
            bool         first = true;
            for (auto word : identifier | detail::chunk_words) {
                if (!first) {
                    out += L'-';
                }
                first = false;
                for (wchar_t c : word) {
                    out += (c >= L'A' && c <= L'Z') ? static_cast<wchar_t>(c - L'A' + L'a') : c;
                }
            }
            return out;
        }

        /// Negation prefix for negatable bools (`--no-sync`): ASCII by
        /// construction, so wide tokens match via ASCII widening. Empty
        /// would mean the style offers no negation at all.
        template <typename Char>
        static constexpr std::basic_string_view<Char> negation_prefix() {
            if constexpr (std::is_same_v<Char, char>) {
                return std::string_view{"no-"};
            } else {
                return std::wstring_view{L"no-"};
            }
        }
    };

    static_assert(NamingStyle<GNUStyle, char>);
    static_assert(NamingStyle<GNUStyle, wchar_t>);
    static_assert(CliStyle<GNUStyle, char>);
    static_assert(CliStyle<GNUStyle, wchar_t>);

    /// Annotations
    struct Short {
        char name;
    };

    /// Alternate long spelling, e.g. `[[=reopts::Alternate{"verbose"}]]`.
    /// A fixed char array (not `string_view`): annotations must be
    /// structural, and `string_view` is not (private members). Mirrors
    /// `Format`; overlong literals fail at the use site.
    struct Alternate {
        char name[64];
    };

    struct Positional {};

    static constexpr auto Pos = Positional{};

    struct Counter {};

    static constexpr auto Count = Counter{};

    /// Opt-in for `bool` (or `std::optional<bool>`) members that accept an
    /// explicit value (`--sync=false`, `--sync false`) in addition to bare
    /// presence (`--sync` means `true`). Plain bools are presence-only
    /// flags: they never consume a following argument and reject `=value`.
    struct ExplicitValue {};

    static constexpr auto Explicit = ExplicitValue{};

    /// Opt-in negation for `bool` (or `std::optional<bool>`) members:
    /// `--no-<name>` sets `false`. The `no-` prefix itself lives in the
    /// CLI style (`Style::negation_prefix`), not here; the negated form
    /// never takes a value.
    struct Negatable {};

    static constexpr auto No = Negatable{};

    /// Format string for chrono members, e.g.
    /// `[[=reopts::Format{"%Y-%m-%d"}]] std::chrono::sys_days date;`.
    /// A fixed char array (not `string_view`): annotations must be
    /// structural, and `string_view` is not. Overlong literals fail at the
    /// use site; the array is zero-padded, so the format is always
    /// null-terminated for `from_stream`.
    struct Format {
        char fmt[64];
    };

    /// Help text for a member or the struct itself, e.g.
    /// `[[=reopts::Help{"repeatable include path"}]]` or
    /// `struct [[=reopts::Help{"does things"}]] Tool {...};`.
    /// A fixed char array (not `string_view`): annotations must be
    /// structural, and `string_view` is not. Mirrors `Format`/`Alternate`;
    /// overlong literals fail at the use site. The stored source string is
    /// a msgid: `help_message` passes it through the caller's translator
    /// (identity by default), so localization needs no library coupling —
    /// bring your own `gettext` wrapper.
    struct Help {
        char text[256];
    };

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

    namespace detail {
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
    } // namespace detail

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
        ParseErrc (*func)(
            void* aggregate, std::basic_string_view<Char> value, bool negated
        ) = nullptr;

        constexpr bool is_positional() const {
            return name.empty() && short_names.empty() && alt_names.empty();
        }
    };

    using ParamSpec  = BasicParamSpec<char>;
    using WParamSpec = BasicParamSpec<wchar_t>;

    namespace detail {
        template <typename Struct, std::meta::info Member, typename Char>
        ParseErrc assign_named(
            void* aggregate, std::basic_string_view<Char> value, bool /*negated*/
        ) {
            using MemberType = typename[:type_of(Member):];
            auto result      = parse_value<MemberType, Char>(value);
            if (!result) {
                return result.error();
            }
            static_cast<Struct*>(aggregate)->[:Member:] = result.value();
            return ParseErrc{};
        }

        template <typename Struct, std::meta::info Member, typename Char>
        ParseErrc assign_counter(
            void* aggregate, std::basic_string_view<Char>, bool /*negated*/
        ) {
            ++(static_cast<Struct*>(aggregate)->[:Member:]);
            return ParseErrc{};
        }

        // Repeated named option (`--inc=a --inc b`): parse one element and
        // append. Each occurrence behaves like a scalar (attached or spaced
        // value); repeats accumulate instead of overwriting. Never required,
        // never negatable, never positional-multi (one fill like scalars).
        template <typename Struct, std::meta::info Member, typename Char>
        ParseErrc assign_append(
            void* aggregate, std::basic_string_view<Char> value, bool /*negated*/
        ) {
            using Vec    = typename[:type_of(Member):];
            using Elem   = typename Vec::value_type;
            auto result  = parse_value<Elem, Char>(value);
            if (!result) {
                return result.error();
            }
            static_cast<Struct*>(aggregate)->[:Member:].push_back(std::move(result.value()));
            return ParseErrc{};
        }

        // Defensive only: span specs never match (empty name, skipped in
        // positional fill); the `--` remainder is assigned directly.
        template <typename Struct, std::meta::info Member, typename Char>
        ParseErrc assign_span_capture(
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
        ParseErrc assign_flag(
            void* aggregate, std::basic_string_view<Char>, bool negated
        ) {
            static_cast<Struct*>(aggregate)->[:Member:] = !negated;
            return ParseErrc{};
        }

        // Chrono member with `[[=Format{"..."}]]`: the format is read
        // constevally from the annotation (no spec/signature change needed
        // — `Member` is a template parameter here); values parse via the
        // two-arg `parse_value`.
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
        // Bool with [[=ExplicitValue]]: bare presence means `true` (or
        // `false` when negated), an attached or spaced value parses as a
        // bool literal.
        template <typename Struct, std::meta::info Member, typename Char>
        ParseErrc assign_explicit_bool(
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
            } else if constexpr (is_vector<MemberType>::value) {
                return &assign_append<Struct, Member, Char>;
            } else if constexpr (is_chrono_parseable<MemberType>) {
                return &assign_chrono<Struct, Member, Char>;
            } else {
                return &assign_named<Struct, Member, Char>;
            }
        }

        template <typename Style, std::meta::info Member>
        consteval std::string_view cli_name_of() {
            constexpr std::string_view id = std::meta::identifier_of(Member);
            constexpr std::size_t      n  = Style::convert_identifier_to_cli_case(id).size();
            return std::string_view{
                std::define_static_string(Style::convert_identifier_to_cli_case(id)), n
            };
        }

        // Synthesized `--<negation_prefix><name>` spelling for
        // `[[=Negatable]]` bools. Narrow immortal storage like `cli_name_of`
        // (the prefix is ASCII by construction); wide tokens match via
        // ASCII widening. The concatenated string is only ever a temporary
        // feeding `define_static_string` — never a named constexpr
        // variable, since `std::string` is not a literal type.
        template <typename Style, std::meta::info Member>
        consteval std::string_view negated_cli_name_of() {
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

        // One `[[=Alternate{"..."}]]` spelling as an immortal view (helper:
        // keeps local declarations out of the `template for` body below,
        // which GCC's template-body handling rejects). The extract result
        // is bound to a named constexpr local: a view straight off the
        // prvalue would dangle at the semicolon.
        template <std::meta::info Ann>
        consteval std::string_view alt_view_of() {
            constexpr auto ann = std::meta::extract<Alternate>(Ann);
            std::string_view raw{ann.name};
            return std::string_view{
                std::define_static_string(std::string{raw}), raw.size()};
        }

        // Backing array for `alt_names_of`, built by pack expansion (no
        // mutation: mutated consteval locals are not usable in constant
        // expressions on this toolchain).
        template <std::meta::info Member, std::size_t... Is>
        consteval std::array<std::string_view, sizeof...(Is)> alt_array_impl(
            std::index_sequence<Is...>
        ) {
            static constexpr auto found = std::define_static_array(
                std::meta::annotations_of_with_type(Member, ^^Alternate)
            );
            return {alt_view_of<found[Is]>()...};
        }

        // `[[=Alternate{"..."}]]` spellings as immortal views over immortal
        // strings (annotations are structural but not storage). The backing
        // array is a function-local `static constexpr`: `define_static_array`
        // only accepts structural element types, and `string_view` is not
        // one — but a plain `static constexpr` array of literal type is.
        template <std::meta::info Member>
        consteval std::span<std::string_view const> alt_names_of() {
            static constexpr auto found = std::define_static_array(
                std::meta::annotations_of_with_type(Member, ^^Alternate)
            );
            if constexpr (found.size() == 0) {
                return {};
            } else {
                static constexpr auto stored =
                    alt_array_impl<Member>(std::make_index_sequence<found.size()>{});
                return std::span<std::string_view const>{stored};
            }
        }

        // True for the subcommand slot: a `std::variant<...>` member (or
        // `std::optional` thereof, making the subcommand optional). Pure
        // type matching like `is_vector` — no `requires` naming (see the
        // `is_trailing_span` note on GCC reflection quirks).
        template <std::meta::info Member>
        consteval bool member_is_subcommand() {
            using MemberType = typename[:type_of(Member):];
            using Variant    = typename subcommand_variant_of<MemberType>::type;
            return is_variant<Variant>::value;
        }

        // The variant type behind the slot (optional already unwrapped).
        template <std::meta::info Member>
        consteval auto subcommand_alternatives() {
            using MemberType = typename[:type_of(Member):];
            using Variant    = typename subcommand_variant_of<MemberType>::type;
            return variant_alternatives<Variant>::infos();
        }

        // Primary subcommand name: cli-case of the alternative's type name
        // (`ShowStatus` → `show-status`). Immortal narrow storage, same
        // pattern as `cli_name_of`.
        template <typename Style, std::meta::info Alt>
        consteval std::string_view subcommand_primary_name() {
            constexpr std::string_view id = std::meta::identifier_of(Alt);
            constexpr std::size_t      n  = Style::convert_identifier_to_cli_case(id).size();
            return std::string_view{
                std::define_static_string(Style::convert_identifier_to_cli_case(id)), n
            };
        }

        // One ordered pair of distinct alternatives: primary-vs-primary,
        // primary-vs-alias, alias-vs-alias. Empty spellings never collide
        // (mirrors `spec_spellings_overlap`).
        template <typename Style, std::meta::info A, std::meta::info B>
        consteval bool subcommand_pair_unique() {
            if (subcommand_primary_name<Style, A>() == subcommand_primary_name<Style, B>()) {
                return false;
            }
            for (std::string_view x : alt_names_of<A>()) {
                if (!x.empty() && x == subcommand_primary_name<Style, B>()) {
                    return false;
                }
                for (std::string_view y : alt_names_of<B>()) {
                    if (!x.empty() && !y.empty() && x == y) {
                        return false;
                    }
                }
            }
            for (std::string_view y : alt_names_of<B>()) {
                if (!y.empty() && y == subcommand_primary_name<Style, A>()) {
                    return false;
                }
            }
            return true;
        }

        // Primary names plus type-level `[[=Alternate{"..."}]]` aliases must
        // be unique across alternatives: dispatch is an exact match, so a
        // collision would be silently unroutable. Nested `template for`
        // keeps every compared info a constant expression (a runtime index
        // into the array is not); a command never collides with itself.
        template <typename Style, std::meta::info Member>
        consteval bool subcommand_names_unique() {
            static constexpr auto alts = subcommand_alternatives<Member>();
            bool ok                    = true;
            template for (constexpr auto a : alts) {
                template for (constexpr auto b : alts) {
                    if constexpr (!std::is_same_v<typename[:a:], typename[:b:]>) {
                        ok = ok && subcommand_pair_unique<Style, a, b>();
                    }
                }
            }
            return ok;
        }

        template <typename Struct>
        consteval bool has_subcommand_member() {
            static constexpr auto ctx = std::meta::access_context::current();
            static constexpr auto members =
                std::define_static_array(std::meta::nonstatic_data_members_of(^^Struct, ctx));
            bool found = false;
            template for (constexpr auto m : members) {
                if constexpr (member_is_subcommand<m>()) {
                    found = true;
                }
            }
            return found;
        }

        // The slot's reflection info for the post-dispatch direct
        // assignment. Self-enforcing: two subcommands cannot exist.
        template <typename Struct>
        consteval std::meta::info subcommand_member_of() {
            static constexpr auto ctx = std::meta::access_context::current();
            static constexpr auto members =
                std::define_static_array(std::meta::nonstatic_data_members_of(^^Struct, ctx));
            std::size_t count = 0;
            template for (constexpr auto m : members) {
                if constexpr (member_is_subcommand<m>()) {
                    ++count;
                }
            }
            if (count != 1) {
                throw "reopts structs support at most one subcommand variant";
            }
            template for (constexpr auto m : members) {
                if constexpr (member_is_subcommand<m>()) {
                    return m;
                }
            }
            throw "unreachable: subcommand counted but not found";
        }

        // The variant owns the trailing argv remainder, so like the span it
        // must come last. Vacuous without a subcommand member.
        template <typename Struct>
        consteval bool subcommand_member_is_last() {
            static constexpr auto ctx = std::meta::access_context::current();
            static constexpr auto members =
                std::define_static_array(std::meta::nonstatic_data_members_of(^^Struct, ctx));
            std::size_t idx = 0;
            bool        any = false;
            std::size_t i   = 0;
            template for (constexpr auto m : members) {
                if constexpr (member_is_subcommand<m>()) {
                    idx = i;
                    any = true;
                }
                ++i;
            }
            return !any || idx + 1 == members.size();
        }

        // Alternative infos for the struct's slot (for dispatch matching).
        template <typename Struct>
        consteval auto subcommand_alternatives_of() {
            return subcommand_alternatives<subcommand_member_of<Struct>()>();
        }

        // Short chars must survive the lexer round-trip: ASCII alnum keeps
        // them clear of prefixes, separators, and the `-`/`--` machinery
        // (all non-alnum by construction).
        template <std::meta::info Member>
        consteval bool short_chars_valid() {
            static constexpr auto found =
                std::define_static_array(std::meta::annotations_of_with_type(Member, ^^Short));
            bool ok = true;
            template for (constexpr auto a : found) {
                char c         = std::meta::extract<Short>(a).name;
                bool alnum     = (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') ||
                             (c >= 'a' && c <= 'z');
                ok             = ok && alnum;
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
        template <typename Struct, typename Style, std::meta::info Member, typename Char>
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
                .is_required  = false,
                .is_counter   = false,
                .takes_value  = false,
                .explicit_bool = false,
                .negated_name = std::string_view{},
                .is_span      = true,
                .is_subcommand = false,
                .repeating    = false,
                .func         = &assign_span_capture<Struct, Member, Char>,
            };
        }

        template <typename Struct, typename Style, std::meta::info Member, typename Char>
        consteval BasicParamSpec<Char> make_spec_for(std::false_type /*is_span*/) {
            using MemberType       = typename[:type_of(Member):];
            constexpr bool counter = is_counter(Member);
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
                    .func        = select_setter<Struct, Member, Char>(),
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
                    .func = select_setter<Struct, Member, Char>(),
                };
            }
        }

        // Subcommand arm of `make_spec`, selected by overload resolution on
        // the tag (same GCC discard-arm quirk as the span arm: an `if
        // constexpr` here would instantiate `select_setter` for the variant
        // member, hitting the `parse_value` static_assert). The false arm
        // continues into the existing span routing above.
        template <typename Struct, typename Style, std::meta::info Member, typename Char>
        consteval BasicParamSpec<Char> make_spec_sub(std::true_type /*is_subcommand*/) {
            static_assert(
                !is_positional(Member) && !is_counter(Member) &&
                    !has_explicit_value(Member) && !is_negatable(Member) &&
                    !has_short_names(Member) && !has_alt_names(Member) &&
                    !has_format(Member),
                "subcommand variants take no param annotations; annotate the alternative structs instead"
            );
            static_assert(
                subcommand_names_unique<Style, Member>(),
                "Subcommand names (primary cli-case type names and Alternate aliases) must be unique"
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
                .func         = nullptr,
            };
        }

        template <typename Struct, typename Style, std::meta::info Member, typename Char>
        consteval BasicParamSpec<Char> make_spec_sub(std::false_type /*is_subcommand*/) {
            using MemberType       = typename[:type_of(Member):];
            constexpr bool span_member =
                member_is_trailing_span<Member, char>() || member_is_trailing_span<Member, wchar_t>();
            return make_spec_for<Struct, Style, Member, Char>(std::bool_constant<span_member>{});
        }

        template <typename Struct, typename Style, std::meta::info Member, typename Char>
        consteval BasicParamSpec<Char> make_spec() {
            using MemberType       = typename[:type_of(Member):];
            constexpr bool counter = is_counter(Member);
            constexpr bool boolean = is_bool_flag<MemberType>::value;
            constexpr bool explicit_value = has_explicit_value(Member);
            constexpr bool negatable = is_negatable(Member);
            constexpr bool chrono_member = is_chrono_parseable<MemberType>;
            static_assert(
                !explicit_value || boolean,
                "ExplicitValue applies only to bool (or optional<bool>) members"
            );
            static_assert(
                !chrono_member || has_format(Member),
                "Chrono members need a format: [[=reopts::Format{\"%Y-%m-%d\"}]]"
            );
            static_assert(
                !has_format(Member) || chrono_member,
                "Format applies only to chrono types"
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
                "Short option chars must be ASCII alphanumeric"
            );
            // Span capture is structural (which member, which width), not a
            // value annotation: route to the span arm before the
            // positional/named split. The subcommand slot routes first
            // (same discarded-arm quirk as the span: tag dispatch, not `if
            // constexpr`, keeps `select_setter` uninstantiated for it).
            return make_spec_sub<Struct, Style, Member, Char>(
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

        // Whether `Struct` captures the `--` remainder into a span member.
        // Gates all span handling (including the extra argv pre-scan), so
        // structs without one pay nothing.
        template <typename Struct>
        consteval bool has_span_member() {
            static constexpr auto ctx = std::meta::access_context::current();
            static constexpr auto members =
                std::define_static_array(std::meta::nonstatic_data_members_of(^^Struct, ctx));
            bool found = false;
            template for (constexpr auto m : members) {
                if constexpr (member_is_trailing_span<m, char>() || member_is_trailing_span<m, wchar_t>()) {
                    found = true;
                }
            }
            return found;
        }

        // The span member's reflection info for the post-parse direct
        // assignment. Self-enforcing: two `--` remainders cannot exist.
        template <typename Struct>
        consteval std::meta::info span_member_of() {
            static constexpr auto ctx = std::meta::access_context::current();
            static constexpr auto members =
                std::define_static_array(std::meta::nonstatic_data_members_of(^^Struct, ctx));
            std::size_t count = 0;
            template for (constexpr auto m : members) {
                if constexpr (member_is_trailing_span<m, char>() || member_is_trailing_span<m, wchar_t>()) {
                    ++count;
                }
            }
            if (count != 1) {
                throw "reopts structs support at most one span member";
            }
            template for (constexpr auto m : members) {
                if constexpr (member_is_trailing_span<m, char>() || member_is_trailing_span<m, wchar_t>()) {
                    return m;
                }
            }
            throw "unreachable: span member counted but not found";
        }

        // Span members model trailing CLI order, so the span must be the
        // last member of the struct. Vacuous without a span member.
        template <typename Struct>
        consteval bool span_member_is_last() {
            static constexpr auto ctx = std::meta::access_context::current();
            static constexpr auto members =
                std::define_static_array(std::meta::nonstatic_data_members_of(^^Struct, ctx));
            std::size_t span_idx = 0;
            bool        any      = false;
            std::size_t i        = 0;
            template for (constexpr auto m : members) {
                if constexpr (member_is_trailing_span<m, char>() || member_is_trailing_span<m, wchar_t>()) {
                    span_idx = i;
                    any      = true;
                }
                ++i;
            }
            return !any || span_idx + 1 == members.size();
        }

        // True when two specs claim the same spelling through any of
        // their names, aliases, or synthesized negated names. Empty
        // spellings (e.g. positional specs' names) never collide. Shorts
        // live in their own single-dash namespace: only short-vs-short
        // collisions matter (`-v` vs `--v` are different spellings).
        template <typename Char>
        consteval bool spec_spellings_overlap(
            BasicParamSpec<Char> const& a, BasicParamSpec<Char> const& b
        ) {
            auto eq = [](std::string_view x, std::string_view y) constexpr {
                return !x.empty() && x == y;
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
                    if (!alt.empty() && alt == balt) {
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

        template <typename Char, std::size_t N>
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
                    if (spec_spellings_overlap(specs[i], specs[j])) {
                        return true;
                    }
                }
            }
            return false;
        }
    } // namespace detail

    template <typename Struct, typename Style, typename Char, typename Lex>
    std::expected<Struct, BasicParseError<Char>> parse_struct_impl(
        Lex lexer, std::size_t arg_count, BasicLexerConfig<Char> cfg, bool require_args
    ) {
        static constexpr auto specs = detail::describe_params<Struct, Style, Char>();
        // Negation synthesizes spellings (`no-<name>`), so collisions that
        // used to be merely unlikely (e.g. `no_cache` vs. negatable
        // `cache`) are now reachable: fail the build instead of routing
        // by match order.
        static_assert(
            !detail::has_duplicate_spellings(specs),
            "Duplicate CLI spelling across params: names, shorts, aliases, and "
            "negated names must be unique"
        );
        // Span members model trailing CLI order: the span must be last.
        static_assert(
            detail::span_member_is_last<Struct>(),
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
                (!detail::has_span_member<Struct>() &&
                 !detail::has_fillable_positional(specs)),
            "A subcommand variant owns the trailing remainder: no span member and "
            "no top-level positionals alongside it (the first positional token is "
            "the subcommand name)"
        );
        // The top-level invocation needs at least the program name, but a
        // dispatched subcommand may legitimately carry zero further args
        // (`tool add` with all-defaulted `Add`): recursion passes false.
        if (require_args && arg_count == 0) {
            return std::expected<Struct, BasicParseError<Char>>(
                std::unexpect, ParseErrc::NoArguments, std::basic_string_view<Char>{}
            );
        }

        Struct                              result{};
        std::array<bool, specs.size()>      seen{};
        for (auto it = lexer.begin(); it != lexer.end(); ++it) {
            BasicToken<Char>            token = *it;
            // Shared delivery for long and short named matches: negated
            // `=value` rejection, presence-vs-value dispatch, spaced-value
            // lookahead, func call, seen marking. Single shorts reuse it
            // with negated=false; cluster chars call it per char (bare
            // presence) or with the rest-of-token as the value. `has_val`
            // and `err` let clusters override the token's own flags/views.
            // Returns the error to propagate, if any (else the caller
            // `continue`s the outer token loop).
            auto deliver = [&](auto spec, bool negated, std::basic_string_view<Char> val,
                               bool has_val, std::basic_string_view<Char> err)
                -> std::optional<BasicParseError<Char>> {
                // The negated form never takes a value (`--no-sync=x` is
                // not double negation, it is an error).
                if (negated && has_val) {
                    return BasicParseError<Char>{ParseErrc::InvalidFormat, err};
                }
                // Presence-only params (counters, plain bool flags): bare
                // presence carries the value, `=value` is rejected, and the
                // next argument is never consumed. The lexer stays
                // type-ignorant; the spec decides here in the parser. The
                // same func delivers true/false via the `negated` bit.
                if (spec->is_counter || !spec->takes_value) {
                    if (has_val) {
                        return BasicParseError<Char>{ParseErrc::InvalidFormat, err};
                    }
                    if (auto errc = spec->func(&result, val, negated); errc != ParseErrc{}) {
                        return BasicParseError<Char>{errc, err};
                    }
                    seen[static_cast<std::size_t>(spec - specs.begin())] = true;
                    return std::nullopt;
                }
                // Negated value-taking bools (`[[=Explicit]] [[=No]]`)
                // behave like bare presence: no lookahead theft.
                if (!has_val && !negated) {
                    auto nxt = it;
                    ++nxt;
                    if (nxt != lexer.end() && nxt->kind == BasicToken<Char>::Kind::Positional) {
                        ++it;
                        val = it->value;
                    }
                }
                if (auto errc = spec->func(&result, val, negated); errc != ParseErrc{}) {
                    return BasicParseError<Char>{errc, err};
                }
                seen[static_cast<std::size_t>(spec - specs.begin())] = true;
                return std::nullopt;
            };
            if (token.kind == BasicToken<Char>::Kind::NamedParam) {
                auto spec = std::ranges::find_if(specs, [&](auto const& s) {
                    if (s.is_positional() || s.is_subcommand) {
                        return false;
                    }
                    if (detail::ascii_equal(s.name, token.name)) {
                        return true;
                    }
                    return std::ranges::any_of(s.alt_names, [&](std::string_view alt) {
                        return detail::ascii_equal(alt, token.name);
                    });
                });
                // Second pass: negated spelling (`--no-sync`) of a
                // `[[=Negatable]]` bool. Explicit members always win
                // because the first pass runs first.
                bool negated = false;
                if (spec == specs.end()) {
                    spec = std::ranges::find_if(specs, [&](auto const& s) {
                        return !s.is_subcommand && !s.negated_name.empty() &&
                               detail::ascii_equal(s.negated_name, token.name);
                    });
                    negated = (spec != specs.end());
                }
                if (spec == specs.end()) {
                    return std::expected<Struct, BasicParseError<Char>>(
                        std::unexpect, ParseErrc::InvalidParam, token.name
                    );
                }
                if (auto err =
                        deliver(spec, negated, token.value, token.has_value, token.name)) {
                    return std::expected<Struct, BasicParseError<Char>>(
                        std::unexpect, err->code, err->argv
                    );
                }
                continue;
            }
            if (token.kind == BasicToken<Char>::Kind::ShortNamedParam) {
                // Single shorts reuse the long path verbatim (negation stays
                // long-only: a 1-char name can never equal a `no-` spelling,
                // so no second pass). Alternate spellings are long-only and
                // do not match here, even 1-char ones (`-v` needs Short).
                auto spec = std::ranges::find_if(specs, [&](auto const& s) {
                    return !s.is_subcommand && !s.is_positional() && token.name.size() == 1 &&
                           std::ranges::any_of(s.short_names, [&](char c) {
                               return static_cast<Char>(c) == token.name[0];
                            });
                });
                if (spec == specs.end()) {
                    return std::expected<Struct, BasicParseError<Char>>(
                        std::unexpect, ParseErrc::InvalidParam, token.name
                    );
                }
                if (auto err =
                        deliver(spec, false, token.value, token.has_value, token.name)) {
                    return std::expected<Struct, BasicParseError<Char>>(
                        std::unexpect, err->code, err->argv
                    );
                }
                continue;
            }
            if (token.kind == BasicToken<Char>::Kind::LikelyClusteredShortParam) {
                // Flag bundles (`-abc`) with an optional trailing value
                // (`-aIx` → `a`, `I="x"`). `=` binds to exactly one short,
                // so a multi-char cluster carrying one is rejected (`-n=5`
                // is fine; `-an=5` is not).
                if (token.has_value) {
                    return std::expected<Struct, BasicParseError<Char>>(
                        std::unexpect, ParseErrc::InvalidFormat, token.name
                    );
                }
                for (std::size_t i = 0; i < token.name.size(); ++i) {
                    Char ch = token.name[i];
                    // Borrow the single char for error attribution: it
                    // still aliases argv, like every other error view.
                    std::basic_string_view<Char> charview = token.name.substr(i, 1);
                    auto spec = std::ranges::find_if(specs, [&](auto const& s) {
                        return !s.is_subcommand && !s.is_positional() &&
                               std::ranges::any_of(s.short_names, [&](char c) {
                                   return static_cast<Char>(c) == ch;
                               });
                    });
                    if (spec == specs.end()) {
                        return std::expected<Struct, BasicParseError<Char>>(
                            std::unexpect, ParseErrc::InvalidParam, charview
                        );
                    }
                    std::optional<BasicParseError<Char>> err;
                    if (spec->takes_value && !spec->explicit_bool) {
                        // The first value-taking short ends the cluster,
                        // consuming the rest of the token; as the last char
                        // with nothing attached it falls back to the spaced
                        // lookahead inside `deliver`.
                        auto rest = token.name.substr(i + 1);
                        if (!rest.empty()) {
                            err = deliver(spec, false, rest, true, charview);
                        } else {
                            err = deliver(spec, false, {}, false, charview);
                        }
                        if (err) {
                            return std::expected<Struct, BasicParseError<Char>>(
                                std::unexpect, err->code, err->argv
                            );
                        }
                        break;
                    }
                    // Flags, counters, and Explicit bools (presence-only in
                    // bundles: `-vsx` means three trues). The Explicit case
                    // passes has_val with an empty value to suppress the
                    // spaced lookahead — bundles don't steal arguments.
                    err = deliver(spec, false, {}, spec->explicit_bool, charview);
                    if (err) {
                        return std::expected<Struct, BasicParseError<Char>>(
                            std::unexpect, err->code, err->argv
                        );
                    }
                }
                continue;
            }
            if (token.kind == BasicToken<Char>::Kind::Positional) {
                // Subcommand dispatch. Top-level positionals are forbidden
                // alongside a variant (asserted above), so the first
                // positional token is the subcommand name: exact match
                // against primary cli-case type names and type-level
                // `Alternate` aliases, then the remainder parses
                // recursively as the alternative. Recursion through
                // `parse_struct_impl` keeps one entry point and nests for
                // free; the overall consumption afterwards belongs to the
                // subcommand, so the outer loop ends here.
                if constexpr (detail::has_subcommand_member<Struct>()) {
                    constexpr auto slot = detail::subcommand_member_of<Struct>();
                    static constexpr auto alts = detail::subcommand_alternatives<slot>();
                    bool dispatched            = false;
                    template for (constexpr auto a : alts) {
                        bool named = detail::ascii_equal(
                            detail::subcommand_primary_name<Style, a>(), token.value
                        );
                        if (!named) {
                            for (std::string_view alias : detail::alt_names_of<a>()) {
                                if (detail::ascii_equal(alias, token.value)) {
                                    named = true;
                                    break;
                                }
                            }
                        }
                        if (!dispatched && named) {
                            dispatched = true;
                            if constexpr (std::is_same_v<Lex, BasicLexer<Char>>) {
                                auto sub_args = it.remaining_args();
                                auto sub      = parse_struct_impl<typename[:a:], Style, Char>(
                                    BasicLexer<Char>{sub_args, cfg}, sub_args.size(), cfg, false
                                );
                                if (!sub) {
                                    return std::expected<Struct, BasicParseError<Char>>(
                                        std::unexpect, sub.error().code, sub.error().argv
                                    );
                                }
                                result.[:slot:] = std::move(*sub);
                            } else {
                                auto        sub_cmd = it.remaining();
                                std::size_t n       = 0;
                                for ([[maybe_unused]] auto arg :
                                     BasicWinArgvView<Char>{sub_cmd}) {
                                    ++n;
                                }
                                auto sub = parse_struct_impl<typename[:a:], Style, Char>(
                                    BasicCmdlineLexer<Char>{sub_cmd, cfg}, n, cfg, false
                                );
                                if (!sub) {
                                    return std::expected<Struct, BasicParseError<Char>>(
                                        std::unexpect, sub.error().code, sub.error().argv
                                    );
                                }
                                result.[:slot:] = std::move(*sub);
                            }
                        }
                    }
                    if (!dispatched) {
                        return std::expected<Struct, BasicParseError<Char>>(
                            std::unexpect, ParseErrc::InvalidSubcommand, token.value
                        );
                    }
                    for (std::size_t i = 0; i < specs.size(); ++i) {
                        if (specs[i].is_subcommand) {
                            seen[i] = true;
                        }
                    }
                    break;
                }
                if constexpr (detail::has_span_member<Struct>()) {
                    // The `--` remainder belongs to the span member, borrowed
                    // as one contiguous subspan post-parse. The argv path
                    // skips these tokens; the raw-cmdline path has no argv
                    // to borrow from, so they stay errors there (loud, not
                    // a silent empty span).
                    if (it.in_trailing()) {
                        if constexpr (std::is_same_v<Lex, BasicLexer<Char>>) {
                            continue;
                        }
                        return std::expected<Struct, BasicParseError<Char>>(
                            std::unexpect, ParseErrc::TrailingArgsNotSupported, token.value
                        );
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
                    return std::expected<Struct, BasicParseError<Char>>(
                        std::unexpect, ParseErrc::TrailingArgsNotSupported, token.value
                    );
                }
                if (auto errc = specs[idx].func(&result, token.value, false); errc != ParseErrc{}) {
                    return std::expected<Struct, BasicParseError<Char>>(
                        std::unexpect, errc, token.value
                    );
                }
                // Repeating (vector) specs accumulate: never marked seen, so
                // a positional vector keeps consuming every positional from
                // its order onward. Named repeats are unaffected (name
                // matching never consults `seen`).
                if (!specs[idx].repeating) {
                    seen[idx] = true;
                }
                continue;
            }
            return std::expected<Struct, BasicParseError<Char>>(
                std::unexpect, ParseErrc::InvalidParam, token.name
            );
        }

        for (std::size_t i = 0; i < specs.size(); ++i) {
            if (specs[i].is_required && !seen[i]) {
                // Spec names are narrow immortal; for the wide error borrow the
                // spec text is ASCII so widening is trivial — but ParseError
                // must borrow from argv. Fall back to the first argv element
                // is wrong; instead borrow an empty view with the right code.
                // (Narrow path borrows the spec name directly.)
                if constexpr (std::is_same_v<Char, char>) {
                    return std::expected<Struct, BasicParseError<Char>>(
                        std::unexpect,
                        ParseErrc::MissingRequiredParam,
                        std::basic_string_view<Char>{specs[i].name.data(), specs[i].name.size()}
                    );
                } else {
                    return std::expected<Struct, BasicParseError<Char>>(
                        std::unexpect, ParseErrc::MissingRequiredParam,
                        std::basic_string_view<Char>{}
                    );
                }
            }
        }
        return result;
    }

    /// Parses argv (`main`/`wmain` style) into Struct. Zero heap allocation on
    /// the success path for non-owning members; errors borrow the offending
    /// argv element (narrow path also borrows spec names for missing-required).
    /// A `std::span<Char const* const>` member captures the whole `--`
    /// remainder as one contiguous borrow (no allocation); without `--` it
    /// is empty. Under `parse_cmdline` there is no argv to borrow from: a
    /// span member stays empty, and any `--` remainder is
    /// `TrailingArgsNotSupported`.
    template <typename Struct, typename Style = GNUStyle, typename Char>
    std::expected<Struct, BasicParseError<Char>> parse_struct(
        std::span<Char const* const> args, BasicLexerConfig<Char> cfg = Style::template lexer_config<Char>()
    ) {
        // Locate the `--` remainder for span capture using the same rule as
        // the lexer: the first argv element equal to the trailing delimiter.
        // Gated on `has_span_member` so structs without one pay nothing.
        std::span<Char const* const> trailing{};
        if constexpr (detail::has_span_member<Struct>()) {
            if (!cfg.trailing_delimiter.empty()) {
                for (std::size_t i = 0; i < args.size(); ++i) {
                    if (std::basic_string_view<Char>{args[i]} == cfg.trailing_delimiter) {
                        trailing = args.subspan(i + 1);
                        break;
                    }
                }
            }
        }
        auto result = parse_struct_impl<Struct, Style, Char>(
            BasicLexer<Char>{args, cfg}, args.size(), cfg, true
        );
        if (result.has_value()) {
            if constexpr (detail::has_span_member<Struct>()) {
                result->[:detail::span_member_of<Struct>():] = trailing;
            }
        }
        return result;
    }

    /// Parses a raw command line (`GetCommandLineW()` style) with no argv
    /// array and no vector: splits and lexes in one pass, still zero-copy.
    template <typename Struct, typename Style = GNUStyle, typename Char>
    std::expected<Struct, BasicParseError<Char>> parse_cmdline(
        std::basic_string_view<Char> cmdline, BasicLexerConfig<Char> cfg = Style::template lexer_config<Char>()
    ) {
        // arg_count: count lazily without materializing (empty counts as 0).
        std::size_t n = 0;
        for ([[maybe_unused]] auto arg : BasicWinArgvView<Char>{cmdline}) {
            ++n;
        }
        return parse_struct_impl<Struct, Style, Char>(
            BasicCmdlineLexer<Char>{cmdline, cfg}, n, cfg, true
        );
    }
} // namespace reopts
