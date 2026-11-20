#!/bin/sh
# Local clang-tidy gate for the reflection-free subset.
#
# Clang cannot parse P2996 (`-freflection`, `template for`, `<meta>`), so TUs
# including parser.hpp/chrono.hpp/help.hpp are out of reach; those rely on
# GCC -Werror plus the sanitizer and fuzz tiers instead. This script runs tidy
# over everything else: the two unit TUs via a `-freflection`-stripped copy
# of a CMake compilation database, and the four libFuzzer harnesses directly
# (they already build with Clang and need no database).
#
# Usage: sh tools/run-clang-tidy.sh [build-dir]   (default: build/default)
set -eu
cd "$(dirname "$0")/.."

db=${1:-build/default}
if [ ! -f "$db/compile_commands.json" ]; then
    cmake --preset default >/dev/null
fi
tmp=$(mktemp -d "${TMPDIR:-/tmp}/reopts-tidy.XXXXXX")
trap 'rm -rf "$tmp"' EXIT INT TERM
sed 's/-freflection//g' "$db/compile_commands.json" > "$tmp/compile_commands.json"

extra="--extra-arg-before=-Wno-unknown-warning-option"
clang-tidy -p "$tmp" $extra tests/test_lexer.cpp tests/test_chunk_words.cpp
for t in fuzz_lexer fuzz_chunk_words fuzz_cmdline fuzz_style; do
    clang-tidy fuzz/"$t".cpp $extra -- -std=c++26 -I include
done
