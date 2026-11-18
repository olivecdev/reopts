# reopts vs lyra probe

Headline, best-of-3 on one machine (`g++ 16.2.0 -O2 -std=c++26` both sides,
lyra 1.9.0): equivalent CLI translation units compile in **2721 ms vs
4610 ms** (1.7x) into **36 KB vs 302 KB** objects (8.4x), and parse in
**567 ns vs 3763 ns** (6.6x, slope-isolated). The rest of this file is how
those numbers were produced, why they come out that way, and what they do
and don't prove.

## The probe

External on purpose: it downloads a third-party library and pins
methodology, so it lives outside the repo (`cli-probe/`: `reopts_app.cpp`,
`lyra_app.cpp`, `run.sh`, `count_alloc.c`, `README.md`). Re-run with
`./run.sh`; everything below is what that script does.

Both apps parse the same CLI shape with owning types on both sides, so the
allocation profiles match:

| option | reopts | lyra |
|---|---|---|
| `--input-path` (required string) | `std::string` member | `opt(input_path, "path")`, `.required()` |
| `--count` (required int) | `int` member | `opt(count, "n")`, `.required()` |
| `--verbose` (flag) | `bool` member | `opt(verbose)` |
| `--mode` (string) | `std::string` member | `opt(mode, "mode")` |
| `--include` (repeatable) | `vector<string>` member | `opt(include, "dir")` |
| `src`, `dst` (required positionals) | `[[=Pos]]` members | `arg(...)`, `.required()` |

Benchmark argv: `--input-path=data.csv --count=42 --verbose --mode=fast
--include=a --include=b src.txt dst.txt`.

Each app loops `N` parses over the same `argv` (lyra builds its `cli`
object once outside the loop — natural usage; reopts has no persistent
parser object, `parse<Args>` is the API) and folds every parsed value into
a printed checksum. The checksum does double duty: it keeps the optimizer
from hollowing out the loop, and it is the **equivalence gate** — both
binaries must print the same value (`8430147253727855360` here), or the
comparison is void.

## Measurements

### Compile time and object size (best-of-3 full TU compile)

| TU | flags | best | object |
|---|---|---|---|
| `reopts_app.cpp` | `-O2 -std=c++26 -freflection` | 2721 ms | 35,848 B |
| `lyra_app.cpp` | `-O2 -std=c++26` | 4610 ms | 302,016 B |
| `lyra_app.cpp` | `-O2 -std=c++26 -freflection` | 4702 ms | 302,016 B |

The third row isolates the flag: `-freflection` costs ~90 ms on the lyra
TU (noise). The 1.7x gap is the libraries, not the flag.

Where the time goes (`-ftime-report`, one run each — totals wobble ±5%
run to run, the shape doesn't):

| GCC phase | reopts (TOTAL 2.94 s) | lyra (TOTAL 5.10 s) |
|---|---|---|
| frontend parsing | 1.48 s (50%) | 1.26 s (25%) |
| template instantiation | 0.87 s (29%) | 0.80 s (16%) |
| language deferred | 0.77 s (26%) | 0.73 s (14%) |
| overload resolution | 0.64 s (22%) | 0.54 s (11%) |
| optimizer + codegen | 0.68 s (23%) | **3.11 s (61%)** |
| callgraph function expansion | 0.52 s (18%) | **2.51 s (49%)** |

Template instantiation is a wash (~0.8 s each). The gap is backend:
lyra's per-option combinator chains monomorphize into a large function
surface the optimizer must expand (hence the 8.4x object size); reopts
computes its specs table constevally in the frontend, then parses through
one shared, already-compiled token loop, so each new struct adds almost no
codegen.

### Runtime (best-of-3; slope isolates the per-parse cost)

| N | reopts | lyra |
|---|---|---|
| 200,000 | 119 ms (598 ns/parse) | 748 ms (3740 ns/parse) |
| 800,000 | 463 ms | 2998 ms |
| **slope (per parse)** | **567 ns** | **3763 ns (6.6x)** |

The slope — `(t(800k) − t(200k)) / 600k` — subtracts fixed startup and
first-call warmup, leaving the steady-state cost of one parse. (The
loop/checksum work is identical on both sides, which *compresses* ratios
toward 1; the parse-only gap is, if anything, larger than 6.6x.)

### Allocator traffic (`LD_PRELOAD` malloc/calloc/realloc counter, N=200k)

| app | allocator calls | per parse |
|---|---|---|
| reopts | 400,002 | **2** |
| lyra | 10,800,052 | **54** |

The 2 on the reopts side are the app's own `vector<string>` growing 0→1→2
for the two `--include` values — the library allocates nothing: argv is
borrowed in place, tokens are `string_view`s into it, the `int` goes
through `from_chars`, strings move once into members. Lyra's 54 come from
its pipeline, confirmed in its headers: `args(argc, argv)`
range-constructs an owned `vector<string>` copy of argv (`args.hpp:31`),
token names materialize as `std::string` via `to_string`/`operator+`
(`detail/tokens.hpp`), and non-string conversion flows through
`std::stringstream`-based `from_string` (`detail/from_string.hpp`).

## What this proves — and doesn't

Proves, within the stated setup: for equivalent CLI behavior, reopts
compiles faster and smaller, and parses with zero library allocations at
roughly a sixth of the per-parse cost. The mechanisms (backend code
volume; borrow-vs-copy pipeline) were read off `-ftime-report`, object
sizes, the allocator shim, and lyra's headers — not inferred from the
stopwatch alone.

Doesn't prove: superiority in general. Lyra ships composable runtime
parsers, choices validation, and help generation — machinery you pay for
even when unused. Its honest advantages are portability (C++11, any
compiler, no P2996) and ecosystem maturity. And the runtime gap is mostly
academic: both parse in single-digit microseconds — no human notices. The
compile-time gap is the one that compounds, ~2 s per CLI translation unit
on every rebuild. Borrow-mode (`string_view` members, zero allocations
even for the vector case) is reopts' home game and was deliberately *not*
measured — owning-vs-owning was chosen for fairness, so treat 6.6x as a
lower bound for borrow-style CLIs.

Re-run before quoting: single machine, best-of-3 wall clock. Ratios this
large won't flip, but absolutes will move.
