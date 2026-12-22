#pragma once

// Tokenizing engine (internal): tokens, argv/cmdline lexers, raw argv
// views. Users never name these; `parse()` fixes the lexer. Style
// customization (config, concepts, `GNUStyle`) lives in `style.hpp`.

#include "reopts/style.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <iterator>
#include <ranges>
#include <span>
#include <string>
#include <string_view>

namespace reopts::detail {

    /// Max dequoted cmdline token held on the stack. Tokens needing
    /// quote/backslash processing longer than this are explicit errors
    /// (no silent truncation); plain tokens without quotes or backslashes
    /// never touch the buffer and stay unbounded views into the cmdline.
    constexpr inline std::size_t kWinTokenMax = 1024;

    /// Dequotes one raw splitter token into `buf`. Returns false when the
    /// output would exceed `Cap`; no partial write, no allocation.
    template <typename Char, std::size_t Cap>
    // NOLINTNEXTLINE(readability-function-cognitive-complexity)
    static constexpr bool try_dequote_win_token(
        std::basic_string_view<Char> raw, std::array<Char, Cap>& buf, std::size_t& out_len
    ) {
        std::size_t       out       = 0;
        std::size_t       i         = 0;
        std::size_t const n         = raw.size();
        bool              in_quotes = false;
        auto const        quote     = static_cast<Char>('"');
        auto const        slash     = static_cast<Char>('\\');
        while (i < n) {
            if (raw[i] == slash) {
                std::size_t j = i;
                while (j < n && raw[j] == slash) {
                    ++j;
                }
                std::size_t const num = j - i;
                if (j < n && raw[j] == quote) {
                    std::size_t const half = num / 2;
                    if (out + half + ((num % 2 == 1) ? 1 : 0) > Cap) {
                        return false;
                    }
                    for (std::size_t k = 0; k < half; ++k) {
                        buf[out++] = slash;
                    }
                    if (num % 2 == 1) {
                        buf[out++] = quote;
                        i          = j + 1;
                    } else {
                        i = j;
                    }
                    continue;
                }
                if (out + num > Cap) {
                    return false;
                }
                for (std::size_t k = 0; k < num; ++k) {
                    buf[out++] = slash;
                }
                i = j;
                continue;
            }
            if (raw[i] == quote) {
                if (in_quotes && i + 1 < n && raw[i + 1] == quote) {
                    if (out + 1 > Cap) {
                        return false;
                    }
                    buf[out++]  = quote;
                    i          += 2;
                    continue;
                }
                in_quotes = !in_quotes;
                ++i;
                continue;
            }
            if (out + 1 > Cap) {
                return false;
            }
            buf[out++] = raw[i++];
        }
        out_len = out;
        return true;
    }

    /// Char-agnostic strict number check (whole view must parse; `42abc` is
    /// not a number). Replaces `from_chars` so `wchar_t` works and the lexer
    /// stays `constexpr` without locale dependence.
    template <typename Char>
    // NOLINTNEXTLINE(readability-function-cognitive-complexity)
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
        auto is_digit = [](Char c) {
            return c >= static_cast<Char>('0') && c <= static_cast<Char>('9');
        };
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
        if (i < str.size() &&
            (str[i] == static_cast<Char>('e') || str[i] == static_cast<Char>('E'))) {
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
        // NOLINTNEXTLINE(performance-enum-size)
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

    // Short-string primitives: config values (prefixes, separator) are
    // runtime-known but almost always 1-2 chars; the generic
    // `starts_with(view)`/`find(char)` lower to libc memcmp/memchr whose
    // AVX2 setup + vzeroupper penalties dominate on tiny strings (profiled
    // ~15% of parse cycles). Manual loops are faster here and stay
    // constexpr. Correct for arbitrary lengths.
    template <typename Char>
    static constexpr bool
    starts_with_at(std::basic_string_view<Char> s, std::basic_string_view<Char> prefix) {
        if (s.size() < prefix.size()) {
            return false;
        }
        for (std::size_t i = 0; i < prefix.size(); ++i) {
            if (s[i] != prefix[i]) {
                return false;
            }
        }
        return true;
    }

    template <typename Char>
    static constexpr std::size_t find_char(std::basic_string_view<Char> s, Char c) {
        for (std::size_t i = 0; i < s.size(); ++i) {
            if (s[i] == c) {
                return i;
            }
        }
        return std::basic_string_view<Char>::npos;
    }

    template <typename Char>
    static constexpr BasicToken<Char> lex_attached(
        // NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
        std::basic_string_view<Char> raw, std::basic_string_view<Char> names,
        std::basic_string_view<Char> value
    ) {
        if (names.empty()) {
            return BasicToken<Char>::error(raw);
        }
        return BasicToken<Char>{BasicToken<Char>::Kind::NamedParam, names, value, true};
    }

    template <typename Char>
    static constexpr BasicToken<Char>
    lex_bare(std::basic_string_view<Char> arg, BasicLexerConfig<Char> cfg) {
        auto sep_pos = find_char(arg, cfg.param_value_separator);
        if (sep_pos == std::basic_string_view<Char>::npos) {
            return BasicToken<Char>::positional(arg);
        }
        return lex_attached(arg, arg.substr(0, sep_pos), arg.substr(sep_pos + 1));
    }

    template <typename Char>
    static constexpr BasicToken<Char>
    lex_long(std::basic_string_view<Char> arg, BasicLexerConfig<Char> cfg) {
        std::basic_string_view<Char> const name = arg.substr(cfg.long_prefix.size());
        if (name.empty()) {
            return BasicToken<Char>::error(arg);
        }
        auto sep_pos = find_char(name, cfg.param_value_separator);
        if (sep_pos == std::basic_string_view<Char>::npos) {
            return BasicToken<Char>{BasicToken<Char>::Kind::NamedParam, name, {}, false};
        }
        return lex_attached(arg, name.substr(0, sep_pos), name.substr(sep_pos + 1));
    }

    template <typename Char>
    static constexpr BasicToken<Char>
    lex_short(std::basic_string_view<Char> arg, BasicLexerConfig<Char> cfg) {
        if (!arg.starts_with(cfg.short_prefix)) {
            return BasicToken<Char>::positional(arg);
        }
        std::basic_string_view<Char> const rest = arg.substr(1);
        if (rest.empty()) {
            return BasicToken<Char>::positional(arg);
        }
        if (rest.size() == 1) {
            return BasicToken<Char>{BasicToken<Char>::Kind::ShortNamedParam, rest, {}, false};
        }
        auto sep_pos = find_char(rest, cfg.param_value_separator);
        if (sep_pos == std::basic_string_view<Char>::npos) {
            return BasicToken<Char>{
                BasicToken<Char>::Kind::LikelyClusteredShortParam, rest, {}, false
            };
        }
        std::basic_string_view<Char> const names = rest.substr(0, sep_pos);
        std::basic_string_view<Char> const value = rest.substr(sep_pos + 1);
        if (names.empty()) {
            return BasicToken<Char>::error(arg);
        }
        if (names.size() == 1) {
            return BasicToken<Char>{BasicToken<Char>::Kind::ShortNamedParam, names, value, true};
        }
        return BasicToken<Char>{
            BasicToken<Char>::Kind::LikelyClusteredShortParam, names, value, true
        };
    }

    /// Shared classifier: pure function of one argv element + config.
    /// Used by both the argv-span lexer and the raw-cmdline lexer.
    template <typename Char>
    static constexpr BasicToken<Char>
    classify_token(std::basic_string_view<Char> arg, BasicLexerConfig<Char> cfg) {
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
        bool const long_hit  = !cfg.long_prefix.empty() && starts_with_at(arg, cfg.long_prefix);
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
    /// Requires `long_prefix != short_prefix` as single chars. Violated
    /// configs make long win, which is almost never what you want — don't
    /// do it.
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

            constexpr iterator& operator++() {
                advance();
                return *this;
            }

            constexpr iterator operator++(int) {
                auto tmp = *this;
                ++(*this);
                return tmp;
            }

            friend constexpr bool
            operator==(iterator const& it, std::default_sentinel_t /*end*/) noexcept {
                return it.at_end_;
            }

            // True once the `--` delimiter was swallowed: subsequent tokens
            // are the contiguous trailing remainder. Lets the parser route
            // them to span capture instead of positional fill.
            [[nodiscard]]
            constexpr bool in_trailing() const noexcept {
                return only_trailing_;
            }

            // The argv elements after the current token, for subcommand
            // dispatch: the parser re-lexes this span as the subcommand's
            // own argv. `advance` already moved `cur_` past the current
            // element, so this starts exactly at the subcommand's first arg.
            [[nodiscard]]
            constexpr std::span<Char const* const> remaining_args() const noexcept {
                return {cur_, end_};
            }

          private:
            friend class BasicLexer;

            constexpr iterator(
                std::span<Char const* const>::iterator cur,
                std::span<Char const* const>::iterator end, BasicLexerConfig<Char> cfg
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
                        current_ =
                            BasicToken<Char>::positional(std::basic_string_view<Char>{*cur_});
                        ++cur_;
                        return;
                    }
                }
                current_ = classify_token(std::basic_string_view<Char>{*cur_}, cfg_);
                ++cur_;
            }

            std::span<Char const* const>::iterator cur_;
            std::span<Char const* const>::iterator end_;
            BasicLexerConfig<Char>                 cfg_;
            BasicToken<Char>                       current_{BasicToken<Char>::Kind::Error, {}, {}};
            bool                                   at_end_        = false;
            bool                                   only_trailing_ = false;
        };

        [[nodiscard]]
        constexpr iterator begin() const {
            return iterator(args_.begin(), args_.end(), cfg_);
        }

        [[nodiscard]]
        constexpr std::default_sentinel_t end() const noexcept {
            return {};
        }

      private:
        std::span<Char const* const> args_;
        BasicLexerConfig<Char>       cfg_;
    };

    using Lexer  = BasicLexer<char>;
    using WLexer = BasicLexer<wchar_t>;

    // --- Windows/raw-cmdline support (zero-alloc) ---------------------------

    /// Lazy splitter for raw command lines with `CommandLineToArgvW`-equivalent
    /// dequoting (ADR-007). Plain tokens borrow the cmdline; the rest use a
    /// per-iterator `kWinTokenMax` buffer and report `overflow()` instead of
    /// truncating.
    template <typename Char>
    class BasicWinArgvView : public std::ranges::view_interface<BasicWinArgvView<Char>> {
      public:
        constexpr explicit BasicWinArgvView(std::basic_string_view<Char> cmdline) : cmd_(cmdline) {}

        class iterator {
          public:
            using value_type      = std::basic_string_view<Char>;
            using difference_type = std::ptrdiff_t;

            constexpr iterator() = default;

            // Dequoted token: either a subview of the cmdline (fast path)
            // or of this iterator's own buffer. Computed on the fly so
            // copies stay valid (the buffer travels with the iterator).
            constexpr value_type operator*() const {
                if (at_end_) {
                    return {};
                }
                if (uses_buf_) {
                    return std::basic_string_view<Char>{buf_.data(), len_};
                }
                return raw_;
            }

            constexpr iterator& operator++() {
                next();
                return *this;
            }

            constexpr iterator operator++(int) {
                auto tmp = *this;
                ++(*this);
                return tmp;
            }

            friend constexpr bool operator==(iterator const& it, std::default_sentinel_t /*end*/) {
                return it.at_end_;
            }

            // The unlexed rest of the command line, for subcommand dispatch:
            // the parser re-lexes this as the subcommand's own cmdline.
            // Starts at the current token's raw start (the view lexes one
            // token ahead: `pos_` already sits past the current token), so
            // nothing is lost. Safe at the end (yields empty). Always raw
            // (still quoted): the recursive parse dequotes it again.
            [[nodiscard]]
            constexpr std::basic_string_view<Char> remaining() const noexcept {
                return cmd_.substr(start_);
            }

            [[nodiscard]]
            constexpr std::basic_string_view<Char> remaining_after_current() const noexcept {
                return cmd_.substr(start_ + raw_.size());
            }

            // Raw (still quoted) token backing `operator*`. Lets the cmdline
            // lexer dequote into its own buffer instead of aliasing ours.
            [[nodiscard]]
            constexpr std::basic_string_view<Char> raw() const noexcept {
                return raw_;
            }

            // True when the current token needed dequoting but exceeded
            // `kWinTokenMax`. `operator*` then yields the raw token; the
            // cmdline lexer turns this into an error token and prog
            // handling reports `InvalidFormat`.
            [[nodiscard]]
            constexpr bool overflow() const noexcept {
                return overflow_;
            }

          private:
            friend class BasicWinArgvView;

            constexpr iterator(std::basic_string_view<Char> cmd, bool end) :
                cmd_(cmd), at_end_(end) {
                if (!at_end_) {
                    next();
                }
            }

            static constexpr bool is_delim(Char c) {
                return c == static_cast<Char>(' ') || c == static_cast<Char>('\t');
            }

            static constexpr bool needs_dequote(std::basic_string_view<Char> raw) {
                auto is_special = [](Char c) {
                    return c == static_cast<Char>('"') || c == static_cast<Char>('\\');
                };
                return std::ranges::any_of(raw, is_special);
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
                    at_end_   = true;
                    raw_      = {};
                    uses_buf_ = false;
                    overflow_ = false;
                    return;
                }
                std::size_t const start     = pos_;
                bool              in_quotes = false;
                while (pos_ < n) {
                    Char c = cmd_[pos_];
                    if (c == static_cast<Char>('"')) {
                        std::size_t bs = 0;
                        while (pos_ > start + bs &&
                               cmd_[pos_ - 1 - bs] == static_cast<Char>('\\')) {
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
                raw_ = cmd_.substr(start, pos_ - start);
                if (!needs_dequote(raw_)) {
                    uses_buf_ = false;
                    overflow_ = false;
                    len_      = 0;
                    return;
                }
                std::size_t len = 0;
                if (!try_dequote_win_token<Char, kWinTokenMax>(raw_, buf_, len)) {
                    uses_buf_ = false;
                    overflow_ = true;
                    len_      = 0;
                    return;
                }
                len_      = len;
                uses_buf_ = true;
                overflow_ = false;
            }

            std::basic_string_view<Char>   cmd_;
            std::size_t                    pos_      = 0;
            // Raw token (still quoted): the anchor `remaining()` re-lexes
            // from `start_`. Always within the string.
            std::size_t                    start_    = 0;
            std::basic_string_view<Char>   raw_      = {};
            std::array<Char, kWinTokenMax> buf_      = {};
            std::size_t                    len_      = 0;
            bool                           uses_buf_ = false;
            bool                           overflow_ = false;
            bool                           at_end_   = false;
        };

        [[nodiscard]]
        constexpr iterator begin() const {
            return iterator(cmd_, cmd_.empty());
        }

        [[nodiscard]]
        constexpr std::default_sentinel_t end() const noexcept {
            return {};
        }

      private:
        std::basic_string_view<Char> cmd_;
    };

    using WinArgvView  = BasicWinArgvView<char>;
    using WWinArgvView = BasicWinArgvView<wchar_t>;

    /// Lexer over a raw command-line string: split via `BasicWinArgvView`,
    /// then reuse `classify_token`. Each iterator owns its dequote buffer;
    /// overlong quoted tokens become `Error` tokens.
    template <typename Char>
    class BasicCmdlineLexer {
      public:
        constexpr BasicCmdlineLexer(
            std::basic_string_view<Char> cmdline, BasicLexerConfig<Char> cfg
        ) : args_(cmdline), cfg_(cfg) {}

        class iterator {
          public:
            using value_type      = BasicToken<Char>;
            using difference_type = std::ptrdiff_t;

            constexpr value_type const& operator*() const noexcept { return current_; }

            constexpr value_type const* operator->() const noexcept { return &current_; }

            constexpr iterator& operator++() {
                advance();
                return *this;
            }

            // Copy/assign rebase token views onto the new buffer: a plain
            // memberwise copy would leave `name`/`value` aliasing the
            // source's buffer.
            constexpr iterator(iterator const& other) :
                cur_(other.cur_), cfg_(other.cfg_), buf_(other.buf_), len_(other.len_),
                uses_buf_(other.uses_buf_), at_end_(other.at_end_),
                only_trailing_(other.only_trailing_) {
                rebase_from(other);
            }

            constexpr iterator& operator=(iterator const& other) {
                if (this != &other) {
                    cur_           = other.cur_;
                    cfg_           = other.cfg_;
                    buf_           = other.buf_;
                    len_           = other.len_;
                    uses_buf_      = other.uses_buf_;
                    at_end_        = other.at_end_;
                    only_trailing_ = other.only_trailing_;
                    rebase_from(other);
                }
                return *this;
            }

            constexpr iterator(iterator&&)            = default;
            constexpr iterator& operator=(iterator&&) = default;

            constexpr ~iterator() = default;

            constexpr iterator operator++(int) {
                auto tmp = *this;
                ++(*this);
                return tmp;
            }

            friend constexpr bool
            operator==(iterator const& it, std::default_sentinel_t /*end*/) noexcept {
                return it.at_end_;
            }

            // Mirrors `BasicLexer::iterator::in_trailing`.
            [[nodiscard]]
            constexpr bool in_trailing() const noexcept {
                return only_trailing_;
            }

            // Mirrors `BasicLexer::iterator::remaining_args` for the
            // cmdline path: the unlexed rest, re-lexed by the subcommand.
            [[nodiscard]]
            constexpr std::basic_string_view<Char> remaining() const noexcept {
                return cur_.remaining_after_current();
            }

            // The raw command line starting at the current token:
            // `remaining()` starts after it.
            [[nodiscard]]
            constexpr std::basic_string_view<Char> remaining_from_current() const noexcept {
                return cur_.remaining();
            }

            // Raw (still quoted) caller slice for the current token: stable
            // error attribution and the quoted-subcommand lifetime anchor.
            [[nodiscard]]
            constexpr std::basic_string_view<Char> raw() const noexcept {
                return cur_.raw();
            }

          private:
            friend class BasicCmdlineLexer;

            constexpr iterator(
                BasicWinArgvView<Char>::iterator cur, std::default_sentinel_t /*end*/,
                BasicLexerConfig<Char>           cfg
            ) : cur_(cur), cfg_(cfg), at_end_(cur == std::default_sentinel) {
                if (!at_end_) {
                    load();
                }
            }

            static constexpr std::basic_string_view<Char> rebase_view(
                std::basic_string_view<Char> v, Char const* old_base, std::size_t old_len,
                Char const* new_base
            ) {
                if (v.empty()) {
                    return v;
                }
                if (v.data() >= old_base && v.data() + v.size() <= old_base + old_len) {
                    return std::basic_string_view<Char>{
                        new_base + static_cast<std::size_t>(v.data() - old_base), v.size()
                    };
                }
                return v;
            }

            constexpr void rebase_from(iterator const& other) {
                if (!uses_buf_ || len_ == 0) {
                    current_ = other.current_;
                    return;
                }
                Char const* old_base = other.buf_.data();
                Char const* new_base = buf_.data();
                current_.kind        = other.current_.kind;
                current_.name        = rebase_view(other.current_.name, old_base, len_, new_base);
                current_.value       = rebase_view(other.current_.value, old_base, len_, new_base);
                current_.has_value   = other.current_.has_value;
            }

            static constexpr bool needs_dequote(std::basic_string_view<Char> raw) {
                auto is_special = [](Char c) {
                    return c == static_cast<Char>('"') || c == static_cast<Char>('\\');
                };
                return std::ranges::any_of(raw, is_special);
            }

            // Dequotes `raw` into this iterator's buffer, returning the part
            // to classify. Sets `overflowed=true` when dequoting needs the
            // buffer but exceeds `kWinTokenMax` (caller emits `Error`).
            constexpr std::basic_string_view<Char>
            dequoted(std::basic_string_view<Char> raw, bool& overflowed) {
                overflowed = false;
                if (!needs_dequote(raw)) {
                    uses_buf_ = false;
                    len_      = 0;
                    return raw;
                }
                std::size_t len = 0;
                if (!try_dequote_win_token<Char, kWinTokenMax>(raw, buf_, len)) {
                    uses_buf_  = false;
                    len_       = 0;
                    overflowed = true;
                    return raw;
                }
                uses_buf_ = true;
                len_      = len;
                return std::basic_string_view<Char>{buf_.data(), len_};
            }

            constexpr void advance() {
                if (cur_ == std::default_sentinel) {
                    at_end_ = true;
                    return;
                }
                ++cur_;
                load();
            }

            constexpr void load() {
                if (cur_ == std::default_sentinel) {
                    at_end_ = true;
                    return;
                }
                auto raw = cur_.raw();
                // Overlong quoted tokens never truncate: surface an error
                // token (the parser reports `InvalidFormat` for it).
                if (cur_.overflow()) {
                    current_ = BasicToken<Char>{BasicToken<Char>::Kind::Error, raw, {}, true};
                    return;
                }
                // Trailing-delimiter handling mirrors BasicLexer: swallow the
                // delimiter element itself, rest is positional. The delimiter
                // comparison uses the dequoted view (a quoted `"--"` is still
                // the delimiter, matching argv semantics).
                if (cfg_.allow_trailing_args()) {
                    bool overflowed = false;
                    auto part       = dequoted(raw, overflowed);
                    if (overflowed) {
                        current_ = BasicToken<Char>{BasicToken<Char>::Kind::Error, raw, {}, true};
                        return;
                    }
                    if (!only_trailing_ && part == cfg_.trailing_delimiter) {
                        only_trailing_ = true;
                        ++cur_;
                        if (cur_ == std::default_sentinel) {
                            at_end_ = true;
                            return;
                        }
                        raw = cur_.raw();
                        if (cur_.overflow()) {
                            current_ =
                                BasicToken<Char>{BasicToken<Char>::Kind::Error, raw, {}, true};
                            return;
                        }
                    }
                    if (only_trailing_) {
                        overflowed = false;
                        part       = dequoted(raw, overflowed);
                        if (overflowed) {
                            current_ =
                                BasicToken<Char>{BasicToken<Char>::Kind::Error, raw, {}, true};
                        } else {
                            current_ = BasicToken<Char>::positional(part);
                        }
                        return;
                    }
                    current_ = classify_token(part, cfg_);
                    return;
                }
                bool overflowed = false;
                auto part       = dequoted(raw, overflowed);
                if (overflowed) {
                    current_ = BasicToken<Char>{BasicToken<Char>::Kind::Error, raw, {}, true};
                } else {
                    current_ = classify_token(part, cfg_);
                }
            }

            BasicWinArgvView<Char>::iterator cur_;
            BasicLexerConfig<Char>           cfg_;
            std::array<Char, kWinTokenMax>   buf_      = {};
            std::size_t                      len_      = 0;
            bool                             uses_buf_ = false;
            value_type                       current_{BasicToken<Char>::Kind::Error, {}, {}};
            bool                             at_end_        = false;
            bool                             only_trailing_ = false;
        };

        [[nodiscard]]
        constexpr iterator begin() const {
            return iterator(args_.begin(), args_.end(), cfg_);
        }

        [[nodiscard]]
        constexpr std::default_sentinel_t end() const noexcept {
            return {};
        }

      private:
        BasicWinArgvView<Char> args_;
        BasicLexerConfig<Char> cfg_;
    };

    using CmdlineLexer  = BasicCmdlineLexer<char>;
    using WCmdlineLexer = BasicCmdlineLexer<wchar_t>;

    static_assert(std::input_or_output_iterator<Lexer::iterator>);
    static_assert(std::sentinel_for<std::default_sentinel_t, Lexer::iterator>);
    static_assert(std::ranges::input_range<Lexer>);
    static_assert(std::input_or_output_iterator<WLexer::iterator>);
    static_assert(std::ranges::input_range<WLexer>);

} // namespace reopts::detail
