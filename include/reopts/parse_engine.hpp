#pragma once

//   SPDX-FileCopyrightText: 2026 Carlos Nihelton <cn@olivec.dev>
//   SPDX-License-Identifier: Apache-2.0
//

#include "reopts/detail/lexer.hpp"
#include "reopts/detail/reflection.hpp"
#include "reopts/parse_spec.hpp"

#include <array>
#include <expected>
#include <optional>
#include <span>
#include <string_view>
#include <type_traits>
#include <utility>

namespace reopts {
    namespace detail {
        // Raw cmdline errors borrow caller storage: this walker replays
        // dequoting while reporting each output character's raw source span.
        // Error-only, no allocation.
        template <typename Char, typename Fn>
        constexpr std::size_t walk_dequoted(std::basic_string_view<Char> raw, Fn&& emit) {
            auto const  quote     = static_cast<Char>('"');
            auto const  slash     = static_cast<Char>('\\');
            std::size_t out       = 0;
            std::size_t i         = 0;
            std::size_t n         = raw.size();
            bool        in_quotes = false;
            auto        put       = [&](std::size_t begin, std::size_t end) {
                emit(out, raw[begin], begin, end);
                ++out;
            };
            while (i < n) {
                if (raw[i] == slash) {
                    std::size_t j = i;
                    while (j < n && raw[j] == slash) {
                        ++j;
                    }
                    std::size_t num = j - i;
                    if (j < n && raw[j] == quote) {
                        std::size_t half = num / 2;
                        for (std::size_t k = 0; k < half; ++k) {
                            put(i + 2 * k, i + 2 * k + 2);
                        }
                        if (num % 2 == 1) {
                            put(j - 1, j + 1);
                            i = j + 1;
                        } else {
                            i = j;
                        }
                        continue;
                    }
                    for (std::size_t k = 0; k < num; ++k) {
                        put(i + k, i + k + 1);
                    }
                    i = j;
                    continue;
                }
                if (raw[i] == quote) {
                    if (in_quotes && i + 1 < n && raw[i + 1] == quote) {
                        put(i, i + 2);
                        i += 2;
                        continue;
                    }
                    in_quotes = !in_quotes;
                    ++i;
                    continue;
                }
                put(i, i + 1);
                ++i;
            }
            return out;
        }

        template <typename Char>
        constexpr std::size_t dequoted_length(std::basic_string_view<Char> raw) {
            return walk_dequoted(raw, [](std::size_t, Char, std::size_t, std::size_t) {});
        }

        template <typename Char>
        constexpr std::basic_string_view<Char>
        raw_dequoted_range(std::basic_string_view<Char> raw, std::size_t begin, std::size_t end) {
            if (begin >= end) {
                return {};
            }
            std::size_t total       = 0;
            std::size_t rb          = 0;
            std::size_t re          = 0;
            bool        begin_found = false;
            total = walk_dequoted(raw, [&](std::size_t out, Char, std::size_t b, std::size_t e) {
                if (out == begin) {
                    rb          = b;
                    begin_found = true;
                }
                if (out + 1 == end) {
                    re = e;
                }
            });
            if (!begin_found || end > total) {
                return {};
            }
            return raw.substr(rb, re - rb);
        }

        template <typename Char>
        constexpr std::basic_string_view<Char>
        raw_dequoted_name(std::basic_string_view<Char> raw, std::size_t start, Char separator) {
            std::size_t rb      = 0;
            std::size_t re      = 0;
            bool        started = false;
            bool        ended   = false;
            walk_dequoted(raw, [&](std::size_t out, Char c, std::size_t b, std::size_t e) {
                if (out < start || ended) {
                    return;
                }
                if (!started) {
                    started = true;
                    rb      = b;
                    re      = b;
                }
                if (c == separator) {
                    ended = true;
                    return;
                }
                re = e;
            });
            if (!started) {
                return {};
            }
            return raw.substr(rb, re - rb);
        }

        // Raw-cmdline dequoting stores borrowed-view members in iterator
        // buffers that die with the parse; reject those schemas up front.
        template <typename Struct, typename Char>
        consteval bool schema_has_borrowed_view() {
            static constexpr auto ctx = std::meta::access_context::current();
            static constexpr auto members =
                std::define_static_array(std::meta::nonstatic_data_members_of(^^Struct, ctx));
            bool found = false;
            template for (constexpr auto m : members) {
                if constexpr (is_borrowed_view<typename[:type_of(m):], Char>::value) {
                    found = true;
                }
            }
            return found;
        }

        // Whether this parse width captures a `--` remainder; gates the extra
        // argv pre-scan (ADR-004).
        template <typename Struct, typename Char>
        consteval bool has_span_member() {
            static constexpr auto ctx = std::meta::access_context::current();
            static constexpr auto members =
                std::define_static_array(std::meta::nonstatic_data_members_of(^^Struct, ctx));
            bool found = false;
            template for (constexpr auto m : members) {
                if constexpr (member_is_plain_span<m, Char>()) {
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
                if constexpr (member_is_plain_span<m, Char>()) {
                    ++count;
                }
            }
            if (count != 1) {
                throw "reopts structs support at most one span member";
            }
            template for (constexpr auto m : members) {
                if constexpr (member_is_plain_span<m, Char>()) {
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
                if constexpr (member_is_plain_span<m, Char>()) {
                    span_idx = i;
                    any      = true;
                }
                ++i;
            }
            return !any || span_idx + 1 == members.size();
        }

        template <typename Struct, typename Char>
        consteval bool has_remainder_member() {
            static constexpr auto ctx = std::meta::access_context::current();
            static constexpr auto members =
                std::define_static_array(std::meta::nonstatic_data_members_of(^^Struct, ctx));
            bool found = false;
            template for (constexpr auto m : members) {
                if constexpr (member_is_remainder_span<m, Char>()) {
                    found = true;
                }
            }
            return found;
        }

        template <typename Struct, typename Char>
        consteval std::meta::info remainder_member_of() {
            static constexpr auto ctx = std::meta::access_context::current();
            static constexpr auto members =
                std::define_static_array(std::meta::nonstatic_data_members_of(^^Struct, ctx));
            std::size_t count = 0;
            template for (constexpr auto m : members) {
                if constexpr (member_is_remainder_span<m, Char>()) {
                    ++count;
                }
            }
            if (count != 1) {
                throw "reopts structs support at most one remainder member";
            }
            template for (constexpr auto m : members) {
                if constexpr (member_is_remainder_span<m, Char>()) {
                    return m;
                }
            }
            throw "unreachable: remainder member counted but not found";
        }

        template <typename Struct, typename Char>
        consteval bool remainder_member_is_last() {
            static constexpr auto ctx = std::meta::access_context::current();
            static constexpr auto members =
                std::define_static_array(std::meta::nonstatic_data_members_of(^^Struct, ctx));
            std::size_t span_idx = 0;
            bool        any      = false;
            std::size_t i        = 0;
            template for (constexpr auto m : members) {
                if constexpr (member_is_remainder_span<m, Char>()) {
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
        consteval bool
        spec_spellings_overlap(BasicParamSpec<Char> const& a, BasicParamSpec<Char> const& b) {
            auto eq = [](std::string_view x, std::string_view y) constexpr {
                return !x.empty() && Style::template names_equal<char>(x, y);
            };
            if (eq(a.name, b.name) || eq(a.name, b.negated_name) || eq(a.negated_name, b.name) ||
                eq(a.negated_name, b.negated_name)) {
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
        consteval bool has_shadowed_positional(std::array<BasicParamSpec<Char>, N> const& specs) {
            // A repeating positional consumes every positional from its
            // order onward, so any fillable positional after one (span
            // members excluded — they capture the `--` remainder, never
            // the positional fill) could never receive a value.
            bool repeating_seen = false;
            for (std::size_t i = 0; i < N; ++i) {
                bool fillable =
                    specs[i].is_positional() && !specs[i].is_span && !specs[i].is_remainder;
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
        // the `--` remainder, never the positional fill). Gates top-level
        // positionals alongside a subcommand variant.
        template <typename Char, std::size_t N>
        consteval bool has_fillable_positional(std::array<BasicParamSpec<Char>, N> const& specs) {
            for (std::size_t i = 0; i < N; ++i) {
                if (specs[i].is_positional() && !specs[i].is_span && !specs[i].is_remainder) {
                    return true;
                }
            }
            return false;
        }

        template <typename Char, std::size_t N>
        consteval bool has_required_params(std::array<BasicParamSpec<Char>, N> const& specs) {
            for (std::size_t i = 0; i < N; ++i) {
                if (specs[i].is_required) {
                    return true;
                }
            }
            return false;
        }

        template <typename Style, typename Char, std::size_t N>
        consteval bool has_duplicate_spellings(std::array<BasicParamSpec<Char>, N> const& specs) {
            // Subcommand slots carry the member name for missing-required
            // errors but own no spellings; dispatch matches alternatives,
            // never the slot itself.
            for (std::size_t i = 0; i < N; ++i) {
                if (specs[i].is_subcommand || specs[i].is_remainder) {
                    continue;
                }
                for (std::size_t j = i + 1; j < N; ++j) {
                    if (specs[j].is_subcommand || specs[j].is_remainder) {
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
            std::basic_string_view<Char> tok, std::span<Char const* const> rest,
            std::span<Char const* const> anchor, BasicLexerConfig<Char> cfg
        );

        template <typename V, typename Style, typename Char>
        std::expected<V, BasicParseError<Char>> parse_variant_alt(
            std::basic_string_view<Char> tok, std::basic_string_view<Char> rest,
            std::basic_string_view<Char> anchor, BasicLexerConfig<Char> cfg
        );

        // Subcommand remainder, normalized across lexer kinds: the argv
        // path borrows the remaining argv span, the raw-cmdline path the
        // remaining command-line view. Exactly one side is live per call;
        // the dispatch hook reads it back through the matching
        // `parse_variant_alt` overload. Lets the erased loop below stay
        // lexer-agnostic past this point.
        template <typename Char>
        struct SubcommandRemainder {
            std::span<Char const* const> args{};
            std::basic_string_view<Char> cmdline{};
            std::span<Char const* const> anchor_args{};
            std::basic_string_view<Char> anchor_cmdline{};
            bool                         from_cmdline = false;
        };

        template <typename Char>
        using SubcommandDispatch = std::optional<BasicParseError<Char>> (*)(
            void*, std::basic_string_view<Char>, SubcommandRemainder<Char>, BasicLexerConfig<Char>
        );

        // Per-struct subcommand glue, called at most once per parse
        // (dispatch breaks the token loop): match the token against the
        // variant's alternatives and assign the winner to the slot. One
        // thin instantiation per (Struct, Style, Char) instead of the
        // whole token loop.
        template <typename Struct, typename Style, typename Char>
        std::optional<BasicParseError<Char>> dispatch_subcommand_slot(
            void* aggregate, std::basic_string_view<Char> name, SubcommandRemainder<Char> remainder,
            BasicLexerConfig<Char> cfg
        ) {
            constexpr auto slot = detail::subcommand_member_of<Struct>();
            using Variant = typename detail::subcommand_variant_of<typename[:type_of(slot):]>::type;
            auto sub      = remainder.from_cmdline ?
                                detail::parse_variant_alt<Variant, Style, Char>(
                                    name, remainder.cmdline, remainder.anchor_cmdline, cfg
                                ) :
                                detail::parse_variant_alt<Variant, Style, Char>(
                                    name, remainder.args, remainder.anchor_args, cfg
                                );
            if (!sub) {
                return sub.error();
            }
            static_cast<Struct*>(aggregate)->[:slot:] = std::move(*sub);
            return std::nullopt;
        }

        // Shared token loop: four instantiations per TU, independent of the
        // struct. The wrapper supplies specs, aggregate, seen set, subcommand
        // hook, and comparator; per-member stores stay in `spec.func`.
        // See ADR-008.
        template <typename Char, typename Lex>
        std::optional<BasicParseError<Char>> parse_loop(
            Lex lexer, std::span<detail::BasicParamSpec<Char> const> specs, void* aggregate,
            std::span<bool> seen, BasicLexerConfig<Char> cfg, std::size_t arg_count,
            bool require_args, bool has_span, bool has_remainder,
            std::span<Char const* const> raw_args, std::span<Char const* const>* remainder_out,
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
                // Defense in depth: empty spellings are unrepresentable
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
                detail::BasicToken<Char>     token = *it;
                // Saved before any lookahead can advance/reuse the iterator
                // buffer; cmdline errors map back into this caller slice.
                std::basic_string_view<Char> raw_token{};
                if constexpr (std::is_same_v<Lex, detail::BasicCmdlineLexer<Char>>) {
                    raw_token = it.raw();
                }
                auto raw_name = [&](std::size_t start) {
                    return detail::raw_dequoted_name<Char>(
                        raw_token, start, cfg.param_value_separator
                    );
                };
                auto raw_char = [&](std::size_t at) {
                    return detail::raw_dequoted_range<Char>(raw_token, at, at + 1);
                };
                auto raw_whole = [&]() {
                    return detail::raw_dequoted_range<Char>(
                        raw_token, 0, detail::dequoted_length<Char>(raw_token)
                    );
                };
                // Shared delivery for long and short named matches: negated
                // `=value` rejection, presence-vs-value dispatch,
                // spaced-value lookahead, func call, seen marking. Single
                // shorts reuse it with negated=false; cluster chars call it
                // per char (bare presence) or with the rest-of-token as the
                // value. `has_val` and `err` let clusters override the
                // token's own flags/views. Returns the error to propagate,
                // if any (else the caller `continue`s the outer token loop).
                auto map_error = [&](BasicParseError<Char> e, std::size_t subject_offset,
                                     std::size_t subject_len) {
                    if constexpr (std::is_same_v<Lex, detail::BasicCmdlineLexer<Char>>) {
                        auto mapped =
                            subject_len == std::basic_string_view<Char>::npos ?
                                raw_name(subject_offset) :
                                detail::raw_dequoted_range<Char>(
                                    raw_token, subject_offset, subject_offset + subject_len
                                );
                        if (mapped.empty() && !e.argv.empty()) {
                            mapped = raw_token;
                        }
                        e.argv = mapped;
                    }
                    return e;
                };
                auto deliver =
                    [&](std::size_t idx, bool negated, std::basic_string_view<Char> val,
                        bool                         has_val,
                        std::basic_string_view<Char> err) -> std::optional<BasicParseError<Char>> {
                    auto const& spec = specs[idx];
                    auto        fail = [&](ParseErrc code, std::basic_string_view<Char> v) {
                        if constexpr (std::is_same_v<Lex, detail::BasicCmdlineLexer<Char>>) {
                            return BasicParseError<Char>{code, err};
                        } else {
                            return BasicParseError<Char>{code, err, v};
                        }
                    };
                    if (spec.is_once && seen[idx]) {
                        return fail(ParseErrc::DuplicateParam, val);
                    }
                    // The negated form never takes a value (`--no-sync=x`
                    // is not double negation, it is an error).
                    if (negated && has_val) {
                        return fail(ParseErrc::InvalidFormat, val);
                    }
                    // Presence-only params (counters, plain bool flags):
                    // bare presence carries the value, `=value` is rejected,
                    // and the next argument is never consumed. The lexer
                    // stays type-ignorant; the spec decides here in the
                    // parser. The same func delivers true/false via the
                    // `negated` bit.
                    if (spec.is_counter || !spec.takes_value) {
                        if (has_val) {
                            return fail(ParseErrc::InvalidFormat, val);
                        }
                        if (auto errc = spec.func(aggregate, val, negated); errc.has_value()) {
                            return fail(*errc, val);
                        }
                        seen[idx] = true;
                        return std::nullopt;
                    }
                    // Probe with a copied iterator so a miss leaves `it`
                    // untouched and a cmdline probe cannot clobber the current
                    // views (ADR-007).
                    if (!has_val && !negated) {
                        auto probe = it;
                        ++probe;
                        if (probe != lexer.end() &&
                            probe->kind == detail::BasicToken<Char>::Kind::Positional &&
                            !probe.in_trailing()) {
                            if constexpr (std::is_same_v<Lex, detail::BasicCmdlineLexer<Char>>) {
                                // Staged only on the cmdline lookahead arm;
                                // argv keeps borrowing the caller token.
                                std::array<Char, detail::kWinTokenMax> val_buf{};
                                std::basic_string_view<Char>           pv = probe->value;
                                if (pv.size() <= val_buf.size()) {
                                    for (std::size_t i = 0; i < pv.size(); ++i) {
                                        val_buf[i] = pv[i];
                                    }
                                    val = std::basic_string_view<Char>{val_buf.data(), pv.size()};
                                } else {
                                    // Overlong fast-path view: already stable,
                                    // borrows the cmdline directly.
                                    val = pv;
                                }
                                it = std::move(probe);
                                if (auto errc = spec.func(aggregate, val, negated);
                                    errc.has_value()) {
                                    return fail(*errc, val);
                                }
                                seen[idx] = true;
                                return std::nullopt;
                            } else {
                                val = probe->value;
                            }
                            it = std::move(probe);
                        }
                    }
                    if (auto errc = spec.func(aggregate, val, negated); errc.has_value()) {
                        return fail(*errc, val);
                    }
                    seen[idx] = true;
                    return std::nullopt;
                };
                if (token.kind == detail::BasicToken<Char>::Kind::NamedParam) {
                    std::size_t idx     = match_named(token.name);
                    bool        negated = false;
                    if (idx == specs.size()) {
                        idx     = match_negated(token.name);
                        negated = (idx != specs.size());
                    }
                    if (idx == specs.size()) {
                        std::basic_string_view<Char> subject = token.name;
                        if constexpr (std::is_same_v<Lex, detail::BasicCmdlineLexer<Char>>) {
                            subject =
                                raw_name(cfg.allow_bare_key_values() ? 0 : cfg.long_prefix.size());
                            if (subject.empty() && !token.name.empty()) {
                                subject = raw_token;
                            }
                        }
                        return BasicParseError<Char>{ParseErrc::InvalidParam, subject};
                    }
                    if (auto err =
                            deliver(idx, negated, token.value, token.has_value, token.name)) {
                        return map_error(
                            *err, cfg.allow_bare_key_values() ? 0 : cfg.long_prefix.size(),
                            std::basic_string_view<Char>::npos
                        );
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
                        std::basic_string_view<Char> subject = token.name;
                        if constexpr (std::is_same_v<Lex, detail::BasicCmdlineLexer<Char>>) {
                            subject = raw_name(1);
                            if (subject.empty() && !token.name.empty()) {
                                subject = raw_token;
                            }
                        }
                        return BasicParseError<Char>{ParseErrc::InvalidParam, subject};
                    }
                    if (auto err = deliver(idx, false, token.value, token.has_value, token.name)) {
                        return map_error(*err, 1, std::basic_string_view<Char>::npos);
                    }
                    continue;
                }
                if (token.kind == detail::BasicToken<Char>::Kind::LikelyClusteredShortParam) {
                    // Flag bundles (`-abc`) with an optional trailing value
                    // (`-aIx` → `a`, `I="x"`). `=` binds to exactly one
                    // short, so a multi-char cluster carrying one is rejected
                    // (`-n=5` is fine; `-an=5` is not).
                    if (token.has_value) {
                        std::basic_string_view<Char> subject = token.name;
                        if constexpr (std::is_same_v<Lex, detail::BasicCmdlineLexer<Char>>) {
                            subject = raw_name(1);
                            if (subject.empty() && !token.name.empty()) {
                                subject = raw_token;
                            }
                        }
                        return BasicParseError<Char>{ParseErrc::InvalidFormat, subject};
                    }
                    for (std::size_t i = 0; i < token.name.size(); ++i) {
                        Char                         ch       = token.name[i];
                        std::basic_string_view<Char> charview = token.name.substr(i, 1);
                        std::size_t                  idx      = match_short(ch);
                        if (idx == specs.size()) {
                            std::basic_string_view<Char> subject = charview;
                            if constexpr (std::is_same_v<Lex, detail::BasicCmdlineLexer<Char>>) {
                                subject = raw_char(1 + i);
                                if (subject.empty() && !charview.empty()) {
                                    subject = raw_token;
                                }
                            }
                            return BasicParseError<Char>{ParseErrc::InvalidParam, subject};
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
                                return map_error(*err, 1 + i, 1);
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
                            return map_error(*err, 1 + i, 1);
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
                            std::size_t consumed = raw_args.size() - it.remaining_args().size() - 1;
                            remainder.args       = raw_args.subspan(consumed + 1);
                            remainder.anchor_args = raw_args.subspan(consumed);
                        } else {
                            remainder.cmdline        = it.remaining();
                            remainder.anchor_cmdline = it.remaining_from_current();
                            remainder.from_cmdline   = true;
                        }
                        if (auto err =
                                dispatch_subcommand(aggregate, token.value, remainder, cfg)) {
                            if constexpr (std::is_same_v<Lex, detail::BasicCmdlineLexer<Char>>) {
                                // The unknown-token error echoes `token.value`;
                                // remap it to the caller's raw slice. Inner
                                // alternative errors keep their own attribution.
                                if (err->code == ParseErrc::InvalidSubcommand &&
                                    err->argv.data() == token.value.data() &&
                                    err->argv.size() == token.value.size()) {
                                    err->argv = raw_whole();
                                }
                            }
                            return err;
                        }
                        for (std::size_t i = 0; i < specs.size(); ++i) {
                            if (specs[i].is_subcommand) {
                                seen[i] = true;
                            }
                        }
                        break;
                    }
                    if (has_remainder) {
                        if constexpr (std::is_same_v<Lex, detail::BasicLexer<Char>>) {
                            std::size_t consumed = raw_args.size() - it.remaining_args().size() - 1;
                            if (remainder_out != nullptr) {
                                *remainder_out = raw_args.subspan(consumed);
                            }
                            for (std::size_t i = 0; i < specs.size(); ++i) {
                                if (specs[i].is_remainder) {
                                    seen[i] = true;
                                }
                            }
                            break;
                        }
                        return BasicParseError<Char>{
                            ParseErrc::TrailingArgsNotSupported, raw_whole()
                        };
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
                                ParseErrc::TrailingArgsNotSupported, raw_whole()
                            };
                        }
                    }
                    std::size_t idx = specs.size();
                    for (std::size_t i = 0; i < specs.size(); ++i) {
                        if (specs[i].is_positional() && !specs[i].is_span &&
                            !specs[i].is_remainder && !seen[i]) {
                            idx = i;
                            break;
                        }
                    }
                    if (idx == specs.size()) {
                        std::basic_string_view<Char> subject = token.value;
                        if constexpr (std::is_same_v<Lex, detail::BasicCmdlineLexer<Char>>) {
                            subject = raw_whole();
                        }
                        return BasicParseError<Char>{ParseErrc::TrailingArgsNotSupported, subject};
                    }
                    if (auto errc = specs[idx].func(aggregate, token.value, false);
                        errc.has_value()) {
                        std::basic_string_view<Char> subject = token.value;
                        if constexpr (std::is_same_v<Lex, detail::BasicCmdlineLexer<Char>>) {
                            subject = raw_whole();
                        }
                        return BasicParseError<Char>{*errc, subject};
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
                std::basic_string_view<Char> subject = token.name;
                if constexpr (std::is_same_v<Lex, detail::BasicCmdlineLexer<Char>>) {
                    subject = raw_whole();
                }
                return BasicParseError<Char>{ParseErrc::InvalidParam, subject};
            }

            for (std::size_t i = 0; i < specs.size(); ++i) {
                if (specs[i].is_required && !seen[i]) {
                    // Wide errors cannot borrow narrow immortal names, so they
                    // carry an empty view; narrow borrows the spec name or
                    // positional label (ADR-005).
                    if constexpr (std::is_same_v<Char, char>) {
                        std::string_view label =
                            specs[i].name.empty() ? specs[i].positional_label : specs[i].name;
                        return BasicParseError<Char>{
                            ParseErrc::MissingRequiredParam,
                            std::basic_string_view<Char>{label.data(), label.size()}
                        };
                    } else {
                        return BasicParseError<Char>{
                            ParseErrc::MissingRequiredParam, std::basic_string_view<Char>{}
                        };
                    }
                }
            }
            return std::nullopt;
        }

        template <typename Style, typename Char>
        bool matches_help_spelling(std::basic_string_view<Char> token) {
            for (std::string_view spelling : Style::help_request_spellings()) {
                if (Style::template names_equal<Char>(spelling, token)) {
                    return true;
                }
            }
            return false;
        }

        template <typename Struct, typename Style, typename Char, typename Lex>
        std::expected<Struct, BasicParseError<Char>> parse_struct_impl(
            Lex lexer, std::span<Char const* const> raw_args, std::size_t arg_count,
            BasicLexerConfig<Char> cfg, bool require_args
        ) {
            static constexpr auto specs = detail::describe_params<Struct, Style, Char>();
            static_assert(
                specs.size() > 0,
                "reopts structs must declare at least one member: empty structs have "
                "nothing to parse"
            );
            // The struct is value-initialized and members are assigned through
            // splices; name the default-constructibility failure (ADR-005).
            static_assert(
                std::is_default_constructible_v<Struct>,
                detail::not_default_constructible_msg<Struct>()
            );
            // Struct blurb: at most one Help, no embedded NUL (member
            // payloads are checked in make_spec above).
            static_assert(
                detail::single_payload_annotations_valid<^^Struct, Help>(),
                detail::single_payload_annotation_msg<^^Struct, Help>()
            );
            // Negation synthesizes spellings (`no-<name>`), so collisions
            // (e.g. `no_cache` vs. negatable `cache`) are reachable: fail the
            // build instead of routing by match order.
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
                     !detail::has_remainder_member<Struct, Char>() &&
                     !detail::has_fillable_positional(specs)),
                "A subcommand variant owns the trailing remainder: no span member and "
                "no top-level positionals alongside it (the first positional token is "
                "the subcommand name)"
            );
            static_assert(
                detail::remainder_member_is_last<Struct, Char>(),
                "Remainder members capture the trailing argv and must be "
                "the last member of the struct"
            );
            static_assert(
                !(detail::has_span_member<Struct, Char>() &&
                  detail::has_remainder_member<Struct, Char>()),
                "A struct captures at most one trailing span: a plain `--` span "
                "member and a remainder member cannot coexist"
            );
            static_assert(
                !(detail::has_subcommand_member<Struct>() &&
                  detail::has_remainder_member<Struct, Char>()),
                "A subcommand variant owns the trailing remainder: no remainder "
                "member alongside it"
            );
            static_assert(
                !detail::has_remainder_member<Struct, Char>() ||
                    !detail::has_fillable_positional(specs),
                "A remainder member owns the trailing argv: no top-level "
                "positionals alongside it (the first positional token starts "
                "the remainder)"
            );
            // Per-struct remainder after erasure: the specs table (consteval
            // above), the aggregate, and the subcommand hook when the struct
            // declares a variant member (null otherwise — dispatch never runs
            // then). The token loop itself is shared across all structs.
            if constexpr (HasHelpRequestSpellings<Style>) {
                if (auto first = lexer.begin(); first != lexer.end()) {
                    detail::BasicToken<Char> token = *first;
                    if (token.kind == detail::BasicToken<Char>::Kind::Positional &&
                        !first.in_trailing() &&
                        detail::matches_help_spelling<Style, Char>(token.value)) {
                        std::basic_string_view<Char> help_argv = token.value;
                        if constexpr (std::is_same_v<Lex, detail::BasicCmdlineLexer<Char>>) {
                            help_argv = first.raw();
                        }
                        return std::expected<Struct, BasicParseError<Char>>(
                            std::unexpect, ParseErrc::HelpRequested, help_argv
                        );
                    }
                }
            }
            Struct                           result{};
            std::array<bool, specs.size()>   seen{};
            detail::SubcommandDispatch<Char> dispatch = nullptr;
            if constexpr (detail::has_subcommand_member<Struct>()) {
                dispatch = &detail::dispatch_subcommand_slot<Struct, Style, Char>;
            }
            std::span<Char const* const> remainder{};
            if (auto err = detail::parse_loop<Char, Lex>(
                    lexer,
                    std::span<detail::BasicParamSpec<Char> const>{specs.data(), specs.size()},
                    &result, std::span<bool>{seen.data(), seen.size()}, cfg, arg_count,
                    require_args && detail::has_required_params(specs),
                    detail::has_span_member<Struct, Char>(),
                    detail::has_remainder_member<Struct, Char>(), raw_args, &remainder, dispatch,
                    detail::select_names_equal<Style, Char>()
                )) {
                return std::unexpected(*err);
            }
            if constexpr (detail::has_remainder_member<Struct, Char>()) {
                result.[:detail::remainder_member_of<Struct, Char>():] = remainder;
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
            BasicLexerConfig<Char>       cfg          = Style::template lexer_config<Char>(),
            bool                         require_args = true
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
                detail::BasicLexer<Char>{args, cfg}, args, args.size(), cfg, require_args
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
            BasicLexerConfig<Char>       cfg          = Style::template lexer_config<Char>(),
            bool                         require_args = true
        ) {
            static_assert(
                !detail::schema_has_borrowed_view<Struct, Char>(),
                "reopts: parse_cmdline cannot store std::basic_string_view members; "
                "use an owning member or parse(argv)"
            );
            // arg_count: count lazily without materializing (empty counts as 0).
            std::size_t n = 0;
            for ([[maybe_unused]]
                 auto arg : detail::BasicWinArgvView<Char>{cmdline}) {
                ++n;
            }
            return detail::parse_struct_impl<Struct, Style, Char>(
                detail::BasicCmdlineLexer<Char>{cmdline, cfg}, {}, n, cfg, require_args
            );
        }

        // Subcommand dispatch context: the innermost failing dispatch owns
        // the anchor, so an outer level only fills an empty remainder.
        template <typename Char, typename Anchor>
        void attach_dispatch_context(BasicParseError<Char>& err, Anchor anchor) {
            bool empty = false;
            std::visit(
                [&](auto const& slot) {
                    if constexpr (
                        std::is_same_v<std::remove_cvref_t<decltype(slot)>, std::monostate>
                    ) {
                        empty = true;
                    }
                },
                err.remainder
            );
            if (empty) {
                err.remainder = anchor;
            }
            ++err.depth;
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
            std::basic_string_view<Char> tok, std::span<Char const* const> rest,
            std::span<Char const* const> anchor, BasicLexerConfig<Char> cfg
        ) {
            // Bare top-level variants get the same name-validity check
            // as member subcommand slots — an unroutable alternative is a
            // build error, not a silent first-match.
            static_assert(
                detail::variant_names_valid<Style, V>(), detail::variant_names_msg<Style, V>()
            );
            // An empty token (explicit `""` argv element) never matches
            // a spelling — it is InvalidSubcommand, not a dispatch.
            if (tok.empty()) {
                BasicParseError<Char> err{ParseErrc::InvalidSubcommand, tok};
                err.remainder = anchor;
                return std::unexpected(std::move(err));
            }
            static constexpr auto alts = variant_alternatives<V>::infos();
            template for (constexpr auto a : alts) {
                bool named =
                    Style::template names_equal<Char>(subcommand_primary_name<Style, a>(), tok);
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
                        BasicParseError<Char> err = sub.error();
                        attach_dispatch_context(err, anchor);
                        return std::unexpected(std::move(err));
                    }
                    return V{std::move(*sub)};
                }
            }
            BasicParseError<Char> err{ParseErrc::InvalidSubcommand, tok};
            err.remainder = anchor;
            return std::unexpected(std::move(err));
        }

        template <typename V, typename Style, typename Char>
        std::expected<V, BasicParseError<Char>> parse_variant_alt(
            std::basic_string_view<Char> tok, std::basic_string_view<Char> rest,
            std::basic_string_view<Char> anchor, BasicLexerConfig<Char> cfg
        ) {
            static_assert(
                detail::variant_names_valid<Style, V>(), detail::variant_names_msg<Style, V>()
            );
            if (tok.empty()) {
                BasicParseError<Char> err{ParseErrc::InvalidSubcommand, tok};
                err.remainder = anchor;
                return std::unexpected(std::move(err));
            }
            static constexpr auto alts = variant_alternatives<V>::infos();
            template for (constexpr auto a : alts) {
                bool named =
                    Style::template names_equal<Char>(subcommand_primary_name<Style, a>(), tok);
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
                        BasicParseError<Char> err = sub.error();
                        attach_dispatch_context(err, anchor);
                        return std::unexpected(std::move(err));
                    }
                    return V{std::move(*sub)};
                }
            }
            BasicParseError<Char> err{ParseErrc::InvalidSubcommand, tok};
            err.remainder = anchor;
            return std::unexpected(std::move(err));
        }

        // Bare-variant parse (top-level `std::variant`, no globals): the first
        // token dispatches, the rest parses as the alternative. T is the
        // declared type (`V` or `optional<V>`); V is the unwrapped variant.
        template <typename T, typename V, typename Style, typename Char>
        std::expected<Parsed<T, Char>, BasicParseError<Char>> parse_bare_span(
            std::span<Char const* const> rest, std::basic_string_view<Char> prog,
            BasicLexerConfig<Char> cfg
        ) {
            if (rest.empty()) {
                if constexpr (is_optional<T>::value) {
                    return Parsed<T, Char>{T{}, prog};
                }
                return std::expected<Parsed<T, Char>, BasicParseError<Char>>(
                    std::unexpect, ParseErrc::MissingRequiredParam, std::basic_string_view<Char>{}
                );
            }
            auto matched = parse_variant_alt<V, Style, Char>(
                std::basic_string_view<Char>{rest[0]}, rest.subspan(1), rest, cfg
            );
            if (!matched) {
                return std::unexpected(matched.error());
            }
            if constexpr (is_optional<T>::value) {
                return Parsed<T, Char>{T{std::move(*matched)}, prog};
            } else {
                return Parsed<T, Char>{std::move(*matched), prog};
            }
        }

        template <typename T, typename V, typename Style, typename Char>
        std::expected<Parsed<T, Char>, BasicParseError<Char>> parse_bare_cmdline(
            typename detail::BasicWinArgvView<Char>::iterator it, bool has_token,
            std::basic_string_view<Char> prog, BasicLexerConfig<Char> cfg
        ) {
            if (!has_token) {
                if constexpr (is_optional<T>::value) {
                    return Parsed<T, Char>{T{}, prog};
                }
                return std::expected<Parsed<T, Char>, BasicParseError<Char>>(
                    std::unexpect, ParseErrc::MissingRequiredParam, std::basic_string_view<Char>{}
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
            auto const                   raw_tok = it.raw();
            std::basic_string_view<Char> anchor  = it.remaining();
            std::basic_string_view<Char> tok     = *it;
            using Iterator = typename detail::BasicWinArgvView<Char>::iterator;
            std::optional<Iterator> held;
            if (tok.data() != raw_tok.data() || tok.size() != raw_tok.size()) {
                // Dequoted token aliases the splitter buffer; keep the iterator
                // alive across `++it`, which reuses that buffer.
                held.emplace(it);
                tok = **held;
            }
            ++it;
            auto matched = parse_variant_alt<V, Style, Char>(tok, it.remaining(), anchor, cfg);
            if (!matched) {
                BasicParseError<Char> err = matched.error();
                if (err.code == ParseErrc::InvalidSubcommand && err.argv.data() == tok.data() &&
                    err.argv.size() == tok.size()) {
                    err.argv = detail::raw_dequoted_range<Char>(
                        raw_tok, 0, detail::dequoted_length<Char>(raw_tok)
                    );
                }
                return std::expected<Parsed<T, Char>, BasicParseError<Char>>(
                    std::unexpect, std::move(err)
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
    /// the first token with no globals. The schema is the accessible direct
    /// non-static data members in declaration order; hidden members fail
    /// the build, while base classes, statics, and functions are ignored.
    /// `T` (and every bare-variant alternative) must be
    /// default-constructible with assignable members. Plain values are required; `optional`,
    /// `vector`, `bool`, and counters are not. A trailing `std::span<Char const* const>` member
    /// must be last and captures the argv `--` remainder contiguously
    /// (empty without `--`); a variant slot must be last with no span or
    /// top-level positionals. Matching is Style-decided: names, aliases,
    /// and negated spellings use `names_equal`, shorts match exactly, and
    /// the first positional token dispatches bare variants and subcommand
    /// slots (empty tokens never dispatch). Unknown names or shorts are
    /// `InvalidParam`; unknown subcommands are `InvalidSubcommand`. A valued
    /// parameter consumes the next token only when it is positional and not
    /// past `--`; positionals fill in strict struct order, and extras are
    /// `TrailingArgsNotSupported`. Every `args` element must be non-null; empty input
    /// is `NoArguments`. `Style` selects naming, negation, and matching;
    /// `cfg` varies the lexer alphabet at runtime. One rule everywhere:
    /// `parse()` owns prog handling; the engine underneath never sees it.
    template <typename T, typename Style = GNUStyle, typename Char>
    std::expected<Parsed<T, Char>, BasicParseError<Char>> parse(
        std::span<Char const* const> args,
        BasicLexerConfig<Char>       cfg = Style::template lexer_config<Char>()
    ) {
        static_assert(std::is_class_v<T>, "parse() takes a struct or a variant");
        if (args.empty() || args.front() == nullptr) {
            return std::expected<Parsed<T, Char>, BasicParseError<Char>>(
                std::unexpect, ParseErrc::NoArguments, std::basic_string_view<Char>{}
            );
        }
        std::basic_string_view<Char> prog{args[0]};
        std::span<Char const* const> rest = args.subspan(1);
        using V                           = typename detail::subcommand_variant_of<T>::type;
        if constexpr (detail::is_variant<V>::value) {
            return detail::parse_bare_span<T, V, Style, Char>(rest, prog, cfg);
        } else {
            auto result = detail::parse_struct<T, Style, Char>(rest, cfg);
            if (!result) {
                return std::unexpected(result.error());
            }
            return Parsed<T, Char>{std::move(*result), prog};
        }
    }

    /// `main`/`wmain` form: `parse<T>(argc, argv)`. `Char` deduces from
    /// `argv`; `prog` borrows `argv[0]`. A non-positive `argc` or null
    /// `argv` is `NoArguments`; otherwise the span contract above applies.
    template <typename T, typename Style = GNUStyle, typename Char>
    std::expected<Parsed<T, Char>, BasicParseError<Char>> parse(
        int argc, Char const* const* argv,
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
    /// is `prog`, the rest parses (and dispatches) as usual. Splitting uses
    /// `CommandLineToArgvW`-equivalent dequoting: backslash runs follow the
    /// `2n`/`2n+1` rules, quotes toggle or yield literals, mid-token quotes
    /// are removed, and an unterminated quote closes at the end. Plain tokens
    /// borrow the cmdline; quote/backslash tokens use a per-token 1024-char
    /// stack buffer, and an overlong one is `InvalidFormat`. A quoted `"--"`
    /// still delimits, matching argv. An empty command line is `NoArguments`; otherwise the span
    /// contract above applies, except borrowed-view members are rejected at compile time: a span
    /// member stays empty and any `--` remainder is `TrailingArgsNotSupported`.
    template <typename T, typename Style = GNUStyle, typename Char>
    std::expected<Parsed<T, Char>, BasicParseError<Char>> parse(
        std::basic_string_view<Char> cmdline,
        BasicLexerConfig<Char>       cfg = Style::template lexer_config<Char>()
    ) {
        static_assert(std::is_class_v<T>, "parse() takes a struct or a variant");
        detail::BasicWinArgvView<Char> view{cmdline};
        auto                           it = view.begin();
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
        std::basic_string_view<Char> prog = it.raw();
        ++it;
        using V = typename detail::subcommand_variant_of<T>::type;
        if constexpr (detail::is_variant<V>::value) {
            return detail::parse_bare_cmdline<T, V, Style, Char>(
                it, it != std::default_sentinel, prog, cfg
            );
        } else {
            auto result = detail::parse_cmdline<T, Style, Char>(it.remaining(), cfg);
            if (!result) {
                return std::unexpected(result.error());
            }
            return Parsed<T, Char>{std::move(*result), prog};
        }
    }

    /// Staged parse without prog stripping: parses every element of `args`
    /// as an argument. Use after a `[[=Remainder]]` member to parse the
    /// borrowed remainder span with a second parser, possibly under another
    /// style. Structs parse as usual; bare variants dispatch on the first
    /// token. Empty input with no required params succeeds; otherwise it is
    /// `NoArguments` or `MissingRequiredParam` per the usual rules. Zero
    /// allocation on the success path for non-owning members.
    template <typename T, typename Style = GNUStyle, typename Char>
    std::expected<T, BasicParseError<Char>> parse_args(
        std::span<Char const* const> args,
        BasicLexerConfig<Char>       cfg = Style::template lexer_config<Char>()
    ) {
        static_assert(std::is_class_v<T>, "parse_args() takes a struct or a variant");
        using V = typename detail::subcommand_variant_of<T>::type;
        if constexpr (detail::is_variant<V>::value) {
            if (args.empty()) {
                if constexpr (detail::is_optional<T>::value) {
                    return T{};
                } else {
                    return std::expected<T, BasicParseError<Char>>(
                        std::unexpect, ParseErrc::MissingRequiredParam,
                        std::basic_string_view<Char>{}
                    );
                }
            }
            auto matched = detail::parse_variant_alt<V, Style, Char>(
                std::basic_string_view<Char>{args[0]}, args.subspan(1), args, cfg
            );
            if (!matched) {
                return std::unexpected(matched.error());
            }
            if constexpr (detail::is_optional<T>::value) {
                return T{std::move(*matched)};
            } else {
                return T{std::move(*matched)};
            }
        } else {
            return detail::parse_struct<T, Style, Char>(args, cfg);
        }
    }

    /// `argc`/`argv` form of `parse_args`: parses every element with no prog
    /// stripping. `Char` deduces from `argv`.
    template <typename T, typename Style = GNUStyle, typename Char>
    std::expected<T, BasicParseError<Char>> parse_args(
        int argc, Char const* const* argv,
        BasicLexerConfig<Char> cfg = Style::template lexer_config<Char>()
    ) {
        if (argc < 0 || argv == nullptr) {
            return std::expected<T, BasicParseError<Char>>(
                std::unexpect, ParseErrc::NoArguments, std::basic_string_view<Char>{}
            );
        }
        return parse_args<T, Style, Char>(
            std::span<Char const* const>{argv, static_cast<std::size_t>(argc)}, cfg
        );
    }
} // namespace reopts
