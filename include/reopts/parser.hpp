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
#include <string_view>
#include <type_traits>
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
    };

    struct ParseError {
        ParseErrc        code;
        std::string_view argv;

        explicit ParseError(ParseErrc c, std::string_view argument = "") :
            code(c), argv(argument) {}
    };

    template <typename T>
    struct is_vector : std::false_type {};

    template <typename T>
    struct is_vector<std::vector<T>> : std::true_type {};

    template <typename T>
    struct is_optional : std::false_type {};

    template <typename T>
    struct is_optional<std::optional<T>> : std::true_type {};

    template <typename T>
    concept parseable_from_chars = requires(std::string_view str, T& value) {
        {
            std::from_chars(str.data(), str.data() + str.size(), value)
        } -> std::same_as<std::from_chars_result>;
    };

    template <typename T>
    constexpr std::expected<T, ParseErrc> parse_value(std::string_view str) {
        // Handle empty str first, only acceptable for optional types, otherwise return an error.
        if (str.empty()) {
            if constexpr (is_optional<T>::value) {
                return std::nullopt;
            } else {
                return std::unexpected(ParseErrc::EmptyValue);
            }
        }
        // Transparent conversion for std::string and std::string_view types.
        if constexpr (std::is_same_v<T, std::string_view>) {
            return str;
        } else if constexpr (std::is_constructible_v<T, std::string_view>) {
            return T{str};
        }
        // Even if T is std::optional, a non-empty string should be parsed into the underlying type.
        else if constexpr (parseable_from_chars<T>) {
            T value{};
            auto [ptr, ec] = std::from_chars(str.data(), str.data() + str.size(), value);
            if (ec == std::errc{} && ptr == str.data() + str.size()) {
                return value;
            } else {
                return std::unexpected(ParseErrc::InvalidFormat);
            }
        } else if constexpr (std::is_enum_v<T>) { // Enums
            template for (constexpr auto e :
                          std::define_static_array(std::meta::enumerators_of(^^T))) {
                if (str == std::meta::identifier_of(e)) {
                    return [:e:];
                }
            }
            return std::unexpected(ParseErrc::InvalidChoice);
        } else if constexpr (is_optional<T>::value) {
            using U  = typename T::value_type;
            auto res = parse_value<U>(str);
            if (res) {
                return res.value();
            } else {
                return std::unexpected(res.error());
            }
        } else {
            static_assert(std::is_same_v<T, void>, "Type is not parseable from chars");
        }
    }

    template <typename T>
    concept is_chrono_parseable = requires(std::ispanstream& is, char const* fmt, T& value) {
        { std::chrono::from_stream(is, fmt, value) } -> std::same_as<std::istream&>;
    };

    template <is_chrono_parseable T>
    constexpr std::expected<T, ParseErrc> parse_value(std::string_view str, std::string_view fmt) {
        T                value{};
        std::ispanstream is(str);
        std::chrono::from_stream(is, fmt.data(), value);
        if (is.fail()) {
            return std::unexpected(ParseErrc::InvalidFormat);
        } else {
            return value;
        }
    }

    template <>
    constexpr std::expected<bool, ParseErrc> parse_value<bool>(std::string_view str) {
        if (str == "true" || str == "1" || str == "yes" || str == "on" || str == "y") {
            return true;
        } else if (str == "false" || str == "0" || str == "no" || str == "off" || str == "n") {
            return false;
        } else {
            return std::unexpected(ParseErrc::InvalidFormat);
        }
    }

    struct GNUParserStyle {
        static constexpr ParserConfig options{
            .long_prefix           = "--",
            .short_prefix          = '-',
            .param_value_separator = '=',
            .trailing_delimiter    = "--",
        };

        static constexpr std::string convert_identifier_to_cli_case(std::string_view identifier) {
            // Manual loops: ranges::to<std::string> and std::tolower are not
            // constant-evaluable, but this must run at compile time.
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
    };

    static_assert(ParserStyle<GNUParserStyle>);

    /// Annotations
    /// Decorates a member with a Short name.
    struct Short {
        char name;
    };

    /// Decores a member with alternate long names, useful for CLI/API migrations.
    struct Alternate {
        std::string_view name;
    };

    /// Marks a member as a positional parameter, thus never matched by name.
    struct Positional {};

    static constexpr auto Pos = Positional{};

    /// Marks a member as a counter, meaning it's value is incremented everytime the name is matched
    /// in the command line arguments.
    struct Counter {};

    static constexpr auto Count = Counter{};

    /// Returns true if the member contains a Positional annotation.
    consteval bool is_positional(std::meta::info member) {
        return std::meta::annotations_of_with_type(member, ^^Positional).size() > 0;
    }

    /// Returns true if the member contains a Counter annotation.
    consteval bool is_counter(std::meta::info member) {
        return std::meta::annotations_of_with_type(member, ^^Counter).size() > 0;
    }

    /// Returns true if the member contains a Short annotation
    consteval bool has_short_names(std::meta::info member) {
        return std::meta::annotations_of_with_type(member, ^^Short).size() > 0;
    }

    /// Returns true if the member contains an Alternate annotation
    consteval bool has_alt_names(std::meta::info member) {
        return std::meta::annotations_of_with_type(member, ^^Alternate).size() > 0;
    }

    template <typename T>
    constexpr inline bool is_required_member_v =
        !is_optional<T>::value && !std::is_same_v<T, bool> &&
        !std::is_same_v<T, std::span<std::string_view>> && !is_vector<T>::value;

    /// A description of a member for the runtime parser to evaluate.
    /// `name` borrows from storage promoted by `std::define_static_string`,
    /// which lives for the program lifetime (see detail::describe_params).
    struct ParamSpec {
        std::string_view            name;
        std::span<std::string_view> short_names;
        std::span<std::string_view> alt_names;
        bool                        is_required;
        bool                        is_counter;
        ParseErrc (*func)(void* aggregate, std::string_view value) = nullptr;

        constexpr bool is_positional() const {
            return name.empty() && short_names.empty() && alt_names.empty();
        }
    };

    namespace detail {
        /// Type-erased setter for one member; instantiated per member so the
        /// splice sees a constant. Keeps ParamSpec.func a plain function pointer.
        template <typename Struct, std::meta::info Member>
        ParseErrc assign_named(void* aggregate, std::string_view value) {
            using MemberType = typename[:type_of(Member):];
            auto result      = parse_value<MemberType>(value);
            if (!result) {
                return result.error();
            }
            static_cast<Struct*>(aggregate)->[:Member:] = result.value();
            return ParseErrc{};
        }

        /// Bare-occurrence setter for Counter members: increments, ignoring
        /// the value (the parse loop rejects any inline `=value` beforehand).
        template <typename Struct, std::meta::info Member>
        ParseErrc assign_counter(void* aggregate, std::string_view) {
            ++(static_cast<Struct*>(aggregate)->[:Member:]);
            return ParseErrc{};
        }

        /// Spells one member's CLI name into immortal static storage. The
        /// explicit length keeps this independent of NUL-termination.
        template <typename Style, std::meta::info Member>
        consteval std::string_view cli_name_of() {
            constexpr std::string_view id = std::meta::identifier_of(Member);
            constexpr std::size_t      n  = Style::convert_identifier_to_cli_case(id).size();
            return std::string_view{
                std::define_static_string(Style::convert_identifier_to_cli_case(id)), n
            };
        }

        /// Builds one member's spec. Positional members get an empty name
        /// (see ParamSpec::is_positional); everything else is computed from
        /// constants, so the whole table can live in static storage.
        /// Counter members (integral type required, `bool` excluded since
        /// `++bool` is ill-formed) get the incrementing setter and are never
        /// required; combining Positional with Counter is rejected.
        template <typename Struct, typename Style, std::meta::info Member>
        consteval ParamSpec make_spec() {
            using MemberType       = typename[:type_of(Member):];
            constexpr bool counter = is_counter(Member);
            if constexpr (is_positional(Member)) {
                static_assert(!counter, "A member cannot be both Positional and Counter");
                return ParamSpec{
                    .name        = std::string_view{},
                    .is_required = is_required_member_v<MemberType>,
                    .is_counter  = false,
                    .func        = &assign_named<Struct, Member>,
                };
            } else {
                if constexpr (counter) {
                    static_assert(
                        std::is_integral_v<MemberType> && !std::is_same_v<MemberType, bool>,
                        "Counter members must have a non-bool integral type"
                    );
                }
                auto setter = &assign_named<Struct, Member>;
                if constexpr (counter) {
                    setter = &assign_counter<Struct, Member>;
                }
                return ParamSpec{
                    .name        = cli_name_of<Style, Member>(),
                    .is_required = is_required_member_v<MemberType> && !counter,
                    .is_counter  = counter,
                    .func        = setter,
                };
            }
        }

        /// Builds one ParamSpec per non-static data member, as a fixed-size
        /// array. Fully constant-evaluated: names borrow from immortal static
        /// storage (see cli_name_of). Short/alternate names land with the
        /// annotations part: spans stay empty for now.
        template <typename Struct, typename Style>
        consteval auto describe_params() {
            static constexpr auto ctx = std::meta::access_context::current();
            static constexpr auto members =
                std::define_static_array(std::meta::nonstatic_data_members_of(^^Struct, ctx));
            constexpr std::size_t    N = members.size();
            std::array<ParamSpec, N> specs{};
            std::size_t              i = 0;
            template for (constexpr auto member : members) {
                specs[i++] = make_spec<Struct, Style, member>();
            }
            return specs;
        }
    } // namespace detail

    /// Parses argv into Struct. Handles NamedParam tokens (inline
    /// `--name=value` form, or spaced `--name value` by claiming a following
    /// Positional token) and Positional tokens, which fill positional members
    /// (annotated with `[[=Pos]]`) in declaration order. Counter members
    /// (`[[=Count]]`, non-bool integral) increment per bare occurrence, never
    /// claim a following value, and reject any inline `=value`. An explicit
    /// inline separator (`--name=`) never claims: empty stays empty. A bare
    /// `--name` with no claimable next fails in its setter (EmptyValue for
    /// required members). Anything else (shorts, clusters, malformed) is
    /// InvalidParam for now.
    ///
    /// Zero heap allocation on the success path for non-owning member types:
    /// specs are static, tokens borrow argv, matched flags live on the stack.
    /// Errors borrow the offending argv element too (`ParseError::argv`).
    /// Only owning members (`std::string`, `std::vector`) may allocate, by
    /// the caller's choice of member types.
    template <typename Struct, ParserStyle StyleT = GNUParserStyle>
    std::expected<Struct, ParseError> parse_struct(std::span<char const* const> args) {
        static constexpr auto specs = detail::describe_params<Struct, StyleT>();
        if (args.empty()) {
            return std::expected<Struct, ParseError>(std::unexpect, ParseErrc::NoArguments, "");
        }

        Struct                         result{};
        std::array<bool, specs.size()> seen{};
        Lexer<StyleT>                  lexer(args);
        for (auto it = lexer.begin(); it != lexer.end(); ++it) {
            // Copy: claiming a spaced value advances `it`, which would
            // invalidate a reference into it.
            Token            token = *it;
            std::string_view value = token.value;
            if (token.kind == Token::Kind::NamedParam) {
                auto spec = std::ranges::find_if(specs, [&](auto const& s) {
                    return !s.is_positional() &&
                           (s.name == token.name ||
                            std::ranges::find(s.alt_names, token.name) != s.alt_names.end());
                });
                if (spec == specs.end()) {
                    return std::expected<Struct, ParseError>(
                        std::unexpect, ParseErrc::InvalidParam, token.name
                    );
                }
                if (spec->is_counter) {
                    // Counters take no value: a bare occurrence increments,
                    // an inline `=value` (even empty) is rejected, and a
                    // following Positional is never claimed as a value.
                    if (token.has_value) {
                        return std::expected<Struct, ParseError>(
                            std::unexpect, ParseErrc::InvalidFormat, token.name
                        );
                    }
                    if (auto errc = spec->func(&result, value); errc != ParseErrc{}) {
                        return std::expected<Struct, ParseError>(std::unexpect, errc, token.name);
                    }
                    seen[static_cast<std::size_t>(spec - specs.begin())] = true; // Mark as matched.
                    continue;
                }
                if (!token.has_value) {
                    // No inline separator: claim the next token as the value,
                    // but only when it is a Positional. Another option (or end
                    // of input) leaves the value empty for the setter to reject.
                    // Peeking is safe: the iterator owns all its state by value,
                    // so advancing the copy leaves `it` undisturbed.
                    auto nxt = it;
                    ++nxt;
                    if (nxt != lexer.end() && nxt->kind == Token::Kind::Positional) {
                        ++it;
                        value = it->value;
                    }
                }
                if (auto errc = spec->func(&result, value); errc != ParseErrc{}) {
                    return std::expected<Struct, ParseError>(std::unexpect, errc, token.name);
                }
                seen[static_cast<std::size_t>(spec - specs.begin())] = true; // Mark as matched.
                continue;
            }
            if (token.kind == Token::Kind::Positional) {
                std::size_t idx = specs.size();
                for (std::size_t i = 0; i < specs.size(); ++i) {
                    if (specs[i].is_positional() && !seen[i]) {
                        idx = i;
                        break;
                    }
                }
                if (idx == specs.size()) {
                    return std::expected<Struct, ParseError>(
                        std::unexpect, ParseErrc::TrailingArgsNotSupported, token.value
                    );
                }
                if (auto errc = specs[idx].func(&result, token.value); errc != ParseErrc{}) {
                    return std::expected<Struct, ParseError>(std::unexpect, errc, token.value);
                }
                seen[idx] = true; // Mark as matched.
                continue;
            }
            return std::expected<Struct, ParseError>(
                std::unexpect, ParseErrc::InvalidParam, token.name
            );
        }

        // Check for any required members that were not matched.
        for (std::size_t i = 0; i < specs.size(); ++i) {
            if (specs[i].is_required && !seen[i]) {
                return std::expected<Struct, ParseError>(
                    std::unexpect, ParseErrc::MissingRequiredParam, specs[i].name
                );
            }
        }
        return result;
    }
} // namespace reopts
