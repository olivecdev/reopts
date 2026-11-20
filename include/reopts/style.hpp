#pragma once

// Public style surface: everything a user needs to define (or pick) a CLI
// style, and nothing else. The tokenizing engine that consumes these lives
// in `detail/lexer.hpp`; `parse()` fixes the lexer, so styles customize
// through config values, never lexer types.

#include "reopts/detail/chunk_words_view.hpp"

#include <concepts>
#include <string>
#include <string_view>
#include <type_traits>

namespace reopts {

namespace detail {
template <typename Char>
constexpr bool is_sv_single_char(std::basic_string_view<Char> sv, Char c) {
    return sv.size() == 1 && sv[0] == c;
}

/// Exact ASCII match between a narrow spec name and a (possibly wide)
/// token. CLI names derive from C++ identifiers, so they are ASCII by
/// construction; the widening compare keeps matching zero-alloc with no
/// transcoding tables and no wide immortal storage.
template <typename Char>
constexpr bool names_equal_exact(std::string_view spec, std::basic_string_view<Char> token) {
    if (spec.size() != token.size()) {
        return false;
    }
    for (std::size_t i = 0; i < spec.size(); ++i) {
        if (static_cast<Char>(spec[i]) != token[i]) {
            return false;
        }
    }
    return true;
}

/// ASCII case-insensitive variant of the above (PowerShell folds case).
/// Only ASCII letters fold; anything else compares exactly.
template <typename Char>
constexpr bool names_equal_fold(std::string_view spec, std::basic_string_view<Char> token) {
    if (spec.size() != token.size()) {
        return false;
    }
    for (std::size_t i = 0; i < spec.size(); ++i) {
        char s = spec[i];
        if (s >= 'A' && s <= 'Z') {
            s = static_cast<char>(s + ('a' - 'A'));
        }
        Char t = token[i];
        if (t >= static_cast<Char>('A') && t <= static_cast<Char>('Z')) {
            t = static_cast<Char>(t + static_cast<Char>('a' - 'A'));
        }
        if (static_cast<Char>(s) != t) {
            return false;
        }
    }
    return true;
}
} // namespace detail

/// Runtime configuration for the lexer (syntax alphabet only, no naming).
/// Empty `long_prefix` disables long options, `C{}` `short_prefix`
/// disables short options, empty `trailing_delimiter` disables trailing
/// mode. A separator of `C{}` never matches, so `=` stays literal. When
/// both prefixes are disabled, the separator alone tokenizes bare
/// `name<sep>value` pairs.
template <typename Char>
struct BasicLexerConfig {
    std::basic_string_view<Char> long_prefix           = {};
    Char                         short_prefix          = Char{};
    Char                         param_value_separator = Char{};
    std::basic_string_view<Char> trailing_delimiter    = {};

    /// True when shorts may cluster: a short prefix exists and is not the
    /// same single character as the long prefix.
    constexpr bool allow_short_clustering() const {
        return short_prefix != Char{} && !detail::is_sv_single_char(long_prefix, short_prefix);
    }

    /// True when a trailing delimiter is configured; otherwise `--` is data.
    constexpr bool allow_trailing_args() const { return !trailing_delimiter.empty(); }

    /// True when a short prefix is configured; otherwise shorts are disabled.
    constexpr bool allow_short_names() const { return short_prefix != Char{}; }

    /// True when the alphabet accepts bare `name<sep>value` pairs: both
    /// prefixes disabled and a separator configured.
    constexpr bool allow_bare_key_values() const {
        return long_prefix.empty() && short_prefix == Char{} &&
               param_value_separator != Char{};
    }
};

/// Narrow/wide configuration aliases. Same semantics, matched to the parse width.
using LexerConfig  = BasicLexerConfig<char>;
using WLexerConfig = BasicLexerConfig<wchar_t>;

/// Naming side: compile-time C++-identifier -> CLI-spelling mapping.
template <typename Style, typename Char>
concept NamingStyle = requires(std::basic_string_view<Char> id) {
    { Style::convert_identifier_to_cli_case(id) } -> std::same_as<std::basic_string<Char>>;
};

/// Full CLI style: naming + default runtime lexer alphabet + negation
/// spelling + name matching for `Char`. An empty `negation_prefix` means
/// the style offers no negation (a negation annotation under it is an
/// error). `names_equal` decides how spec spellings match tokens: exact
/// for GNU, case-insensitive for PowerShell. Shorts (single chars) and
/// enum *values* always match exactly — shorts live in their own
/// namespace, and `parse_value` is style-agnostic by design.
template <typename Style, typename Char>
concept CliStyle = NamingStyle<Style, Char> && requires {
    { Style::template lexer_config<Char>() } -> std::same_as<BasicLexerConfig<Char>>;
    {
        Style::template negation_prefix<Char>()
    } -> std::same_as<std::basic_string_view<Char>>;
    {
        Style::template names_equal<Char>(
            std::string_view{}, std::basic_string_view<Char>{}
        )
    } -> std::same_as<bool>;
};

/// GNU-style CLI: `--long`/`-s`, `=` separator, `--` trailing.
/// Models `CliStyle` for both `char` and `wchar_t` (narrow specs are
/// ASCII; wide tokens match via widening, still allocation-free).
struct GNUStyle {
    /// Alphabet for the requested width: `--long`, `-s`, `=` values, `--` trailing.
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

    /// Identifier words become lowercase kebab-case (`input_path` -> `input-path`).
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

    /// Same word mapping as the narrow overload, for wide identifiers.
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

    /// Name matching for this style: exact. CLI names are ASCII by
    /// construction; the widening compare keeps wide matching zero-alloc.
    template <typename Char>
    static constexpr bool names_equal(
        std::string_view spec, std::basic_string_view<Char> token
    ) {
        return detail::names_equal_exact<Char>(spec, token);
    }
};

static_assert(NamingStyle<GNUStyle, char>);
static_assert(NamingStyle<GNUStyle, wchar_t>);
static_assert(CliStyle<GNUStyle, char>);
static_assert(CliStyle<GNUStyle, wchar_t>);

/// PowerShell-style CLI: `-Name`/`-Name:value` (or space), PascalCase
/// names, `--` trailing. Shorts are disabled (single-dash names are
/// long-only, so a `Short` annotation under this style is a build
/// error), names match case-insensitively (real PowerShell folds case),
/// and negation uses the `No` prefix (`-NoSync`, after `-NoProfile`).
/// Enum *values* still match exactly: `parse_value` is style-agnostic
/// by design (see `CliStyle`).
struct PowerShellStyle {
    /// Alphabet for the requested width: `-Name`, `:` values, `--` trailing, no shorts.
    template <typename Char>
    static constexpr BasicLexerConfig<Char> lexer_config() {
        if constexpr (std::is_same_v<Char, char>) {
            return BasicLexerConfig<Char>{
                .long_prefix           = "-",
                .short_prefix          = Char{},
                .param_value_separator = ':',
                .trailing_delimiter    = "--",
            };
        } else {
            return BasicLexerConfig<Char>{
                .long_prefix           = L"-",
                .short_prefix          = Char{},
                .param_value_separator = L':',
                .trailing_delimiter    = L"--",
            };
        }
    }

    /// Identifier words become PascalCase (`input_path` -> `InputPath`).
    static constexpr std::string convert_identifier_to_cli_case(std::string_view identifier) {
        std::string out;
        for (auto word : identifier | detail::chunk_words) {
            if (word.empty()) {
                continue;
            }
            char c = word[0];
            out += (c >= 'a' && c <= 'z') ? static_cast<char>(c - 'a' + 'A') : c;
            for (std::size_t i = 1; i < word.size(); ++i) {
                out += word[i];
            }
        }
        return out;
    }

    /// Same word mapping as the narrow overload, for wide identifiers.
    static constexpr std::wstring convert_identifier_to_cli_case(std::wstring_view identifier) {
        std::wstring out;
        for (auto word : identifier | detail::chunk_words) {
            if (word.empty()) {
                continue;
            }
            wchar_t c = word[0];
            out += (c >= L'a' && c <= L'z') ? static_cast<wchar_t>(c - L'a' + L'A') : c;
            for (std::size_t i = 1; i < word.size(); ++i) {
                out += word[i];
            }
        }
        return out;
    }

    /// Negation prefix (`-NoSync`): ASCII by construction, like GNU's.
    template <typename Char>
    static constexpr std::basic_string_view<Char> negation_prefix() {
        if constexpr (std::is_same_v<Char, char>) {
            return std::string_view{"No"};
        } else {
            return std::wstring_view{L"No"};
        }
    }

    /// Name matching for this style: ASCII case-insensitive.
    template <typename Char>
    static constexpr bool names_equal(
        std::string_view spec, std::basic_string_view<Char> token
    ) {
        return detail::names_equal_fold<Char>(spec, token);
    }
};

static_assert(NamingStyle<PowerShellStyle, char>);
static_assert(NamingStyle<PowerShellStyle, wchar_t>);
static_assert(CliStyle<PowerShellStyle, char>);
static_assert(CliStyle<PowerShellStyle, wchar_t>);

} // namespace reopts
