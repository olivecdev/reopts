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
        constexpr bool
        names_equal_exact(std::string_view spec, std::basic_string_view<Char> token) {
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

        template <typename Char>
        constexpr std::basic_string<Char>
        kebab_case_words(std::basic_string_view<Char> identifier) {
            std::basic_string<Char> out;
            bool                    first = true;
            for (auto word : identifier | chunk_words) {
                if (!first) {
                    out += static_cast<Char>('-');
                }
                first = false;
                for (Char c : word) {
                    out +=
                        (c >= static_cast<Char>('A') && c <= static_cast<Char>('Z')) ?
                            static_cast<Char>(c - static_cast<Char>('A') + static_cast<Char>('a')) :
                            c;
                }
            }
            return out;
        }

        template <typename Char>
        constexpr std::basic_string<Char>
        pascal_case_words(std::basic_string_view<Char> identifier) {
            std::basic_string<Char> out;
            for (auto word : identifier | chunk_words) {
                if (word.empty()) {
                    continue;
                }
                Char c = word[0];
                out += (c >= static_cast<Char>('a') && c <= static_cast<Char>('z')) ?
                           static_cast<Char>(c - static_cast<Char>('a') + static_cast<Char>('A')) :
                           c;
                for (std::size_t i = 1; i < word.size(); ++i) {
                    out += word[i];
                }
            }
            return out;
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
        [[nodiscard]]
        constexpr bool allow_short_clustering() const {
            return short_prefix != Char{} && !detail::is_sv_single_char(long_prefix, short_prefix);
        }

        /// True when a trailing delimiter is configured; otherwise `--` is data.
        [[nodiscard]]
        constexpr bool allow_trailing_args() const {
            return !trailing_delimiter.empty();
        }

        /// True when a short prefix is configured; otherwise shorts are disabled.
        [[nodiscard]]
        constexpr bool allow_short_names() const {
            return short_prefix != Char{};
        }

        /// True when the alphabet accepts bare `name<sep>value` pairs: both
        /// prefixes disabled and a separator configured.
        [[nodiscard]]
        constexpr bool allow_bare_key_values() const {
            return long_prefix.empty() && short_prefix == Char{} && param_value_separator != Char{};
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
    /// namespace, and `parse_value` is style-agnostic by design. Pass a config
    /// value to vary the alphabet at runtime; pass a style type to vary naming,
    /// negation, and matching. Alphabets carry one long/short prefix and one
    /// separator: there is intentionally no multi-prefix/multi-separator shape.
    template <typename Style, typename Char>
    concept CliStyle = NamingStyle<Style, Char> && requires {
        { Style::template lexer_config<Char>() } -> std::same_as<BasicLexerConfig<Char>>;
        { Style::template negation_prefix<Char>() } -> std::same_as<std::basic_string_view<Char>>;
        {
            Style::template names_equal<Char>(std::string_view{}, std::basic_string_view<Char>{})
        } -> std::same_as<bool>;
    };

    /// Optional style customization: bare-word help requests. A style
    /// declares `help_request_spellings()` when a leading bare word (not a
    /// flag) means help — prefix-less grammars, where `--help` would
    /// otherwise bind as data. The engine reports `ParseErrc::HelpRequested`
    /// when the first token of a struct parse classifies `Positional` and
    /// matches a spelling via `names_equal`; flags, `name=value` pairs, and
    /// post-`--` tokens never match. Narrow specs, both widths. Undeclared
    /// styles parse exactly as before.
    template <typename Style>
    concept HasHelpRequestSpellings = requires {
        Style::help_request_spellings().begin();
        Style::help_request_spellings().end();
        { *Style::help_request_spellings().begin() } -> std::convertible_to<std::string_view>;
    };

    /// GNU-style CLI: `--name value`, `--name=value`, and bare `--name` for
    /// flags/counters; unknown names or shorts are `InvalidParam`. Singles are
    /// `-n value`, `-n=value`, and bare `-n`; a 1-char name can never be a `no-`
    /// spelling, so negation stays long-only. Clusters are flag-only until the
    /// first value-taker, which ends the cluster consuming the rest (`=` binds
    /// to exactly one short: `-n=5` is fine, `-an=5` is `InvalidFormat`).
    /// Explicit bools take literals (`--sync=false`, `--sync false`); lookahead
    /// never steals a flag, and clusters stay presence-only. Negated spellings
    /// never take a value. Spaced values consume the next token only when it is
    /// positional and not past `--`; positionals fill in strict struct order
    /// (a repeating vector consumes from its order onward), and a missing
    /// required one is `MissingRequiredParam`. Past `--`, argv tokens are
    /// skipped by matching and borrowed as one span for a trailing span member;
    /// raw-cmdline remainders are `TrailingArgsNotSupported`. The first
    /// positional token dispatches subcommands by Style match and the rest
    /// parses recursively; a greedy valued global consumes the token, and
    /// globals after the subcommand belong to it. Wide parsing follows the
    /// same rules: names match via ASCII widening and values transcode via
    /// stack buffers, still allocation-free.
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
            return detail::kebab_case_words<char>(identifier);
        }

        /// Same word mapping as the narrow overload, for wide identifiers.
        static constexpr std::wstring convert_identifier_to_cli_case(std::wstring_view identifier) {
            return detail::kebab_case_words<wchar_t>(identifier);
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
        static constexpr bool
        names_equal(std::string_view spec, std::basic_string_view<Char> token) {
            return detail::names_equal_exact<Char>(spec, token);
        }
    };

    static_assert(NamingStyle<GNUStyle, char>);
    static_assert(NamingStyle<GNUStyle, wchar_t>);
    static_assert(CliStyle<GNUStyle, char>);
    static_assert(CliStyle<GNUStyle, wchar_t>);

    /// PowerShell-style CLI: longs only (`-Name value`, `-Name:value`, bare
    /// `-Name`); no shorts or clusters, so a `Short` annotation under this style
    /// is a build error. Names are PascalCase and match case-insensitively;
    /// negation uses the `No` prefix (`-NoSync`, after `-NoProfile`). Spaced
    /// values, positionals, `--` trailing, subcommands, and wide parsing work
    /// as in GNU. Enum *values* still match exactly: `parse_value` is
    /// style-agnostic by design (see `CliStyle`).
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
            return detail::pascal_case_words<char>(identifier);
        }

        /// Same word mapping as the narrow overload, for wide identifiers.
        static constexpr std::wstring convert_identifier_to_cli_case(std::wstring_view identifier) {
            return detail::pascal_case_words<wchar_t>(identifier);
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
        static constexpr bool
        names_equal(std::string_view spec, std::basic_string_view<Char> token) {
            return detail::names_equal_fold<Char>(spec, token);
        }
    };

    static_assert(NamingStyle<PowerShellStyle, char>);
    static_assert(NamingStyle<PowerShellStyle, wchar_t>);
    static_assert(CliStyle<PowerShellStyle, char>);
    static_assert(CliStyle<PowerShellStyle, wchar_t>);

} // namespace reopts
