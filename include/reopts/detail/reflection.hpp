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

template <typename Style, std::meta::info Member>
consteval std::string_view cli_name_of() {
    constexpr std::string_view id = std::meta::identifier_of(Member);
    constexpr std::size_t      n  = Style::convert_identifier_to_cli_case(id).size();
    return std::string_view{
        std::define_static_string(Style::convert_identifier_to_cli_case(id)), n
    };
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
// be unique across alternatives: dispatch matches with the Style's
// comparator, so a collision would be silently unroutable. Nested
// `template for` keeps every compared info a constant expression (a
// runtime index into the array is not); a command never collides with
// itself.
template <typename Style, std::meta::info Member>
consteval bool subcommand_names_unique() {
    static constexpr auto alts = subcommand_alternatives<Member>();
    bool ok                    = true;
    template for (constexpr auto a : alts) {
        template for (constexpr auto b : alts) {
            if constexpr (!std::is_same_v<typename[:a:], typename[:b:]>) {
                ok = ok && subcommand_pair_unique<Style, a, b>();
            }
        }
    }
    return ok;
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
