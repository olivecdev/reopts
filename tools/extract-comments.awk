# extract-comments.awk -- literal-aware C++ comment extractor.
#
# Usage: awk -f tools/extract-comments.awk file...
# Emits records: path:line:kind:text
#   kind = doc   `///...` (full-line or trailing)
#   kind = line  `//...`  (full-line or trailing)
#   kind = block `/*...*/` content (one record per non-empty content line)
#
# Comment markers inside "...", '...', and R"delim(...)delim" literals are
# ignored, so URLs and comment-like test data never surface as comments.
# Backslash-newline joins lines before scanning (code and comments alike).
# Only POSIX awk features are used (mawk/gawk/BSD awk).

function is_cont(line,   k, n) {
    n = 0
    for (k = length(line); k >= 1 && substr(line, k, 1) == "\\"; k--)
        n++
    return (n % 2 == 1)
}

function skipq(line, i, n,   q, c) {
    q = substr(line, i, 1)
    i++
    while (i <= n) {
        c = substr(line, i, 1)
        if (c == "\\")
            i += 2
        else if (c == q)
            return i + 1
        else
            i++
    }
    return n + 1
}

function blockline(inner, lineno) {
    sub(/^[ \t*]+/, "", inner)
    sub(/[ \t]+$/, "", inner)
    if (inner != "")
        print FILENAME ":" lineno ":block:" inner
}

function scan(line, lineno,   i, n, c, rest, p, delim, closer, tail, q, text) {
    i = 1
    n = length(line)
    if (inraw != "") {
        q = index(line, inraw)
        if (q == 0)
            return
        i = q + length(inraw)
        inraw = ""
    }
    if (inblock) {
        q = index(line, "*/")
        if (q == 0) {
            blockline(line, lineno)
            return
        }
        blockline(substr(line, 1, q - 1), lineno)
        i = q + 2
        inblock = 0
    }
    while (i <= n) {
        c = substr(line, i, 1)
        if (c == "\"" || c == "'") {
            i = skipq(line, i, n)
        } else if (c == "R" && substr(line, i + 1, 1) == "\"" && \
                   (i == 1 || substr(line, i - 1, 1) !~ /[A-Za-z0-9_]/)) {
            rest = substr(line, i + 2)
            p = index(rest, "(")
            delim = (p == 0) ? " " : substr(rest, 1, p - 1)
            if (p == 0 || index(delim, " ") > 0 || index(delim, ")") > 0 || \
                index(delim, "\\") > 0 || length(delim) > 16) {
                i += 2
            } else {
                closer = ")" delim "\""
                tail = substr(rest, p + 1)
                q = index(tail, closer)
                if (q == 0) {
                    inraw = closer
                    return
                }
                i = i + p + q + length(closer) + 1
            }
        } else if (c == "/" && substr(line, i + 1, 1) == "/") {
            text = substr(line, i + 2)
            sub(/^[ \t]+/, "", text)
            if (substr(text, 1, 1) == "/")
                print FILENAME ":" lineno ":doc:" text
            else
                print FILENAME ":" lineno ":line:" text
            return
        } else if (c == "/" && substr(line, i + 1, 1) == "*") {
            tail = substr(line, i + 2)
            q = index(tail, "*/")
            if (q == 0) {
                inblock = 1
                blockline(tail, lineno)
                return
            }
            blockline(substr(tail, 1, q - 1), lineno)
            i = i + q + 3
        } else {
            i++
        }
    }
}

FNR == 1 {
    pending = ""
    inraw = ""
    inblock = 0
}

{
    if (pending == "")
        first = FNR
    line = pending $0
    if (is_cont(line)) {
        pending = substr(line, 1, length(line) - 1)
        next
    }
    pending = ""
    scan(line, first)
}
