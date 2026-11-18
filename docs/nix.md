# Nix flake

`flake.nix` provides the development shell: every tool the repo needs,
pinned via `flake.lock`. Enter it with `nix develop` (`.direnv/` is
git-ignored, so direnv users get it automatically).

## What the devshell provides

| package | why |
|---|---|
| `gcc16` | unit tests + engine: the only compiler here with P2996 reflection (`-freflection`) |
| `llvmPackages_22.clang-tools`, `llvmPackages_22.clang` | libFuzzer tiers (`fuzz` preset), linting |
| `cmake`, `ninja`, `git` | builds (note: presets use Unix Makefiles, so ninja is optional) |
| `ut` | Boost.UT 2.3.1 + CMake config for `find_package(ut)` |
| `linuxPackages.perf` | `perf stat`/`record` microbenchmarks |
| `cppcheck`, `gdb` | analysis, debugging |
| `nixfmt` | flake formatting |
| `aflplusplus` (overridden, see below) | AFL++ engine fuzzing (`fuzz-afl` preset) |

## The aflplusplus override

Upstream nixpkgs builds `aflplusplus` with `stdenvNoCC` plus an
explicit `gcc` input (currently GCC 15) — so the prebuilt plugin links
older GCC internals and **fails to load** under this shell's gcc16
(`undefined symbol: _ZN6irange12verify_rangeEv`, a GCC 15→16 internal
drift). The flake therefore overrides the compiler input rather than
the stdenv (which the derivation doesn't use):

```nix
(aflplusplus.override { gcc = gcc16; })
```

This rebuilds AFL++ against gcc16's plugin headers; verified by
instrumenting, linking, and running a `-freflection` TU, plus a 60 s
`afl-fuzz` run with coverage live. If nixpkgs' AFL++ ever supports the
pinned GCC out of the box, the override can go back to plain
`aflplusplus`.

## Without nix

Everything also works with a manual toolchain — the CI workflow
(`.github/workflows/ci.yml`) is the reference recipe: GCC 16 (via the
`gcc:16` container image), CMake ≥ 3.26, `make`, `git`, and Boost.UT
2.3.1 installed as a header plus a CMake config file (exact URL, hash,
and config in the workflow). No nix daemon, no flake evaluation.
