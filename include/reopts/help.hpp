#pragma once

// Help-text rendering. `[[=Help{"..."}]]` supplies msgids; rendering
// allocates on this cold path. The translator sees only human sentences, so
// localisation never changes the CLI contract. Output is narrow for every
// struct. See ADR-001 and ADR-010.

#include "reopts/detail/reflection.hpp"
#include "reopts/parse_spec.hpp"

#include <optional>
#include <string>
#include <utility>

namespace reopts {

    /// Default translator: renders source strings as written. Returns a view
    /// (no per-string allocation; only the final message buffer allocates).
    struct identity_translator {
        constexpr std::string_view operator()(std::string_view msgid) const { return msgid; }
    };

    namespace detail {
        // Help text carried by a `[[=Help{...}]]` annotation, as immortal
        // storage. Same pattern as `format_of`: reflection reads only via
        // `extract` in template-parameter context.
        template <std::meta::info Member>
        consteval std::string_view help_of() {
            constexpr auto found =
                std::define_static_array(std::meta::annotations_of_with_type(Member, ^^Help));
            if constexpr (found.size() == 0) {
                return {};
            } else {
                constexpr std::size_t n =
                    std::string_view{std::meta::extract<Help>(found[0]).text}.size();
                return std::string_view{
                    std::define_static_string(std::string{std::meta::extract<Help>(found[0]).text}),
                    n
                };
            }
        }

        // One rendered row: the spec fields help needs, plus the description
        // and the positional display label (cli-case identifier). Narrow
        // throughout — CLI names are ASCII by construction.
        struct HelpEntry {
            std::string_view                  name;
            std::string_view                  short_names;
            std::span<std::string_view const> alt_names;
            std::string_view                  negated_name;
            std::string_view                  help;
            std::string_view                  positional_label;
            bool                              is_required;
            bool                              is_counter;
            bool                              takes_value;
            bool                              repeating;
            bool                              is_span;
            bool                              is_remainder;
            bool                              is_subcommand;

            constexpr bool is_named() const { return !name.empty(); }

            constexpr bool is_positional() const {
                return name.empty() && !is_span && !is_remainder;
            }
        };

        // One subcommand row: primary name plus type-level aliases, joined
        // once (`add, rm`), and the alternative's struct blurb.
        struct SubcommandEntry {
            std::string_view spelling;
            std::string_view help;
        };

        // `primary, alias, ...` as one immortal string (same pack pattern as
        // `short_names_of`: mutation feeding `define_static_string`).
        // constraints: GCC 16 P2996 cannot compare immortal pointers from
        // `define_static_string` in its constant evaluator, so append raw
        // (ptr, n) pairs instead of constructing from the views.
        // Remove when immortal-pointer comparison becomes usable.
        template <typename Style, std::meta::info Alt>
        consteval std::string_view subcommand_spelling() {
            std::string s;
            auto        primary = subcommand_primary_name<Style, Alt>();
            s.append(primary.data(), primary.size());
            for (std::string_view a : alt_names_of<Alt>()) {
                s += ", ";
                s.append(a.data(), a.size());
            }
            return std::string_view{std::define_static_string(s), s.size()};
        }

        // `add|remove|...` for the usage line, immortal (same raw-append rule as
        // the marker above).
        template <typename V, typename Style>
        consteval std::string_view variant_usage() {
            static constexpr auto alts = variant_alternatives<V>::infos();
            std::string           s;
            bool                  first = true;
            template for (constexpr auto a : alts) {
                if (!first) {
                    s += "|";
                }
                first        = false;
                auto primary = subcommand_primary_name<Style, a>();
                // constraints: GCC 16.2 rejects the literal's address in the constexpr
                // evaluator under -fsanitize=address,undefined, so copy characters instead
                // of passing the pointer to std::string::append.
                // Remove when the constexpr evaluator accepts that address under sanitizers.
                for (char const piece : primary) {
                    s.push_back(piece);
                }
            }
            return std::string_view{std::define_static_string(s), s.size()};
        }

        template <typename Struct, typename Style>
        consteval std::string_view subcommand_usage() {
            using MemberType = typename[:type_of(subcommand_member_of<Struct>()):];
            using Variant    = typename subcommand_variant_of<MemberType>::type;
            return variant_usage<Variant, Style>();
        }

        template <typename V, typename Style>
        consteval auto describe_variant_subcommands() {
            static constexpr auto                    alts = variant_alternatives<V>::infos();
            std::array<SubcommandEntry, alts.size()> out{};
            std::size_t                              i = 0;
            template for (constexpr auto a : alts) {
                out[i++] = SubcommandEntry{subcommand_spelling<Style, a>(), help_of<a>()};
            }
            return out;
        }

        template <typename Struct, typename Style>
        consteval auto describe_subcommands() {
            using MemberType = typename[:type_of(subcommand_member_of<Struct>()):];
            using Variant    = typename subcommand_variant_of<MemberType>::type;
            return describe_variant_subcommands<Variant, Style>();
        }

        // Static description in declaration order. Reuses `make_spec` with
        // `Char=char` and `ForHelp=true`, so no setter is instantiated.
        template <typename Struct, typename Style>
        consteval auto describe_help() {
            // Struct blurb (member payloads are checked in make_spec
            // below): at most one Help annotation, no embedded NUL.
            static_assert(
                single_payload_annotations_valid<^^Struct, Help>(),
                single_payload_annotation_msg<^^Struct, Help>()
            );
            static constexpr auto ctx = std::meta::access_context::current();
            static constexpr auto members =
                std::define_static_array(std::meta::nonstatic_data_members_of(^^Struct, ctx));
            static_assert(
                members.size() > 0,
                "reopts structs must declare at least one member: empty structs have nothing to "
                "parse"
            );
            constexpr std::size_t    N = members.size();
            std::array<HelpEntry, N> entries{};
            std::size_t              i = 0;
            template for (constexpr auto member : members) {
                constexpr auto spec = make_spec<Struct, Style, member, char, true>();
                entries[i++]        = HelpEntry{
                    .name             = spec.name,
                    .short_names      = spec.short_names,
                    .alt_names        = spec.alt_names,
                    .negated_name     = spec.negated_name,
                    .help             = help_of<member>(),
                    .positional_label = cli_name_of<Style, member>(),
                    .is_required      = spec.is_required,
                    .is_counter       = spec.is_counter,
                    .takes_value      = spec.takes_value,
                    .repeating        = spec.repeating,
                    .is_span          = spec.is_span,
                    .is_remainder     = spec.is_remainder,
                    .is_subcommand    = spec.is_subcommand,
                };
            }
            return entries;
        }
    } // namespace detail

    /// Compose the full help message for `T` as understood by `Style`.
    ///
    /// `T` is a struct or a bare `std::variant` (optionally `optional`).
    /// `prog` is the program name as shown (pass `argv[0]` or a basename;
    /// never translated). `tr` maps each human msgid to its rendering; it sees only human
    /// sentences (blurb, descriptions, `Usage:`/`Options:`/`Arguments:`/
    /// `Commands:`, `(required)`/`(repeatable)`) — never names, placeholders,
    /// or `prog`. Bring your own `gettext` wrapper (identity by default; the
    /// library never couples to `gettext`); anything convertible to
    /// `std::string` goes (`string_view`, `const char*`, `std::string`).
    /// Runtime, allocates: the cold-path exception to zero-alloc. Renders
    /// narrow text for every width. Struct sections are `Usage: prog [options]`
    /// `[<pos>...] [-- args...] [<alt|...>]`, then `Options:`, `Arguments:`,
    /// and `Commands:` (an index; recurse with `help_message<Alt>` per
    /// alternative). Bare variants render `Usage: prog <alt|...>` plus the
    /// `Commands:` index.
    template <typename T, typename Style = GNUStyle, typename Translator = identity_translator>
    std::string help_message(std::string_view prog, Translator&& tr = Translator{}) {
        auto const t = [&](std::string_view msgid) -> std::string {
            if (msgid.empty()) {
                return {};
            }
            // Direct-init: the string_view converting ctor is explicit, and
            // this also moves when the translator returns an owning string.
            return std::string{tr(msgid)};
        };

        using Variant = typename detail::subcommand_variant_of<T>::type;
        if constexpr (detail::is_variant<Variant>::value) {
            static_assert(
                detail::variant_names_valid<Style, Variant>(),
                detail::variant_names_msg<Style, Variant>()
            );
            static constexpr auto cmds = detail::describe_variant_subcommands<Variant, Style>();
            static_assert(cmds.size() > 0, "subcommand slot with no alternatives");
            static constexpr std::string_view usage = detail::variant_usage<Variant, Style>();
            static constexpr std::string_view blurb = detail::help_of<^^Variant>();
            std::string                       out;
            out += t("Usage:");
            out += ' ';
            out += prog;
            if constexpr (detail::is_optional<T>::value) {
                out += " [<" + std::string{usage} + ">]";
            } else {
                out += " <" + std::string{usage} + ">";
            }
            out += '\n';
            if (!blurb.empty()) {
                out += t(blurb);
                out += '\n';
            }
            out                += t("Commands:");
            out                += '\n';
            std::size_t cwidth  = 0;
            for (auto const& c : cmds) {
                cwidth = cwidth < c.spelling.size() ? c.spelling.size() : cwidth;
            }
            for (auto const& c : cmds) {
                std::string line = "  " + std::string{c.spelling};
                std::string desc = t(c.help);
                if (!desc.empty()) {
                    line += std::string(cwidth - c.spelling.size(), ' ');
                    line += "  " + desc;
                }
                out += line;
                out += '\n';
            }
            return out;
        } else {
            static constexpr auto             entries = detail::describe_help<T, Style>();
            static constexpr std::string_view blurb   = detail::help_of<^^T>();

            bool const has_options = [&] {
                for (auto const& e : entries) {
                    if (e.is_named() && !e.is_subcommand) {
                        return true;
                    }
                }
                return false;
            }();
            // Spelling column, one string per entry, in declaration order.
            std::array<std::string, entries.size()> spellings{};
            static constexpr BasicLexerConfig<char> cfg = Style::template lexer_config<char>();
            std::string const                       long_prefix{cfg.long_prefix};
            constexpr bool bare = cfg.long_prefix.empty() && cfg.short_prefix == char{} &&
                                  cfg.param_value_separator != char{};
            for (std::size_t i = 0; i < entries.size(); ++i) {
                auto const& e = entries[i];
                if (e.is_remainder) {
                    spellings[i] = "[<args...>]";
                } else if (e.is_span) {
                    spellings[i] = "[" + std::string{cfg.trailing_delimiter} + " args...]";
                } else if (e.is_named()) {
                    std::string s;
                    auto const  add = [&](std::string token) {
                        if (!s.empty()) {
                            s += ", ";
                        }
                        if (e.takes_value) {
                            if (bare) {
                                token += cfg.param_value_separator;
                                token += "<value>";
                            } else {
                                token += " <value>";
                            }
                        }
                        s += token;
                    };
                    if (cfg.short_prefix != char{}) {
                        for (char c : e.short_names) {
                            add(std::string{cfg.short_prefix} + c);
                        }
                    }
                    add(long_prefix + std::string{e.name});
                    for (auto const& a : e.alt_names) {
                        add(long_prefix + std::string{a});
                    }
                    if (!e.negated_name.empty()) {
                        if (!s.empty()) {
                            s += ", ";
                        }
                        // Negated forms never take a value: no placeholder.
                        s += long_prefix + std::string{e.negated_name};
                    }
                    spellings[i] = s;
                } else {
                    spellings[i] = "<" + std::string{e.positional_label} + ">";
                }
            }

            std::size_t width = 0;
            for (auto const& s : spellings) {
                width = width < s.size() ? s.size() : width;
            }

            std::string out;
            out += t("Usage:");
            out += ' ';
            out += prog;
            if (has_options) {
                out += " [options]";
            }
            for (auto const& e : entries) {
                if (e.is_positional()) {
                    out += e.is_required ? " <" + std::string{e.positional_label} + ">" :
                                           " [<" + std::string{e.positional_label} + ">]";
                }
            }
            for (auto const& e : entries) {
                if (e.is_span) {
                    out += " [" + std::string{cfg.trailing_delimiter} + " args...]";
                }
                if (e.is_remainder) {
                    out += " [<args...>]";
                }
            }
            if constexpr (detail::has_subcommand_member<T>()) {
                static constexpr std::string_view usage = detail::subcommand_usage<T, Style>();
                bool                              sub_required = false;
                for (auto const& e : entries) {
                    if (e.is_subcommand) {
                        sub_required = e.is_required;
                    }
                }
                out += sub_required ? " <" + std::string{usage} + ">" :
                                      " [<" + std::string{usage} + ">]";
            }
            out += '\n';
            if (!blurb.empty()) {
                out += t(blurb);
                out += '\n';
            }

            auto const section = [&](std::string_view header, bool named) {
                bool any = false;
                for (auto const& e : entries) {
                    if (e.is_subcommand) {
                        continue;
                    }
                    any = any || (named ? e.is_named() :
                                          (e.is_positional() || e.is_span || e.is_remainder));
                }
                if (!any) {
                    return;
                }
                out += t(header);
                out += '\n';
                for (std::size_t i = 0; i < entries.size(); ++i) {
                    auto const& e = entries[i];
                    if (e.is_subcommand || (named ? !e.is_named() : (e.is_named()))) {
                        continue;
                    }
                    std::string line = "  " + spellings[i];
                    std::string desc = t(e.help);
                    if (e.is_required) {
                        if (!desc.empty()) {
                            desc += ' ';
                        }
                        desc += t("(required)");
                    }
                    if (e.repeating) {
                        if (!desc.empty()) {
                            desc += ' ';
                        }
                        desc += t("(repeatable)");
                    }
                    if (!desc.empty()) {
                        line += std::string(width - spellings[i].size(), ' ');
                        line += "  " + desc;
                    }
                    out += line;
                    out += '\n';
                }
            };
            section("Options:", true);
            section("Arguments:", false);
            // Subcommands recurse the same way parsing does: each alternative
            // renders via its own `help_message<Alt>("prog sub")`; here just the
            // index with blurbs.
            if constexpr (detail::has_subcommand_member<T>()) {
                static constexpr auto cmds = detail::describe_subcommands<T, Style>();
                static_assert(cmds.size() > 0, "subcommand slot with no alternatives");
                out                += t("Commands:");
                out                += '\n';
                std::size_t cwidth  = 0;
                for (auto const& c : cmds) {
                    cwidth = cwidth < c.spelling.size() ? c.spelling.size() : cwidth;
                }
                for (auto const& c : cmds) {
                    std::string line = "  " + std::string{c.spelling};
                    std::string desc = t(c.help);
                    if (!desc.empty()) {
                        line += std::string(cwidth - c.spelling.size(), ' ');
                        line += "  " + desc;
                    }
                    out += line;
                    out += '\n';
                }
            }
            return out;
        }
    }

    /// Two-phase global help: `Global` carries the shared options plus a
    /// `[[=Remainder]]` span, `Variant` enumerates the verbs dispatched from
    /// that remainder. Renders `prog [options] [<a|b>]`: `[options]` appears
    /// exactly when `Global` declares named options, and the verb alternation
    /// stays optional (a missing verb is a downstream parse failure, never a
    /// `MissingRequiredParam`). Then the `Options:` section for `Global`
    /// (remainder and span members are a parse seam, never shown) and the
    /// `Commands:` index for `Variant`. `GStyle` names `Global`, `VStyle`
    /// names the verbs; `tr` sees only human sentences, as in `help_message`.
    /// Runtime, allocates: the cold-path exception to zero-alloc.
    template <
        typename Global, typename Variant, typename GStyle = GNUStyle, typename VStyle = GNUStyle,
        typename Translator = identity_translator>
    std::string
    help_global_with_subcommands(std::string_view prog, Translator&& tr = Translator{}) {
        auto const t = [&](std::string_view msgid) -> std::string {
            if (msgid.empty()) {
                return {};
            }
            return std::string{tr(msgid)};
        };

        using V = typename detail::subcommand_variant_of<Variant>::type;
        static_assert(
            detail::is_variant<V>::value,
            "reopts: help_global_with_subcommands needs a std::variant (or optional thereof) "
            "as its Variant"
        );
        static_assert(
            detail::variant_names_valid<VStyle, V>(), detail::variant_names_msg<VStyle, V>()
        );
        static constexpr auto cmds = detail::describe_variant_subcommands<V, VStyle>();
        static_assert(cmds.size() > 0, "subcommand slot with no alternatives");
        static constexpr std::string_view usage   = detail::variant_usage<V, VStyle>();
        static constexpr auto             entries = detail::describe_help<Global, GStyle>();
        static constexpr std::string_view blurb   = detail::help_of<^^Global>();

        bool const has_options = [&] {
            for (auto const& e : entries) {
                if (e.is_named() && !e.is_subcommand && !e.is_remainder && !e.is_span) {
                    return true;
                }
            }
            return false;
        }();
        std::array<std::string, entries.size()> spellings{};
        static constexpr BasicLexerConfig<char> cfg = GStyle::template lexer_config<char>();
        std::string const                       long_prefix{cfg.long_prefix};
        constexpr bool bare = cfg.long_prefix.empty() && cfg.short_prefix == char{} &&
                              cfg.param_value_separator != char{};
        for (std::size_t i = 0; i < entries.size(); ++i) {
            auto const& e = entries[i];
            if (!e.is_named() || e.is_subcommand || e.is_remainder || e.is_span) {
                continue;
            }
            std::string s;
            auto const  add = [&](std::string token) {
                if (!s.empty()) {
                    s += ", ";
                }
                if (e.takes_value) {
                    if (bare) {
                        token += cfg.param_value_separator;
                        token += "<value>";
                    } else {
                        token += " <value>";
                    }
                }
                s += token;
            };
            if (cfg.short_prefix != char{}) {
                for (char c : e.short_names) {
                    add(std::string{cfg.short_prefix} + c);
                }
            }
            add(long_prefix + std::string{e.name});
            for (auto const& a : e.alt_names) {
                add(long_prefix + std::string{a});
            }
            if (!e.negated_name.empty()) {
                if (!s.empty()) {
                    s += ", ";
                }
                s += long_prefix + std::string{e.negated_name};
            }
            spellings[i] = s;
        }

        std::size_t width = 0;
        for (auto const& s : spellings) {
            width = width < s.size() ? s.size() : width;
        }

        std::string out;
        out += t("Usage:");
        out += ' ';
        out += prog;
        if (has_options) {
            out += " [options]";
        }
        out += " [<" + std::string{usage} + ">]";
        out += '\n';
        if (!blurb.empty()) {
            out += t(blurb);
            out += '\n';
        }

        bool any = false;
        for (auto const& e : entries) {
            if (e.is_subcommand || e.is_remainder || e.is_span) {
                continue;
            }
            any = any || e.is_named();
        }
        if (any) {
            out += t("Options:");
            out += '\n';
            for (std::size_t i = 0; i < entries.size(); ++i) {
                auto const& e = entries[i];
                if (!e.is_named() || e.is_subcommand || e.is_remainder || e.is_span) {
                    continue;
                }
                std::string line = "  " + spellings[i];
                std::string desc = t(e.help);
                if (e.is_required) {
                    if (!desc.empty()) {
                        desc += ' ';
                    }
                    desc += t("(required)");
                }
                if (e.repeating) {
                    if (!desc.empty()) {
                        desc += ' ';
                    }
                    desc += t("(repeatable)");
                }
                if (!desc.empty()) {
                    line += std::string(width - spellings[i].size(), ' ');
                    line += "  " + desc;
                }
                out += line;
                out += '\n';
            }
        }
        out                += t("Commands:");
        out                += '\n';
        std::size_t cwidth  = 0;
        for (auto const& c : cmds) {
            cwidth = cwidth < c.spelling.size() ? c.spelling.size() : cwidth;
        }
        for (auto const& c : cmds) {
            std::string line = "  " + std::string{c.spelling};
            std::string desc = t(c.help);
            if (!desc.empty()) {
                line += std::string(cwidth - c.spelling.size(), ' ');
                line += "  " + desc;
            }
            out += line;
            out += '\n';
        }
        return out;
    }

    /// Two-phase verb help: `V` enumerates the verbs dispatched from a
    /// remainder (as in `help_global_with_subcommands`), `spelling` is the
    /// verb token. Renders the match via `help_message<Alt>` under `prog`
    /// plus the primary name when `spelling` dispatches under `Style`,
    /// `nullopt` otherwise. Matching mirrors `parse_variant_alt`:
    /// primary name then `Alternate` aliases, first wins, empty never
    /// matches. `tr` sees only human sentences, as in `help_message`.
    /// Runtime, allocates: the cold-path exception to zero-alloc.
    template <typename V, typename Style = GNUStyle, typename Translator = identity_translator>
    std::optional<std::string> subcommand_help_for(
        std::string_view prog, std::string_view spelling, Translator&& tr = Translator{}
    ) {
        using U = typename detail::subcommand_variant_of<V>::type;
        static_assert(
            detail::is_variant<U>::value,
            "reopts: subcommand_help_for needs a std::variant (or optional thereof)"
        );
        static_assert(
            detail::variant_names_valid<Style, U>(), detail::variant_names_msg<Style, U>()
        );
        if (spelling.empty()) {
            return std::nullopt;
        }
        static constexpr auto alts = detail::variant_alternatives<U>::infos();
        template for (constexpr auto a : alts) {
            bool named = Style::template names_equal<char>(
                detail::subcommand_primary_name<Style, a>(), spelling
            );
            if (!named) {
                for (std::string_view alias : detail::alt_names_of<a>()) {
                    if (Style::template names_equal<char>(alias, spelling)) {
                        named = true;
                        break;
                    }
                }
            }
            if (named) {
                return help_message<typename[:a:], Style>(
                    std::string{prog} + " " +
                        std::string{detail::subcommand_primary_name<Style, a>()},
                    std::forward<Translator>(tr)
                );
            }
        }
        return std::nullopt;
    }

} // namespace reopts
