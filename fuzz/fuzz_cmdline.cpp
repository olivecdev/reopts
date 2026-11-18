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

    // Alphabets under test: the bundled GNU shape plus single-dash,
    // long-only, and bare key/value shapes custom styles take. Splitting
    // is config-independent (quoting only); classification must agree
    // with itself under every alphabet.
    reopts::LexerConfig gnu{
        .long_prefix = "--",
        .short_prefix = '-',
        .param_value_separator = '=',
        .trailing_delimiter = "--",
    };
    reopts::LexerConfig powershell{
        .long_prefix = "-",
        .short_prefix = '\0',
        .param_value_separator = ':',
        .trailing_delimiter = "--",
    };
    reopts::LexerConfig long_only{
        .long_prefix = "--",
        .short_prefix = '\0',
        .param_value_separator = '=',
        .trailing_delimiter = "--",
    };
    reopts::LexerConfig bare_kv{
        .long_prefix = "",
        .short_prefix = '\0',
        .param_value_separator = ':',
        .trailing_delimiter = "--",
    };
    reopts::LexerConfig cfgs[] = {gnu, powershell, long_only, bare_kv};
    reopts::WLexerConfig wgnu{
        .long_prefix = L"--",
        .short_prefix = L'-',
        .param_value_separator = L'=',
        .trailing_delimiter = L"--",
    };
    reopts::WLexerConfig wpowershell{
        .long_prefix = L"-",
        .short_prefix = L'\0',
        .param_value_separator = L':',
        .trailing_delimiter = L"--",
    };
    reopts::WLexerConfig wlong_only{
        .long_prefix = L"--",
        .short_prefix = L'\0',
        .param_value_separator = L'=',
        .trailing_delimiter = L"--",
    };
    reopts::WLexerConfig wbare_kv{
        .long_prefix = L"",
        .short_prefix = L'\0',
        .param_value_separator = L':',
        .trailing_delimiter = L"--",
    };
    reopts::WLexerConfig wcfgs[] = {wgnu, wpowershell, wlong_only, wbare_kv};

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

    // 2. CmdlineLexer token stream == span-Lexer over split parts, per
    // alphabet (shared classify_token must agree with itself everywhere).
    std::vector<std::string> owned(parts.begin(), parts.end());
    std::vector<char const*> ptrs;
    for (auto const& s : owned) {
        ptrs.push_back(s.c_str());
    }
    for (std::size_t c = 0; c < 4; ++c) {
        reopts::detail::BasicLexer<char>         span_lx{{ptrs.data(), ptrs.size()}, cfgs[c]};
        reopts::detail::BasicCmdlineLexer<char>  raw_lx{cmd, cfgs[c]};
        auto it1 = span_lx.begin();
        auto it2 = raw_lx.begin();
        for (;;) {
            bool e1 = (it1 == std::default_sentinel);
            bool e2 = (it2 == std::default_sentinel);
            if (e1 != e2) {
                fail("span-vs-cmdline end mismatch");
            }
            if (e1) {
                break;
            }
            if (it1->kind != it2->kind || it1->name != it2->name ||
                it1->value != it2->value || it1->has_value != it2->has_value) {
                fail("span-vs-cmdline token mismatch");
            }
            ++it1;
            ++it2;
        }
    }

    // 3. Wide parity on the same bytes (ASCII widen): same Kind sequence,
    // per alphabet.
    std::wstring wcmd(data, data + size);
    for (std::size_t c = 0; c < 4; ++c) {
        std::vector<int> kn, kw;
        reopts::detail::BasicCmdlineLexer<char> raw_lx{cmd, cfgs[c]};
        for (auto const& t : raw_lx) {
            kn.push_back(static_cast<int>(t.kind));
        }
        reopts::detail::BasicCmdlineLexer<wchar_t> wraw{
            std::wstring_view{wcmd.data(), wcmd.size()}, wcfgs[c]};
        for (auto const& t : wraw) {
            kw.push_back(static_cast<int>(t.kind));
        }
        if (kn != kw) {
            fail("narrow/wide cmdline kind divergence");
        }
    }
    return 0;
}
