```text
                                                              ░██               
                                                              ░██               
                 ░██░████  ░███████   ░███████  ░████████  ░████████  ░███████  
 ░██████ ░██████ ░███     ░██    ░██ ░██    ░██ ░██    ░██    ░██    ░██        
                 ░██      ░█████████ ░██    ░██ ░██    ░██    ░██     ░███████  
                 ░██      ░██        ░██    ░██ ░███   ░██    ░██           ░██ 
                 ░██       ░███████   ░███████  ░██░█████      ░████  ░███████  
                                                ░██                             
                                                ░██                             
```

# reopts

> C++26 static-reflection command line parser.

## Why?

C++ has good command line parsers from all ages, from `Boost.Program_options` to `bfgroup::lyra`.
But none of them operate without allocating memory for the intermediary steps and produce a
struct value in a simple way like this:

```cpp
// 1. Define a simple struct with your options
struct ServerOptions {
    std::string_view host; // --host <value>  (required)
    int port;              // --port <value>  (required)
    bool verbose;          // --verbose       (optional flag)
};

int main(int argc, char** argv) {
    // 2. Parsing creates std::expected<Parsed<ServerOptions>, ParseError>.
    auto options = reopts::parse<ServerOptions>(argc, argv);

    // Value semantics: no const& everywhere, no monadic interface required.
    if (!options) {
        // 3. Handle errors: code + offending argv element, both borrowed.
        return 1;
    }
    // 4. Use the value. prog borrows argv[0].
    std::println("Serving on {}:{} (as {})",
                 options->value.host, options->value.port, options->prog);
    return 0;
}
```

`reopts` also acknowledges that Windows is just different and lets you write:

```cpp
#include <reopts/reopts.hpp>

int main() {
    auto options = reopts::parse<ServerOptions>(GetCommandLineW());

    if (options) {
        // Use options->value ...
    }
    return 0;
}
```

> **Note on encoding:** option names are matched against C++ identifiers (always ASCII). On Windows
> the library upscales ASCII to UTF-16 for comparison with zero allocations. Values may use any
> encoding, but flag names must be ASCII.

## Features

- **No intermediary allocations, no heap usage**: if you use owning types in your parsed structs,
their allocations are unavoidable (and desired, right?). The parser itself is heap-allocation-free
(the one exception: `help_message` rendering, a cold path).
- **No external dependencies**: header-only, C++ standard library only, plus a compiler with
C++26 reflection (GCC 16+ with `-freflection`).
- **Type-safe, macro-free**: C++26 reflection infers option names and validates the mapping at
build time — annotations are plain structs (`[[=reopts::Short{'v'}]]`), no code generation.
- **Flexible error handling**: `std::expected<Parsed<T>, ParseError>` — `if`, `and_then`,
`value_or`, `value()`, whatever you prefer.
- **Multi-width**: `char` and `wchar_t` CLIs with identical rules (`reopts::GNUStyle` models
both); custom styles via the `CliStyle` concept.
- **Simple to use**: define a struct, call `reopts::parse<YourStruct>(argc, argv)`.
- **Extensible**: specialize `reopts::value_parser<T, Char>` to parse your
own types (ULID, …) straight into the struct — the library never sees
your parsing function, it just calls it.
- **Strong conventions**: types infer named vs positional, required vs optional, counters,
enums as choices, subcommands as variants — GNU style by default.
- **Help included**: `[[=reopts::Help{"..."}]]` + `help_message<T>("prog")`, with a translator
seam for localization that never couples the library to gettext.
- **Fast to compile and run**: on the probe CLI, translation units compile in
2.7s vs 4.6s and parse in 567ns vs 3763ns against lyra — see
[`docs/bench.md`](docs/bench.md) for methodology, tables, and caveats.
- **Thoughtful compilation design**: the token loop is shared across all structs in a TU
(~0.16s marginal per parsed struct); chrono support lives in its own header so TUs that
don't need it don't pay ~0.7s for `<chrono>` + `<spanstream>`. Best used as an
implementation detail of a CLI-specific translation unit.
- **Portable**: The only portability constraint is the support for C++26 static reflection.

## Type conventions

Fields default to **named options** (`--member-name`, cli-case). Wrap with `[[=reopts::Pos]]`
for positionals, or use `std::span<const char* const>` for the `--` remainder. Plain scalars
are **required**; `std::optional`, `std::vector`, `bool`, and counters are optional.

| C++ member type | CLI kind | Example | Required? |
| --- | --- | --- | --- |
| `bool`, `std::optional<bool>` | Toggle flag | `--verbose` | No (`false` / `nullopt`) |
| integral + `[[=reopts::Count]]` | Counting flag | `-vvv` | No (`0`) |
| arithmetic, `std::string_view` | Named scalar | `--port 8080` | **Yes** |
| `std::string`, `std::filesystem::path` | Owning scalar | `--name "John Doe"` | **Yes** |
| Your type + `value_parser<T, Char>` | Custom scalar (your parse function) | `--id 01J…` | per wrapper (plain: **Yes**) |
| `std::optional<T>` | Optional | `--port 8080` | No (`nullopt`) |
| `std::vector<T>` | Repeatable | `-I /a -I /b` | No (empty) |
| `enum` / `enum class` | Choice by name (always exact) | `--format json` | **Yes** |
| `std::chrono::duration<…>` | Unit-suffix (`500ms`, `2s`, `1min`; bare = target period) | `--timeout 500ms` | **Yes** |
| chrono date/time (`sys_days`, …) | `from_stream`, per-type default format (`Format` overrides) | `--date 2026-09-03` | **Yes** |
| `[[=reopts::Pos]] T` | Positional (strict order) | `app src dst` | iff `T` required |
| `std::span<const char* const>` | `--` remainder | `app -- a b` | No (empty) |
| `[[=reopts::Remainder]] std::span<const char* const>` | Remainder (first positional onward) | `tyr add …` | No (empty) |
| `std::variant<…>` member | Subcommand | `tool add …` | iff non-`optional` |

Shorts (`-v`), aliases (`--verbose`), renames (`Rename`), explicit values (`--sync=false`), negation
(`--no-sync`), lenient empty (`AllowEmpty`), and remainder capture (`Remainder`) are annotations, not types — see below.

See the public headers for the full contract (`include/reopts/reopts.hpp`
facade; `parse_error.hpp` for errors; `parse_value.hpp` for custom value
types; `parse_spec.hpp` for the spec/schema; `parse_engine.hpp` for entry
points (`parser.hpp` is the umbrella including all four;
`style.hpp` for styles and matching grammar; `annotations.hpp` for the
vocabulary; `chrono.hpp` for date/time; `help.hpp` for help),
[`docs/parser.md`](docs/parser.md)
and [`docs/lexer.md`](docs/lexer.md) for the engine internals, [`docs/adr.md`](docs/adr.md)
for architectural decisions, [`docs/fuzzing.md`](docs/fuzzing.md)
for the fuzzing setup, [`docs/nix.md`](docs/nix.md) for the nix devshell,
[`include/reopts/parse_value.hpp`](include/reopts/parse_value.hpp) (`value_parser`) for custom
value types, [`docs/packaging.md`](docs/packaging.md) for install /
`find_package` / CPS export, and [`docs/bench.md`](docs/bench.md) for the
lyra compile-time/runtime comparison.

## Annotations

Twelve structs in `reopts/annotations.hpp` — the whole user vocabulary
(`Short`, `Alternate`, `Rename`, `Positional`/`Pos`, `Counter`/`Count`,
`ExplicitValue`/`Explicit`, `Negatable`/`No`, `Format`, `RemainderTag`/`Remainder`,
`Help`, `AllowEmptyTag`/`AllowEmpty`, `OnceTag`/`Once`):

```cpp
struct Tool {
    [[=reopts::Short{'v'}]] [[=reopts::Alternate{"verbose"}]]
    bool verbose;                                            // -v, --verbose

    [[=reopts::Short{'I'}]] std::vector<std::string> include; // -I/a -I/b, repeatable

    [[=reopts::Explicit]] [[=reopts::No]] std::optional<bool> sync;
    // --sync, --sync=false, --sync false, --no-sync

    [[=reopts::Short{'n'}]] [[=reopts::Count]] int level = 0; // -n -n -n, -nnn

    [[=reopts::Pos]] std::string_view src;                   // positional
    [[=reopts::Pos]] std::string_view dst;                   // positional

    [[=reopts::Format{"%d.%m.%Y"}]] std::chrono::sys_days date; // explicit Format overrides the %Y-%m-%d default

    [[=reopts::Help{"What to do"}]] std::string action;      // help text

    [[=reopts::Rename{"+context"}]] std::string ctx;           // primary spelling replaced
    [[=reopts::AllowEmpty]] std::optional<std::string> note;   // --note= means "" (tristate: absent/nullopt, empty/"", filled)
    [[=reopts::Remainder]] std::span<char const* const> rest; // trailing argv from first positional on
};
```

Duplicate spellings across names, shorts, aliases, and negated names are a **build
error**. Grammar details (clusters, `=` binding, spaced-value lookahead, negation,
`--` handling, PowerShell) live in [`include/reopts/parse_engine.hpp`](include/reopts/parse_engine.hpp)
(`parse`), [`include/reopts/parse_spec.hpp`](include/reopts/parse_spec.hpp) (spec/schema),
and [`include/reopts/style.hpp`](include/reopts/style.hpp).

## Subcommands as `std::variant`

```cpp
struct Add { std::string file; [[=reopts::Help{"Stage it"}]] bool force; };
struct Rm  { std::string file; };

using Tool = std::variant<Add, Rm>;   // or std::optional<Tool> for optional subcommand

int main(int argc, char** argv) {
    auto options = reopts::parse<Tool>(argc, argv);
    if (!options) return 1;  // InvalidSubcommand, MissingRequiredParam, ...
    std::visit([](auto const& cmd) { /* ... */ }, options->value);
    return 0;
}
```

Subcommand names default to the cli-case type name (`add`, `rm`); type-level
`[[=reopts::Alternate{"remove"}]]` adds aliases. Everything after the subcommand
token belongs to it; globals must come first.

## Help text

```cpp
struct [[=reopts::Help{"Copy files"}]] Copy {
    [[=reopts::Pos]] [[=reopts::Help{"Source file"}]] std::string_view src;
    [[=reopts::Pos]] [[=reopts::Help{"Destination"}]] std::string_view dst;
    [[=reopts::Short{'f'}]] [[=reopts::Help{"Overwrite"}]] bool force;
};

std::println("{}", reopts::help_message<Copy>("cp"));
// Usage: cp [options] <src> <dst>
// Options:
//   -f, --force    Overwrite
// Arguments:
//   <src>          Source file (required)
//   <dst>          Destination (required)
```

Pass a translator for localization — it sees only human sentences, never names:

```cpp
auto tr = [](std::string_view s) { return std::string{gettext(std::string{s}.c_str())}; };
std::println("{}", reopts::help_message<Copy>("cp", tr));
```

No implicit `--help`: the parser never intercepts flags, prints, or exits — it
just returns `expected`. Define the flag yourself and check before full parse
(required params would otherwise fail first):

```cpp
struct Tool {
    [[=reopts::Short{'h'}]] bool help;
    std::string input; // required
};

for (int i = 1; i < argc; ++i) {
    std::string_view a{argv[i]};
    if (a == "--help" || a == "-h") {
        std::println("{}", reopts::help_message<Tool>(argv[0]));
        return 0;
    }
}
auto options = reopts::parse<Tool>(argc, argv);
```

That's because the `help_message` function is a cold path that allocates memory for the formatted
help text, contradicting the library's zero-allocation design. Also, the exact spelling for the help
option in the CLI can very in multiple ways: it can be a subcommand or a flag or a flag to a
subcommand... The library can't reliably know which one best match your intent.

## Styles

`reopts::GNUStyle` is the default (`--long`, `-s`, `=`, `--` trailing,
`no-` negation, exact matching, both widths). `reopts::PowerShellStyle`
is the second bundled style (`-Name` / `-Name:value`, `No` negation,
PascalCase names, case-insensitive matching, no shorts). Runtime
alphabet tweaks go through `BasicLexerConfig` (passed to any `parse()`
overload); naming, negation, and name matching through the `CliStyle`
concept — implement four functions and pass your style as
`parse<T, MyStyle>`. Styles that disable shorts make `Short` a build
error, so incoherent combinations fail loudly.

Non-goals: a `counter` marker type, subcommand renames, multi-prefix /
multi-separator alphabets, and case-insensitive enum values.

## Errors

```cpp
if (!options) {
    auto const& err = options.error();  // reopts::ParseError{code, argv, depth, remainder}
    // err.code: NoArguments, MissingRequiredParam, InvalidParam,
    // InvalidSubcommand, InvalidFormat, InvalidChoice, ...
    // err.argv: the offending element (borrowed)
    std::println(stderr, "error: {}", reopts::message(err));
    // "error: unknown parameter '--frobnicate'"
}
```

See [`include/reopts/parse_error.hpp`](include/reopts/parse_error.hpp) (`ParseErrc`, `message`) for the full code table.
