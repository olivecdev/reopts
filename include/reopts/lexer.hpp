#pragma once

//   SPDX-FileCopyrightText: 2026 Carlos Nihelton <cn@olivec.dev>
//   SPDX-License-Identifier: Apache-2.0
//

#include <iterator>
#include <ranges>
#include <span>
#include <string>
#include <string_view>

namespace reopts {

    template <typename Char>
    constexpr bool is_sv_single_char(std::basic_string_view<Char> sv, Char c) {
        return sv.size() == 1 && sv[0] == c;
    }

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
            return short_prefix != Char{} && !is_sv_single_char(long_prefix, short_prefix);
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

    /// Char-agnostic strict number check (whole view must parse; `42abc` is
    /// not a number). Replaces `from_chars` so `wchar_t` works and the lexer
    /// stays `constexpr` without locale dependence.
    template <typename Char>
    static constexpr bool is_number_str(std::basic_string_view<Char> str) {
        if (str.empty()) {
            return false;
        }
        std::size_t i = 0;
        if (str[i] == static_cast<Char>('+') || str[i] == static_cast<Char>('-')) {
            if (++i >= str.size()) {
                return false;
            }
        }
        auto is_digit = [](Char c) { return c >= static_cast<Char>('0') && c <= static_cast<Char>('9'); };
        bool saw_int = false;
        while (i < str.size() && is_digit(str[i])) {
            saw_int = true;
            ++i;
        }
        bool saw_frac = false;
        if (i < str.size() && str[i] == static_cast<Char>('.')) {
            ++i;
            while (i < str.size() && is_digit(str[i])) {
                saw_frac = true;
                ++i;
            }
        }
        if (!saw_int && !saw_frac) {
            return false;
        }
        if (i < str.size() && (str[i] == static_cast<Char>('e') || str[i] == static_cast<Char>('E'))) {
            if (++i >= str.size()) {
                return false;
            }
            if (str[i] == static_cast<Char>('+') || str[i] == static_cast<Char>('-')) {
                if (++i >= str.size()) {
                    return false;
                }
            }
            bool saw_exp = false;
            while (i < str.size() && is_digit(str[i])) {
                saw_exp = true;
                ++i;
            }
            if (!saw_exp) {
                return false;
            }
        }
        return i == str.size();
    }

    template <typename Char>
    struct BasicToken {
        enum class Kind {
            NamedParam,
            ShortNamedParam,
            Positional,
            LikelyClusteredShortParam,
            Error,
        };
        Kind                         kind;
        std::basic_string_view<Char> name;
        std::basic_string_view<Char> value;
        bool                         has_value = false;

        static constexpr BasicToken positional(std::basic_string_view<Char> v) {
            return BasicToken{Kind::Positional, {}, v, false};
        }

        static constexpr BasicToken error(std::basic_string_view<Char> argv) {
            return BasicToken{Kind::Error, argv, {}, false};
        }
    };

    using Token  = BasicToken<char>;
    using WToken = BasicToken<wchar_t>;

    namespace detail {
        template <typename Char>
        static constexpr BasicToken<Char> lex_attached(
            std::basic_string_view<Char> raw,
            std::basic_string_view<Char> names,
            std::basic_string_view<Char> value
        ) {
            if (names.empty()) {
                return BasicToken<Char>::error(raw);
            }
            return BasicToken<Char>{BasicToken<Char>::Kind::NamedParam, names, value, true};
        }

        template <typename Char>
        static constexpr BasicToken<Char> lex_bare(
            std::basic_string_view<Char> arg, BasicLexerConfig<Char> cfg
        ) {
            auto sep_pos = arg.find(cfg.param_value_separator);
            if (sep_pos == std::basic_string_view<Char>::npos) {
                return BasicToken<Char>::positional(arg);
            }
            return lex_attached(arg, arg.substr(0, sep_pos), arg.substr(sep_pos + 1));
        }

        template <typename Char>
        static constexpr BasicToken<Char> lex_long(
            std::basic_string_view<Char> arg, BasicLexerConfig<Char> cfg
        ) {
            std::basic_string_view<Char> name = arg.substr(cfg.long_prefix.size());
            if (name.empty()) {
                return BasicToken<Char>::error(arg);
            }
            auto sep_pos = name.find(cfg.param_value_separator);
            if (sep_pos == std::basic_string_view<Char>::npos) {
                return BasicToken<Char>{
                    BasicToken<Char>::Kind::NamedParam, name, {}, false};
            }
            return lex_attached(arg, name.substr(0, sep_pos), name.substr(sep_pos + 1));
        }

        template <typename Char>
        static constexpr BasicToken<Char> lex_short(
            std::basic_string_view<Char> arg, BasicLexerConfig<Char> cfg
        ) {
            if (!arg.starts_with(cfg.short_prefix)) {
                return BasicToken<Char>::positional(arg);
            }
            std::basic_string_view<Char> rest = arg.substr(1);
            if (rest.empty()) {
                return BasicToken<Char>::positional(arg);
            }
            if (rest.size() == 1) {
                return BasicToken<Char>{
                    BasicToken<Char>::Kind::ShortNamedParam, rest, {}, false};
            }
            auto sep_pos = rest.find(cfg.param_value_separator);
            if (sep_pos == std::basic_string_view<Char>::npos) {
                return BasicToken<Char>{
                    BasicToken<Char>::Kind::LikelyClusteredShortParam, rest, {}, false};
            }
            std::basic_string_view<Char> names = rest.substr(0, sep_pos);
            std::basic_string_view<Char> value = rest.substr(sep_pos + 1);
            if (names.empty()) {
                return BasicToken<Char>::error(arg);
            }
            if (names.size() == 1) {
                return BasicToken<Char>{
                    BasicToken<Char>::Kind::ShortNamedParam, names, value, true};
            }
            return BasicToken<Char>{
                BasicToken<Char>::Kind::LikelyClusteredShortParam, names, value, true};
        }
    } // namespace detail

    /// Shared classifier: pure function of one argv element + config.
    /// Used by both the argv-span lexer and the raw-cmdline lexer.
    template <typename Char>
    static constexpr BasicToken<Char> classify_token(
        std::basic_string_view<Char> arg, BasicLexerConfig<Char> cfg
    ) {
        if (arg.empty()) {
            return BasicToken<Char>::positional(arg);
        }
        if (cfg.allow_bare_key_values()) {
            return detail::lex_bare(arg, cfg);
        }
        // Strict numbers are always positional (`-42abc` is not a number).
        if (is_number_str(arg)) {
            return BasicToken<Char>::positional(arg);
        }
        bool const long_hit  = !cfg.long_prefix.empty() && arg.starts_with(cfg.long_prefix);
        bool const short_hit = cfg.short_prefix != Char{} && arg.starts_with(cfg.short_prefix);
        if (!long_hit && !short_hit) {
            return BasicToken<Char>::positional(arg);
        }
        if (long_hit) {
            return detail::lex_long(arg, cfg);
        }
        if (cfg.allow_short_names()) {
            return detail::lex_short(arg, cfg);
        }
        return BasicToken<Char>::error(arg);
    }

    /// Lexer over an argv array (`main`/`wmain` style). Zero-copy views into
    /// argv; exactly one token per element, no cross-element consumption.
    /// Requires `long_prefix != short_prefix` as single chars (as in the old
    /// static_assert); violated configs make long win, which is almost never
    /// what you want — don't do it.
    template <typename Char>
    class BasicLexer {
      public:
        constexpr BasicLexer(std::span<Char const* const> args, BasicLexerConfig<Char> cfg) :
            args_(args), cfg_(cfg) {}

        class iterator {
          public:
            using value_type      = BasicToken<Char>;
            using difference_type = std::ptrdiff_t;

            constexpr BasicToken<Char> const& operator*() const noexcept { return current_; }
            constexpr BasicToken<Char> const* operator->() const noexcept { return &current_; }
            constexpr iterator&               operator++() {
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
            // True once the `--` delimiter was swallowed: subsequent tokens
            // are the contiguous trailing remainder. Lets the parser route
            // them to span capture instead of positional fill.
            constexpr bool in_trailing() const noexcept { return only_trailing_; }
            // The argv elements after the current token, for subcommand
            // dispatch: the parser re-lexes this span as the subcommand's
            // own argv. `advance` already moved `cur_` past the current
            // element, so this starts exactly at the subcommand's first arg.
            constexpr std::span<Char const* const> remaining_args() const noexcept {
                return {cur_, end_};
            }

          private:
            friend class BasicLexer;

            constexpr iterator(
                typename std::span<Char const* const>::iterator cur,
                typename std::span<Char const* const>::iterator end,
                BasicLexerConfig<Char>                           cfg
            ) : cur_(cur), end_(end), cfg_(cfg), at_end_(cur == end) {
                if (!at_end_) {
                    advance();
                }
            }

            constexpr void advance() {
                if (cur_ == end_) {
                    at_end_ = true;
                    return;
                }
                if (cfg_.allow_trailing_args()) {
                    if (!only_trailing_ &&
                        std::basic_string_view<Char>{*cur_} == cfg_.trailing_delimiter) {
                        only_trailing_ = true;
                        if (++cur_ == end_) {
                            at_end_ = true;
                            return;
                        }
                    }
                    if (only_trailing_) {
                        current_ = BasicToken<Char>::positional(std::basic_string_view<Char>{*cur_});
                        ++cur_;
                        return;
                    }
                }
                current_ = classify_token(std::basic_string_view<Char>{*cur_}, cfg_);
                ++cur_;
            }

            typename std::span<Char const* const>::iterator cur_;
            typename std::span<Char const* const>::iterator end_;
            BasicLexerConfig<Char>                                   cfg_;
            BasicToken<Char>                                         current_{BasicToken<Char>::Kind::Error, {}, {}};
            bool                                                     at_end_   = false;
            bool                                                     only_trailing_ = false;
        };

        constexpr iterator begin() const { return iterator(args_.begin(), args_.end(), cfg_); }
        constexpr std::default_sentinel_t end() const noexcept { return {}; }

      private:
        std::span<Char const* const> args_;
        BasicLexerConfig<Char>       cfg_;
    };

    using Lexer  = BasicLexer<char>;
    using WLexer = BasicLexer<wchar_t>;

    // --- Windows/raw-cmdline support (zero-alloc) ---------------------------

    /// Lazy splitter for raw command lines (`GetCommandLineW()` style).
    /// Yields one `basic_string_view` per argument using MSVC-ish rules:
    /// spaces/tabs delimit unless double-quoted; a `"` toggles quoting only
    /// when preceded by an even number of backslashes. Outer grouping quotes
    /// are stripped as a subview (no copy); embedded escaped quotes
    /// (`a\"b`) are kept verbatim — documented limitation, avoids allocation.
    template <typename Char>
    class BasicWinArgvView : public std::ranges::view_interface<BasicWinArgvView<Char>> {
      public:
        constexpr explicit BasicWinArgvView(std::basic_string_view<Char> cmdline) : cmd_(cmdline) {}

        class iterator {
          public:
            using value_type      = std::basic_string_view<Char>;
            using difference_type = std::ptrdiff_t;

            constexpr iterator() = default;
            constexpr value_type operator*() const { return current_; }
            constexpr iterator&  operator++() {
                next();
                return *this;
            }
            constexpr iterator operator++(int) {
                auto tmp = *this;
                ++(*this);
                return tmp;
            }
            friend constexpr bool operator==(iterator const& it, std::default_sentinel_t) {
                return it.at_end_;
            }
            // The unlexed rest of the command line, for subcommand dispatch:
            // the parser re-lexes this as the subcommand's own cmdline.
            // Starts at the current token's raw start (the view lexes one
            // token ahead: `pos_` already sits past the current token), so
            // nothing is lost. Safe at the end (yields empty).
            constexpr std::basic_string_view<Char> remaining() const noexcept {
                return cmd_.substr(start_);
            }

          private:
            friend class BasicWinArgvView;
            constexpr iterator(std::basic_string_view<Char> cmd, bool end) :
                cmd_(cmd), pos_(0), at_end_(end) {
                if (!at_end_) {
                    next();
                }
            }

            static constexpr bool is_delim(Char c) {
                return c == static_cast<Char>(' ') || c == static_cast<Char>('\t');
            }

            constexpr void next() {
                auto n = cmd_.size();
                while (pos_ < n && is_delim(cmd_[pos_])) {
                    ++pos_;
                }
                // Raw start of the upcoming token (or `n` at the end): the
                // anchor `remaining()` re-lexes from.
                start_ = pos_;
                if (pos_ >= n) {
                    at_end_ = true;
                    current_ = {};
                    return;
                }
                std::size_t start     = pos_;
                bool        in_quotes = false;
                while (pos_ < n) {
                    Char c = cmd_[pos_];
                    if (c == static_cast<Char>('"')) {
                        std::size_t bs = 0;
                        std::size_t q  = pos_;
                        while (q > start && cmd_[q - 1] == static_cast<Char>('\\')) {
                            // Count contiguous backslashes immediately before the quote.
                            // Walk left from pos_; break at first non-backslash.
                            --q;
                            ++bs;
                            if (q == start) {
                                break;
                            }
                            // Re-check loop condition via cmd_[q-1]; handled above.
                            if (cmd_[q - 1] != static_cast<Char>('\\')) {
                                break;
                            }
                        }
                        // Simpler correct count: rescan run directly.
                        bs = 0;
                        while (pos_ > start + bs && cmd_[pos_ - 1 - bs] == static_cast<Char>('\\')) {
                            ++bs;
                        }
                        if (bs % 2 == 0) {
                            in_quotes = !in_quotes;
                        }
                        ++pos_;
                        continue;
                    }
                    if (!in_quotes && is_delim(c)) {
                        break;
                    }
                    ++pos_;
                }
                std::basic_string_view<Char> raw = cmd_.substr(start, pos_ - start);
                // Strip one pair of outer grouping quotes (common `"a b"` case).
                if (raw.size() >= 2 && raw.front() == static_cast<Char>('"') &&
                    raw.back() == static_cast<Char>('"')) {
                    raw = raw.substr(1, raw.size() - 2);
                }
                current_ = raw;
            }

            std::basic_string_view<Char> cmd_;
            std::size_t                  pos_     = 0;
            // Raw start of `current_` (pre quote-strip): the anchor
            // `remaining()` re-lexes from. Always within the string.
            std::size_t                  start_   = 0;
            value_type                   current_ = {};
            bool                         at_end_  = false;
        };

        constexpr iterator begin() const { return iterator(cmd_, cmd_.empty()); }
        constexpr std::default_sentinel_t end() const { return {}; }

      private:
        std::basic_string_view<Char> cmd_;
    };

    using WinArgvView  = BasicWinArgvView<char>;
    using WWinArgvView = BasicWinArgvView<wchar_t>;

    /// Lexer directly over a raw command-line string (no argv array, no
    /// vector). Splits via `BasicWinArgvView` then reuses `classify_token`,
    /// so all token rules stay shared with the argv lexer.
    template <typename Char>
    class BasicCmdlineLexer {
      public:
        constexpr BasicCmdlineLexer(std::basic_string_view<Char> cmdline, BasicLexerConfig<Char> cfg) :
            args_(cmdline), cfg_(cfg) {}

        class iterator {
          public:
            using value_type      = BasicToken<Char>;
            using difference_type = std::ptrdiff_t;

            constexpr value_type const& operator*() const noexcept { return current_; }
            constexpr value_type const* operator->() const noexcept { return &current_; }
            constexpr iterator&         operator++() {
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
            // Mirrors `BasicLexer::iterator::in_trailing`.
            constexpr bool in_trailing() const noexcept { return only_trailing_; }
            // Mirrors `BasicLexer::iterator::remaining_args` for the
            // cmdline path: the unlexed rest, re-lexed by the subcommand.
            constexpr std::basic_string_view<Char> remaining() const noexcept {
                return cur_.remaining();
            }

          private:
            friend class BasicCmdlineLexer;
            constexpr iterator(
                typename BasicWinArgvView<Char>::iterator cur,
                std::default_sentinel_t /*end*/,
                BasicLexerConfig<Char> cfg
            ) : cur_(cur), cfg_(cfg), at_end_(cur == std::default_sentinel) {
                if (!at_end_) {
                    advance();
                }
            }

            constexpr void advance() {
                if (cur_ == std::default_sentinel) {
                    at_end_ = true;
                    return;
                }
                // Trailing-delimiter handling mirrors BasicLexer: swallow the
                // delimiter element itself, rest is positional.
                if (cfg_.allow_trailing_args()) {
                    if (!only_trailing_ && *cur_ == cfg_.trailing_delimiter) {
                        only_trailing_ = true;
                        ++cur_;
                        if (cur_ == std::default_sentinel) {
                            at_end_ = true;
                            return;
                        }
                    }
                    if (only_trailing_) {
                        current_ = BasicToken<Char>::positional(*cur_);
                        ++cur_;
                        return;
                    }
                }
                current_ = classify_token(*cur_, cfg_);
                ++cur_;
            }

            typename BasicWinArgvView<Char>::iterator cur_;
            BasicLexerConfig<Char>                            cfg_;
            value_type                                        current_{BasicToken<Char>::Kind::Error, {}, {}};
            bool                                              at_end_       = false;
            bool                                              only_trailing_ = false;
        };

        constexpr iterator begin() const {
            return iterator(args_.begin(), args_.end(), cfg_);
        }
        constexpr std::default_sentinel_t end() const noexcept { return {}; }

      private:
        BasicWinArgvView<Char> args_;
        BasicLexerConfig<Char> cfg_;
    };

    using CmdlineLexer  = BasicCmdlineLexer<char>;
    using WCmdlineLexer = BasicCmdlineLexer<wchar_t>;

    namespace detail {
        struct LexerCheckConfig {
            static constexpr LexerConfig options{
                .long_prefix           = "--",
                .short_prefix          = '-',
                .param_value_separator = '=',
                .trailing_delimiter    = "--",
            };
        };
    } // namespace detail

    static_assert(std::input_or_output_iterator<Lexer::iterator>);
    static_assert(std::sentinel_for<std::default_sentinel_t, Lexer::iterator>);
    static_assert(std::ranges::input_range<Lexer>);
    static_assert(std::input_or_output_iterator<WLexer::iterator>);
    static_assert(std::ranges::input_range<WLexer>);

} // namespace reopts
