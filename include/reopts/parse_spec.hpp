#pragma once

//   SPDX-FileCopyrightText: 2026 Carlos Nihelton <cn@olivec.dev>
//   SPDX-License-Identifier: Apache-2.0
//

#include "reopts/annotations.hpp"
#include "reopts/detail/reflection.hpp"
#include "reopts/parse_value.hpp"
#include "reopts/style.hpp"

#include <array>
#include <limits>
#include <meta>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>

namespace reopts {
    namespace detail {
        // Member predicates: one annotation probe each. The struct-level
        // queries shared with help live in `detail/reflection.hpp`.
        consteval bool is_positional(std::meta::info member) {
            return std::meta::annotations_of_with_type(member, ^^Positional).size() > 0;
        }

        consteval bool is_counter(std::meta::info member) {
            return std::meta::annotations_of_with_type(member, ^^Counter).size() > 0;
        }

        consteval bool has_explicit_value(std::meta::info member) {
            return std::meta::annotations_of_with_type(member, ^^ExplicitValue).size() > 0;
        }

        consteval bool is_negatable(std::meta::info member) {
            return std::meta::annotations_of_with_type(member, ^^Negatable).size() > 0;
        }

        consteval bool allows_empty(std::meta::info member) {
            return std::meta::annotations_of_with_type(member, ^^AllowEmptyTag).size() > 0;
        }

        consteval bool is_once(std::meta::info member) {
            return std::meta::annotations_of_with_type(member, ^^OnceTag).size() > 0;
        }

        template <typename T>
        constexpr inline bool is_string_like_v =
            std::is_same_v<T, std::string_view> || std::is_same_v<T, std::wstring_view> ||
            std::is_constructible_v<T, std::string_view> ||
            std::is_constructible_v<T, std::wstring_view>;

        template <typename T>
        constexpr inline bool is_allow_empty_ok_v = is_optional<T>::value || is_string_like_v<T>;

        template <typename T>
        constexpr inline bool is_optional_string_like_v = false;

        template <typename U>
        constexpr inline bool is_optional_string_like_v<std::optional<U>> = is_string_like_v<U>;

        template <typename T>
        constexpr inline bool is_vector_allow_empty_ok_v = [] {
            if constexpr (is_vector<T>::value) {
                using Elem = typename T::value_type;
                return is_optional<Elem>::value || is_string_like_v<Elem>;
            } else {
                return false;
            }
        }();

        consteval bool has_format(std::meta::info member) {
            return std::meta::annotations_of_with_type(member, ^^Format).size() > 0;
        }

        consteval bool has_short_names(std::meta::info member) {
            return std::meta::annotations_of_with_type(member, ^^Short).size() > 0;
        }

        consteval bool has_alt_names(std::meta::info member) {
            return std::meta::annotations_of_with_type(member, ^^Alternate).size() > 0;
        }

        consteval bool has_rename(std::meta::info member) {
            return std::meta::annotations_of_with_type(member, ^^Rename).size() > 0;
        }

        template <typename T>
        constexpr inline bool is_required_member_v =
            !is_optional<T>::value && !std::is_same_v<T, bool> && !is_vector<T>::value;

        /// Runtime description of one member. `name` borrows narrow immortal
        /// storage; wide matching widens ASCII. `func` is per-`Char`.
        template <typename Char>
        struct BasicParamSpec {
            std::string_view                  name;
            // Short option chars (`-abc`) packed into one immortal string;
            // empty when the member declares no `[[=Short]]`. Single-dash
            // namespace: matched one char at a time, wide tokens via ASCII
            // widening of the narrow char.
            std::string_view                  short_names;
            // Alternate long spellings (`--verbose`), each borrowing immortal
            // storage; empty when no `[[=Alternate]]`.
            std::span<std::string_view const> alt_names;
            bool                              is_required;
            bool                              is_counter;
            // False for presence-only params (plain bool flags, counters):
            // bare presence carries the value, `=value` is rejected, and the
            // parser never consumes a following argument as the value.
            bool                              takes_value;
            // True for `[[=Explicit]]` bools: singles/longs accept values, but
            // in short clusters they behave as presence-only (bundles stay
            // bundles; use `-s=false` or the long form for explicit values).
            bool                              explicit_bool;
            // Synthesized negated spelling (`no-<name>`) for
            // `[[=Negatable]]` bools; empty when N/A. Narrow immortal
            // storage like `name`; wide tokens match via ASCII widening.
            std::string_view                  negated_name;
            // True for span members capturing the `--` remainder. Such specs
            // never match (empty name, skipped in positional fill); the span
            // is assigned directly post-parse.
            bool                              is_span;
            // True for remainder members capturing every argv element from
            // the first unrecognized positional onward. Such specs never
            // match; the span is assigned directly post-parse.
            bool                              is_remainder;
            // True for the subcommand slot (`std::variant<...>` member). Such
            // specs never match a flag (the slot has no spellings of its own);
            // the first positional token dispatches instead, and the remainder
            // is parsed recursively as the alternative.
            bool                              is_subcommand;
            // True for vector specs: each occurrence appends instead of
            // overwriting. Named repeats accumulate across matches; a
            // positional vector is never marked seen, so it keeps consuming
            // every positional from its declaration order onward (strict
            // order: positionals must appear in struct order).
            bool                              repeating;
            // True for `[[=Once]]` members: the option may appear at most
            // once; a second match fails with `DuplicateParam`.
            bool                              is_once;
            // Display label for positional members (the cli-case identifier),
            // kept separate from `name`: `is_positional()` depends on `name`
            // being empty, so the label must not reuse it.
            // Borrowed in the narrow `MissingRequiredParam` error; the wide
            // path stays empty by design (nothing to borrow from).
            std::string_view                  positional_label;
            std::optional<ParseErrc> (*func)(
                void* aggregate, std::basic_string_view<Char> value, bool negated
            ) = nullptr;

            constexpr bool is_positional() const {
                return name.empty() && short_names.empty() && alt_names.empty();
            }
        };

        using ParamSpec  = BasicParamSpec<char>;
        using WParamSpec = BasicParamSpec<wchar_t>;

        template <typename Struct, std::meta::info Member, typename Char>
        std::optional<ParseErrc> assign_named(
            void* aggregate, std::basic_string_view<Char> value, bool /*negated*/
        ) {
            using MemberType = typename[:type_of(Member):];
            if (value.empty()) {
                if constexpr (allows_empty(Member)) {
                    if constexpr (is_optional_string_like_v<MemberType>) {
                        static_cast<Struct*>(aggregate)
                            ->[:Member:] = typename MemberType::value_type{};
                        return std::nullopt;
                    } else if constexpr (is_optional<MemberType>::value) {
                        static_cast<Struct*>(aggregate)->[:Member:] = std::nullopt;
                        return std::nullopt;
                    } else if constexpr (is_string_like_v<MemberType>) {
                        static_cast<Struct*>(aggregate)->[:Member:] = MemberType{};
                        return std::nullopt;
                    } else {
                        return ParseErrc::EmptyValue;
                    }
                } else {
                    return ParseErrc::EmptyValue;
                }
            }
            auto result = parse_value<MemberType, Char>(value);
            if (!result) {
                return result.error();
            }
            static_cast<Struct*>(aggregate)->[:Member:] = result.value();
            return std::nullopt;
        }

        template <typename Struct, std::meta::info Member, typename Char>
        std::optional<ParseErrc> assign_counter(
            void* aggregate, std::basic_string_view<Char>, bool /*negated*/
        ) {
            auto& counter = static_cast<Struct*>(aggregate)->[:Member:];
            using Counter = std::remove_cvref_t<decltype(counter)>;
            // Saturating increment: a signed `++` past max is UB, an
            // unsigned one wraps. Clamp at max instead, per the `Count`
            // contract. Practically unreachable via real argv (needs
            // 2^31+ repetitions), but unit-testable at the setter level.
            if (counter == std::numeric_limits<Counter>::max()) {
                return std::nullopt;
            }
            ++counter;
            return std::nullopt;
        }

        // Repeated named option (`--inc=a --inc b`): parse one element and
        // append. Each occurrence behaves like a scalar (attached or spaced
        // value); repeats accumulate instead of overwriting. Never required,
        // never negatable, never positional-multi (one fill like scalars).
        template <typename Struct, std::meta::info Member, typename Char>
        std::optional<ParseErrc> assign_append(
            void* aggregate, std::basic_string_view<Char> value, bool /*negated*/
        ) {
            using Vec  = typename[:type_of(Member):];
            using Elem = typename Vec::value_type;
            if (value.empty()) {
                if constexpr (allows_empty(Member)) {
                    if constexpr (is_optional<Elem>::value) {
                        static_cast<Struct*>(aggregate)->[:Member:].push_back(std::nullopt);
                        return std::nullopt;
                    } else if constexpr (is_string_like_v<Elem>) {
                        static_cast<Struct*>(aggregate)->[:Member:].push_back(Elem{});
                        return std::nullopt;
                    } else {
                        return ParseErrc::EmptyValue;
                    }
                } else {
                    return ParseErrc::EmptyValue;
                }
            }
            auto result = parse_value<Elem, Char>(value);
            if (!result) {
                return result.error();
            }
            static_cast<Struct*>(aggregate)->[:Member:].push_back(std::move(result.value()));
            return std::nullopt;
        }

        // Defensive only: span specs never match (empty name, skipped in
        // positional fill); the `--` remainder is assigned directly.
        template <typename Struct, std::meta::info Member, typename Char>
        std::optional<ParseErrc> assign_span_capture(
            void*, std::basic_string_view<Char>, bool /*negated*/
        ) {
            return ParseErrc::InvalidFormat;
        }

        // Presence-only bool flag: the parser rejects inline `=value`
        // before calling, so bare presence carries the value — `true` for
        // the plain spelling, `false` for the negated one. The match site
        // decides; this one func serves both. Works for `bool` and
        // `std::optional<bool>` (engages with the decided value).
        template <typename Struct, std::meta::info Member, typename Char>
        std::optional<ParseErrc>
        assign_flag(void* aggregate, std::basic_string_view<Char>, bool negated) {
            static_cast<Struct*>(aggregate)->[:Member:] = !negated;
            return std::nullopt;
        }

        // Bool with [[=ExplicitValue]]: bare presence means `true` (or
        // `false` when negated), an attached or spaced value parses as a
        // bool literal.
        template <typename Struct, std::meta::info Member, typename Char>
        std::optional<ParseErrc>
        assign_explicit_bool(void* aggregate, std::basic_string_view<Char> value, bool negated) {
            if (value.empty()) {
                return assign_flag<Struct, Member, Char>(aggregate, value, negated);
            }
            return assign_named<Struct, Member, Char>(aggregate, value, negated);
        }

        // Setter dispatch. Separate function (not inline in `make_spec`)
        // because forming `&assign_named<T>` instantiates it: defaulting the
        // pointer to `assign_named` and overwriting would hard-error for
        // member types `assign_named` cannot compile (vectors, chrono).
        // Non-taken `if constexpr` branches are discarded, never
        // instantiated. Positional bools are NOT flags (they parse the
        // literal), hence the `!is_positional` on the flag arm.
        template <typename Struct, std::meta::info Member, typename Char>
        consteval auto select_setter() {
            using MemberType = typename[:type_of(Member):];
            if constexpr (is_counter(Member)) {
                return &assign_counter<Struct, Member, Char>;
            } else if constexpr (
                is_bool_flag<MemberType>::value && !has_explicit_value(Member) &&
                !is_positional(Member)
            ) {
                return &assign_flag<Struct, Member, Char>;
            } else if constexpr (has_explicit_value(Member)) {
                return &assign_explicit_bool<Struct, Member, Char>;
            } else if constexpr (is_vector<MemberType>::value && !is_chrono_v<MemberType>) {
                return &assign_append<Struct, Member, Char>;
            } else if constexpr (is_chrono_v<MemberType>) {
                return &assign_chrono<Struct, Member, Char>;
            } else {
                return &assign_named<Struct, Member, Char>;
            }
        }

        // Style comparator for the erased loop, chosen constevally per parse;
        // shorts and enums stay exact (ADR-003, ADR-008).
        template <typename Style, typename Char>
        consteval auto select_names_equal() {
            return &Style::template names_equal<Char>;
        }

        // Synthesized `--<negation_prefix><name>` spelling for
        // `[[=Negatable]]` bools. Narrow immortal storage like `cli_name_of`
        // (the prefix is ASCII by construction); wide tokens match via
        // ASCII widening. The concatenated string is only ever a temporary
        // feeding `define_static_string` — never a named constexpr
        // variable, since `std::string` is not a literal type.
        template <typename Style, std::meta::info Member>
        consteval std::string_view negated_cli_name_of() {
            require_identifier<Member>();
            constexpr std::string_view prefix = Style::template negation_prefix<char>();
            constexpr std::string_view id     = std::meta::identifier_of(Member);
            constexpr std::size_t      n =
                prefix.size() + Style::convert_identifier_to_cli_case(id).size();
            return std::string_view{
                std::define_static_string(
                    std::string{prefix} + Style::convert_identifier_to_cli_case(id)
                ),
                n
            };
        }

        // Concatenated `[[=Short{'x'}]]` chars as one immortal string (one
        // entry per member, not per char). Multiple annotations
        // concatenate; duplicates within a member are harmless (`find`
        // returns the same spec either way). Same immortal pattern as
        // `cli_name_of` (reflection reads only via `extract` in
        // template-parameter context).
        template <std::meta::info Member>
        consteval std::string_view short_names_of() {
            static constexpr auto found =
                std::define_static_array(std::meta::annotations_of_with_type(Member, ^^Short));
            if constexpr (found.size() == 0) {
                return {};
            } else {
                std::string pack;
                template for (constexpr auto a : found) {
                    pack += std::meta::extract<Short>(a).name;
                }
                return std::string_view{std::define_static_string(pack), found.size()};
            }
        }

        // Short chars must survive the lexer round-trip as letters: a
        // standalone `-5` lexes as a positional number (numbers first), so
        // digit shorts only half-work (clusters/`=` only) and are rejected
        // here; use a long option for numeric flags.
        template <std::meta::info Member>
        consteval bool short_chars_valid() {
            static constexpr auto found =
                std::define_static_array(std::meta::annotations_of_with_type(Member, ^^Short));
            bool ok = true;
            template for (constexpr auto a : found) {
                char c     = std::meta::extract<Short>(a).name;
                bool alpha = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
                ok         = ok && alpha;
            }
            return ok;
        }

        // Span arm selected by tag dispatch.
        // constraints: GCC 16 P2996 instantiates the discarded `if constexpr`
        // arm for the first span member, so keep the arms separate.
        // Remove when discarded reflection arms stay uninstantiated.
        template <
            typename Struct, typename Style, std::meta::info Member, typename Char,
            bool ForHelp = false>
        consteval BasicParamSpec<Char> make_spec_for(std::true_type /*is_span*/) {
            static_assert(
                Style::template lexer_config<Char>().allow_trailing_args(),
                "span members capture the `--` remainder, which needs a trailing "
                "delimiter; this CLI style offers none"
            );
            static_assert(
                !is_positional(Member) && !is_counter(Member) && !has_explicit_value(Member) &&
                    !is_negatable(Member) && !has_short_names(Member) && !has_alt_names(Member) &&
                    !is_remainder_annotation(Member) && !allows_empty(Member) && !is_once(Member),
                "span members capture the `--` remainder and take no annotations"
            );
            return BasicParamSpec<Char>{
                .name             = std::string_view{},
                .short_names      = std::string_view{},
                .alt_names        = {},
                .is_required      = false,
                .is_counter       = false,
                .takes_value      = false,
                .explicit_bool    = false,
                .negated_name     = std::string_view{},
                .is_span          = true,
                .is_remainder     = false,
                .is_subcommand    = false,
                .repeating        = false,
                .is_once          = false,
                .positional_label = std::string_view{},
                .func             = &assign_span_capture<Struct, Member, Char>,
            };
        }

        template <
            typename Struct, typename Style, std::meta::info Member, typename Char,
            bool ForHelp = false>
        consteval BasicParamSpec<Char> make_spec_for(std::false_type /*is_span*/) {
            using MemberType       = typename[:type_of(Member):];
            constexpr bool counter = is_counter(Member);
            // Help renders from the same fields but never calls the
            // setter, so it must not instantiate `select_setter` (naming
            // e.g. `assign_named<sys_days>` would pull in `parse_value`
            // and its static_assert without <reopts/chrono.hpp>).
            using Func = std::optional<ParseErrc> (*)(void*, std::basic_string_view<Char>, bool);
            Func func  = nullptr;
            if constexpr (!ForHelp) {
                func = select_setter<Struct, Member, Char>();
            }
            constexpr bool boolean        = is_bool_flag<MemberType>::value;
            constexpr bool explicit_value = has_explicit_value(Member);
            constexpr bool negatable      = is_negatable(Member);
            if constexpr (is_positional(Member)) {
                static_assert(!counter, "A member cannot be both Positional and Counter");
                static_assert(
                    !allows_empty(Member),
                    "AllowEmpty applies to named values; positional emptiness is data"
                );
                static_assert(
                    !is_once(Member), "Once applies to named members; positionals have no "
                                      "repeatable spelling to guard"
                );
                static_assert(
                    !explicit_value,
                    "Positional bools already take values; ExplicitValue is meaningless"
                );
                static_assert(!negatable, "Positional params have no name to negate");
                static_assert(
                    !has_short_names(Member) && !has_alt_names(Member),
                    "Positional params have no name to shorten or alias"
                );
                return BasicParamSpec<Char>{
                    .name             = std::string_view{},
                    .short_names      = std::string_view{},
                    .alt_names        = {},
                    .is_required      = is_required_member_v<MemberType>,
                    .is_counter       = false,
                    .takes_value      = true,
                    .explicit_bool    = false,
                    .negated_name     = std::string_view{},
                    .is_span          = false,
                    .is_remainder     = false,
                    .is_subcommand    = false,
                    .repeating        = is_vector<MemberType>::value,
                    .is_once          = false,
                    .positional_label = cli_name_of<Style, Member>(),
                    .func             = func,
                };
            } else {
                if constexpr (counter) {
                    static_assert(
                        std::is_integral_v<MemberType> && !std::is_same_v<MemberType, bool>,
                        "Counter members must have a non-bool integral type"
                    );
                }
                // Plain bool: presence-only flag. ExplicitValue bool:
                // presence means true, values parse as bool literals.
                // Either kind may additionally offer `--no-<name>`.
                // Vectors: repeated named options accumulate.
                constexpr bool flag = boolean && !explicit_value;
                static_assert(
                    !allows_empty(Member) || (!counter && !flag && !explicit_value),
                    "AllowEmpty needs a valued member; bool flags and counters own presence"
                );
                static_assert(
                    !allows_empty(Member) ||
                        (is_allow_empty_ok_v<MemberType> || is_vector_allow_empty_ok_v<MemberType>),
                    "AllowEmpty needs an optional or string-like valued member; required "
                    "non-string members have no empty value"
                );
                return BasicParamSpec<Char>{
                    .name          = primary_cli_name_of<Style, Member>(),
                    .short_names   = short_names_of<Member>(),
                    .alt_names     = alt_names_of<Member>(),
                    .is_required   = is_required_member_v<MemberType> && !counter,
                    .is_counter    = counter,
                    .takes_value   = !flag && !counter,
                    .explicit_bool = explicit_value,
                    .negated_name =
                        negatable ? negated_cli_name_of<Style, Member>() : std::string_view{},
                    .is_span          = false,
                    .is_remainder     = false,
                    .is_subcommand    = false,
                    .repeating        = is_vector<MemberType>::value,
                    .is_once          = is_once(Member),
                    .positional_label = std::string_view{},
                    .func             = func,
                };
            }
        }

        // Subcommand arm; same tag-dispatch separation as the span-arm marker above.
        template <
            typename Struct, typename Style, std::meta::info Member, typename Char,
            bool ForHelp = false>
        consteval BasicParamSpec<Char> make_spec_sub(std::true_type /*is_subcommand*/) {
            static_assert(
                !is_positional(Member) && !is_counter(Member) && !has_explicit_value(Member) &&
                    !is_negatable(Member) && !has_short_names(Member) && !has_alt_names(Member) &&
                    !has_format(Member) && !allows_empty(Member) && !is_once(Member),
                "subcommand variants take no param annotations; annotate the alternative structs "
                "instead"
            );
            static_assert(
                subcommand_slot_names_valid<Style, Member>(), subcommand_slot_msg<Style, Member>()
            );
            using MemberType = typename[:type_of(Member):];
            // The member name borrows narrowly so a missing required
            // subcommand reports it, exactly like missing required params.
            // The spec never matches a flag (all matching skips it); the
            // first positional token dispatches instead.
            return BasicParamSpec<Char>{
                .name             = cli_name_of<Style, Member>(),
                .short_names      = std::string_view{},
                .alt_names        = {},
                .is_required      = is_required_member_v<MemberType>,
                .is_counter       = false,
                .takes_value      = false,
                .explicit_bool    = false,
                .negated_name     = std::string_view{},
                .is_span          = false,
                .is_remainder     = false,
                .is_subcommand    = true,
                .repeating        = false,
                .is_once          = false,
                .positional_label = std::string_view{},
                .func             = nullptr,
            };
        }

        template <
            typename Struct, typename Style, std::meta::info Member, typename Char,
            bool ForHelp = false>
        consteval BasicParamSpec<Char> make_spec_rem(std::true_type /*is_remainder*/) {
            static_assert(
                !is_positional(Member) && !is_counter(Member) && !has_explicit_value(Member) &&
                    !is_negatable(Member) && !has_short_names(Member) && !has_alt_names(Member) &&
                    !has_format(Member) && !allows_empty(Member) && !is_once(Member),
                "remainder members capture the trailing argv and take no annotations"
            );
            return BasicParamSpec<Char>{
                .name             = std::string_view{},
                .short_names      = std::string_view{},
                .alt_names        = {},
                .is_required      = false,
                .is_counter       = false,
                .takes_value      = false,
                .explicit_bool    = false,
                .negated_name     = std::string_view{},
                .is_span          = false,
                .is_remainder     = true,
                .is_subcommand    = false,
                .repeating        = false,
                .is_once          = false,
                .positional_label = std::string_view{},
                .func             = &assign_span_capture<Struct, Member, Char>,
            };
        }

        template <
            typename Struct, typename Style, std::meta::info Member, typename Char,
            bool ForHelp = false>
        consteval BasicParamSpec<Char> make_spec_rem(std::false_type /*is_remainder*/) {
            constexpr bool span_member = span_member_for<Member, Char, ForHelp>();
            return make_spec_for<Struct, Style, Member, Char, ForHelp>(
                std::bool_constant<span_member>{}
            );
        }

        template <
            typename Struct, typename Style, std::meta::info Member, typename Char,
            bool ForHelp = false>
        consteval BasicParamSpec<Char> make_spec_sub(std::false_type /*is_subcommand*/) {
            constexpr bool remainder_member = remainder_member_for<Member, Char, ForHelp>();
            return make_spec_rem<Struct, Style, Member, Char, ForHelp>(
                std::bool_constant<remainder_member>{}
            );
        }

        template <
            typename Struct, typename Style, std::meta::info Member, typename Char,
            bool ForHelp = false>
        consteval BasicParamSpec<Char> make_spec() {
            using MemberType              = typename[:type_of(Member):];
            constexpr bool boolean        = is_bool_flag<MemberType>::value;
            constexpr bool explicit_value = has_explicit_value(Member);
            constexpr bool negatable      = is_negatable(Member);
            constexpr bool chrono_member  = is_chrono_v<MemberType>;
            // Validate the schema before routing; messages name the offender.
            static_assert(std::meta::has_identifier(Member), anonymous_member_msg<Struct>());
            // Only accessible direct non-static data members form the schema;
            // hidden members fail instead of vanishing (ADR-005).
            static_assert(
                !struct_has_inaccessible_members<Struct>(), inaccessible_member_msg<Struct>()
            );
            // ASCII-only spellings keep runtime widening valid (ADR-002).
            static_assert(
                is_ascii(cli_name_of<Style, Member>()), non_ascii_name_msg<Style, Member>()
            );
            static_assert(
                !negatable || is_ascii(negated_cli_name_of<Style, Member>()),
                std::string("reopts: member '") + target_tag<Member>() +
                    std::string("' has a non-ASCII negated CLI name '") +
                    std::string(negated_cli_name_of<Style, Member>()) +
                    std::string("'; rename the member (CLI matching is ASCII-only)")
            );
            // A non-positional member with an empty cli-case name is a build
            // error; `is_positional()` then means explicit `[[=Pos]]` only.
            static_assert(
                !std::meta::has_identifier(Member) || is_positional(Member) ||
                    !cli_name_of<Style, Member>().empty(),
                empty_name_msg<Member>()
            );
            // Validate each Alternate spelling (member aliases).
            static_assert(
                member_alt_spellings_valid<Style, Member>(), bad_member_alt_msg<Style, Member>()
            );
            static_assert(
                member_rename_valid<Style, Member>(), bad_member_rename_msg<Style, Member>()
            );
            static_assert(single_rename_valid<Member>(), duplicate_rename_msg<Member>());
            static_assert(
                !has_rename(Member) || !has_alt_names(Member),
                "Rename replaces the primary spelling: it cannot combine with Alternate on the "
                "same member"
            );
            static_assert(
                !has_rename(Member) || !negatable,
                "Rename cannot combine with Negatable on the same member: the negated spelling "
                "would derive from the replaced name"
            );
            static_assert(
                !has_rename(Member) || (!is_positional(Member) && !member_is_subcommand<Member>() &&
                                        !span_member_for<Member, Char, ForHelp>() &&
                                        !remainder_member_for<Member, Char, ForHelp>()),
                "Rename applies only to named members: positional, subcommand, span, and "
                "remainder members have no primary spelling to replace"
            );
            // Annotation payloads: at most one, no embedded NUL.
            static_assert(
                single_payload_annotations_valid<Member, Format>(),
                single_payload_annotation_msg<Member, Format>()
            );
            static_assert(
                single_payload_annotations_valid<Member, Help>(),
                single_payload_annotation_msg<Member, Help>()
            );
            static_assert(
                !explicit_value || boolean,
                "ExplicitValue applies only to bool (or optional<bool>) members"
            );
            // Format is chrono-only; durations reject it in `assign_chrono`
            // because they parse suffix syntax instead.
            static_assert(
                !has_format(Member) || chrono_member,
                "Format applies only to chrono types (for std::chrono members "
                "include <reopts/chrono.hpp>)"
            );
            static_assert(
                !negatable || boolean, "Negatable applies only to bool (or optional<bool>) members"
            );
            static_assert(
                !negatable || !Style::template negation_prefix<char>().empty(),
                "This CLI style offers no negation (empty negation_prefix); "
                "Negatable cannot be used with it"
            );
            // Shorts need a short prefix plus clustering, or they never reach
            // the parser.
            static_assert(
                !has_short_names(Member) ||
                    (Style::template lexer_config<char>().allow_short_names() &&
                     Style::template lexer_config<char>().allow_short_clustering()),
                "Short options need a style with a short prefix and clustering enabled"
            );
            // Alternates are long spellings: they need a long prefix.
            static_assert(
                !has_alt_names(Member) || !Style::template lexer_config<char>().long_prefix.empty(),
                "Alternate spellings are long options and need a style with a long prefix"
            );
            static_assert(
                !has_short_names(Member) || short_chars_valid<Member>(),
                "Short option chars must be ASCII letters (digits never match standalone; use a "
                "long option)"
            );
            // A span-typed member must be a usable trailing span for this
            // caller (ADR-004).
            static_assert(
                !is_span_like<MemberType>::value || span_member_for<Member, Char, ForHelp>() ||
                    is_remainder_annotation(Member),
                span_shape_msg<Member>()
            );
            static_assert(
                !is_remainder_annotation(Member) || remainder_member_for<Member, Char, ForHelp>(),
                remainder_shape_msg<Member>()
            );
            // Structural routing: subcommand slot first, then remainder, then
            // span, then the positional/named split.
            return make_spec_sub<Struct, Style, Member, Char, ForHelp>(
                std::bool_constant<member_is_subcommand<Member>()>{}
            );
        }

        template <typename Struct, typename Style, typename Char>
        consteval auto describe_params() {
            static constexpr auto ctx = std::meta::access_context::current();
            static constexpr auto members =
                std::define_static_array(std::meta::nonstatic_data_members_of(^^Struct, ctx));
            constexpr std::size_t               N = members.size();
            std::array<BasicParamSpec<Char>, N> specs{};
            std::size_t                         i = 0;
            template for (constexpr auto member : members) {
                specs[i++] = make_spec<Struct, Style, member, Char>();
            }
            return specs;
        }
    } // namespace detail
} // namespace reopts
