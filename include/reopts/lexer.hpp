#pragma once

//
//                                                             ░██
//                                                             ░██
//                ░██░████  ░███████   ░███████  ░████████  ░████████  ░███████
// ░█████  ░█████ ░███     ░██    ░██ ░██    ░██ ░██    ░██    ░██    ░██
//                ░██      ░█████████ ░██    ░██ ░██    ░██    ░██     ░███████
//                ░██      ░██        ░██    ░██ ░███   ░██    ░██           ░██
//                ░██       ░███████   ░███████  ░██░█████      ░████  ░███████
//                                               ░██
//                                               ░██
//

//
//   SPDX-FileCopyrightText: 2026 Carlos Nihelton <cn@olivec.dev>
//   SPDX-License-Identifier: Apache-2.0
//

#include <charconv>
#include <cstdint>
#include <iterator>
#include <span>
#include <string>
#include <string_view>

namespace reopts {

    constexpr bool is_sv_equal_to_char(std::string_view sv, char c) {
        return sv.size() == 1 && sv[0] == c;
    }

    // Configuration for the lexer, supplied per parser style. An empty
    // `long_prefix` disables long options, a `'\0'` `short_prefix` disables
    // short options, an empty `trailing_delimiter` disables trailing mode.
    // A separator of `'\0'` never matches, so `=` stays literal. When both
    // prefixes are disabled, the separator alone tokenizes bare
    // `name<sep>value` pairs (see `allow_bare_key_values`).
    struct ParserConfig {
        // Prefix for matching parameters by their long names. It might be empty like in
        // task 1 modify project:Home.fixes
        std::string_view long_prefix           = "";
        // Prefix for matching parameters by their short names (single char). Not required.
        char             short_prefix          = '\0';
        // The separator for when parameter and value appear in the same argv element, like
        // --param=value. Not required.
        char             param_value_separator = '\0';
        // The delimiter for trailing positional arguments, like in git checkout -- <file1> <file2>.
        // Not required.
        std::string_view trailing_delimiter    = "";

        // Whether to allow clustering of short options, like -abc instead of -a -b -c. Only
        // allowed if the short prefix is set and is not equal to the long prefix.
        constexpr bool allow_short_clustering() const {
            return short_prefix != '\0' && !is_sv_equal_to_char(long_prefix, short_prefix);
        }

        constexpr bool allow_trailing_args() const { return !trailing_delimiter.empty(); }

        constexpr bool allow_short_names() const { return short_prefix != '\0'; }

        // Bare `name<sep>value` pairs (e.g. Taskwarrior's `proj:Home`) are only
        // recognized when no prefixes are set at all; otherwise the separator
        // only applies after a matched prefix.
        constexpr bool allow_bare_key_values() const {
            return long_prefix.empty() && short_prefix == '\0' && param_value_separator != '\0';
        }
    };

    template <typename ST>
    concept ParserStyle = requires(std::string_view identifier) {
        // Style contract: options select the token alphabet, the function maps
        // a C++ identifier to its CLI spelling (only used by the parser).
        { ST::options } -> std::same_as<ParserConfig const&>; // must be static constexpr
        // must be static constexpr member function.
        { ST::convert_identifier_to_cli_case(identifier) } -> std::same_as<std::string>;
    };

    /// Token contract (see Lexer for the full classification rules).
    ///
    /// - `name`/`value` are zero-copy views into the originating argv element,
    ///   except `Positional("", "")` for an empty argv element. They stay valid
    ///   as long as that argv storage lives.
    /// - `has_value` is true iff `value` came from an inline separator in the
    ///   same argv element (`--name=foo`, `--name=`, `-p=v`). It distinguishes
    ///   explicit-empty (`--name=`) from missing (`--name`). Always false for
    ///   `Positional` and `Error`.
    /// - `Error.name` holds the offending argv element verbatim; `value` is empty.
    struct Token {
        enum class Kind {
            /// `--name`, `--name=v`, or a bare `proj:Home` pair when no
            /// prefixes are set (name never empty; value empty unless the
            /// separator is present).
            NamedParam,
            /// `-v`, `-v=x` (single short name; value empty unless `=` present).
            ShortNamedParam,
            /// Anything the lexer will not interpret: plain words, numbers
            /// (`42`, `-3`, `3.14`), lone `-`, empty argv, and everything after
            /// a swallowed trailing delimiter. `name` is empty.
            Positional,
            /// `-abc`, `-abc=v`, `-ofile.txt`: more than one short char in one
            /// element. The lexer never splits it; the parser decides between a
            /// flag cluster and a name with attached value. `has_value` tracks
            /// an inline `=` as above.
            LikelyClusteredShortParam,
            /// Empty long name (`--`, `--=foo`) or empty short name (`-=foo`).
            /// The parser must reject these.
            Error,
        };
        Kind             kind;
        // Might be the parameter long name, short name or an entire cluster of short names.
        // For Error, holds the offending argv element.
        std::string_view name;
        // Might be the value of an argument, or empty for flags and counters. If a cluster of short
        // names ends with a non-flag, i.e., a parameter that requires a value, this field will be
        // set by the parser, never by the lexer.
        std::string_view value;
        // True iff `value` was attached with an inline separator in the same argv
        // element (e.g. `--name=foo`, `--name=`, `-p=value`). Distinguishes
        // explicit-empty (`--name=`) from missing (`--name`). Always false for
        // Positional and Error.
        bool             has_value = false;

        static constexpr Token positional(std::string_view value) {
            return Token{Kind::Positional, "", value, false};
        }

        static constexpr Token error(std::string_view argv) {
            return Token{Kind::Error, argv, "", false};
        }
    };

    /// Lexer contract: pure syntactic tokenizer over `argv`, no semantic knowledge.
    ///
    /// Input: a span of non-null `char const*` (classically `argv` without the
    /// program name). The span need only outlive iteration; the pointed-to
    /// strings must outlive any `Token` views taken from them.
    ///
    /// Guarantees:
    /// - Exactly one argv element per token (`advance()` does `++cur_` only).
    ///   A value in the next element is never consumed: `--name foo` yields
    ///   `NamedParam("name")` + `Positional("foo")`, `-abc val` yields a bare
    ///   cluster + `Positional("val")`. The parser joins them using arity info.
    /// - With both prefixes disabled, the separator alone tokenizes bare
    ///   `name<sep>value` pairs (`proj:Home`); elements without it stay
    ///   positional. Otherwise the separator only applies after a matched
    ///   prefix.
    /// - Classification order per element: trailing mode, empty argv, bare
    ///   `name<sep>value` fallback (only when no prefixes are set),
    ///   `is_value` (numbers parse fully via `from_chars`, so `-42abc` is not
    ///   a number), long prefix, short prefix/cluster. Empty prefixes are
    ///   disabled rather than match-all.
    /// - The trailing delimiter is swallowed: it emits no token, everything
    ///   after it (including a second `--`) is `Positional`. A trailing
    ///   delimiter as the last element yields zero tokens.
    /// - Malformed names are `Error`, never silently accepted: bare long prefix
    ///   (`--`), `--=foo`, `-=foo`.
    /// - Short clustering is always on whenever short names are enabled (the
    ///   `static_assert` below forbids the only config that would disable it),
    ///   so multi-char shorts are always `LikelyClusteredShortParam`.
    ///
    /// Non-goals (parser responsibilities): consuming spaced values, splitting
    /// clusters, accepting `Positional`/`-5` as an expected value, rejecting
    /// unknown names, enforcing required options.
    ///
    /// Iteration: single-pass `input_range` over `const` lexer; `begin()` returns
    /// a fresh independent iterator, so re-iterating re-lexes. `Token`s are
    /// zero-copy views into argv. Requires `long_prefix != short_prefix` as
    /// single chars.
    template <ParserStyle Style>
    class Lexer {
        static_assert(
            !is_sv_equal_to_char(Style::options.long_prefix, Style::options.short_prefix),
            "Long and short prefixes must be different"
        );

      public:
        explicit Lexer(std::span<char const* const> args) : args_(args) {}

        /// Single-pass input iterator: `*`/`->` expose the current token,
        /// `++` lexes exactly one argv element, equality is only against
        /// `default_sentinel`. Not default-constructible, not multi-pass:
        /// compare or re-iterate via fresh `Lexer::begin()` instead.
        class iterator {
          public:
            using value_type      = Token;
            using difference_type = std::ptrdiff_t;

            constexpr Token const& operator*() const noexcept { return current_; }

            constexpr Token const* operator->() const noexcept { return &current_; }

            constexpr iterator& operator++() {
                advance();
                return *this;
            }

            constexpr iterator operator++(int) {
                auto tmp = *this;
                ++(*this);
                return tmp;
            }

            friend constexpr bool operator==(iterator const& it, std::default_sentinel_t) noexcept {
                return it.at_end_;
            }

          private:
            friend class Lexer;

            constexpr iterator(
                std::span<char const* const>::iterator cur,
                std::span<char const* const>::iterator end
            ) : cur_(cur), end_(end), at_end_(cur == end) {
                if (!at_end_) {
                    advance();
                }
            }

            static constexpr bool is_number(std::string_view str) {
                // check if it's signed integer or signed floating point; the whole
                // view must parse, partial parses like "42abc" are not numbers.
                std::int64_t value;
                auto [ptr, ec] = std::from_chars(str.data(), str.data() + str.size(), value);
                if (ec == std::errc{} && ptr == str.data() + str.size()) {
                    return true;
                }
                double dvalue;
                auto [ptr2, ec2] = std::from_chars(str.data(), str.data() + str.size(), dvalue);
                return ec2 == std::errc{} && ptr2 == str.data() + str.size();
            }

            static constexpr bool is_value(std::string_view argv) {
                if (argv.empty()) {
                    return false;
                }
                if (is_number(argv)) {
                    return true;
                }
                // Empty prefixes mean disabled: they never match.
                bool const long_hit  = !Style::options.long_prefix.empty() &&
                                       argv.starts_with(Style::options.long_prefix);
                bool const short_hit = Style::options.short_prefix != '\0' &&
                                       argv.starts_with(Style::options.short_prefix);
                return !long_hit && !short_hit;
            }

            // Splits `names<sep>value` after a matched prefix: empty names are
            // errors, otherwise the value counts as explicitly attached.
            static constexpr Token
            lex_attached(std::string_view raw, std::string_view names, std::string_view value) {
                if (names.empty()) {
                    return Token::error(raw);
                }
                return Token{Token::Kind::NamedParam, names, value, true};
            }

            // Bare `name<sep>value` fallback, used only when no prefixes are
            // set. Anything without the separator stays positional.
            static constexpr Token lex_bare(std::string_view arg) {
                auto sep_pos = arg.find(Style::options.param_value_separator);
                if (sep_pos == std::string_view::npos) {
                    return Token::positional(arg);
                }
                return lex_attached(arg, arg.substr(0, sep_pos), arg.substr(sep_pos + 1));
            }

            // Long option; caller guarantees a non-empty long prefix match.
            static constexpr Token lex_long(std::string_view arg) {
                std::string_view name = arg.substr(Style::options.long_prefix.size());
                if (name.empty()) {
                    return Token::error(arg);
                }
                auto sep_pos = name.find(Style::options.param_value_separator);
                if (sep_pos == std::string_view::npos) {
                    // The value, if any, lives in a following argv element and is
                    // left for the parser to claim.
                    return Token{Token::Kind::NamedParam, name, "", false};
                }
                return lex_attached(arg, name.substr(0, sep_pos), name.substr(sep_pos + 1));
            }

            // Short options and clusters; caller guarantees shorts are enabled.
            static constexpr Token lex_short(std::string_view arg) {
                if (!arg.starts_with(Style::options.short_prefix)) {
                    return Token::positional(arg);
                }
                std::string_view rest = arg.substr(1);
                if (rest.empty()) {
                    return Token::positional(arg); // Lone prefix, e.g. `-`.
                }
                if (rest.size() == 1) {
                    // A flag or an option whose value, if any, lives in a
                    // following argv element left for the parser to claim.
                    return Token{Token::Kind::ShortNamedParam, rest, "", false};
                }
                // Something like -p=value or -abc=value.
                auto sep_pos = rest.find(Style::options.param_value_separator);
                if (sep_pos == std::string_view::npos) {
                    // A cluster or an attached value inside a single argv
                    // element; a following argv element is left for the parser.
                    // This might still not be a cluster, but a single option
                    // with an attached value, like -ofile.txt. The parser
                    // disambiguates. (Clustering is always on here: the Lexer
                    // static_assert forbids the only config that would
                    // disable it.)
                    return Token{Token::Kind::LikelyClusteredShortParam, rest, "", false};
                }
                std::string_view names = rest.substr(0, sep_pos);
                std::string_view value = rest.substr(sep_pos + 1);
                if (names.empty()) {
                    return Token::error(arg);
                }
                if (names.size() == 1) {
                    return Token{Token::Kind::ShortNamedParam, names, value, true};
                }
                return Token{Token::Kind::LikelyClusteredShortParam, names, value, true};
            }

            // Classifies one argv element. Pure function of the element text;
            // cursor movement is the caller's job.
            static constexpr Token classify(std::string_view arg) {
                // Preserve empty argv elements as empty positionals.
                if (arg.empty()) {
                    return Token::positional(arg);
                }
                // No prefixes set: fall back to the separator to tokenize bare
                // `name<sep>value` pairs. Anything without the separator stays
                // positional for the parser to classify.
                if constexpr (Style::options.allow_bare_key_values()) {
                    return lex_bare(arg);
                }
                // Handle positional arguments right away.
                if (is_value(arg)) {
                    return Token::positional(arg);
                }
                // Handle long named parameters (disabled when the prefix is empty).
                if (!Style::options.long_prefix.empty() &&
                    arg.starts_with(Style::options.long_prefix)) {
                    return lex_long(arg);
                }
                // Handle short named parameters, including clusters.
                if constexpr (Style::options.allow_short_names()) {
                    return lex_short(arg);
                } else {
                    return Token::error(arg);
                }
            }

            // Lexes the next token. Always consumes exactly one argv element,
            // except that swallowing the trailing delimiter consumes it and
            // emits the element after it.
            constexpr void advance() {
                if (cur_ == end_) {
                    at_end_ = true;
                    return;
                }
                // Swallow the trailing delimiter itself; everything after it is
                // positional.
                if constexpr (Style::options.allow_trailing_args()) {
                    if (!only_trailing_allowed_now_ &&
                        std::string_view{*cur_} == Style::options.trailing_delimiter) {
                        only_trailing_allowed_now_ = true;
                        if (++cur_ == end_) {
                            at_end_ = true;
                            return;
                        }
                    }
                    if (only_trailing_allowed_now_) {
                        current_ = Token::positional(std::string_view{*cur_});
                        ++cur_;
                        return;
                    }
                }
                current_ = classify(std::string_view{*cur_});
                ++cur_;
            }

            std::span<char const* const>::iterator cur_;
            std::span<char const* const>::iterator end_;
            Token                                  current_{Token::Kind::Error, "", ""};
            bool                                   at_end_                    = false;
            bool                                   only_trailing_allowed_now_ = false;
        };

        constexpr iterator begin() const { return iterator(args_.begin(), args_.end()); }

        constexpr std::default_sentinel_t end() const noexcept { return {}; }

      private:
        std::span<char const* const> args_;
    };

    namespace detail {
        struct LexerCheckStyle {
            static constexpr ParserConfig options{
                .long_prefix           = "--",
                .short_prefix          = '-',
                .param_value_separator = '=',
                .trailing_delimiter    = "--",
            };

            static constexpr std::string convert_identifier_to_cli_case(std::string_view id) {
                return std::string(id);
            }
        };
    } // namespace detail

    static_assert(ParserStyle<detail::LexerCheckStyle>);
    static_assert(std::input_or_output_iterator<Lexer<detail::LexerCheckStyle>::iterator>);
    static_assert(
        std::sentinel_for<std::default_sentinel_t, Lexer<detail::LexerCheckStyle>::iterator>
    );
    static_assert(std::ranges::input_range<Lexer<detail::LexerCheckStyle>>);

} // namespace reopts
