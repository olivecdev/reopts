# Fuzzing reopts

Two fuzzer families, split by a hard compiler line: Clang has libFuzzer
but no P2996 reflection; GCC has reflection but no libFuzzer driver.
Everything above the lexer (`parse_value`, the engine, chrono, help)
needs reflection, so it cannot compile under Clang at all
(`#include <meta>` fails) — and everything below it is plain C++ that
fuzzes fine under Clang+libFuzzer today.

| tier | driver | compiler | harnesses | preset |
|---|---|---|---|---|
| lexer | libFuzzer | Clang | `fuzz_chunk_words`, `fuzz_lexer`, `fuzz_cmdline`, `fuzz_style` | `fuzz` |
| engine | AFL++ | GCC + `-freflection` | `fuzz_parse` | `fuzz-afl` |

## libFuzzer tiers (Clang)

`cmake --preset fuzz` (requires `clang++` on `PATH`; the nix devshell
provides it). Each harness asserts structural invariants and traps on
violation (`fail()` → `__builtin_trap`), so sanitizer aborts *and*
logic divergences are findings.

| harness | covers | key invariants |
|---|---|---|
| `fuzz_chunk_words` | `BasicChunkWordsView` (char + wide) | termination, non-empty words, source aliasing, multipass equality, narrow/wide word-count agreement (ASCII) |
| `fuzz_lexer` | `BasicLexer` argv spans, 5 alphabets (GNU, PowerShell `-`+`:`, long-only, bare `k:v`, no-separator) | crash-freedom, token⊆argv, token count ≤ argv count, `has_value` ⇒ separator present, deterministic re-lex, narrow/wide Kind parity per alphabet |
| `fuzz_cmdline` | splitter + `BasicCmdlineLexer`, 4 alphabets | split stays in-bounds + terminates, span-vs-cmdline token equivalence, narrow/wide parity |
| `fuzz_style` | `CliStyle` surface (naming, `names_equal`, bundled configs) | exact⇒fold implication, fold reflexivity, narrow/wide naming agreement, determinism + length bounds, bundled alphabets sane |

What each harness asserts beyond crash-freedom (the `fail("...")` messages):

- `fuzz_chunk_words`: no empty word, every word aliases the source range, iteration terminates, two begins stay equal through lockstep increments, post-increment stays coherent, ASCII-widened input yields the same word count.
- `fuzz_lexer`: every non-empty name/value aliases some argv element, `has_value` implies the separator occurs in argv, token count ≤ argv count, re-lex yields the same Kind sequence, ASCII-widened storage yields identical Kind sequences per alphabet.
- `fuzz_cmdline`: 9 fixed `CommandLineToArgvW` vectors must reproduce exactly on every input; split parts stay within the cmdline and iteration terminates; span-Lexer-over-split and CmdlineLexer token streams agree per alphabet (inputs with an overlong quoted token skip this check: the cmdline lexer reports an explicit overflow error there); ASCII-widened input yields the same Kind sequence per alphabet.
- `fuzz_style`: every exact match is a fold match, matching is reflexive, naming is deterministic with length bounds (GNU ≤ 2×, PowerShell ≤ 1×), narrow/wide naming agrees; plus once-only spot checks of the fold/exact distinction and the bundled alphabets.
- `fuzz_parse`: every input parses identically twice across all four type/style combos plus the cmdline form (success compares value + `prog`, errors compare code + `argv`); every outcome renders `message()`/`help_message()` for coverage.

Bounds are hardcoded smoke caps: ≤64 args / 512 B each (lexer),
4 KiB cmdline, 512 B chunk id, 1 KiB style input.

Run the corpus, then fuzz briefly:

```sh
cmake --preset fuzz && cmake --build --preset fuzz
./build-fuzz/fuzz/fuzz_lexer fuzz/corpus/lexer -max_total_time=60
./build-fuzz/fuzz/fuzz_cmdline fuzz/corpus/cmdline -max_total_time=60
./build-fuzz/fuzz/fuzz_chunk_words fuzz/corpus/chunk -max_total_time=30
./build-fuzz/fuzz/fuzz_style fuzz/corpus/style -max_total_time=30
```

## AFL++ engine tier (GCC)

`cmake --preset fuzz-afl` (requires `afl-g++-fast` on `PATH`; the nix
devshell provides a gcc16-built AFL++ — see `docs/nix.md`). The harness
`fuzz/fuzz_parse.cpp` shapes stdin into argv (NUL-split, ≤64 args,
512 B each, `prog` prepended) and parses the same bytes four ways —
GNU argv, PowerShell argv, GNU and PowerShell subcommand variants —
plus a raw-cmdline parse truncated at the first NUL. Every outcome
renders `message()`/`help_message()` too, so error paths and help get
coverage for free.

Invariants: sanitizer-clean execution, plus **determinism** — every
input parses identically twice (success/value/prog or code/argv).
The lookahead restores iterators, so any divergence would mean engine
state leaking between parses. Structs define `operator==` for the
value comparison.

```sh
cmake --preset fuzz-afl && cmake --build --preset fuzz-afl
ASAN_OPTIONS=abort_on_error=1:detect_leaks=0:symbolize=0 \
AFL_SKIP_CPUFREQ=1 AFL_I_DONT_CARE_ABOUT_MISSING_CRASHES=1 \
afl-fuzz -i fuzz/corpus/engine -o out -m none -t 2000+ -- ./build-fuzz-afl/fuzz/fuzz_parse
```

The harness has a dual entry: `main()` under AFL++ and plain compilers
(stdin-driven, forkserver-friendly, no AFL API coupled in);
`LLVMFuzzerTestOneInput` otherwise — currently unreachable, but ready
if Clang ever ships P2996. Seeds live in `fuzz/corpus/engine/seed{1,2,3}` (GNU happy path,
PowerShell happy path, subcommand dispatch + leftovers).

## Corpus policy

Committed: `fuzz/corpus/*/seed*` only. Everything the fuzzer writes
back (hash-named units, `lock` files, `crash-*`, `oom-*`, `timeout-*`,
`leak-*`, logs) is git-ignored — minimize a finding (`afl-tmin` /
libFuzzer merge), then promote the reduced unit as a `seed*` file.

## Scaling up

The smoke run above is the default. For longer runs, raise
`-max_total_time` (libFuzzer) / `-V` seconds (AFL++) and, for the
nightly/gigantic shapes, raise the harness caps (arg count, per-arg
bytes, cmdline/span sizes) — they are constants at the top of each
`LLVMFuzzerTestOneInput`/`run_bytes`, deliberately not flags. Worth
covering on a schedule: 100k-argument spans (remainder borrow),
128 KiB single args (stack transcode bounds), `--`-heavy inputs.

## Adding coverage

1. New parser/value feature → extend `fuzz_parse.cpp`'s structs (both
   styles where the feature applies) + seeds hitting the happy path.
2. New lexer/style rule → extend the Clang harness + its seed.
3. Keep inputs bounded and fast (fuzz exec budget is per-millisecond).
4. Run the corpus + a 60 s smoke before committing seeds.

## Triage

Reproduce with the crashing input on stdin (AFL) or as argv
(libFuzzer), minimize (`afl-tmin -i crash -o small -- ./target` or
libFuzzer `-merge`), fix, add the minimized unit as a regression test
*and* a seed. Current open directions: wide engine paths (covered by
unit tests + lexer parity today, not by the engine harness), the
`from_stream` wrapper internals (thin over libstdc++), and the nightly
shapes above.
