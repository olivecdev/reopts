#pragma once

// Shared consteval query layer: member reflection reads, immortal name
// storage, subcommand enumeration, struct descriptions. Used by the spec
// engine (`parser.hpp`) and the renderer (`help.hpp`) — that sharing is
// what earns this file its place in `detail/` rather than in a
// header-local `detail` block. Single-header internals stay where they
// are used; only cross-header machinery lives here.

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

// M6 primitive: CLI spellings are ASCII by construction. Every member
// CLI name, negated name, and `Alternate` alias is checked against
// this in `make_spec` (and the subcommand check), so the runtime
// widening compares stay valid with no transcoding tables.
consteval bool is_ascii(std::string_view s) {
    for (char c : s) {
        auto uc = static_cast<unsigned char>(c);
        if (uc > 127) {
            return false;
        }
    }
    return true;
}

// H4: `identifier_of` throws `std::meta::exception` for members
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

// One `[[=Alternate{"..."}]]` spelling as an immortal view (helper:
// keeps local declarations out of the `template for` body below,
// which GCC's template-body handling rejects). The extract result
// is bound to a named constexpr local: a view straight off the
// prvalue would dangle at the semicolon.
template <std::meta::info Ann>
consteval std::string_view alt_view_of() {
    constexpr auto ann = std::meta::extract<Alternate>(Ann);
    std::string_view raw{ann.name};
    return std::string_view{
        std::define_static_string(std::string{raw}), raw.size()};
}

// Backing array for `alt_names_of`, built by pack expansion (no
// mutation: mutated consteval locals are not usable in constant
// expressions on this toolchain).
template <std::meta::info Member, std::size_t... Is>
consteval std::array<std::string_view, sizeof...(Is)> alt_array_impl(
    std::index_sequence<Is...>
) {
    static constexpr auto found = std::define_static_array(
        std::meta::annotations_of_with_type(Member, ^^Alternate)
    );
    return {alt_view_of<found[Is]>()...};
}

    // `[[=Alternate{"..."}]]` spellings as immortal views over immortal
    // strings (annotations are structural but not storage). The backing
    // array is a function-local `static constexpr`: `define_static_array`
    // only accepts structural element types, and `string_view` is not
    // one — but a plain `static constexpr` array of literal type is.
    template <std::meta::info Member>
    consteval std::span<std::string_view const> alt_names_of() {
        static constexpr auto found = std::define_static_array(
            std::meta::annotations_of_with_type(Member, ^^Alternate)
        );
        if constexpr (found.size() == 0) {
            return {};
        } else {
            static constexpr auto stored =
                alt_array_impl<Member>(std::make_index_sequence<found.size()>{});
            return std::span<std::string_view const>{stored};
        }
    }

    // L1: fixed-array annotation payloads (`Alternate::name`,
    // `Format::fmt`, `Help::text`) are NUL-padded, so a non-NUL byte
    // after the first NUL means the stored string was silently
    // truncated. Terminal-safety note: these payloads render verbatim
    // (help text, error labels); rejecting embedded NULs — and control
    // characters in spellings below — keeps a schema from smuggling
    // truncated text or terminal escapes past review.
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

    // One `Alternate` spelling validated as a CLI spelling: M1
    // non-empty, M6 ASCII, L1 no style separator/control characters.
    // Subcommand aliases additionally must not start with `-`:
    // subcommand dispatch matches positional tokens, which never carry
    // a dash prefix, so such an alias would be silently unreachable.
    template <typename Style>
    consteval bool cli_spelling_valid(
        std::string_view spelling, bool is_subcommand_alias
    ) {
        if (spelling.empty() || !is_ascii(spelling)) {
            return false;
        }
        constexpr char sep =
            Style::template lexer_config<char>().param_value_separator;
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
    // spelling (M1/M6/L1). Enforced in `make_spec`.
    template <typename Style, std::meta::info Member>
    consteval bool member_alt_spellings_valid() {
        static constexpr auto found = std::define_static_array(
            std::meta::annotations_of_with_type(Member, ^^Alternate)
        );
        bool ok = true;
        template for (constexpr auto a : found) {
            constexpr auto ann = std::meta::extract<Alternate>(a);
            ok = ok && fixed_payload_clean(ann.name) &&
                 cli_spelling_valid<Style>(alt_view_of<a>(), false);
        }
        return ok;
    }

    // L1: at most one annotation (first-wins was silent), no embedded
    // NUL. One function serves members and structs (`^^Struct`): both
    // are annotation targets. Enforced in `make_spec` (members),
    // `parse_struct_impl` (struct blurb), and `describe_help`.
    template <std::meta::info Target>
    consteval bool format_annotations_valid() {
        static constexpr auto found = std::define_static_array(
            std::meta::annotations_of_with_type(Target, ^^Format)
        );
        if constexpr (found.size() > 1) {
            return false;
        } else if constexpr (found.size() == 1) {
            constexpr auto ann = std::meta::extract<Format>(found[0]);
            return fixed_payload_clean(ann.fmt);
        } else {
            return true;
        }
    }

    template <std::meta::info Target>
    consteval bool help_annotations_valid() {
        static constexpr auto found = std::define_static_array(
            std::meta::annotations_of_with_type(Target, ^^Help)
        );
        if constexpr (found.size() > 1) {
            return false;
        } else if constexpr (found.size() == 1) {
            constexpr auto ann = std::meta::extract<Help>(found[0]);
            return fixed_payload_clean(ann.text);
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
               std::string("' has an anonymous union/unnamed member, which is not "
                           "supported in a reopts schema");
    }

    // L3 schema scope: only accessible direct non-static data members
    // form the schema. True when the struct hides members from the
    // caller's access context (private/protected) that would otherwise
    // be silently ignored — same context query as the member
    // enumeration, so the two always agree.
    template <typename Struct>
    consteval bool struct_has_inaccessible_members() {
        return std::meta::has_inaccessible_nonstatic_data_members(
            ^^Struct, std::meta::access_context::current()
        );
    }

    template <typename Struct>
    consteval std::string inaccessible_member_msg() {
        return std::string("reopts: struct '") + target_tag<^^Struct>() +
               std::string("' has inaccessible non-static data members (e.g. "
                           "private), which are not part of the CLI schema: "
                           "make every parsed member public");
    }

    // L4 requirements: the schema struct is value-initialized by the
    // parse, so it (and, for subcommands, each variant alternative)
    // must be default-constructible.
    template <typename Struct>
    consteval std::string not_default_constructible_msg() {
        return std::string("reopts: struct '") + target_tag<^^Struct>() +
               std::string("' must be default-constructible: parse "
                           "value-initializes the result (variant alternatives too)");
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
               std::string("' converts to an empty CLI name; annotate it with "
                           "[[=Pos]] for a positional or rename it");
    }

    template <typename Style, std::meta::info Member>
    consteval std::string bad_member_alt_msg() {
        static constexpr auto found = std::define_static_array(
            std::meta::annotations_of_with_type(Member, ^^Alternate)
        );
        template for (constexpr auto a : found) {
            constexpr auto ann = std::meta::extract<Alternate>(a);
            auto v             = alt_view_of<a>();
            if (!fixed_payload_clean(ann.name) ||
                !cli_spelling_valid<Style>(v, false)) {
                return std::string("reopts: member '") + target_tag<Member>() +
                       std::string("' has an invalid Alternate spelling '") +
                       std::string(v) +
                       std::string("' (must be non-empty ASCII without the style "
                                   "separator, control characters, or an embedded NUL)");
            }
        }
        return "reopts: Alternate spellings invalid (unreachable)";
    }

    template <std::meta::info Target>
    consteval std::string format_msg() {
        static constexpr auto found = std::define_static_array(
            std::meta::annotations_of_with_type(Target, ^^Format)
        );
        if constexpr (found.size() > 1) {
            return std::string("reopts: '") + target_tag<Target>() + std::string("' has ") +
                   std::to_string(found.size()) +
                   std::string(" Format annotations (at most one)");
        } else if constexpr (found.size() == 1) {
            return std::string("reopts: '") + target_tag<Target>() +
                   std::string("' Format payload has an embedded NUL (silently truncates)");
        } else {
            return "reopts: Format annotations invalid (unreachable)";
        }
    }

    template <std::meta::info Target>
    consteval std::string help_msg() {
        static constexpr auto found = std::define_static_array(
            std::meta::annotations_of_with_type(Target, ^^Help)
        );
        if constexpr (found.size() > 1) {
            return std::string("reopts: '") + target_tag<Target>() + std::string("' has ") +
                   std::to_string(found.size()) +
                   std::string(" Help annotations (at most one)");
        } else if constexpr (found.size() == 1) {
            return std::string("reopts: '") + target_tag<Target>() +
                   std::string("' Help payload has an embedded NUL (silently truncates)");
        } else {
            return "reopts: Help annotations invalid (unreachable)";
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
// type matching like `is_vector` — no `requires` naming (see the
// `is_trailing_span` note on GCC reflection quirks).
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

// One ordered pair of distinct alternatives: primary-vs-primary,
// primary-vs-alias, alias-vs-alias. Empty spellings never collide
// (mirrors `spec_spellings_overlap`); comparison uses the Style's
// matcher so a case-only collision under a folding style still fails
// the build.
template <typename Style, std::meta::info A, std::meta::info B>
consteval bool subcommand_pair_unique() {
    auto eq = [](std::string_view x, std::string_view y) {
        return !x.empty() && !y.empty() && Style::template names_equal<char>(x, y);
    };
    if (eq(subcommand_primary_name<Style, A>(), subcommand_primary_name<Style, B>())) {
        return false;
    }
    for (std::string_view x : alt_names_of<A>()) {
        if (eq(x, subcommand_primary_name<Style, B>())) {
            return false;
        }
        for (std::string_view y : alt_names_of<B>()) {
            if (eq(x, y)) {
                return false;
            }
        }
    }
    for (std::string_view y : alt_names_of<B>()) {
        if (eq(y, subcommand_primary_name<Style, A>())) {
            return false;
        }
    }
    return true;
}

    // Primary names plus type-level `[[=Alternate{"..."}]]` aliases must
    // be valid (M1 non-empty, M6 ASCII, L1 alias rules) and unique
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
        static constexpr auto found = std::define_static_array(
            std::meta::annotations_of_with_type(A, ^^Alternate)
        );
        bool ok = true;
        template for (constexpr auto a : found) {
            constexpr auto ann = std::meta::extract<Alternate>(a);
            ok = ok && fixed_payload_clean(ann.name) &&
                 cli_spelling_valid<Style>(alt_view_of<a>(), true);
        }
        return ok;
    }

    // Variant-level check over alternatives (H7): per-alternative
    // spelling validity plus pairwise uniqueness. Asserted for bare
    // top-level variants in both `parse_variant_alt` overloads and, via
    // the slot wrapper below, for member subcommand slots.
    template <typename Style, typename V>
    consteval bool variant_names_valid() {
        static constexpr auto alts = variant_alternatives<V>::infos();
        bool                  ok   = true;
        template for (constexpr auto a : alts) {
            ok = ok && subcommand_alt_spellings_valid<Style, a>();
            template for (constexpr auto b : alts) {
                if constexpr (!std::is_same_v<typename[:a:], typename[:b:]>) {
                    ok = ok && subcommand_pair_unique<Style, a, b>();
                }
            }
        }
        return ok;
    }

    // Slot wrapper: the same check over the member's variant type.
    template <typename Style, std::meta::info Member>
    consteval bool subcommand_slot_names_valid() {
        using Variant =
            typename subcommand_variant_of<typename[:type_of(Member):]>::type;
        return variant_names_valid<Style, Variant>();
    }

    // First colliding spelling between two alternatives (empty when the
    // pair is unique). Feeds the H7 message below.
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

    // H7 message: first invalid alternative, else first colliding pair
    // (naming the spelling and both alternatives).
    template <typename Style, typename V>
    consteval std::string variant_names_msg() {
        static constexpr auto alts = variant_alternatives<V>::infos();
        template for (constexpr auto a : alts) {
            if (!subcommand_alt_spellings_valid<Style, a>()) {
                return std::string("reopts: subcommand alternative '") + target_tag<a>() +
                       std::string("' has an empty/non-ASCII name or alias (aliases: no "
                                   "style separator/control characters, never dash-prefixed)");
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
        using Variant =
            typename subcommand_variant_of<typename[:type_of(Member):]>::type;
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
