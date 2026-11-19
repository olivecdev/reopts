# reopts API reference

User-facing surface. Internals (`detail/`, the token loop, the specs table)
are documented in `docs/parser.md` and `docs/lexer.md`.

## Entry points

```cpp
#include <reopts/reopts.hpp>   // facade: everything below
// ...or include individual headers for a smaller surface:
//   reopts/annotations.hpp, reopts/style.hpp, reopts/parser.hpp,
//   reopts/chrono.hpp (date/time members), reopts/help.hpp
```

```cpp
// 1. argv span (args[0] is prog, stripped and borrowed into the result)
template <typename T, typename Style = GNUStyle, typename Char>
std::expected<Parsed<T, Char>, BasicParseError<Char>> parse(
    std::span<Char const* const> args,
    BasicLexerConfig<Char> cfg = Style::template lexer_config<Char>());

// 2. main/wmain form (Char deduces from argv)
template <typename T, typename Style = GNUStyle, typename Char>
std::expected<Parsed<T, Char>, BasicParseError<Char>> parse(
    int argc, Char const* const* argv,
    BasicLexerConfig<Char> cfg = Style::template lexer_config<Char>());

// 3. raw command line, GetCommandLineW() style (first token is prog)
template <typename T, typename Style = GNUStyle, typename Char>
std::expected<Parsed<T, Char>, BasicParseError<Char>> parse(
    std::basic_string_view<Char> cmdline,
    BasicLexerConfig<Char> cfg = Style::template lexer_config<Char>());
```

`T` is a struct, or a bare `std::variant<...>` (optionally `optional`)
dispatching on the first token with no globals. `parse()` owns prog
handling — empty input is `NoArguments`, never a parse of nothing. All
`args` elements must be non-null (`argv[0]`-style contract; a null prog
reports `NoArguments`).

```cpp
template <typename T, typename Char>
struct Parsed {
    T                                value; // the parsed struct (or variant)
    std::basic_string_view<Char> prog;   // argv[0], borrowed
};
```

Both fields borrow on success; errors borrow the offending argv element.
Zero heap allocation unless your members own (`std::string`,
`std::vector`, `filesystem::path` allocate exactly their own storage).

## Annotations

Attributes on members (and `Help` on the struct itself). All structural —
fixed char arrays, never `string_view` — so overlong literals fail at the
use site. `annotations.hpp:9-68`.

| annotation | spelling | effect |
|---|---|---|
| `Short` | `[[=reopts::Short{'v'}]]` | `-v` (or `-v<value>` / `-v=<value>`). ASCII letters only (digits never match standalone `-5`, which lexes as a number); needs a short-capable style |
| `Alternate` | `[[=reopts::Alternate{"verbose"}]]` | extra `--verbose` spelling (long-only, even 1-char). Must be non-empty ASCII with no style separator (`=`/`:`) or control characters; a subcommand-alternative alias must additionally not start with `-`. Violations are **build errors** |
| `Pos` | `[[=reopts::Pos]]` | positional: filled in struct order, not by name. A non-`Pos` member whose name converts to empty (e.g. `_`) is a **build error**, not a silent positional |
| `Count` | `[[=reopts::Count]]` | counter on an integral: each presence increments (`-vvv` with `Short`) |
| `Explicit` | `[[=reopts::Explicit]]` | bool also accepts `--flag=false` / `--flag false`; bare still means `true` |
| `No` | `[[=reopts::No]]` | bool also accepts `--no-<name>` (always `false`, never takes a value) |
| `Format` | `[[=reopts::Format{"%Y-%m-%d"}]]` | chrono `from_stream` format override (optional; per-type defaults apply; forbidden on durations). At most one per member, no embedded NUL |
| `Help` | `[[=reopts::Help{"..."}]]` | description (member) or blurb (struct) for `help_message`. At most one per member/struct, no embedded NUL |

Duplicate spellings across names, shorts, aliases, and negated names are a
**build error**, not a routing decision. So are non-ASCII member CLI names,
negated names, and aliases (CLI matching is ASCII-only by construction);
anonymous unions/unnamed members (unsupported in a schema); and bare
top-level `std::variant` alternatives with colliding names — they get the
same uniqueness check as member subcommand slots.

## Schema

The CLI schema is the struct's accessible direct non-static data
members, in declaration order:

- Only **accessible direct non-static data members** are parsed. A
  private or protected member is a **build error** naming the struct
  (it would otherwise vanish silently). Base-class members, static
  data members, and member functions are ignored — keep schema
  structs flat and self-contained.
- The struct must be **default-constructible**: parse
  value-initializes the result, so a deleted default constructor is
  a build error naming the struct. Every parsed member must be
  assignable — `const` members are rejected at the assignment, and
  reference members and C arrays fail with the compiler's own
  diagnostic. Each bare-`variant` alternative dispatches through the
  same parse, so alternatives must be default-constructible too.

## Type conventions

Members default to named options (`--member-name`, cli-case). Plain scalars
are required; `optional`, `vector`, `bool`, and counters are not.

| C++ member type | CLI kind | example | required? |
|---|---|---|---|
| `bool`, `optional<bool>` | presence flag | `--verbose` | no (`false` / `nullopt`) |
| integral + `[[=Count]]` | counting flag (saturating at `numeric_limits::max()`, never overflows) | `--verbose --verbose`, `-vvv` | no (`0`) |
| arithmetic (`int`, `double`, …) | `--port 8080`, `--port=8080` (spaced via lookahead) | `--port 8080` | **yes** |
| `std::string_view` (+ wide variants) | zero-copy borrow | `--host localhost` | **yes** |
| `std::string`, `std::filesystem::path` | owning copy | `--name "John Doe"` | **yes** |
| `std::optional<T>` | optional named/positional | `--port 8080` | no |
| `std::vector<T>` (any allocator, e.g. `std::pmr::vector<T>`) | repeatable (`--i a --i b`); positional vectors consume from their order on | `-I /a -I /b` | no (empty) |
| enum / `enum class` | choice by enumerator name (`InvalidChoice` on mismatch; always exact, even under PowerShell) | `--format json` | **yes** |
| `std::chrono::duration<…>` | unit-suffix syntax (`ns us ms s m min h d w`, bare = target period); fractions truncate | `--timeout 500ms` | **yes** |
| chrono date/time (`sys_days`, …) | `from_stream` with per-type default format (`Format` overrides) | `--date 2026-09-03` | **yes** |
| Your type + `value_parser<T, Char>` | your `parse` function (see below) | `--id 01J…` | per wrapper (plain: **yes**) |
| `[[=Pos]] T` | positional, strict struct order | `app src dst` | iff `T` is required |
| `std::span<Char const* const>` | `--` remainder, dynamic extent only, matching the parse width (must be last; argv path only) | `app -- a b` | no (empty) |
| `std::variant<…>` member | subcommand slot (must be last; no positionals/span alongside) | `tool add …` | iff non-`optional` |

Enum, duration, and chrono members behave like scalars for
required-ness, and all three work through `optional`/`vector` wrappers
(`optional<sys_days>` clears on empty, `vector<milliseconds>` appends).
`bool` positionals parse the literal (`true`/`false`), they are never
flags. A `Format` on a duration member is a **build error** (durations
never go through `from_stream` on this toolchain — the annotation would
be silently dead). A leading `+` on arithmetic values is normalized away
(`--count +42` parses as 42); `-5` and `+42` lex as positionals (numbers
first), so they can be claimed as spaced values but never match a short.

### Raw command lines (Windows)

`parse(cmdline)` splits `GetCommandLineW()`-style input with
`CommandLineToArgvW`-equivalent dequoting: backslash runs follow the
`2n`/`2n+1` rules, `"` toggles quoting or yields a literal quote,
mid-token quotes are removed (`--opt="a b"` arrives as `--opt=a b`,
`a"b c"d` as `ab cd`), and an unterminated quote is treated as closed
at the end. Tokens without quotes or backslashes borrow the cmdline
directly; others dequote into a per-token stack buffer capped at 1024
chars — an overlong quoted token is `InvalidFormat`, never silent
truncation. A quoted `"--"` still delimits, matching argv.

## Matching and grammar

Name matching (options, aliases, negated spellings, subcommands) is
decided by the `CliStyle` via `names_equal`: exact for GNU,
case-insensitive for PowerShell. Shorts (single chars) and enum
*values* always match exactly — shorts live in their own namespace,
and `parse_value` is style-agnostic by design.

### GNU style

- **Long:** `--name value`, `--name=value`, `--name` (flags/counters).
  Unknown names → `InvalidParam`.
- **Short single:** `-n value`, `-n=value`, `-n`. A 1-char name can never
  be a `no-` spelling, so negation stays long-only.
- **Clusters:** `-abc` (flag-only until the first value-taker, which ends
  the cluster consuming the rest: `-aIx` → `a`, `I="x"`). `=` binds to
  exactly one short: `-n=5` is fine, `-an=5` is `InvalidFormat`.
- **Explicit bools:** `--sync`, `--sync=false`, `--sync false`
  (lookahead never steals a flag: `--sync --verbose` leaves `--verbose`
  alone). In clusters they are presence-only (`-vsx` means three trues).
- **Negated:** `--no-sync` (never takes a value; `--no-sync=x` is
  `InvalidFormat`).
- **Spaced values:** `--name alice` consumes the next token only if it is
  positional **and not past `--`** (`--` always wins as a delimiter:
  `--name -- alice` is `EmptyValue` for `--name`, `alice` stays trailing).
  Classified exactly once (advance-and-restore, no double lex).
- **Positionals** fill in strict struct order; a missing required one is
  `MissingRequiredParam`. A repeating positional vector consumes every
  positional from its order onward; nothing fillable may follow it
  (build error).
- **`--`** switches to trailing mode: argv tokens are skipped by matching
  and borrowed as one span for a trailing `span` member, which must be
  exactly `std::span<char const* const>` (dynamic extent) for `char`
  parsing or `std::span<wchar_t const* const>` for `wchar_t` parsing —
  any other span shape is a build error naming the member (raw-cmdline
  remainders are `TrailingArgsNotSupported` — nothing to borrow from).
- **Subcommands:** the first positional token dispatches by Style match
  against cli-case alternative type names plus type-level `Alternate`
  aliases (`InvalidSubcommand` on miss); everything after belongs to the
  alternative, parsed recursively. Globals-after-subcommand is the
  subcommand's `InvalidParam`. A greedy valued global consumes the token
  (`--out add` makes `add` a value, not a subcommand).
- **Wide (`wchar_t`):** identical rules; names match via ASCII widening,
  values transcode via stack buffers, still allocation-free.

### PowerShell style (`parse<T, PowerShellStyle>`)

- **Longs only:** `-Name value`, `-Name:value`, `-Name` (no shorts, no
  clusters — a `Short` annotation under this style is a build error).
- **PascalCase names:** `input_path` → `-InputPath`; matching folds case
  (`-port`, `-PORT`, `-Port` all match).
- **Negation:** `-NoSync` (the `No` prefix, after `-NoProfile`).
- Everything else (spaced values, positionals, `--`, subcommands, wide)
  works as in GNU.

## Errors

```cpp
enum class ParseErrc {
    NoArguments, MissingRequiredParam, TrailingArgsNotSupported,
    InvalidParam,        // unknown flag/short/positional overflow
    InvalidSubcommand,   // unknown subcommand (distinct from bad values)
    InvalidFormat,       // unparsable value, =value on flags, --no-x=y, bad cluster
    InvalidChoice,       // enum mismatch only
    EmptyValue,          // empty attached/spaced value for non-optional
    NoKVSeparator, MissingParamPrefix,  // reserved, currently unused
};

template <typename Char>
struct BasicParseError {
    ParseErrc                    code;
    std::basic_string_view<Char> argv;  // offending element (narrow missing-required: spec name, or positional label for positionals)
};
using ParseError  = BasicParseError<char>;
using WParseError = BasicParseError<wchar_t>;
```

`code` is stable API; `argv` always borrows. Human rendering:

```cpp
template <typename Char>
std::basic_string<Char> message(BasicParseError<Char> const& err);
// "unknown parameter '--verbose'", "missing required parameter '--port'",
// "invalid value for '--port'", "no arguments provided", ...
```

`message()` is the only error-path API that allocates (cold path, like
`help_message`). The phrase names the code; the offending text is quoted
when present (wide `MissingRequiredParam` has no text to borrow, so the
phrase stands alone). A fabricated out-of-range code renders `"error"`.

## Styles

`GNUStyle` (`style.hpp`): `--long` / `-s`, `=` separator, `--`
trailing, `no-` negation, exact matching; models `CliStyle` for both
widths. `PowerShellStyle`: `-Name` / `-Name:value`, `--` trailing, `No`
negation, PascalCase names, case-insensitive matching; no shorts (a
`Short` annotation under it is a build error). Both model `CliStyle`
for `char` and `wchar_t`.

Custom styles implement the `CliStyle` concept: naming
(`convert_identifier_to_cli_case`), the runtime alphabet
(`lexer_config<Char>()`: `long_prefix`, `short_prefix` as a single
`Char`, `param_value_separator`, `trailing_delimiter`), the negation
spelling (`negation_prefix<Char>()`, empty disables negation), and name
matching (`names_equal<Char>(spec, token)`, exact or folding — shorts
and enum values stay exact regardless). Pass a config value to any
`parse()` overload to vary the alphabet at runtime; pass a style type
to vary naming, negation, and matching.

A style with both prefixes disabled plus a separator tokenizes bare
`name<sep>value` pairs (`BasicLexerConfig::allow_bare_key_values`).
There is intentionally no multi-prefix / multi-separator alphabet.

## Help

```cpp
struct identity_translator {  // default: render msgids as written
    constexpr std::string_view operator()(std::string_view msgid) const;
};

template <typename Struct, typename Style = GNUStyle, typename Translator = identity_translator>
std::string help_message(std::string_view prog, Translator&& tr = Translator{});
```

`Help` annotations supply blurbs and descriptions; the translator sees
**only human sentences** (blurb, descriptions, `Usage:` / `Options:` /
`Arguments:` / `Commands:`, `(required)` / `(repeatable)`) — never names,
placeholders, or prog. Bring your own `gettext` wrapper (identity by
default; the library never couples to gettext). Runtime, allocates: the
documented cold-path exception to zero-alloc. Renders narrow text for
every width. Sections: `Usage: prog [options] [<pos>…] [-- args…]
[<add|remove>]`, then `Options:`, `Arguments:`, `Commands:` (index only;
recurse with `help_message<Alt>("prog sub")` per alternative).

## Chrono (`<reopts/chrono.hpp>`)

Opt-in header for duration and date/time members (pulls `<chrono>` +
`<spanstream>`, ~0.7s/TU — kept out of `parser.hpp`). Missing the
include fails loudly at the `Format` assert with a pointer here.

**Durations** (`milliseconds`, `seconds`, `duration<…>`) parse
unit-suffix syntax, no `Format` (a `Format` on a duration is a build
error — `from_stream` does not support durations on this toolchain, so
it would be silently dead):

```
[+-]?digits[.digits][unit]    e.g. 500ms  2s  1.5s  1min  2h  1d  1w  250us  42ns
```

Units: `ns us ms s m min h d w` (lowercase ASCII only; `m` = minutes).
A bare number counts in the target period (`--retries 5` into
`seconds` is 5 s). Fractions truncate toward zero (`1500ms` into
`seconds` is 1 s). Wide values transcode via stack buffers.

Counts compute as exact integer ticks (value × unit ÷ period, no
floating point anywhere): boundary values like `INT64_MAX`,
`UINT64_MAX`, and `2^53 + 1` nanoseconds are exact on every
platform. Out-of-range counts (and negatives into unsigned reps;
`-0` is still zero) are `InvalidFormat`. Up to 19 fraction digits
are significant — extras are consumed but dropped before truncation.
Floating reps (`duration<double, …>`) keep the historical approximate
`long double` path instead.

**Dates, times, calendrical** (`sys_days`, `sys_seconds`,
`year_month_day`, …) parse `from_stream` with a per-type default
format; an explicit `Format` overrides it:

| type | default |
|---|---|
| `sys_days`, `local_days` (any `time_point<·, days>`) | `%Y-%m-%d` |
| `sys_seconds` et al. (any sub-day `time_point`) | `%Y-%m-%dT%H:%M:%S` |
| `time_point<·, minutes>` / `<·, hours>` | `%Y-%m-%dT%H:%M` / `%Y-%m-%dT%H` |
| `year_month_day` | `%Y-%m-%d` |
| `year_month` / `month_day` / `year` / `month` / `day` / `weekday` | `%Y-%m` / `%m-%d` / `%Y` / `%m` / `%d` / `%a` |

Sub-second inputs need an explicit `Format` with fraction handling;
without one only whole seconds parse. Full consumption is required
(trailing junk is `InvalidFormat`, like `42abc`).

Supported clocks are `system_clock` and `local_time` time points,
durations, and the calendrical types in the table. `steady_clock`,
`file_clock`, and custom clocks are build errors — `from_stream`
has no support for them, and the diagnostic names the member.
Nested wrappers (`optional<vector<…>>` and friends) are build errors
for every member type, chrono included.

Parsing uses the classic locale regardless of the application's
global locale: weekday/month names are English, whitespace is ASCII.

## Custom value types (`value_parser`)

Built-ins cover scalars, strings, enums, and chrono — but parsing a
ULID is not this library's job. For your own types, specialize the
customization point (lives in `parser.hpp`, no new header):

```cpp
namespace reopts {
template <typename T, typename Char>
struct value_parser;  // primary: leave undefined; specialize to opt in
}
```

```cpp
// Your type (e.g. from a ulid26 library) + its parsing function.
struct Ulid {
    std::string text;
};

template <>
struct reopts::value_parser<Ulid, char> {
    static std::expected<Ulid, reopts::ParseErrc> parse(std::string_view text) {
        if (text.size() != 26 /* + alphabet check via your library */) {
            return std::unexpected(reopts::ParseErrc::InvalidFormat);
        }
        return Ulid{std::string{text}};
    }
};

struct Args {
    Ulid        id;    // --id 01J9Z... (required, like any scalar)
    std::string input;
};
```

Rules:

- **Signature is fixed**: `static std::expected<T, ParseErrc>
  parse(std::basic_string_view<Char>)`. Return `InvalidFormat` for a bad
  value; that is what the member spelling gets attributed with. Any
  `ParseErrc` (including `NoArguments`) surfaces as an error — no enumerator
  is treated as success.
- **It runs first**: a specialization wins over every built-in rule
  (including `from_chars` / `string_view`-constructibility), so even a
  type the library could parse on its own goes through your function.
- **Empty never reaches you**: the empty check runs before dispatch, so
  `optional<Ulid>` clears on empty and plain `Ulid` reports
  `EmptyValue` — consistent with built-ins, no special-casing needed.
- **Wrappers compose**: `optional<Ulid>` (absent → `nullopt`) and
  `vector<Ulid>` (repeats accumulate, each element validated) work with
  no further wiring — the optional/vector arms recurse into
  `parse_value`, which dispatches to your specialization.
- **Requiredness is structural**: plain `Ulid` is required, `optional`
  / `vector` / flags are not — same table as built-in scalars.
- **Specialize per width**: `char` and `wchar_t` are independent
  specializations. For ASCII-encoded types (ULIDs are), implement
  `char` and delegate from `wchar_t` through an ASCII stack buffer —
  no heap, same as the library's own wide arithmetic path:

```cpp
template <>
struct reopts::value_parser<Ulid, wchar_t> {
    static std::expected<Ulid, reopts::ParseErrc> parse(std::wstring_view text) {
        char buf[32] = {};
        if (text.size() != 26) {
            return std::unexpected(reopts::ParseErrc::InvalidFormat);
        }
        for (std::size_t i = 0; i < text.size(); ++i) {
            if (text[i] > 127) {
                return std::unexpected(reopts::ParseErrc::InvalidFormat);
            }
            buf[i] = static_cast<char>(text[i]);
        }
        return reopts::value_parser<Ulid, char>::parse(std::string_view{buf, text.size()});
    }
};
```

- **Placement**: specialize at namespace scope in an enclosing
  namespace of `reopts` (typically global scope, next to your type) —
  never inside a function or an anonymous namespace. It must be visible
  before the first `parse<T>` instantiation for your struct.
- **Unparseable types still fail loudly**: with no specialization and
  no built-in rule, the `parse_value` `static_assert` fires and names
  this hook. (`tests/test_parse_struct.cpp` pins the whole contract:
  direct, member, spaced, `optional`/`vector`, wide, and error paths.)

## Includes and compile-time notes

| header | pulls in | use when |
|---|---|---|
| `reopts/reopts.hpp` | everything | default; all features |
| `reopts/parser.hpp` | lexer, styles, annotations | no chrono members (~0.7s/TU cheaper) |
| `reopts/chrono.hpp` | parser + chrono machinery | `Format` members |
| `reopts/help.hpp` | parser | `help_message` |
| `reopts/annotations.hpp`, `reopts/style.hpp` | near-nothing | vocabulary / custom styles |

Rules of thumb: keep parsing in a CLI-specific TU (marginal ≈ 0.16s per
parsed struct; the shared loop instantiates 4×/TU total); include
`parser.hpp` directly when no member needs chrono; expect full rebuilds
on header touch (header-only library).

## Roadmap (explicitly not planned)

Earlier docs promised more than the library does; the gaps that mattered
are now implemented (suffix durations, default formats, `message()`,
`PowerShellStyle`, style-decided matching). What remains is deliberately
out of scope — none of it affects the current API:

- **`counter` marker type** (`counter verbosity;` vs `[[=Count]] int`):
  ergonomics only, zero new semantics. Not worth the vocabulary.
- **Subcommand rename**: the primary name stays the cli-case type name;
  `Alternate` aliases cover the rest.
- **Multi-prefix / multi-separator alphabets** (the old `ParseOptions`
  shape) and case-insensitive *enum values*: real design work, no
  current demand. (Case-insensitive *names* are done — via the style.)
