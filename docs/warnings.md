# reopts warning policy

The active set lives in `cmake/ReoptsDevWarnings.cmake` and applies to our
own targets only (tests, fuzz harnesses) — never to consumers.
`REOPTS_WERROR` promotes everything to errors (on in the `ci` and `san`
presets, off for local `default` iteration).

Kept, with evidence (silent on GCC 16 and Clang 22 across the suite):

- Base discipline: `-Wall -Wextra -Wshadow -Wnon-virtual-dtor
  -Wold-style-cast -Wcast-qual -Woverloaded-virtual -Wsuggest-override
  -Wimplicit-fallthrough -Wdouble-promotion -Wmissing-declarations
  -Wnull-dereference`.
- Conversion discipline: `-Wconversion -Wsign-conversion` — silent even in
  the lexer char arithmetic and the portable 128-bit chrono math, so there
  is no excuse left for implicit narrowing.
- Layout and format: `-Wcast-align -Wformat=2` (both compilers),
  `-Wduplicated-branches` (GCC only; Clang has no such flag).
- ISO purity: `-Wpedantic` — silent across the suite on both compilers now
  that the chrono math is extension-free (verified on a parsing TU before
  adopting); it locks out the next `__int128`-style reliance at the flag
  level.
- Effective C++: `-Weffc++` — every hit so far was a genuinely
  uninitialized member, fixed with a semantics-preserving NSDMI one-liner.
- Lifetime (Clang only, GCC has no equivalent): `-Wdangling-gsl` catches
  `string_view`-from-temporary; `-Wreturn-stack-address` is on by default.

## Deferred inventory

Adopt a flag from this list only together with its code fixes, in the
same change — never flag-on with known warnings, never lingering.

- GCC `-Wdangling-reference`: no diagnostic power for our core pattern —
  proven silent on a dedicated probe (`string_view` from temporary,
  view-of-local return, member view of temporary), even when forced on.
  Clang covers the pattern via `-Wdangling-gsl`. Revisit if GCC gains
  GSL-owner analysis.
- `-Wexperimental-lifetime-safety` (Clang): an umbrella switch that added
  nothing beyond the dangling group on unannotated code. Revisit together
  with lifetime annotations, not before.

## Notes for future hits

- `-Weffc++` fires on GCC's partial-init heuristic: classes that already
  initialize something. Bare structs stay silent — that is fine, because
  test structs model bare user structs. Do not blanket-initialize the test
  corpus to chase it; fix flagged members with NSDMI only when
  semantics-preserving (class types: safe; scalars: think twice, then
  record the decision here).
