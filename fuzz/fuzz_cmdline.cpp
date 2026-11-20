#include <algorithm>
#include <cstdint>
#include <print>
#include <ranges>
#include <reopts/detail/lexer.hpp>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace {

    [[noreturn]]
    void fail(char const* what) {
        std::println(stderr, "INVARIANT FAILED: {}", what);
        __builtin_trap();
    }

    bool check_CommandLineToArgvW_vectors() {
        using reopts::detail::BasicWinArgvView;
        auto split_cmdline = [](std::string_view cmd) {
            std::vector<std::string> out;
            for (auto p : BasicWinArgvView<char>{cmd}) {
                out.emplace_back(p);
            }
            return out;
        };
        using V = std::vector<std::string>;
        if (split_cmdline("--opt=\"a b\"") != V{"--opt=a b"}) {
            return false;
        }
        if (split_cmdline("a\"b c\"d") != V{"ab cd"}) {
            return false;
        }
        if (split_cmdline("a\\\"b") != V{"a\"b"}) {
            return false;
        }
        {
            auto v = split_cmdline("\"\"");
            if (v.size() != 1 || !v[0].empty()) {
                return false;
            }
        }
        if (split_cmdline("\"abc") != V{"abc"}) {
            return false;
        }
        if (split_cmdline("--opt=\"abc") != V{"--opt=abc"}) {
            return false;
        }
        if (split_cmdline(R"("a""b")") != V{"a\"b"}) {
            return false;
        }
        if (split_cmdline("a\\\\b") != V{"a\\\\b"}) {
            return false;
        }
        if (split_cmdline(R"(a\\"b c"d)") != V{"a\\b cd"}) {
            return false;
        }
        return true;
    }

} // namespace

// NOLINTNEXTLINE(readability-function-cognitive-complexity)
extern "C" int LLVMFuzzerTestOneInput(unsigned char const* data, unsigned long size) {
    if (!check_CommandLineToArgvW_vectors()) {
        fail("known CommandLineToArgvW vectors");
    }
    constexpr unsigned long kMaxCmdline = 4096;
    unsigned long           nul_end     = 0;
    while (nul_end < size && data[nul_end] != 0) {
        ++nul_end;
    }
    size = std::min(nul_end, kMaxCmdline);
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
    std::string_view const cmd{reinterpret_cast<char const*>(data), size};

    reopts::LexerConfig const gnu{
        .long_prefix           = "--",
        .short_prefix          = '-',
        .param_value_separator = '=',
        .trailing_delimiter    = "--",
    };
    reopts::LexerConfig const powershell{
        .long_prefix           = "-",
        .short_prefix          = '\0',
        .param_value_separator = ':',
        .trailing_delimiter    = "--",
    };
    reopts::LexerConfig const long_only{
        .long_prefix           = "--",
        .short_prefix          = '\0',
        .param_value_separator = '=',
        .trailing_delimiter    = "--",
    };
    reopts::LexerConfig const bare_kv{
        .long_prefix           = "",
        .short_prefix          = '\0',
        .param_value_separator = ':',
        .trailing_delimiter    = "--",
    };
    reopts::LexerConfig const  cfgs[] = {gnu, powershell, long_only, bare_kv};
    reopts::WLexerConfig const wgnu{
        .long_prefix           = L"--",
        .short_prefix          = L'-',
        .param_value_separator = L'=',
        .trailing_delimiter    = L"--",
    };
    reopts::WLexerConfig const wpowershell{
        .long_prefix           = L"-",
        .short_prefix          = L'\0',
        .param_value_separator = L':',
        .trailing_delimiter    = L"--",
    };
    reopts::WLexerConfig const wlong_only{
        .long_prefix           = L"--",
        .short_prefix          = L'\0',
        .param_value_separator = L'=',
        .trailing_delimiter    = L"--",
    };
    reopts::WLexerConfig const wbare_kv{
        .long_prefix           = L"",
        .short_prefix          = L'\0',
        .param_value_separator = L':',
        .trailing_delimiter    = L"--",
    };
    reopts::WLexerConfig const wcfgs[] = {wgnu, wpowershell, wlong_only, wbare_kv};

    std::vector<std::string> owned;
    auto                     splitter_terminates_and_stays_bounded = [&] {
        std::size_t split_count = 0;
        for (auto p : reopts::detail::BasicWinArgvView<char>{cmd}) {
            if (p.size() > size) {
                fail("split part longer than cmdline");
            }
            owned.emplace_back(p);
            if (++split_count > size + 1) {
                fail("splitter no termination");
            }
        }
    };
    splitter_terminates_and_stays_bounded();

    std::vector<char const*> ptrs;
    ptrs.reserve(owned.size());
    for (auto const& s : owned) {
        ptrs.push_back(s.c_str());
    }
    auto span_cmdline_streams_agree = [&] {
        for (auto const& cfg : cfgs) {
            reopts::detail::BasicLexer<char> const span_lx{
                {ptrs.data(), ptrs.size()},
                cfg
            };
            reopts::detail::BasicCmdlineLexer<char> const raw_lx{cmd, cfg};
            auto                                          span_it            = span_lx.begin();
            auto                                          raw_it             = raw_lx.begin();
            bool                                          saw_overflow_error = false;
            for (auto const& t : raw_lx) {
                if (t.kind == reopts::detail::Token::Kind::Error && t.has_value) {
                    saw_overflow_error = true;
                    break;
                }
            }
            if (saw_overflow_error) {
                continue;
            }
            for (;;) {
                bool const span_ended = (span_it == std::default_sentinel);
                bool const raw_ended  = (raw_it == std::default_sentinel);
                if (span_ended != raw_ended) {
                    fail("span-vs-cmdline end mismatch");
                }
                if (span_ended) {
                    break;
                }
                if (span_it->kind != raw_it->kind || span_it->name != raw_it->name ||
                    span_it->value != raw_it->value || span_it->has_value != raw_it->has_value) {
                    fail("span-vs-cmdline token mismatch");
                }
                ++span_it;
                ++raw_it;
            }
        }
    };
    span_cmdline_streams_agree();

    auto narrow_wide_kinds_agree = [&] {
        std::wstring wcmd(data, data + size);
        for (auto const [cfg, wcfg] : std::views::zip(cfgs, wcfgs)) {
            std::vector<int>                              narrow_kinds;
            std::vector<int>                              wide_kinds;
            reopts::detail::BasicCmdlineLexer<char> const raw_lx{cmd, cfg};
            for (auto const& t : raw_lx) {
                narrow_kinds.push_back(static_cast<int>(t.kind));
            }
            reopts::detail::BasicCmdlineLexer<wchar_t> const wraw{
                std::wstring_view{wcmd.data(), wcmd.size()},
                wcfg
            };
            for (auto const& t : wraw) {
                wide_kinds.push_back(static_cast<int>(t.kind));
            }
            if (narrow_kinds != wide_kinds) {
                fail("narrow/wide cmdline kind divergence");
            }
        }
    };
    narrow_wide_kinds_agree();
    return 0;
}
