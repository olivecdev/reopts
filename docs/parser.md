# reopts parser — developer docs

How the parsing engine works, for maintainers. User-facing behavior lives in
the public headers (`include/reopts/reopts.hpp` facade, plus
`annotations.hpp`, `style.hpp`, `parser.hpp`, `chrono.hpp`, and
`help.hpp`); this file explains the machinery that implements it. The
reasoning behind the design lives in [`adr.md`](adr.md).

File: `include/reopts/parser.hpp` (engine + public entry points),
`include/reopts/chrono.hpp` (chrono support, split out for compile time).

## Pipeline

```
parse<T>(args | argc,argv | cmdline [, cfg])
  │  strips prog (argv[0] / first cmdline token, borrowed into Parsed::prog)
  │  bare variant? ──yes──▶ parse_bare_* → parse_variant_alt → parse_struct<Alt>
  │  struct?      ──no───▶ parse_struct / parse_cmdline (engine entries)
  │                           │  span remainder pre-scan (argv path only)
  │                           ▼
  │                  parse_struct_impl<Struct, Style, Char, Lex>   (thin, per struct)
  │                     1. specs table   (consteval describe_params)
  │                     2. validators    (consteval static_asserts — fail the build, not the parse)
  │                     3. result + seen + subcommand hook (or null)
  │                           ▼
  │                  parse_loop<Char, Lex>                         (shared, 4×/TU)
  │                     match token → deliver → spec.func ──▶ assign_*<Struct, Member>
  │                     positional → subcommand hook ──▶ dispatch_subcommand_slot
  │                                                        └─▶ parse_variant_alt → recurse
  └─ Parsed<T, Char>{value, prog}  /  BasicParseError<Char>{code, argv, depth, remainder}
```

One rule everywhere: `parse()` owns prog handling; the engine underneath never
sees it. Recursion (subcommands) re-enters through the engine entries, never
by duplicating the loop.

## The specs table

`detail::describe_params<Struct, Style, Char>()` is
`consteval` and returns `std::array<BasicParamSpec<Char>, N>` — one entry per
non-static data member, in declaration order. Each `BasicParamSpec`
carries:

| field | meaning |
|---|---|
| `name` | cli-case member name (narrow immortal storage; ASCII by construction) |
| `short_names` | packed `Short` chars, one immortal string |
| `alt_names` | span of immortal `Alternate` views |
| `is_required` | set unless optional/vector/bool/counter |
| `is_counter` / `takes_value` / `explicit_bool` | presence-vs-value behavior |
| `negated_name` | synthesized `--no-<name>` for `Negatable` |
| `is_span` | `--`-remainder capture; never matches, assigned post-parse |
| `is_remainder` | remainder capture (first positional onward); never matches, assigned post-parse |
| `is_subcommand` | variant slot; never matches, dispatches instead |
| `repeating` | vector: append, never mark seen (positionals keep consuming) |
| `func` | `ParseErrc(*)(void*, string_view<Char>, bool)` — the store |

The table is `static constexpr` inside the wrapper: built once per
(Struct, Style, Char), reused across parses, zero runtime construction.

## Setter dispatch

`select_setter<Struct, Member, Char>()` picks one of six
`assign_*` instantiations per member via `if constexpr` — **as a separate
function, not inline in `make_spec`**, because forming `&assign_named<T>`
instantiates it: defaulting-then-overwriting would hard-error for member
types `assign_named` cannot compile (vectors, chrono). Non-taken branches
are discarded, never instantiated.

| member | setter |
|---|---|
| `[[=Count]]` integral | `assign_counter` (increments; presence-only) |
| plain `bool` / `optional<bool>`, named | `assign_flag` (presence → `!negated`) |
| `[[=Explicit]]` bool | `assign_explicit_bool` (bare presence or bool literal) |
| `std::vector<T>` (non-chrono) | `assign_append` (parse one element, push back) |
| chrono (plain / `optional` / `vector`) | `assign_chrono` (suffix syntax for durations, `from_stream` with effective format otherwise; lives in `chrono.hpp`) |
| everything else | `assign_named` (`parse_value` + move-assign) |

`is_chrono_v` recurses through `optional`/`vector`, and the vector arm
skips chrono-element vectors so they reach `assign_chrono` (which
unwraps one layer: empty is `EmptyValue` by default, `AllowEmpty` engages
an empty string-like (`optional<string>` holds `""`) or clears a
non-string-like `optional` to `nullopt`, each occurrence appends
to a `vector`; nested wrappers like `optional<vector<…>>` were never
supported shapes and fail loudly). Positional bools are NOT flags (they
`!is_positional` guard on the flag arm. `assign_span_capture` is defensive
only (span specs never match); the span is assigned directly post-parse.

## The type-erased loop

`parse_loop<Char, Lex>` is templated **only** on character
width and lexer kind — four instantiations per TU, shared by all structs —
instead of per (Struct, Style, Char, Lex). The per-struct remainder travels
through four type-free channels:

1. **Specs.** `std::span<const BasicParamSpec<Char>>` over the wrapper's
   `static constexpr` table. All matching is index loops over the span.
2. **Aggregate.** `void*`. Stores run through `spec.func`, whose
   `static_cast<Struct*>` is a zero-instruction type adjustment (verified
   identical codegen vs `T&`). Inlining/aliasing are bounded by the indirect
   call itself, which `T&` wouldn't remove.
3. **Seen set.** `std::span<bool>` over a wrapper-owned array.
4. **Subcommand hook.** `SubcommandDispatch<Char>` — a function pointer to
   `dispatch_subcommand_slot<Struct, Style, Char>`, null
   when the struct has no variant member. The hook reconstitutes everything
   the loop erased (slot identity via `subcommand_member_of`, `Variant`,
   assignment) and runs at most once per parse.
5. **Name comparator.** `names_equal(spec, token)` — the Style's matcher
   (`select_names_equal<Style, Char>()`, consteval per parse), used for
   primary names, aliases, negated spellings, and subcommand dispatch.
   Shorts stay exact (single-char namespace, matched inline).

Two lexer kinds need two remainder shapes, so the hook takes a normalized
`SubcommandRemainder<Char>`: the argv span or the cmdline
view plus a tag. The loop fills the live side via `if constexpr` on `Lex`;
past that point it is lexer-agnostic.

`Style` is otherwise absent from the loop's signature — it flows through
the consteval specs, the hook's `parse_variant_alt`, and the comparator,
never the loop body.

Per-parse cost of erasure: one predictable null check per positional token,
one indirect call per subcommand parse. Measured: no counter regression
(IPC 2.7, 0.6% branch misses; −10% cycles after the lexer fast paths).

## `deliver`: the single delivery point

All named matches (long, single short, cluster chars) funnel through the
`deliver` lambda (index, negated, value, has-value, error-view). It enforces,
in order:

1. `Once` + already seen → `DuplicateParam` (no lookahead consumed).
2. Negated + value → `InvalidFormat` (`--no-sync=x` is not double negation).
3. Presence-only (`is_counter || !takes_value`): bare presence required,
   `=value` rejected, never consume the next argument.
4. Otherwise: **spaced-value lookahead** — advance-and-validate, not
   peek-then-advance: `++it`, consume if positional, else restore the
   iterator. The value token is classified exactly once (a former double
   lex was measured and removed). Negated `Explicit` bools skip lookahead
   (no theft: `--no-sync` never consumes).
5. `spec.func(aggregate, value, negated)` → mark seen.

Cluster chars call `deliver` per char: bare presence, or the rest-of-token
as the value for the first value-taking short (which ends the cluster).
`=` binds to exactly one short (`-an=5` → `InvalidFormat`).

## Match namespaces (checked in order per token)

1. **Primary + alternates** (`match_named`): long names and `Alternate`
   spellings. Positionals and subcommand slots never match here.
2. **Negated** (`match_negated`, only on first-pass miss): `--no-<name>`.
   Explicit (valued) spellings always win by running first.
3. **Short single** (`match_short`, 1-char tokens only): `Short` chars.
   Alternates never match here, even 1-char ones (`-v` needs `Short`).
4. **Clusters** (`LikelyClusteredShortParam`): per-char `match_short`;
   unknown char borrows its 1-char subview for the error.
5. **Positional**: subcommand hook if set (then `break` — the subcommand
   owns the remainder); else `--`-remainder skip (argv) or error (cmdline);
   else first unseen fillable positional in declaration order (**strict
   order** — positionals must appear in struct order); else
   `TrailingArgsNotSupported`.

Vectors never mark seen, so a positional vector consumes every positional
from its order onward, and named repeats accumulate across matches.

## Validators (build-time, not runtime)

`parse_struct_impl` asserts, all consteval on the specs table:

- no duplicate spellings across names/shorts/alts/negated (negation
  synthesis makes collisions reachable — fail the build, not the routing);
- span member (if any) is last; no shadowed positional after a repeating one;
- subcommand slot (if any) is last, with no span member and no top-level
  positionals alongside it (the first positional token IS the name);
- per-member coherence: `Counter` is integral and non-bool, positionals
  take no name annotations, `Explicit`/`No` apply only to bools, shorts
  need a short-capable style, alternates need a long prefix, `Format`
  applies only to chrono (and durations take none), annotations live on
  the right slot. Duplicate detection compares with the Style matcher,
  so case-only collisions fail the build under folding styles too.

## Values: `parse_value`

Single-arg overload: empty → `EmptyValue` always (strict by default;
`AllowEmpty` is handled by the `assign_*` setters, which short-circuit
before calling here); same-view borrow; `is_constructible` (owning strings,
`filesystem::path`); bool literals (`true/1/yes/on/y`, …); `from_chars`
arithmetic (wide: ASCII stack transcode, 64 B); enums via
`enumerators_of` (**linear scan** — the old "O(log N)" claim was false);
`optional` recursion; otherwise a `static_assert` naming the width rule
(and pointing chrono users at `<reopts/chrono.hpp>`).

Two-arg overload (`chrono.hpp`): `from_stream` with a stack-terminated
format copy, full-consumption enforced (trailing junk is `InvalidFormat`,
like `42abc`). Wide path transcodes both value and format to the stack.
The member's effective format is explicit-`Format`-wins-else-per-type-
default (`default_chrono_format`: days → `%Y-%m-%d`, sub-day
time_points → `%Y-%m-%dT%H:%M:%S`, minutes/hours truncated accordingly,
calendrical pieces each their own).

Duration overloads (`chrono.hpp`): unit-suffix syntax parsed as an exact
integer-ratio conversion (no decimal round-trip: `500ms` into
`milliseconds` is exactly 500), range-guarded before the cast (float
`duration_cast` from out-of-range is UB — unsigned reps reject negatives
via `lowest() == 0`), then truncated toward zero. Units `ns us ms s m
min h d w`, lowercase ASCII; bare numbers count in the target period;
narrow (`string_view` literal or `char`) and wide (`Char`) spellings.
Durations route through `optional`/`vector` like everything else; a
`Format` on any duration shape is a build error (`from_stream` does not
support durations on this toolchain, so it would be silently dead).

## Errors

`ParseErrc`: `NoArguments`, `EmptyValue`,
`InvalidFormat`, `InvalidChoice` (enum mismatch only), `NoKVSeparator`
and `MissingParamPrefix` (**reserved, currently unused**),
`MissingRequiredParam`, `TrailingArgsNotSupported`, `InvalidParam`,
`InvalidSubcommand` (kept distinct from `InvalidChoice`: bad subcommand
vs. bad value), `HelpRequested` (leading help word under a style that
declares `help_request_spellings()`; see below). `BasicParseError<Char>`
carries `code`, `argv`, `value`, `depth`, and `remainder`. `argv` borrows the
offending argv element (narrow missing-required borrows the spec name).
`depth` counts the subcommand dispatches matched between the parse call and
the failure, relative to that call: 0 means the failure is in the entry
struct or its subcommand token, n means n levels matched. `remainder` is the
`ParseRemainder<Char>` of the innermost failing dispatch, beginning at the
dispatched token: `std::monostate` when no dispatch was attempted,
`std::span<Char const* const>` on the argv path, or
`std::basic_string_view<Char>` on the raw command-line path. Both fields
borrow the caller's input for the same lifetime as `argv`; neither
allocates.
`message(err)` renders a short phrase plus the quoted text when present —
the only error-path API that allocates (cold path, like `help_message`).

A style opts into bare-word help requests by declaring
`help_request_spellings()` (narrow specs, any width): when the first token
of a struct parse classifies `Positional` and matches a spelling via the
style's `names_equal`, the parse yields `HelpRequested` instead of parsing.
Flags, `name=value` pairs, and post-`--` tokens never match; matching is
case-sensitive or folding per the style. Undeclared styles parse exactly as
before, so prefix styles (where `--help` is a flag owned by members) need
nothing. Probe the same test from a pre-scan with
`is_help_spelling<Style>(token)`.

## Compile-time architecture

Per struct (unavoidable): `describe_params` + validators + one `assign_*`
per member + the thin wrapper and hook. Shared: `parse_loop` (4×/TU),
`parse_value` per (type, width) — which dedupes across structs. Measured
marginal: **0.16s per parsed struct** (was 0.27s pre-erasure).

Big-ticket includes are quarantined: `<chrono>`+`<spanstream>` (~0.7s/TU)
live in `chrono.hpp`, included by the facade but not by `parser.hpp`;
`parser.hpp` itself uses no `<algorithm>`/`<ranges>` (raw index loops).

## Runtime characteristics

Zero heap allocation on the success path for non-owning members (owning
members allocate exactly their own storage, by user choice). Errors borrow.
Measured steady state ≈ 125 cycles / ~340 instructions per token at IPC
2.7: roughly a third lexing/classification (see `docs/lexer.md`), a third
match + delivery, a third value parsing and assignment. The per-argument
`func` indirect call is ~2ns of that and well-predicted — replacing it
with a jump table was measured and rejected.

## File map

| file | contains |
|---|---|
| `parser.hpp` top | `ParseErrc`, `BasicParseError`, `message`, `Parsed`, `parse_value` (1-arg), `parse()` ×3, `parse_args()` ×2 |
| `parser.hpp` detail | traits, `BasicParamSpec`, `assign_*`, `select_setter`/`select_names_equal`, `make_spec*`, validators, `SubcommandRemainder` + hook, `parse_loop`, impl wrapper, engine entries, `parse_variant_alt`, bare helpers, remainder capture |
| `chrono.hpp` | concept, 1-arg duration `parse_value` (+ literal convenience), 2-arg `parse_value`, `default_chrono_format`, suffix machinery, `format_of`, `assign_chrono` (+ wrappers), `is_chrono_v` opt-ins (recursive through `optional`/`vector`) |
| `style.hpp` | `BasicLexerConfig`, `NamingStyle`/`CliStyle` (+`names_equal`), `GNUStyle`, `PowerShellStyle` |
| `annotations.hpp` | the 9 user annotations, nothing else |
| `detail/lexer.hpp` | tokenizing engine (see `docs/lexer.md`) |
| `detail/reflection.hpp` | shared consteval queries (names, alternates, subcommand enumeration) |
| `detail/chunk_words_view.hpp` | cli-case word splitting |
| `help.hpp` | runtime `help_message`, `help_global_with_subcommands`, `subcommand_help_for` + translator seam |
