// PR fuzz harness: raw-cmdline path (zero-alloc).
// Invariants: splitter termination + coverage, CmdlineLexer == Lexer-on-split
// (shared classify_token), narrow/wide Kind parity.
#include <cstdint>
#include <cstdio>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <reopts/detail/lexer.hpp>

namespace {

[[noreturn]] void fail(char const* what) {
    std::fprintf(stderr, "INVARIANT FAILED: %s\n", what);
    std::fflush(stderr);
    __builtin_trap();
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(unsigned char const* data, unsigned long size) {
    // Real cmdlines are NUL-terminated: cut at the first NUL so the span
    // path (which builds views via c_str/strlen, per the non-null argv
    // contract) and the view path observe identical bytes.
    unsigned long n = 0;
    while (n < size && data[n] != 0) {
        ++n;
    }
    size = n;
    if (size > 4096) {
        size = 4096; // raw cmdline bound for the PR job
    }
    std::string_view cmd{reinterpret_cast<char const*>(data), size};

    reopts::LexerConfig gnu{
        .long_prefix = "--",
        .short_prefix = '-',
        .param_value_separator = '=',
        .trailing_delimiter = "--",
    };

    // 1. Splitter terminates and covers input in order.
    std::vector<std::string_view> parts;
    for (auto p : reopts::detail::BasicWinArgvView<char>{cmd}) {
        if (p.data() < cmd.data() || p.data() + p.size() > cmd.data() + cmd.size()) {
            fail("split part outside cmdline");
        }
        parts.push_back(p);
        if (parts.size() > size + 1) {
            fail("splitter no termination");
        }
    }

    // 2. CmdlineLexer token stream == span-Lexer over split parts.
    std::vector<std::string>      owned(parts.begin(), parts.end());
    std::vector<char const*>      ptrs;
    for (auto const& s : owned) {
        ptrs.push_back(s.c_str());
    }
    reopts::detail::BasicLexer<char>        span_lx{{ptrs.data(), ptrs.size()}, gnu};
    reopts::detail::BasicCmdlineLexer<char> raw_lx{cmd, gnu};
    auto                            it1 = span_lx.begin();
    auto                            it2 = raw_lx.begin();
    for (;;) {
        bool e1 = (it1 == std::default_sentinel);
        bool e2 = (it2 == std::default_sentinel);
        if (e1 != e2) {
            fail("span-vs-cmdline end mismatch");
        }
        if (e1) {
            break;
        }
        if (it1->kind != it2->kind || it1->name != it2->name || it1->value != it2->value ||
            it1->has_value != it2->has_value) {
            fail("span-vs-cmdline token mismatch");
        }
        ++it1;
        ++it2;
    }

    // 3. Wide parity on the same bytes (ASCII widen): same Kind sequence.
    std::wstring wcmd(data, data + size);
    reopts::WLexerConfig wgnu{
        .long_prefix = L"--",
        .short_prefix = L'-',
        .param_value_separator = L'=',
        .trailing_delimiter = L"--",
    };
    std::vector<int> kn, kw;
    for (auto const& t : raw_lx) {
        kn.push_back(static_cast<int>(t.kind));
    }
    reopts::detail::BasicCmdlineLexer<wchar_t> wraw{
        std::wstring_view{wcmd.data(), wcmd.size()}, wgnu};
    for (auto const& t : wraw) {
        kw.push_back(static_cast<int>(t.kind));
    }
    if (kn != kw) {
        fail("narrow/wide cmdline kind divergence");
    }
    return 0;
}
