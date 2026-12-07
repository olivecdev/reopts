#pragma once

// Shared consteval query layer: member reflection reads, immortal name
// storage, subcommand enumeration, struct descriptions. Used by the spec
// engine (`parser.hpp`) and the renderer (`help.hpp`) — that sharing is
// what earns this file its place in `detail/` rather than in a
// header-local `detail` block. Single-header internals stay where they
// are used; only cross-header machinery lives here.

#if !defined(__cpp_lib_reflection) && !defined(__cpp_impl_reflection)
#error "reopts needs P2996 static reflection (GCC 16+ with -freflection)"
#endif

#include "reopts/annotations.hpp"

#include <array>
#include <meta>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <variant>

namespace reopts {
    namespace detail {

        template <typename T>
        struct is_optional : std::false_type {};

        template <typename T>
        struct is_optional<std::optional<T>> : std::true_type {};

        // Primitive for the ASCII-only spelling rule (ADR-002).
        consteval bool is_ascii(std::string_view s) {
            for (char c : s) {
                auto uc = static_cast<unsigned char>(c);
                if (uc > 127) {
                    return false;
                }
            }
            return true;
        }

        // Anonymous members: `identifier_of` throws `std::meta::exception` for members
        // without identifiers (anonymous unions, unnamed bitfields). Fail
        // with a library-pointing message instead of the meta throw. A
        // template (not a function parameter): only template parameters are
        // constant expressions usable in a static_assert.
        template <std::meta::info Member>
        consteval void require_identifier() {
            static_assert(
                std::meta::has_identifier(Member),
                "reopts: anonymous unions/unnamed members are not supported in a reopts schema"
            );
        }

        template <typename Style, std::meta::info Member>
        consteval std::string_view cli_name_of() {
            if constexpr (!std::meta::has_identifier(Member)) {
                return {};
            } else {
                require_identifier<Member>();
                constexpr std::string_view id = std::meta::identifier_of(Member);
                constexpr std::size_t      n  = Style::convert_identifier_to_cli_case(id).size();
                return std::string_view{
                    std::define_static_string(Style::convert_identifier_to_cli_case(id)), n
                };
            }
        }

        // One `[[=Alternate{"..."}]]` spelling as an immortal view.
        // constraints: GCC 16 P2996 rejects local declarations in this `template for`
        // body, so the extraction stays in this helper; bind the extracted value to a
        // named constexpr local to avoid a dangling view.
        // Remove when template-body locals are accepted.
        template <std::meta::info Ann>
        consteval std::string_view alt_view_of() {
            constexpr auto   ann = std::meta::extract<Alternate>(Ann);
            std::string_view raw{ann.name};
            return std::string_view{std::define_static_string(std::string{raw}), raw.size()};
        }

        // Backing array for `alt_names_of`, built by pack expansion.
        // constraints: GCC 16 P2996 cannot use mutated consteval locals in constant
        // expressions here, so build the array without mutation.
        // Remove when mutated consteval locals become usable.
        template <std::meta::info Member, std::size_t... Is>
        consteval std::array<std::string_view, sizeof...(Is)>
        alt_array_impl(std::index_sequence<Is...>) {
            static constexpr auto found =
                std::define_static_array(std::meta::annotations_of_with_type(Member, ^^Alternate));
            return {alt_view_of<found[Is]>()...};
        }

        // `[[=Alternate{"..."}]]` spellings as immortal views over immortal
        // strings (annotations are structural but not storage). The backing
        // array is a function-local `static constexpr`: `define_static_array`
        // only accepts structural element types, and `string_view` is not
        // one — but a plain `static constexpr` array of literal type is.
        template <std::meta::info Member>
        consteval std::span<std::string_view const> alt_names_of() {
            static constexpr auto found =
                std::define_static_array(std::meta::annotations_of_with_type(Member, ^^Alternate));
            if constexpr (found.size() == 0) {
                return {};
            } else {
                static constexpr auto stored =
                    alt_array_impl<Member>(std::make_index_sequence<found.size()>{});
                return std::span<std::string_view const>{stored};
            }
        }

        template <std::meta::info Ann>
        consteval std::string_view rename_view_of() {
            constexpr auto   ann = std::meta::extract<Rename>(Ann);
            std::string_view raw{ann.name};
            return std::string_view{std::define_static_string(std::string{raw}), raw.size()};
        }

        template <typename Style, std::meta::info Member>
        consteval std::string_view primary_cli_name_of() {
            static constexpr auto found =
                std::define_static_array(std::meta::annotations_of_with_type(Member, ^^Rename));
            if constexpr (found.size() == 0) {
                return cli_name_of<Style, Member>();
            } else {
                return rename_view_of<found[0]>();
            }
        }

        // Fixed-array annotation payloads are NUL-padded; a non-NUL byte after
        // the first NUL means truncation. Embedded NULs and control characters in
        // spellings are rejected (ADR-005).
        template <std::size_t N>
        consteval bool fixed_payload_clean(char const (&arr)[N]) {
            bool seen_nul = false;
            for (std::size_t i = 0; i < N; ++i) {
                if (arr[i] == '\0') {
                    seen_nul = true;
                } else if (seen_nul) {
                    return false;
                }
            }
            return true;
        }

        // One `Alternate` spelling: non-empty, ASCII, no separator/control
        // characters. Subcommand aliases also cannot start with `-`, since
        // dispatch only sees positional tokens.
        template <typename Style>
        consteval bool cli_spelling_valid(std::string_view spelling, bool is_subcommand_alias) {
            if (spelling.empty() || !is_ascii(spelling)) {
                return false;
            }
            constexpr char sep = Style::template lexer_config<char>().param_value_separator;
            for (char c : spelling) {
                auto uc = static_cast<unsigned char>(c);
                if (uc < 0x20 || uc == 0x7f) {
                    return false;
                }
                if (sep != char{} && c == sep) {
                    return false;
                }
            }
            if (is_subcommand_alias && spelling[0] == '-') {
                return false;
            }
            return true;
        }

        // Every `[[=Alternate]]` on a member, validated as a member
        // spelling. Enforced in `make_spec`.
        template <typename Style, std::meta::info Member>
        consteval bool member_alt_spellings_valid() {
            static constexpr auto found =
                std::define_static_array(std::meta::annotations_of_with_type(Member, ^^Alternate));
            bool ok = true;
            template for (constexpr auto a : found) {
                constexpr auto ann = std::meta::extract<Alternate>(a);
                ok                 = ok && fixed_payload_clean(ann.name) &&
                                     cli_spelling_valid<Style>(alt_view_of<a>(), false);
            }
            return ok;
        }

        template <typename Style, std::meta::info Member>
        consteval bool member_rename_valid() {
            static constexpr auto found =
                std::define_static_array(std::meta::annotations_of_with_type(Member, ^^Rename));
            bool ok = true;
            template for (constexpr auto a : found) {
                constexpr auto ann = std::meta::extract<Rename>(a);
                ok                 = ok && fixed_payload_clean(ann.name) &&
                                     cli_spelling_valid<Style>(rename_view_of<a>(), false);
            }
            return ok;
        }

        template <std::meta::info Member>
        consteval bool single_rename_valid() {
            static constexpr auto found =
                std::define_static_array(std::meta::annotations_of_with_type(Member, ^^Rename));
            return found.size() <= 1;
        }

        consteval bool annotation_payload_clean(Format const& ann) {
            return fixed_payload_clean(ann.fmt);
        }

        consteval bool annotation_payload_clean(Help const& ann) {
            return fixed_payload_clean(ann.text);
        }

        template <std::meta::info Target, typename Annotation>
        consteval bool single_payload_annotations_valid() {
            static constexpr auto found =
                std::define_static_array(std::meta::annotations_of_with_type(Target, ^^Annotation));
            if constexpr (found.size() > 1) {
                return false;
            } else if constexpr (found.size() == 1) {
                constexpr auto ann = std::meta::extract<Annotation>(found[0]);
                return annotation_payload_clean(ann);
            } else {
                return true;
            }
        }

        // P2741 user-generated static_assert messages: the message operand
        // may be any constant expression (e.g. a consteval-built
        // std::string), so schema asserts name the offending member or
        // spelling instead of pointing at the library. Each builder is
        // total: on a valid schema it returns an unreachable fallback that
        // is never displayed (the message is still constant-evaluated when
        // the assert passes, so it must stay well-formed — hence
        // `target_tag` instead of raw `identifier_of`, and `if constexpr`
        // around span indexing as in the validators above).
        template <std::meta::info Target>
        consteval std::string target_tag() {
            if (!std::meta::has_identifier(Target)) {
                return "(unnamed)";
            }
            return std::string(std::meta::identifier_of(Target));
        }

        template <typename Struct>
        consteval std::string anonymous_member_msg() {
            return std::string("reopts: struct '") + target_tag<^^Struct>() +
                   std::string(
                       "' has an anonymous union/unnamed member, which is not "
                       "supported in a reopts schema"
                   );
        }

        // True when private/protected members would vanish from the schema;
        // uses the same access context as member enumeration (ADR-005).
        template <typename Struct>
        consteval bool struct_has_inaccessible_members() {
            return std::meta::has_inaccessible_nonstatic_data_members(
                ^^Struct, std::meta::access_context::current()
            );
        }

        template <typename Struct>
        consteval std::string inaccessible_member_msg() {
            return std::string("reopts: struct '") + target_tag<^^Struct>() +
                   std::string(
                       "' has inaccessible non-static data members (e.g. "
                       "private), which are not part of the CLI schema: "
                       "make every parsed member public"
                   );
        }

        // The schema struct and each subcommand alternative are
        // value-initialized, so they must be default-constructible (ADR-005).
        template <typename Struct>
        consteval std::string not_default_constructible_msg() {
            return std::string("reopts: struct '") + target_tag<^^Struct>() +
                   std::string(
                       "' must be default-constructible: parse "
                       "value-initializes the result (variant alternatives too)"
                   );
        }

        template <typename Style, std::meta::info Member>
        consteval std::string non_ascii_name_msg() {
            return std::string("reopts: member '") + target_tag<Member>() +
                   std::string("' has a non-ASCII CLI name '") +
                   std::string(cli_name_of<Style, Member>()) +
                   std::string("'; rename the member (CLI matching is ASCII-only)");
        }

        template <std::meta::info Member>
        consteval std::string empty_name_msg() {
            return std::string("reopts: member '") + target_tag<Member>() +
                   std::string(
                       "' converts to an empty CLI name; annotate it with "
                       "[[=Pos]] for a positional or rename it"
                   );
        }

        template <typename Style, std::meta::info Member>
        consteval std::string bad_member_alt_msg() {
            static constexpr auto found =
                std::define_static_array(std::meta::annotations_of_with_type(Member, ^^Alternate));
            template for (constexpr auto a : found) {
                constexpr auto ann = std::meta::extract<Alternate>(a);
                auto           v   = alt_view_of<a>();
                if (!fixed_payload_clean(ann.name) || !cli_spelling_valid<Style>(v, false)) {
                    return std::string("reopts: member '") + target_tag<Member>() +
                           std::string("' has an invalid Alternate spelling '") + std::string(v) +
                           std::string(
                               "' (must be non-empty ASCII without the style "
                               "separator, control characters, or an embedded NUL)"
                           );
                }
            }
            return "reopts: Alternate spellings invalid (unreachable)";
        }

        template <typename Style, std::meta::info Member>
        consteval std::string bad_member_rename_msg() {
            static constexpr auto found =
                std::define_static_array(std::meta::annotations_of_with_type(Member, ^^Rename));
            template for (constexpr auto a : found) {
                constexpr auto ann = std::meta::extract<Rename>(a);
                auto           v   = rename_view_of<a>();
                if (!fixed_payload_clean(ann.name) || !cli_spelling_valid<Style>(v, false)) {
                    return std::string("reopts: member '") + target_tag<Member>() +
                           std::string("' has an invalid Rename spelling '") + std::string(v) +
                           std::string(
                               "' (at most one; must be non-empty ASCII without the "
                               "style separator, control characters, or an embedded NUL)"
                           );
                }
            }
            return "reopts: Rename spelling invalid (unreachable)";
        }

        template <std::meta::info Member>
        consteval std::string duplicate_rename_msg() {
            return std::string("reopts: member '") + target_tag<Member>() +
                   std::string("' has more than one Rename annotation (at most one)");
        }

        template <std::meta::info Target, typename Annotation>
        consteval std::string single_payload_annotation_msg() {
            static constexpr auto found =
                std::define_static_array(std::meta::annotations_of_with_type(Target, ^^Annotation));
            constexpr std::string_view label = std::meta::identifier_of(^^Annotation);
            if constexpr (found.size() > 1) {
                return std::string("reopts: '") + target_tag<Target>() + std::string("' has ") +
                       std::to_string(found.size()) + std::string(" ") + std::string{label} +
                       std::string(" annotations (at most one)");
            } else if constexpr (found.size() == 1) {
                return std::string("reopts: '") + target_tag<Target>() + std::string("' ") +
                       std::string{label} +
                       std::string(" payload has an embedded NUL (silently truncates)");
            } else {
                return std::string("reopts: ") + std::string{label} +
                       std::string(" annotations invalid (unreachable)");
            }
        }

        template <typename T>
        struct is_variant : std::false_type {};

        template <typename... Ts>
        struct is_variant<std::variant<Ts...>> : std::true_type {};

        // Subcommand slots may be optional (`std::optional<std::variant<...>>`
        // makes the subcommand itself optional); unwrap one optional layer to
        // reach the variant for alternative enumeration.
        template <typename T>
        struct subcommand_variant_of {
            using type = T;
        };

        template <typename T>
        struct subcommand_variant_of<std::optional<T>> {
            using type = T;
        };

        template <typename V>
        struct variant_alternatives;

        template <typename... Ts>
        struct variant_alternatives<std::variant<Ts...>> {
            static consteval auto infos() {
                return std::array<std::meta::info, sizeof...(Ts)>{^^Ts...};
            }
        };

        // True for the subcommand slot: a `std::variant<...>` member (or
        // `std::optional` thereof, making the subcommand optional). Pure
        // partial matching (see the `is_trailing_span` marker).
        template <std::meta::info Member>
        consteval bool member_is_subcommand() {
            using MemberType = typename[:type_of(Member):];
            using Variant    = typename subcommand_variant_of<MemberType>::type;
            return is_variant<Variant>::value;
        }

        // The variant type behind the slot (optional already unwrapped).
        template <std::meta::info Member>
        consteval auto subcommand_alternatives() {
            using MemberType = typename[:type_of(Member):];
            using Variant    = typename subcommand_variant_of<MemberType>::type;
            return variant_alternatives<Variant>::infos();
        }

        // Primary subcommand name: cli-case of the alternative's type name
        // (`ShowStatus` → `show-status`). Immortal narrow storage, same
        // pattern as `cli_name_of`.
        template <typename Style, std::meta::info Alt>
        consteval std::string_view subcommand_primary_name() {
            require_identifier<Alt>();
            constexpr std::string_view id = std::meta::identifier_of(Alt);
            constexpr std::size_t      n  = Style::convert_identifier_to_cli_case(id).size();
            return std::string_view{
                std::define_static_string(Style::convert_identifier_to_cli_case(id)), n
            };
        }

        // First colliding spelling between two alternatives (empty when the
        // pair is unique). Feeds the variant message below.
        template <typename Style, std::meta::info A, std::meta::info B>
        consteval std::string first_spelling_collision() {
            auto eq = [](std::string_view x, std::string_view y) {
                return !x.empty() && !y.empty() && Style::template names_equal<char>(x, y);
            };
            if (eq(subcommand_primary_name<Style, A>(), subcommand_primary_name<Style, B>())) {
                return std::string(subcommand_primary_name<Style, A>());
            }
            for (std::string_view x : alt_names_of<A>()) {
                if (eq(x, subcommand_primary_name<Style, B>())) {
                    return std::string(x);
                }
                for (std::string_view y : alt_names_of<B>()) {
                    if (eq(x, y)) {
                        return std::string(x);
                    }
                }
            }
            for (std::string_view y : alt_names_of<B>()) {
                if (eq(y, subcommand_primary_name<Style, A>())) {
                    return std::string(y);
                }
            }
            return {};
        }

        // Primary names plus type-level `[[=Alternate{"..."}]]` aliases must
        // be valid (non-empty, ASCII, alias rules) and unique
        // across alternatives: dispatch matches with the Style's
        // comparator, so a collision would be silently unroutable. Nested
        // `template for` keeps every compared info a constant expression (a
        // runtime index into the array is not); a command never collides
        // with itself.
        template <typename Style, std::meta::info A>
        consteval bool subcommand_alt_spellings_valid() {
            if (subcommand_primary_name<Style, A>().empty() ||
                !is_ascii(subcommand_primary_name<Style, A>())) {
                return false;
            }
            static constexpr auto found =
                std::define_static_array(std::meta::annotations_of_with_type(A, ^^Alternate));
            bool ok = true;
            template for (constexpr auto a : found) {
                constexpr auto ann = std::meta::extract<Alternate>(a);
                ok                 = ok && fixed_payload_clean(ann.name) &&
                                     cli_spelling_valid<Style>(alt_view_of<a>(), true);
            }
            return ok;
        }

        // Type-level `Rename` on a subcommand alternative is rejected: a
        // renamed verb silently changes the documented surface (or, with a
        // `-` prefix, names an undisdispatchable subcommand), so verbs are
        // renamed by renaming the type, never by annotation.
        template <std::meta::info Alt>
        consteval bool subcommand_no_rename_valid() {
            return std::meta::annotations_of_with_type(Alt, ^^Rename).size() == 0;
        }

        template <std::meta::info Alt>
        consteval std::string subcommand_rename_msg() {
            return std::string("reopts: subcommand alternative '") + target_tag<Alt>() +
                   std::string(
                       "' has a Rename annotation; rename the type itself, Rename "
                       "applies only to members"
                   );
        }

        // Variant-level check over alternatives: per-alternative
        // spelling validity plus pairwise uniqueness. Asserted for bare
        // top-level variants in both `parse_variant_alt` overloads and, via
        // the slot wrapper below, for member subcommand slots.
        template <typename Style, typename V>
        consteval bool variant_names_valid() {
            static constexpr auto alts = variant_alternatives<V>::infos();
            bool                  ok   = true;
            template for (constexpr auto a : alts) {
                ok = ok && subcommand_alt_spellings_valid<Style, a>() &&
                     subcommand_no_rename_valid<a>();
                template for (constexpr auto b : alts) {
                    if constexpr (!std::is_same_v<typename[:a:], typename[:b:]>) {
                        ok = ok && first_spelling_collision<Style, a, b>().empty();
                    }
                }
            }
            return ok;
        }

        // Slot wrapper: the same check over the member's variant type.
        template <typename Style, std::meta::info Member>
        consteval bool subcommand_slot_names_valid() {
            using Variant = typename subcommand_variant_of<typename[:type_of(Member):]>::type;
            return variant_names_valid<Style, Variant>();
        }

        // Variant message: first invalid alternative, else first colliding pair
        // (naming the spelling and both alternatives).
        template <typename Style, typename V>
        consteval std::string variant_names_msg() {
            static constexpr auto alts = variant_alternatives<V>::infos();
            template for (constexpr auto a : alts) {
                if (!subcommand_alt_spellings_valid<Style, a>()) {
                    return std::string("reopts: subcommand alternative '") + target_tag<a>() +
                           std::string(
                               "' has an empty/non-ASCII name or alias (aliases: no "
                               "style separator/control characters, never dash-prefixed)"
                           );
                }
                if (!subcommand_no_rename_valid<a>()) {
                    return subcommand_rename_msg<a>();
                }
                template for (constexpr auto b : alts) {
                    if constexpr (!std::is_same_v<typename[:a:], typename[:b:]>) {
                        auto collision = first_spelling_collision<Style, a, b>();
                        if (!collision.empty()) {
                            return std::string("reopts: subcommand spelling '") + collision +
                                   std::string("' is claimed by both '") + target_tag<a>() +
                                   std::string("' and '") + target_tag<b>() +
                                   std::string("'; rename one or change an alias");
                        }
                    }
                }
            }
            return "reopts: variant subcommand names invalid (unreachable)";
        }

        // Slot wrapper: the same message over the member's variant type.
        template <typename Style, std::meta::info Member>
        consteval std::string subcommand_slot_msg() {
            using Variant = typename subcommand_variant_of<typename[:type_of(Member):]>::type;
            return variant_names_msg<Style, Variant>();
        }

        template <typename Struct>
        consteval bool has_subcommand_member() {
            static constexpr auto ctx = std::meta::access_context::current();
            static constexpr auto members =
                std::define_static_array(std::meta::nonstatic_data_members_of(^^Struct, ctx));
            bool found = false;
            template for (constexpr auto m : members) {
                if constexpr (member_is_subcommand<m>()) {
                    found = true;
                }
            }
            return found;
        }

        // The slot's reflection info for the post-dispatch direct
        // assignment. Self-enforcing: two subcommands cannot exist.
        template <typename Struct>
        consteval std::meta::info subcommand_member_of() {
            static constexpr auto ctx = std::meta::access_context::current();
            static constexpr auto members =
                std::define_static_array(std::meta::nonstatic_data_members_of(^^Struct, ctx));
            std::size_t count = 0;
            template for (constexpr auto m : members) {
                if constexpr (member_is_subcommand<m>()) {
                    ++count;
                }
            }
            if (count != 1) {
                throw "reopts structs support at most one subcommand variant";
            }
            template for (constexpr auto m : members) {
                if constexpr (member_is_subcommand<m>()) {
                    return m;
                }
            }
            throw "unreachable: subcommand counted but not found";
        }

        // The variant owns the trailing argv remainder, so like the span it
        // must come last. Vacuous without a subcommand member.
        template <typename Struct>
        consteval bool subcommand_member_is_last() {
            static constexpr auto ctx = std::meta::access_context::current();
            static constexpr auto members =
                std::define_static_array(std::meta::nonstatic_data_members_of(^^Struct, ctx));
            std::size_t idx = 0;
            bool        any = false;
            std::size_t i   = 0;
            template for (constexpr auto m : members) {
                if constexpr (member_is_subcommand<m>()) {
                    idx = i;
                    any = true;
                }
                ++i;
            }
            return !any || idx + 1 == members.size();
        }

        // Alternative infos for the struct's slot (for dispatch matching).
        template <typename Struct>
        consteval auto subcommand_alternatives_of() {
            return subcommand_alternatives<subcommand_member_of<Struct>()>();
        }

    } // namespace detail
} // namespace reopts
