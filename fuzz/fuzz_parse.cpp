// AFL++ engine harness: the full parse() surface (GNU + PowerShell,
// argv + cmdline forms) over a kitchen-sink struct, a subcommand variant,
// and both styles. Needs -freflection, so GCC-only — Clang builds stop at
// <meta>. Pair with afl-g++-fast for coverage (plain g++ still gives the
// sanitizers, just no feedback).
//
// Dual entry: AFL++ drives main() (stdin, forkserver-friendly, no AFL API
// coupled in); a future Clang with P2996 can use LLVMFuzzerTestOneInput.
// Invariants are crash-freedom (sanitizers trap) plus parse determinism:
// every input parses identically twice (the lookahead restores iterators,
// so a divergence would mean engine state leaks between parses).
#include <reopts/reopts.hpp>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace {

enum class Color { Red, Green, Blue };

struct GnuArgs {
    bool                                      verbose = false;
    int                                       port;
    std::string                               host;
    std::optional<int>                        level;
    std::vector<std::string>                  inc;
    [[=reopts::Short{'t'}]] std::chrono::milliseconds timeout;
    std::chrono::sys_days                     date;
    std::optional<std::chrono::sys_days>      since;
    std::vector<std::chrono::milliseconds>    budgets;
    std::filesystem::path                     out;
    Color                                     color;
    [[=reopts::No]] bool                      sync = true;
    [[=reopts::Count]] int                    verbosity = 0;
    std::span<char const* const>              rest;

    // Span has no operator==: compare everything else by value, the
    // remainder element-wise (both parses borrow the same argv, so
    // pointers coincide — a stricter check than content equality).
    friend bool operator==(GnuArgs const& a, GnuArgs const& b) {
        return a.verbose == b.verbose && a.port == b.port && a.host == b.host &&
               a.level == b.level && a.inc == b.inc && a.timeout == b.timeout &&
               a.date == b.date && a.since == b.since && a.budgets == b.budgets &&
               a.out == b.out && a.color == b.color && a.sync == b.sync &&
               a.verbosity == b.verbosity && a.rest.size() == b.rest.size() &&
               std::equal(a.rest.begin(), a.rest.end(), b.rest.begin());
    }
};

struct Add {
    std::string file;
    bool        force = false;

    friend bool operator==(Add const&, Add const&) = default;
};

struct Rm {
    std::string file;

    friend bool operator==(Rm const&, Rm const&) = default;
};

struct GnuTool {
    std::string                mode;
    std::variant<Add, Rm>      cmd;

    friend bool operator==(GnuTool const&, GnuTool const&) = default;
};

struct PsArgs {
    int                       port;
    std::string               host;
    bool                      verbose = false;
    [[=reopts::No]] bool      sync    = true;
    std::chrono::milliseconds timeout;
    std::chrono::sys_days     date;

    friend bool operator==(PsArgs const&, PsArgs const&) = default;
};

struct PsAdd {
    std::string file;

    friend bool operator==(PsAdd const&, PsAdd const&) = default;
};

struct PsRm {
    std::string file;

    friend bool operator==(PsRm const&, PsRm const&) = default;
};

struct PsTool {
    std::variant<PsAdd, PsRm> cmd;

    friend bool operator==(PsTool const&, PsTool const&) = default;
};

[[noreturn]] void fail(char const* what) {
    std::fprintf(stderr, "INVARIANT FAILED: %s\n", what);
    std::fflush(stderr);
    __builtin_trap();
}

// Parse twice; the engine holds no cross-parse state, so both outcomes
// (value or error) must agree exactly.
template <typename T, typename Style, typename Char>
void check_deterministic(std::span<Char const* const> args) {
    auto first  = reopts::parse<T, Style, Char>(args);
    auto second = reopts::parse<T, Style, Char>(args);
    if (first.has_value() != second.has_value()) {
        fail("nondeterministic success");
    }
    if (!first.has_value()) {
        if (first.error().code != second.error().code ||
            first.error().argv != second.error().argv) {
            fail("nondeterministic error");
        }
        volatile auto m = reopts::message(first.error());
        (void)m;
        return;
    }
    if (!(first->value == second->value) || first->prog != second->prog) {
        fail("nondeterministic value");
    }
    volatile auto h = reopts::help_message<T, Style>("prog");
    (void)h;
}

void run_bytes(unsigned char const* data, unsigned long size) {
    if (size > 16384) {
        size = 16384;
    }
    // Shape bytes into argv: split on NUL, cap 64 args / 512B each.
    std::vector<std::string> owned;
    std::string              cur;
    for (unsigned long i = 0; i < size && owned.size() < 64; ++i) {
        if (data[i] == 0) {
            owned.push_back(cur);
            cur.clear();
        } else {
            if (cur.size() < 512) {
                cur.push_back(static_cast<char>(data[i]));
            }
        }
    }
    owned.push_back(cur);

    std::vector<char const*> argv;
    argv.push_back("prog");
    for (auto const& s : owned) {
        argv.push_back(s.c_str());
    }
    std::span<char const* const> args{argv.data(), argv.size()};

    check_deterministic<GnuArgs, reopts::GNUStyle>(args);
    check_deterministic<PsArgs, reopts::PowerShellStyle>(args);
    check_deterministic<GnuTool, reopts::GNUStyle>(args);
    check_deterministic<PsTool, reopts::PowerShellStyle>(args);

    // Cmdline form: real command lines carry no NULs; truncate there.
    std::string_view cmd{reinterpret_cast<char const*>(data), size};
    if (auto pos = cmd.find('\0'); pos != std::string_view::npos) {
        cmd.remove_suffix(cmd.size() - pos);
    }
    {
        auto first  = reopts::parse<GnuArgs>(cmd);
        auto second = reopts::parse<GnuArgs>(cmd);
        if (first.has_value() != second.has_value()) {
            fail("nondeterministic cmdline success");
        }
        if (!first.has_value() && first.error().code != second.error().code) {
            fail("nondeterministic cmdline error");
        }
    }
}

} // namespace

#if defined(__AFL_COMPILER) || !defined(__clang__)
// Direct entry: slurp stdin per exec (forkserver-friendly; no AFL API
// coupled in, so plain runs, deferred mode, and afl-fuzz all work
// unchanged). libFuzzer never sees this TU (no <meta> under Clang).
int main() {
    std::string input;
    char        buf[4096];
    while (input.size() < 16384) {
        std::size_t n = std::fread(buf, 1, sizeof(buf), stdin);
        if (n == 0) {
            break;
        }
        input.append(buf, n);
    }
    run_bytes(
        reinterpret_cast<unsigned char const*>(input.data()), input.size()
    );
    return 0;
}
#else
// Future Clang-with-reflection entry (currently unbuildable: <meta>).
extern "C" int LLVMFuzzerTestOneInput(unsigned char const* data, unsigned long size) {
    run_bytes(data, size);
    return 0;
}
#endif
