#pragma once

// The user vocabulary: every annotation the library understands, in one
// place. These are the only names (besides `parse`, errors, styles, and
// help) that earn a spot in the top-level `reopts::` namespace.

namespace reopts {

    /// Short option char, e.g. `[[=reopts::Short{'v'}]]` for `-v`.
    /// ASCII letters only: digits never match standalone `-5` and fail the
    /// build. Shorts need a style with a short prefix and clustering enabled.
    struct Short {
        char name;
    };

    /// Alternate long spelling, e.g. `[[=reopts::Alternate{"verbose"}]]`.
    /// Long-only even for one char; must be non-empty ASCII with no style
    /// separator or control characters. A subcommand-alternative alias must
    /// not start with `-`. Violations fail the build.
    /// A fixed char array (not `string_view`): annotations must be
    /// structural, and `string_view` is not (private members). Mirrors
    /// `Format`; overlong literals fail at the use site.
    struct Alternate {
        char name[64];
    };

    /// Replacement primary spelling, e.g. `[[=reopts::Rename{"+context"}]]`.
    /// The member matches only under this name; the identifier-derived
    /// cli-case spelling is unused. At most one per member; must be
    /// non-empty ASCII with no style separator or control characters.
    /// Unlike `Alternate` a rename is the primary spelling, so it needs no
    /// long prefix and works under bare `name=value` styles, and it may
    /// start with `+` or `-`. Cannot combine with `Alternate`, `Negatable`,
    /// or `Positional` on the same member, nor with span, remainder, or
    /// subcommand members. Violations fail the build.
    /// A fixed char array (not `string_view`): annotations must be
    /// structural, and `string_view` is not. Mirrors `Alternate`;
    /// overlong literals fail at the use site.
    struct Rename {
        char name[64];
    };

    /// Positional parameter: fills in struct declaration order, not by name.
    /// A member with an empty CLI-case name is only positional with this marker.
    struct Positional {};

    /// Spelling for `[[=Positional]]` positional members.
    static constexpr auto Pos = Positional{};

    /// Counter on a non-`bool` integral: each presence increments, saturating at
    /// `numeric_limits::max()` instead of overflowing.
    struct Counter {};

    /// Spelling for `[[=Counter]]` counting members.
    static constexpr auto Count = Counter{};

    /// Opt-in for `bool` (or `std::optional<bool>`) members that accept an
    /// explicit value (`--sync=false`, `--sync false`) in addition to bare
    /// presence (`--sync` means `true`). Plain bools are presence-only
    /// flags: they never consume a following argument and reject `=value`.
    struct ExplicitValue {};

    static constexpr auto Explicit = ExplicitValue{};

    /// Opt-in negation for `bool` (or `std::optional<bool>`) members:
    /// `--no-<name>` sets `false`. The `no-` prefix itself lives in the
    /// CLI style (`Style::negation_prefix`), not here; the negated form
    /// never takes a value.
    struct Negatable {};

    static constexpr auto No = Negatable{};

    /// Format string for chrono members, e.g.
    /// `[[=reopts::Format{"%Y-%m-%d"}]] std::chrono::sys_days date`.
    /// At most one per member; payloads reject embedded NUL.
    /// A fixed char array (not `string_view`): annotations must be
    /// structural, and `string_view` is not. Overlong literals fail at the
    /// use site; the array is zero-padded, so the format is always
    /// null-terminated for `from_stream`.
    struct Format {
        char fmt[64];
    };

    /// Remainder marker for a member capturing every argv element from the
    /// first unrecognized positional onward as `std::span<Char const* const>`.
    /// The span borrows contiguously to the end of argv with no allocation;
    /// a leading `--` is consumed, inner `--` tokens stay in the span.
    struct RemainderTag {};

    /// Spelling for `[[=RemainderTag]]` remainder members.
    static constexpr auto Remainder = RemainderTag{};

    /// Help text for a member or the struct itself, e.g.
    /// `[[=reopts::Help{"repeatable include path"}]]` or
    /// `struct [[=reopts::Help{"does things"}]] Tool {...};`.
    /// At most one per member/struct; payloads reject embedded NUL.
    /// A fixed char array (not `string_view`): annotations must be
    /// structural, and `string_view` is not. Mirrors `Format`/`Alternate`;
    /// overlong literals fail at the use site. The stored source string is
    /// a msgid: `help_message` passes it through the caller's translator
    /// (identity by default), so localization needs no library coupling —
    /// bring your own `gettext` wrapper.
    struct Help {
        char text[256];
    };

    /// Opt-out leniency for valued members: an explicitly present but
    /// empty value (`--name=`) is `""` for string-like members (required or
    /// `optional`, the latter engaging with an empty value for tristate
    /// unset/empty/filled), or absent (`nullopt`) for non-string-like
    /// `optional` members, instead of the default `EmptyValue` error.
    /// Without it, empty is always an error.
    /// Needs a valued member that can hold emptiness: `optional` (any),
    /// required string-like, or a vector thereof. Bool flags, counters,
    /// positionals, spans, remainders, and subcommand slots own presence
    /// or capture instead, and fail the build; required non-string
    /// members have no empty value and fail the build too.
    struct AllowEmptyTag {};

    /// Spelling for `[[=AllowEmptyTag]]` lenient members.
    static constexpr auto AllowEmpty = AllowEmptyTag{};

    /// At-most-once marker for named members: the option may appear at most
    /// once (`--name x --name y` fails with `DuplicateParam`). Applies only
    /// to named members; positionals, spans, remainders, and subcommand
    /// slots own trailing input instead and fail the build.
    struct OnceTag {};

    /// Spelling for `[[=OnceTag]]` single-use members.
    static constexpr auto Once = OnceTag{};

} // namespace reopts
