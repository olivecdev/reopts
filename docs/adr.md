# reopts Architecture Decision Records

Status: accepted.
Scope: decisions that shape the public contract, lifetime model, compile-time
validation, build strategy, and documentation ownership.

This file is the single home for design rationale. Public normative contracts
live in the headers, `docs/parser.md` and `docs/lexer.md` describe the
machinery, and code comments keep only local implementation notes.

## ADR-001 Zero allocation, borrow model, and cold-path exceptions

Status: accepted.

Context: `reopts` is a header-only parser over `argv` or a raw command line.
The input outlives the parse call, so most parsed values can borrow it. The
library must stay viable for latency-sensitive command-line tools and must not
materialize an argv vector for the Windows-style command-line path.

Decision:

- The success path performs no heap allocation for non-owning members.
- Parsed values borrow from `argv` or the caller's command-line buffer.
  Owning member types allocate only their own storage, by user choice.
- Errors borrow the offending input text (and, on the narrow missing-required
  path, immortal spec text); `BasicParseError` never owns a string.
- Dequoted command-line tokens use a per-iterator fixed stack buffer. Plain
  tokens continue to borrow the command line.
- `help_message` and `message` allocate on their cold error/help paths. They
  are the documented exceptions to the zero-allocation rule.
- Fixed-size stack buffers and hard caps are preferred over fallback
  allocation. Overflow is loud, never silent truncation.

Consequences:

- The public API exposes lifetimes: callers must keep the input alive while
  using borrowed results.
- The command-line path cannot support borrowed-view schema members without
  either caller-owned storage or a new lifetime contract.
- Owning `std::string` members, custom allocators, and filesystem paths remain
  available because they own their data.

Revisit if a future standard library or platform API provides allocation-free
help formatting, or if the raw command-line path gains a stable caller-owned
scratch-buffer contract.

## ADR-002 ASCII-only CLI names and wide matching by widening

Status: accepted.

Context: CLI names derive from C++ identifiers. Identifiers can contain
non-ASCII source characters, but option matching must work for both `char` and
`wchar_t` without transcoding tables or per-width immortal storage.

Decision:

- CLI names, negated names, aliases, and short option characters are ASCII by
  construction. Non-ASCII schema spellings are rejected at compile time.
- Wide tokens match narrow immortal names by widening ASCII characters.
  No Unicode normalization or transcoding is involved.
- Values may contain non-ASCII text; the lexer never inspects value content.
- Help is rendered as narrow text for every struct, including wide CLIs.
  Encoding of help output is the application's decision.
- Short option characters must survive the lexer round trip as letters;
  digit shorts are rejected because a standalone digit token lexes as a
  positional number.

Consequences:

- The matching path stays allocation-free and width-generic.
- Non-ASCII option names are unsupported by design, even on platforms whose
  command line is Unicode.
- Wide values that need arithmetic or enum comparison are ASCII-transcoded on
  a stack buffer; non-ASCII values are rejected where the target parser cannot
  represent them.

Revisit if localised option names or Unicode normalization become a product
requirement.

## ADR-003 Styles are lexer configuration, not lexer types

Status: accepted.

Context: GNU, PowerShell, and bare-key-value command lines differ in syntax
alphabet (prefixes, separators, clustering, naming), not in token structure.

Decision:

- `BasicLexerConfig` carries syntax alphabet only: long/short prefixes, value
  separator, trailing delimiter, and derived predicates.
- Naming policy lives in the style (`CliStyle`, `GNU`, `PowerShell`) and is
  exposed to the parser as a consteval-selected comparator.
- The type-erased parse loop receives that comparator as a function pointer.
  Shorts stay exact; names, aliases, and negated spellings use the style
  comparator.
- Alternates are long spellings and require a long prefix. Shorts require a
  short-capable style with clustering where needed.
- Style-specific spelling collisions are detected with the same comparator at
  compile time.

Consequences:

- Adding a style normally adds configuration and naming rules, not a new lexer
  template instantiation.
- A style cannot change token shape without changing the shared lexer contract.

Revisit if a style needs a structurally different tokenization model.

## ADR-004 Trailing remainder ownership: `--` span and subcommand slots

Status: accepted.

Context: Two schema shapes own the unconsumed trailing command line: a
`std::span<Char const* const>` member after `--`, and a subcommand variant.
Only one such owner can exist in a struct.

Decision:

- A trailing span must be exactly `std::span<Char const* const>` (dynamic
  extent, matching width) and must be the last schema member.
- On the argv path the span captures the contiguous `--` remainder as one
  borrowed subspan. Without `--` it stays empty.
- On the raw command-line path there is no argv to borrow from: a span member
  stays empty and any `--` remainder is `TrailingArgsNotSupported`.
- A subcommand slot is a `std::variant` member, optionally wrapped in
  `std::optional` (making the subcommand optional). It must be last, with no
  span member and no top-level positionals alongside it: the first positional
  token is the subcommand name.
- A bare top-level `std::variant` (optionally `std::optional`) uses the same
  dispatch without a wrapper struct or globals.
- Subcommand dispatch consumes the remainder and recursively parses it through
  the same engine entry points. The outer loop ends at dispatch.
- Positionals follow strict declaration order. A positional vector consumes
  every positional from its order onward, so nothing fillable may follow it.

Consequences:

- The span and subcommand shapes are mutually exclusive trailing owners.
- Schema validation can reject ambiguous ownership at compile time.

Revisit if multiple trailing captures or nested trailing owners become a
requirement.

## ADR-005 Compile-time schema validation and error borrowing

Status: accepted.

Context: Reflection lets the library inspect a schema before parsing. Broken
schemas should fail the build with a message that names the offending member,
not fail later inside routing or assignment code.

Decision:

- Schema validation runs consteval over the specs table before parsing.
  Failures are `static_assert`s with P2741 user-generated messages naming the
  member or spelling.
- Validation covers: identifiers for anonymous members, accessible direct
  non-static data members, ASCII spellings, non-empty non-positional names,
  annotation payload validity, duplicate spellings under the style comparator,
  short-character viability, span shape/order, subcommand slot coherence, and
  positional/repeating order.
- Duplicate detection includes synthesized negated spellings and subcommand
  aliases; case-only collisions fail under folding styles too.
- Hidden private/protected members fail instead of disappearing from the
  schema. Base-class members, static data members, and member functions are
  ignored.
- The schema struct must be default-constructible; parsed members must be
  assignable; each variant alternative must also be default-constructible.
- Annotation payloads reject embedded NULs. Spellings reject control
  characters and style separators so a schema cannot smuggle truncated text
  or terminal escapes past review.
- Negative schema tests use one inverted `try_compile` mechanism, so a TU
  that unexpectedly compiles fails configuration.
- Runtime errors use `ParseErrc` plus a borrowed `BasicParseError` view.
  Missing-required borrows the spec name on narrow paths; wide paths use an
  empty view because there is no argv text to borrow. `message()` renders on
  the cold path and may allocate.

Consequences:

- Authoring mistakes surface early and point at schema elements.
- The binary carries validation machinery only as consteval work; runtime
  parsing does not revalidate.
- Validation cannot repair a schema; any schema the library cannot prove safe
  at compile time is rejected rather than accepted with a runtime fallback.

Revisit if reflection capabilities or diagnostic facilities change enough to
make a different validation strategy cheaper or clearer.

## ADR-006 Chrono contract: suffixes, formats, exact paths, limits

Status: accepted.

Context: Chrono support is split into its own header to keep `<chrono>` and
`<spanstream>` out of the default include path. Durations and calendar/time
point types have different grammar and failure modes.

Decision:

- Durations parse unit-suffix syntax (`500ms`, `2s`, `1min`) as exact integer
  ratios. The result is truncated toward zero and range-checked before any
  cast. Unsigned representations reject negative inputs.
- Bare duration numbers count in the target period. Units are lowercase ASCII:
  `ns us ms s m min h d w`. Durations take no `Format`.
- At most 19 fractional digits are significant; extra digits are consumed and
  dropped, consistent with truncation toward zero.
- Time points and calendrical types use `from_stream` with an explicit
  `Format` when present, otherwise a per-type default format. Full consumption
  is enforced; trailing junk is `InvalidFormat`.
- The classic locale is used so weekday/month names and whitespace are
  locale-independent.
- Wide chrono parsing ASCII-transcodes value and format onto stack buffers.
- `optional` and `vector` wrappers route like their plain types. Unsupported
  clock types and unsupported nested wrappers fail loudly with a message naming
  the member and the supported set.
- Chrono is quarantined in `<reopts/chrono.hpp>`; including it opts chrono
  members in.

Consequences:

- Duration conversion avoids floating-point rounding on the exact integer
  path. Floating `Rep` keeps the approximate `long double` path.
- Users pay the chrono header cost only when they include it.

Revisit if `from_stream` gains duration support on the supported toolchain or
if chrono parsing gains a different default format.

## ADR-007 Raw command line dequoting, fixed caps, iterator/token lifetime

Status: accepted.

Context: Windows-style raw command lines have no argv array. The library splits
and dequotes lazily, and the parser's spaced-value lookahead copies/advances
iterators. Borrowed token views must not escape a buffer that the next token
reuses.

Decision:

- `BasicWinArgvView` applies `CommandLineToArgvW`-equivalent quoting rules in
  one pass: backslash runs before quotes, quote toggling, literal `""`,
  mid-token merge, and unterminated quotes treated as closed.
- Plain tokens borrow the raw command line. Quoted/backslash tokens use a
  per-iterator fixed 1024-character stack buffer. Overlong quoted tokens are
  explicit `InvalidFormat` errors, never truncation.
- Splitting and classification stay fused; no argv vector is materialized.
- The raw-cmdline `prog` is the verbatim first raw token, not a dequoted value.
  The splitter still dequotes during tokenization, so the first-token overflow
  rejection remains. Plain tokens are unbounded cmdline views; only quoted or
  backslash-processed tokens touch the fixed buffer.
- Command-line errors borrow raw caller slices. An error-only mapping helper
  recovers the raw option name, value, or cluster character so messages keep
  their logical subject. Raw views are captured before lookahead can advance
  the iterator.
- A quoted subcommand token that must survive lookahead keeps its splitter
  iterator/buffer alive. The guard applies only when the token aliases the
  dequote buffer.
- Raw-cmdline schemas reject `std::basic_string_view<Char>` and its
  `optional`/`vector` wrappers at compile time. `std::span<Char const* const>`
  keeps its existing empty/remainder contract. Custom value parsers that
  retain borrowed storage remain a documented contract gap.
- Fixed caps stay fixed in this migration: 1024-character command-line token
  buffer, 64/128 narrow-copy and chrono buffers, and the 19-digit duration
  fraction limit.

Consequences:

- The raw command-line path stays zero-vector and mostly zero-copy, at the cost
  of fixed token caps and a narrower schema shape.
- The argv overload retains full zero-copy borrowed-view support.

Revisit if the command-line path gains a caller-owned scratch buffer, if the
dequote cap becomes a practical limit, or if custom parsers need enforced
borrowed-storage lifetimes.

## ADR-008 Type-erased parse loop and compile-time strategy

Status: accepted.

Context: A fully templated parser would instantiate the token loop per
`(Struct, Style, Char, Lexer)`, increasing compile time and code size. The
hot loop still needs per-struct data and a small amount of style/subcommand
behavior.

Decision:

- `parse_loop` is templated only on character width and lexer kind: four
  instantiations per translation unit, shared by all structs.
- Per-struct data travels through four type-free channels: a `std::span` of
  consteval specs, a `void*` aggregate, a `std::span<bool>` seen set, and a
  subcommand hook. The style comparator is another function pointer.
- Per-member assignment stays in `spec.func`, instantiated per member. The
  `void*` to `Struct*` static cast is a zero-instruction adjustment; inlining
  is bounded by the indirect call itself.
- The per-struct wrapper is thin: build specs, validate, create result/seen,
  run the shared loop, and assign trailing captures after parsing.
- The loop uses raw index scans rather than ranges/algorithm machinery.
- Span/subcommand factory arms use tag dispatch rather than `if constexpr`
  because of a GCC reflection discard-arm quirk: the discarded arm can be
  instantiated for the first span member and hit a `parse_value` assert.
- A two-translation-unit test links the same schema twice, so reflection
  NTTPs, spec tables, and inline chrono specializations must merge cleanly.

Consequences:

- Compile time and code size are dominated by per-member setters, not by the
  loop.
- Erasure adds one predictable null check per positional token and one indirect
  subcommand call per parse. Measurements showed no counter regression and a
  net win after lexer fast paths.
- The ODR test also verifies that `-freflection` reaches consumers through the
  CMake interface target, not by manual flags.

Revisit if compiler reflection support removes the discard-arm quirk or if
whole-program optimization makes per-struct loops cheaper.

## ADR-009 Fuzzing split by compiler

Status: accepted.

Context: On the supported toolchain split, Clang has libFuzzer but no P2996
reflection, while GCC has reflection but no libFuzzer driver.

Decision:

- Lexer/style/chunk-word harnesses build under Clang with libFuzzer.
- The reflective parser engine builds under GCC with AFL++.
- Input shapes and caps are hardcoded constants so upstream fuzzing stays
  deterministic and fast; corpus seeds are committed, generated artifacts are
  ignored.
- Harnesses assert structural invariants and trap on violations, so logic
  divergence is a finding even without a sanitizer abort.
- Engine parsing is checked for determinism across repeated parses; lookahead
  must not leak state.

Consequences:

- Both compiler tiers are required for full coverage.
- Raising caps for long runs is a source edit, not a runtime flag.

Revisit if Clang ships P2996 reflection, GCC ships a libFuzzer-compatible
driver, or the supported compiler matrix changes.

## ADR-010 Public contract placement and documentation ownership

Status: accepted.

Context: The public contract was split between header comments, a temporary
API reference, and developer docs. Duplicated prose drifts; comments should
carry local rationale, while normative contracts need one home.

Decision:

- Public contracts live in `///` comments on public headers.
- A temporary API reference was used only during migration and was deleted in
  Phase 6 after every normative contract and still-useful example had a header
  home.
- ADR-level decisions live in this file; code comments keep only local
  implementation rationale.
- Compiler/language constraints stay in code with one consistent marker; they
  are not ADRs.
- Developer machinery docs stay in `docs/parser.md`, `docs/lexer.md`,
  `docs/fuzzing.md`, and `docs/packaging.md`; user-facing behavior belongs with
  the headers.
- Help text, error rendering, and parse entry points document their allocation
  and lifetime contracts at the declaration.
- The help translator boundary is narrow by contract: it sees only human
  sentences (blurbs, descriptions, section headers, markers), never option
  names, placeholders, or `prog`. Applications inject gettext or another
  localisation layer; the library never includes one.

Consequences:

- Contract changes require header edits and review, not a separate API
  document.
- Documentation examples that still matter must move before the temporary
  API reference is deleted.

Revisit if a generated reference or external documentation site becomes a
product requirement.

## Phase 3 resolution

The Phase 2 queue is resolved. ADR-level rationale lives here; code comments
retain only local invariants, mechanics, and compiler workarounds. The
developer guides link back here for the reasoning behind the machinery.

Related documents: [parser engine](parser.md), [lexer](lexer.md),
[fuzzing](fuzzing.md), [packaging](packaging.md).

## Comment cleanup completion

Status: accepted 2026-11-20.

Context: Phases 1–9 of the comment cleanup and contract migration are done.
The tree builds warning-free, the full suite passes under sanitizers, and
the new comment policy is machine-checked.

Decision:

- The policy in `AGENTS.md` ("Comments") is normative; `tools/check-comments.sh`
  enforces it and runs as a CI job.
- `tests/` and `fuzz/` carry no `//` comments; fuzz invariants live in
  `docs/fuzzing.md`.
- Six `// constraints:` sites remain, each naming the toolchain and a
  `Remove when ...` condition.

Consequences:

- New comments must pass the check; narration belongs in names, not comments.
- No deferred limitations: the final sweep found no TODO/FIXME markers,
  no history narratives, and no live references to the deleted API page.
