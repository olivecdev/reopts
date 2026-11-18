#pragma once

// The user vocabulary: every annotation the library understands, in one
// place. These are the only names (besides `parse`, errors, styles, and
// help) that earn a spot in the top-level `reopts::` namespace.

namespace reopts {

/// Short option char, e.g. `[[=reopts::Short{'v'}]]` for `-v`.
struct Short {
    char name;
};

/// Alternate long spelling, e.g. `[[=reopts::Alternate{"verbose"}]]`.
/// A fixed char array (not `string_view`): annotations must be
/// structural, and `string_view` is not (private members). Mirrors
/// `Format`; overlong literals fail at the use site.
struct Alternate {
    char name[64];
};

struct Positional {};

static constexpr auto Pos = Positional{};

struct Counter {};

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
/// `[[=reopts::Format{"%Y-%m-%d"}]] std::chrono::sys_days date;`.
/// A fixed char array (not `string_view`): annotations must be
/// structural, and `string_view` is not. Overlong literals fail at the
/// use site; the array is zero-padded, so the format is always
/// null-terminated for `from_stream`.
struct Format {
    char fmt[64];
};

/// Help text for a member or the struct itself, e.g.
/// `[[=reopts::Help{"repeatable include path"}]]` or
/// `struct [[=reopts::Help{"does things"}]] Tool {...};`.
/// A fixed char array (not `string_view`): annotations must be
/// structural, and `string_view` is not. Mirrors `Format`/`Alternate`;
/// overlong literals fail at the use site. The stored source string is
/// a msgid: `help_message` passes it through the caller's translator
/// (identity by default), so localization needs no library coupling —
/// bring your own `gettext` wrapper.
struct Help {
    char text[256];
};

} // namespace reopts
