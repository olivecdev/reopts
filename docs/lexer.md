# reopts lexer — developer docs

How tokenizing works, for maintainers. The lexer is deliberately
type-ignorant: it classifies syntax (prefixes, separators, clusters) and
never knows what a token means. All type decisions live in the parser
(`docs/parser.md`); design rationale lives in [`adr.md`](adr.md).

File: `include/reopts/detail/lexer.hpp` (internal — users never name these;
`parse()` fixes the lexer, styles customize through config values).

## Tokens

`BasicToken<Char>` (`lexer.hpp:70`) — a view triple plus a kind:

| kind | meaning | `name` | `value` |
|---|---|---|---|
| `NamedParam` | `--name` or `--name=v` | `name` | attached value or empty |
| `ShortNamedParam` | `-n` or `-n=v` | 1 char | attached value or empty |
| `LikelyClusteredShortParam` | `-abc` or `-abc=v` | rest after `-` | attached value or empty |
| `Positional` | anything else | — | the whole token |
| `Error` | e.g. lone `--`, `-=x` | offending text | — |

All views borrow the input (`argv` strings or the cmdline buffer).
`has_value` records whether a separator was present — the parser
distinguishes `--flag` from `--flag=` by it.

## The three front ends

| class | input | notes |
|---|---|---|
| `BasicLexer<Char>` (`lexer.hpp:233`) | `span<Char const* const>` argv | one token per element, zero-copy |
| `BasicCmdlineLexer<Char>` | raw `string_view` cmdline | splits (Windows quoting rules) and lexes in one pass |
| `BasicWinArgvView<Char>` (`lexer.hpp`) | raw `string_view` cmdline | argv-shaped **view** over the cmdline (no vector) with `CommandLineToArgvW`-equivalent dequoting (`2n`/`2n+1` backslashes, quote toggling, `""` as literal quote, mid-token merge, unterminated treated as closed); plain tokens borrow the cmdline, quoted ones use a per-token 1024-char stack buffer (`overflow()` on excess) |

Both lexers expose the same iterator protocol the parser relies on:
`begin()/end()`, `operator*`/`->` (a `const BasicToken&`), prefix `++`
(classify exactly one token), plus `remaining_args()` (argv span past the
current token — subcommand dispatch re-lexes it) and `remaining()`
(cmdline view past the current token), and `in_trailing()` (past a
swallowed `--` delimiter). Iterators are a few words and freely copied —
the parser's spaced-value lookahead depends on advance-and-restore.

## Classification: `classify_token`

Pure function of one argv element + config (`lexer.hpp:201`):

1. Empty → positional (defensive; argv elements are never empty in practice).
2. `allow_bare_key_values()` style (no prefixes, separator set) → `lex_bare`:
   `name<sep>value` pairs, else positional.
3. `is_number_str(arg)` → positional. Strict: the whole token must parse
   (`-42abc` is not a number), so `-42` never becomes a cluster. ASCII-only
   scan, fails fast on the first char.
4. `long_hit` / `short_hit` prefix tests → `lex_long` / `lex_short`, else
   positional. Long wins ties; a short-only style without short names
   configured yields `Error`.
5. `lex_long`: strip prefix; empty remainder → `Error` (lone `--`);
   `=`-split via `lex_attached` (empty names → `Error`: `-=x`).
   `lex_short`: strip one char; empty → positional (lone `-`); 1 char →
   short; longer → cluster unless `=`-attached (then 1-char names stay
   short, longer become clusters — `=` binds to the whole rest).

## Config: `BasicLexerConfig<Char>`

Syntax alphabet only, no naming (`style.hpp:31`): `long_prefix`,
`short_prefix` (`Char{}`, not empty-view, disables shorts — a single char
by design), `param_value_separator` (`Char{}` never matches, so `=` stays
literal), `trailing_delimiter` (empty disables trailing mode). Derived
predicates: `allow_short_clustering()` (needs distinct single-char long
prefix — otherwise clusters would be ambiguous), `allow_trailing_args()`,
`allow_short_names()`, `allow_bare_key_values()` (both prefixes off plus
a separator: the taskwarrior shape). When both prefixes are off and no
separator is set, everything is positional.

## Wide handling

The lexer is `Char`-generic; CLI names are ASCII by construction, so wide
tokens match via ASCII widening with no transcoding tables and no wide
immortal storage. `is_number_str` and the classifiers compare against
widened literals (`static_cast<Char>('=')`); only *values* may carry
non-ASCII, and values are never inspected here.

## Short-string fast paths

`starts_with_at` / `find_char` (`lexer.hpp:102-125`): manual loops
replacing `string_view::starts_with(view)` and `find(char)` at the four
call sites (`classify_token`, `lex_bare/long/short`). Rationale, measured
with `perf`: the generic calls lower to libc `memcmp`/`memchr`, whose AVX2
setup + `vzeroupper` penalties dominate on the 1–6 char config values and
flags — ~15% of parse cycles. The manual loops are faster, stay
`constexpr`, and are correct for arbitrary lengths (prefixes are
runtime values; custom styles may use longer ones). `strlen` stays: argv
gives no lengths, one scan per token is inherent and minimal.

## Zero-copy rules

- Never allocate: views into `argv` / the cmdline buffer only, except
  dequoted cmdline tokens, which use a per-iterator 1024-char stack buffer
  (plain tokens without quotes or backslashes still borrow the cmdline;
  overlong quoted tokens are explicit `InvalidFormat` errors, never
  truncation). The one documented heap exception is help rendering
  (`help.hpp`), not lexing.
- Never re-lex on the happy path: `advance()` classifies each element
  once. The parser's lookahead advances and restores rather than peeking
  (a former double-lex was measured at ~5ns/token and removed).
- Subcommand dispatch borrows, never copies: `remaining_args()` /
  `remaining()` re-slice the unconsumed input for the recursive parse.
- `BasicWinArgvView` splits lazily: quoting rules in one pass, no
  materialized vector (Windows has no argv to borrow).

## Runtime profile (for context)

Steady state ≈ 125 cycles/token at IPC 2.7, 0.6% branch misses. Roughly:
a third lexing/classification (one `strlen` + prefix/separator scans per
token), a third match + delivery, a third value parsing and assignment.
The single biggest lexer lever remaining would be fusing classification
with the parser's kind dispatch (inlining `advance()`); the saving is
single-digit percent on a cold-path microsecond parse — not pursued.
