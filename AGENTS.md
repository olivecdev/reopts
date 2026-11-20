# AGENTS.md

`reopts` is a flexible command line parser built on top of C++26 static reflection, that allows
users to deserialize command line arguments into a user-defined struct.

## Principles

- Zero heap allocations in the library's hot path. All allocations come from the user-defined struct.
- Low runtime overhead: compile-time reflection does the heavy lifting, so runtime stays a thin loop.
- Sensible compile-time design to avoid excessive template instantiations and long compile times.
- Flexible and extensible: users define their own CLI styles and parsers for custom types, with sane
  defaults and power-user escape hatches.
- Safe and robust, with compile-time validation to prevent common mistakes and ambiguities.
- Clear and honest about its limitations by design.
- Simple design, no hidden magic, no hidden control flows. The only magic allowed is the C++ static reflection.
- Portable: the only portability constraint is the support for C++26 static reflection.
- Clean and simple CMake project model for easy consumption.

## Coding style

Rely on `clang-format` and `clang-tidy` to enforce a consistent coding style.
`clang-format` (LLVM 22, matching the flake) is enforced by the CI `lint`
job; run it locally before pushing. `clang-tidy` cannot parse P2996, so it
covers the reflection-free subset only: `sh tools/run-clang-tidy.sh` (clean
before pushing; reflection TUs rely on GCC `-Werror` instead).

Keep CMake declarative: plain commands and simple `if()`s, no generator-expression
soup, no metaprogramming. A small stamping helper is fine only where it removes real
duplication (the `try_compile` neg-test harness, the shared dev-warnings target in
`cmake/`); consumer-facing behavior (targets, options, install exports) must read
top to bottom.

## Build and test

```sh
cmake --workflow --preset ci
```

Per-step equivalent (and the other tiers):

```sh
cmake --preset ci
cmake --build --preset ci -j2
ctest --preset ci --output-on-failure
```

Sanitizers (also a CI job): `cmake --workflow --preset san`.

Fuzz tiers: `cmake --preset fuzz` (Clang libFuzzer: lexer, chunk-words, cmdline, style) and `cmake
--preset fuzz-afl` (AFL++ engine harness, needs `afl-g++-fast`). Fuzz design and per-harness
invariants live in `docs/fuzzing.md`.

Comment policy: run `sh tools/check-comments.sh` from anywhere (also enforced by the CI `lint` job).
It must pass before pushing. To allow new prose: `sh tools/check-comments.sh --emit-missing`,
append the printed lines to `tools/comments-allow.txt` (keep it `LC_ALL=C sort -u` sorted), re-run.

## Comments

Default: do not add comments. What exists is allowlisted: every comment
must match one of the allowed kinds below, enforced by
`tools/check-comments.sh` (also a CI job). It must pass before pushing.

Allowed exceptions only:

1. SPDX/license and branding headers.
2. Tool directives: `#pragma once`, `NOLINT*`, `clang-format off/on` - sparingly.
3. Public API contract comments (`///`) in `include/`, concise, only for behavior users must know.
   Full context lives at the declaration, not in a parallel API page.
4. `// constraints:` markers: state compiler/library/version and the removal condition (`Remove when
   ...` on one line). No comment may touch a constraints block.
5. `/*identifier*/` unnamed-parameter tags and `// namespace X` closers.
6. Short `//` implementation notes, for non-obvious code — each one listed verbatim in
   `tools/comments-allow.txt`. Never narration, never history.
7. Fuzz invariant notes only if `docs/fuzzing.md` is insufficient; prefer docs.

Forbidden:

- Issue/session/PR IDs.
- "old", "former", "used to", "as before", "historical" narratives.
- Comments that restate facts clearly readable in the adjacent code.
- Test assertion narration; rename the test instead.
- Description of a code block smelling like a latent helper function that needs a name.
- Performance anecdotes without `docs/bench.md` backing.
- `//` comments in `tests/` and `fuzz/` (intent lives in names,
  split cases, helpers, and assertion structure; mechanical `// namespace`
  closers from clang-format are exempt). `//` inside a string
  literal is data, not a comment.
- `docs/*.md` pointers to files that do not exist.

To allow new prose: run `sh tools/check-comments.sh --emit-missing`,
append the printed lines to `tools/comments-allow.txt` (keep the file
`LC_ALL=C sort -u` sorted), and re-run the script.
