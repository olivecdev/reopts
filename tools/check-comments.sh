#!/bin/sh
# Comment-policy check for reopts. See AGENTS.md ("Comments").
#
# Allowlist design: every comment must match one of the allowed kinds:
#   - `///` doc lines (self-marking API contracts; `/// constraints` is
#     rejected, the marker is `// constraints:`),
#   - `// constraints:` blocks (each names a toolchain and states a
#     `Remove when` condition on one line; no comment may touch a block),
#   - SPDX lines and tool directives (NOLINT, clang-format),
#   - blank lines and banner art (no word characters),
#   - `/*identifier*/` unnamed-parameter tags,
#   - `// namespace X` closing markers (mechanical, clang-format style),
#   - prose listed verbatim in tools/comments-allow.txt (reviewed during
#     phases 1-9; contributors append the stripped comment to allow more).
# Anything else fails. tests/ and fuzz/ allow no `//` prose at all
# (a `//` inside a string literal is data, not a comment, and is fine).
# `docs/*.md` pointers must resolve to existing files; the frozen migration
# records (docs/comment-cleanup/ and docs/comment-cleanup-plan.md) are exempt.
#
# Adding prose: run `sh tools/check-comments.sh --emit-missing`, append the
# printed lines to tools/comments-allow.txt, keep the file
# `LC_ALL=C sort -u` sorted, and re-run this script.
#
# Portable: POSIX sh plus grep/sed/awk/find/sort. Run from the repo root,
# or let it find the root from its own location:
#   sh tools/check-comments.sh

set -eu
cd "$(dirname "$0")/.."

emit=0
if [ "${1:-}" = "--emit-missing" ]; then
    emit=1
fi

allow=tools/comments-allow.txt
if [ ! -f "$allow" ]; then
    echo "check-comments: missing $allow" >&2
    exit 2
fi
tmp=$(mktemp "${TMPDIR:-/tmp}/reopts-check.XXXXXX")
stream=$tmp.stream
members=$tmp.members
need=$tmp.need
missing=$tmp.missing
cmake_need=$tmp.cmake
e1=$tmp.e1
e2=$tmp.e2
e3=$tmp.e3
e4=$tmp.e4
e5=$tmp.e5
trap 'rm -f "$tmp" "$tmp".*' EXIT INT TERM
: > "$members"

# --- 0. Extract comments (literal-aware: strings and raw strings ignored).
awk -f tools/extract-comments.awk \
    include/reopts/*.hpp include/reopts/detail/*.hpp \
    tests/*.cpp tests/*.hpp tests/neg/*.cpp fuzz/*.cpp > "$stream"

# --- 1. No `//` prose in tests/ and fuzz/ (directives and mechanical
# `// namespace` closers exempt; both are clang-format output, not prose).
awk -F: '$1 ~ /^(tests|fuzz)\// && ($3 == "line" || $3 == "doc" || $3 == "block")' \
    "$stream" | grep -vE 'NOLINT|clang-format|:line:namespace( [A-Za-z_:]+)?$' > "$e1" || true

# --- 2. constraints blocks: spelling, toolchain, removal, adjacency.
# Marker spelling is byte-exact on source lines (the extractor strips the
# space after `//`, so `//constraints:` and `// Constraints:` are checked
# here, not on the stream).
grep -rEn '//constraints|// +Constraints' include --include='*.hpp' > "$e2" || true
if [ -s "$e2" ]; then
    { printf 'misspelled constraints marker (want exactly `// constraints:`):\n'; cat "$e2"; } > "$e2.tmp"
    mv "$e2.tmp" "$e2"
fi
# Emits member locations to $members, errors to $e2.
awk -F: -v members="$members" '
function text(   p) { p = length($1) + length($2) + length($3) + 4; return substr($0, p) }
function endblock() {
    if (!tool) print "NOTOOL " mfile ":" mline ": block never names a toolchain"
    inblock = 0; guard = 1; gfile = mfile; guardline = $2
}
$3 == "doc" && text() ~ /^\/ constraints/ {
    print "MISSPELL " $1 ":" $2 ": use `// constraints:`, not `/// constraints`"
    next
}
$1 != cur {
    if (inblock)
        print "UNTERM constraints block at " mfile ":" mline " (no `Remove when` line)"
    cur = $1; inblock = 0; guard = 0
}
guard {
    if ($1 == gfile && $2 == guardline + 1 && $3 == "line")
        print "FUSED " $1 ":" $2 ": comment touches a constraints block; merge it or move it away"
    guard = 0
}
!inblock && $3 == "line" && text() ~ /^constraints: / {
    inblock = 1; mfile = $1; mline = $2; prev = $2
    tool = (text() ~ /(GCC|Clang|MSVC)( [0-9]+)?/)
    print mfile ":" mline >> members
    if (text() ~ /Remove when/) endblock()
    next
}
inblock {
    if ($1 != mfile || $3 != "line" || $2 != prev + 1) {
        print "UNTERM constraints block at " mfile ":" mline " (no `Remove when` line)"
        inblock = 0; guard = 0
        next
    }
    print mfile ":" $2 >> members
    if (text() ~ /(GCC|Clang|MSVC)( [0-9]+)?/) tool = 1
    if (text() ~ /Remove when/) endblock()
    else prev = $2
    next
}
END {
    if (inblock)
        print "UNTERM constraints block at " mfile ":" mline " (no `Remove when` line)"
}
' "$stream" >> "$e2" || true

# --- 3. include/ prose must be an allowed kind or listed in the inventory.
awk -F: -v members="$members" '
function text(   p) { p = length($1) + length($2) + length($3) + 4; return substr($0, p) }
BEGIN { while ((getline l < members) > 0) seen[l] = 1 }
$1 !~ /^include\// { next }
$3 == "doc" { next }
$3 == "block" {
    t = text()
    if (t ~ /^[A-Za-z_][A-Za-z0-9_]*$/) next
    print "/* " t " */"
    next
}
$3 == "line" {
    if (($1 ":" $2) in seen) next
    t = text()
    if (t ~ /^[^A-Za-z0-9_]*$/) next
    if (t ~ /^SPDX-/) next
    if (t ~ /NOLINT|clang-format/) next
    if (t ~ /^namespace [A-Za-z_:]+$/) next
    print "// " t
}
' "$stream" | LC_ALL=C sort -u > "$need"
grep -vxFf "$allow" "$need" > "$missing" || true
: > "$e3"
while IFS= read -r line; do
    {
        printf 'not allowlisted (add it to %s or use a marked kind): %s\n' "$allow" "$line"
        grep -rF --include='*.hpp' -- "$line" include | head -n 3
    } >> "$e3"
done < "$missing"

# --- 4. CMake `#` comments: full-line only, allowed kind or listed.
: > "$cmake_need"
: > "$e4"
for f in CMakeLists.txt tests/CMakeLists.txt fuzz/CMakeLists.txt; do
    sed 's/"[^"]*"//g' "$f" | grep -n '#' | while IFS= read -r hit; do
        ln=${hit%%:*}
        txt=${hit#*:}
        stripped=$(printf '%s' "$txt" | sed 's/^[[:space:]]*//')
        case "$stripped" in
            \#*) : full-line ;;
            *) printf 'TRAILING %s:%s: move `#` comments to their own line\n' "$f" "$ln" >> "$e4"; continue ;;
        esac
        # Glob `*` cannot express "rest is all non-word chars"; use grep.
        if printf '%s' "$stripped" | grep -qE '^#[^A-Za-z0-9_]*$'; then
            : banner art or blank
        elif printf '%s' "$stripped" | grep -qE '^#[[:space:]]*SPDX-'; then
            : license header
        else
            printf '%s\n' "$stripped" >> "$cmake_need"
        fi
    done
done
cmake_missing=$(LC_ALL=C sort -u "$cmake_need" | grep -vxFf "$allow" || true)
if [ -n "$cmake_missing" ]; then
    {
        printf 'CMake comment not in the allowlist (add it to %s):\n' "$allow"
        printf '%s\n' "$cmake_missing"
    } >> "$e4"
fi

# --- 5. `docs/*.md` pointers must resolve (archive exempt: frozen records).
: > "$e5"
sed 's/^[^:]*:[0-9][0-9]*:[a-z]*://' "$stream" > "$tmp.texts"
{
    for f in CMakeLists.txt tests/CMakeLists.txt fuzz/CMakeLists.txt \
        README.md AGENTS.md tools/*.sh .github/workflows/*.yml \
        docs/bench.md docs/fuzzing.md docs/lexer.md docs/nix.md \
        docs/packaging.md docs/parser.md docs/adr.md; do
        grep -hoE 'docs/[A-Za-z0-9_./-]+\.md' "$f" 2>/dev/null || true
    done
    grep -hoE 'docs/[A-Za-z0-9_./-]+\.md' "$tmp.texts" || true
} | LC_ALL=C sort -u | sed 's/[.,;:!?)]*$//' > "$tmp.tokens"
while IFS= read -r tok; do
    case "$tok" in
        docs/comment-cleanup/*|docs/comment-cleanup-plan.md) continue ;;
    esac
    if [ -n "$tok" ] && [ ! -f "$tok" ]; then
        printf 'dangling docs reference: %s\n' "$tok" >> "$e5"
    fi
done < "$tmp.tokens"

if [ "$emit" = 1 ]; then
    LC_ALL=C sort -u "$need" "$cmake_need" | grep -vxFf "$allow" || true
    exit 0
fi

fail=0
for e in "tests/fuzz prose:$e1" "constraints blocks:$e2" "include/ prose:$e3" \
    "CMake comments:$e4" "docs pointers:$e5"; do
    label=${e%%:*}
    file=${e#*:}
    if [ -s "$file" ]; then
        printf 'check-comments: %s\n' "$label"
        cat "$file"
        fail=1
    fi
done

if [ "$fail" -eq 0 ]; then
    printf 'check-comments: PASS\n'
fi
exit "$fail"
