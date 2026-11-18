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

    constexpr bool allow_short_clustering() const {
        return short_prefix != Char{} && !detail::is_sv_single_char(long_prefix, short_prefix);
    }

    constexpr bool allow_trailing_args() const { return !trailing_delimiter.empty(); }

    constexpr bool allow_short_names() const { return short_prefix != Char{}; }

    constexpr bool allow_bare_key_values() const {
        return long_prefix.empty() && short_prefix == Char{} &&
               param_value_separator != Char{};
    }
};

using LexerConfig  = BasicLexerConfig<char>;
using WLexerConfig = BasicLexerConfig<wchar_t>;

/// Naming side: compile-time C++-identifier -> CLI-spelling mapping.
template <typename Style, typename Char>
concept NamingStyle = requires(std::basic_string_view<Char> id) {
    { Style::convert_identifier_to_cli_case(id) } -> std::same_as<std::basic_string<Char>>;
};

/// Full CLI style: naming + default runtime lexer alphabet + negation
/// spelling for `Char`. An empty `negation_prefix` means the style
/// offers no negation (a negation annotation under it is an error).
template <typename Style, typename Char>
concept CliStyle = NamingStyle<Style, Char> && requires {
    { Style::template lexer_config<Char>() } -> std::same_as<BasicLexerConfig<Char>>;
    {
        Style::template negation_prefix<Char>()
    } -> std::same_as<std::basic_string_view<Char>>;
};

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

} // namespace reopts
