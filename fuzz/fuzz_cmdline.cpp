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

// Independently computed `CommandLineToArgvW` expectations: the splitter
// must reproduce these exactly, not merely agree with itself.
bool check_known_vectors() {
    using reopts::detail::BasicWinArgvView;
    auto split = [](std::string_view cmd) {
        std::vector<std::string> out;
        for (auto p : BasicWinArgvView<char>{cmd}) {
            out.emplace_back(p);
        }
        return out;
    };
    using V = std::vector<std::string>;
    if (split("--opt=\"a b\"") != V{"--opt=a b"}) {
        return false;
    }
    if (split("a\"b c\"d") != V{"ab cd"}) {
        return false;
    }
    if (split("a\\\"b") != V{"a\"b"}) {
        return false;
    }
    {
        auto v = split("\"\"");
        if (v.size() != 1 || !v[0].empty()) {
            return false;
        }
    }
    if (split("\"abc") != V{"abc"}) {
        return false;
    }
    if (split("--opt=\"abc") != V{"--opt=abc"}) {
        return false;
    }
    if (split("\"a\"\"b\"") != V{"a\"b"}) {
        return false;
    }
    if (split("a\\\\b") != V{"a\\\\b"}) {
        return false;
    }
    if (split("a\\\\\"b c\"d") != V{"a\\b cd"}) {
        return false;
    }
    return true;
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(unsigned char const* data, unsigned long size) {
    if (!check_known_vectors()) {
        fail("known CommandLineToArgvW vectors");
    }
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

    // 1. Splitter terminates and stays bounded. Dequoted parts borrow
    // either the cmdline (fast path) or the iterator's stack buffer, so
    // they are owned immediately: holding views across increments would
    // dangle once the iterator reuses its buffer.
    std::vector<std::string> owned;
    {
        std::size_t count = 0;
        for (auto p : reopts::detail::BasicWinArgvView<char>{cmd}) {
            if (p.size() > size) {
                fail("split part longer than cmdline");
            }
            owned.emplace_back(p);
            if (++count > size + 1) {
                fail("splitter no termination");
            }
        }
    }

    // 2. CmdlineLexer token stream == span-Lexer over split parts, per
    // alphabet (shared classify_token must agree with itself everywhere).
    // Overlong quoted tokens are the one exception: the cmdline lexer
    // reports an explicit overflow error while the span path classifies
    // the raw text, so inputs containing one skip this check.
    std::vector<char const*> ptrs;
    for (auto const& s : owned) {
        ptrs.push_back(s.c_str());
    }
    for (std::size_t c = 0; c < 4; ++c) {
        reopts::detail::BasicLexer<char>         span_lx{{ptrs.data(), ptrs.size()}, cfgs[c]};
        reopts::detail::BasicCmdlineLexer<char>  raw_lx{cmd, cfgs[c]};
        auto it1 = span_lx.begin();
        auto it2 = raw_lx.begin();
        bool overflowed = false;
        for (auto const& t : raw_lx) {
            if (t.kind == reopts::detail::Token::Kind::Error && t.has_value) {
                overflowed = true;
                break;
            }
        }
        if (overflowed) {
            continue;
        }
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
