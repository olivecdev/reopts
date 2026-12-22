#pragma once

//   SPDX-FileCopyrightText: 2026 Carlos Nihelton <cn@olivec.dev>
//   SPDX-License-Identifier: Apache-2.0
//

#include "reopts/style.hpp"

#include <cstddef>
#include <meta>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <variant>

namespace reopts {
    /// Stable parse error codes. `code` is API; `argv` borrows input text.
    enum class ParseErrc {
        /// Empty input: no `argv[0]`/no command-line token. Never a parse of nothing.
        NoArguments,
        /// Empty attached or spaced value for a named valued member.
        /// Strict by default; `AllowEmpty` opts into leniency.
        EmptyValue,
        /// Unparsable value, a value where presence-only was required, or an
        /// otherwise malformed parameter token.
        InvalidFormat,
        /// Enum mismatch only. Bad subcommands are `InvalidSubcommand`.
        InvalidChoice,
        /// Reserved codes; currently unused.
        NoKVSeparator,
        /// Unknown named parameter or short option character.
        InvalidParam,
        /// Reserved codes; currently unused.
        MissingParamPrefix,
        /// A required named or positional member received no value. Narrow
        /// errors borrow the spec name (or positional label); wide errors
        /// carry an empty view.
        MissingRequiredParam,
        /// Extra positional input with nowhere to put it, or a `--`
        /// remainder with no borrowable argv span.
        TrailingArgsNotSupported,
        /// A `[[=Once]]` named member appeared twice. Primary, alias, short,
        /// and negated spellings all count as the same member.
        DuplicateParam,
        /// Unknown subcommand name (exact primary-or-alias match failed).
        /// Kept distinct from `InvalidChoice` (reserved for value choices)
        /// so callers can distinguish "bad subcommand" from "bad value".
        InvalidSubcommand,
        /// Leading help request: the first token of a struct parse classified
        /// `Positional` and matched a style-declared help spelling. Callers
        /// route to help text; the parse itself consumed nothing.
        HelpRequested,
    };

    /// Dispatch context of a parse failure: the input slice beginning at
    /// the innermost failing subcommand token. `std::monostate` means no
    /// dispatch was attempted; the span alternative is the argv path and
    /// the string-view alternative the raw command-line path. Both borrow
    /// caller input for the same lifetime as `BasicParseError::argv`.
    template <typename Char>
    using ParseRemainder =
        std::variant<std::monostate, std::span<Char const* const>, std::basic_string_view<Char>>;

    /// Parse failure: a stable code plus the offending input text. All
    /// fields borrow; the error never owns a string.
    template <typename Char>
    struct BasicParseError {
        /// Stable machine-readable failure code.
        ParseErrc                    code;
        /// Offending input slice: argv element, raw command-line range, or
        /// spec name for narrow missing-required errors.
        std::basic_string_view<Char> argv;
        /// Offending value for value errors: the rejected text behind
        /// `InvalidChoice` and `InvalidFormat`. Empty when the failure names
        /// no value. Borrowed only from caller argv (span parses);
        /// command-line parses leave it empty.
        std::basic_string_view<Char> value{};
        /// Subcommand dispatches matched between the parse call and the
        /// failure, relative to that call: 0 when the failure is in the
        /// entry struct or its subcommand token, n when n levels matched.
        std::size_t                  depth = 0;
        /// Innermost failing dispatch, set once on propagation: the slice
        /// beginning at the dispatched token, through the end of the input.
        /// `std::monostate` when no dispatch was attempted. Borrows the same
        /// input as `argv`, never a dequoted token buffer.
        ParseRemainder<Char>         remainder{};

        constexpr explicit BasicParseError(
            ParseErrc c, std::basic_string_view<Char> argument = {},
            std::basic_string_view<Char> v = {}
        ) : code(c), argv(argument), value(v) {}
    };

    /// Narrow/wide error aliases. Same semantics, matched to the parse width.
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
        case ParseErrc::NoArguments:
            phrase = "no arguments provided";
            break;
        case ParseErrc::MissingRequiredParam:
            phrase = "missing required parameter";
            break;
        case ParseErrc::InvalidParam:
            phrase = "unknown parameter";
            break;
        case ParseErrc::InvalidSubcommand:
            phrase = "unknown subcommand";
            break;
        case ParseErrc::HelpRequested:
            phrase = "help requested";
            break;
        case ParseErrc::InvalidFormat:
            phrase = "invalid value for";
            break;
        case ParseErrc::InvalidChoice:
            phrase = "invalid choice for";
            break;
        case ParseErrc::EmptyValue:
            phrase = "empty value for";
            break;
        case ParseErrc::TrailingArgsNotSupported:
            phrase = "trailing arguments not supported";
            break;
        case ParseErrc::DuplicateParam:
            phrase = "duplicate parameter";
            break;
        case ParseErrc::NoKVSeparator:
            phrase = "missing key/value separator";
            break;
        case ParseErrc::MissingParamPrefix:
            phrase = "missing parameter prefix";
            break;
        // Conservative default for a fabricated out-of-range code. Note:
        // adding `default` silences `-Wswitch` exhaustiveness checking,
        // so new enumerators will not warn here — accepted tradeoff so
        // `message()` never renders an empty phrase.
        default:
            phrase = "error";
            break;
        }
        std::basic_string<Char> out;
        out.reserve(phrase.size() + err.argv.size() + err.value.size() + 8);
        if (!err.value.empty() &&
            (err.code == ParseErrc::InvalidChoice || err.code == ParseErrc::InvalidFormat)) {
            std::string_view stem =
                err.code == ParseErrc::InvalidChoice ? "invalid choice" : "invalid value";
            for (char c : stem) {
                out += static_cast<Char>(c);
            }
            out += static_cast<Char>(' ');
            out += static_cast<Char>('\'');
            out.append(err.value.data(), err.value.size());
            out += static_cast<Char>('\'');
            if (!err.argv.empty()) {
                for (char c : std::string_view{" for '"}) {
                    out += static_cast<Char>(c);
                }
                out.append(err.argv.data(), err.argv.size());
                out += static_cast<Char>('\'');
            }
            return out;
        }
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

    /// Valid-choice list for diagnostics: comma-joined enumerator names
    /// (`"LL, L, None, H, HH"`). Cold path, may allocate; lets callers render
    /// `expected one of ...` without hand tables. Enums only.
    template <typename T>
        requires std::is_enum_v<T>
    std::string choices_for() {
        std::string out;
        bool        first = true;
        template for (constexpr auto e : std::define_static_array(std::meta::enumerators_of(^^T))) {
            if (!first) {
                out += ", ";
            }
            first                           = false;
            constexpr std::string_view name = std::meta::identifier_of(e);
            out.append(name.data(), name.size());
        }
        return out;
    }

    /// Whether a bare word is a help request under a style: true when
    /// the token matches a style-declared help spelling via the style's
    /// own `names_equal`. For two-phase CLIs pre-scanning payload tokens;
    /// the engine applies the same test (plus the leading-positional rule)
    /// during the parse itself.
    template <typename Style>
        requires HasHelpRequestSpellings<Style>
    bool is_help_spelling(std::string_view token) {
        for (std::string_view spelling : Style::help_request_spellings()) {
            if (Style::template names_equal<char>(spelling, token)) {
                return true;
            }
        }
        return false;
    }

    /// Result of the top-level `parse()`: the value plus the program name
    /// (`argv[0]` / first cmdline token) it was invoked as. Both borrow
    /// from the input; still zero-alloc. Errors carry no prog — the caller
    /// already holds `argv[0]` at the call site.
    template <typename T, typename Char>
    struct Parsed {
        T                            value;
        std::basic_string_view<Char> prog;
    };
} // namespace reopts
