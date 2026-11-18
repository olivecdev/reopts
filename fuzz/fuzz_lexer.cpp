// PR fuzz harness: BasicLexer over argv spans (char + wchar_t).
// Invariants: crash-freedom, token<=argv count, source aliasing,
// has_value => separator present, deterministic re-lex, narrow/wide Kind parity.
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

template <typename Char>
void check_span_lexer(
    std::vector<std::basic_string<Char>> const& storage, reopts::BasicLexerConfig<Char> cfg
) {
    using Lexer = reopts::detail::BasicLexer<Char>;
    std::vector<Char const*> ptrs;
    ptrs.reserve(storage.size());
    for (auto const& s : storage) {
        ptrs.push_back(s.c_str());
    }
    std::span<Char const* const> span{ptrs.data(), ptrs.size()};
    Lexer                        lexer{span, cfg};

    std::size_t n = 0;
    for (auto const& tok : lexer) {
        // Aliasing: non-empty name/value must point into some argv element.
        for (auto sv : {tok.name, tok.value}) {
            if (sv.empty()) {
                continue;
            }
            bool found = false;
            for (auto const& arg : storage) {
                std::basic_string_view<Char> view{arg.data(), arg.size()};
                if (!view.empty() && sv.data() >= view.data() &&
                    sv.data() + sv.size() <= view.data() + view.size()) {
                    found = true;
                    break;
                }
            }
            if (!found) {
                fail("token does not alias argv");
            }
        }
        if (tok.has_value) {
            // An attached value implies the separator char occurs in the raw
            // element the token was classified from. We check loosely: some
            // argv contains the separator (tight check would need raw access).
            bool any_sep = false;
            for (auto const& arg : storage) {
                if (arg.find(cfg.param_value_separator) != std::basic_string<Char>::npos) {
                    any_sep = true;
                    break;
                }
            }
            if (!any_sep && cfg.param_value_separator != Char{}) {
                fail("has_value without separator in argv");
            }
        }
        if (++n > storage.size()) {
            fail("more tokens than argv elements");
        }
    }
    // Determinism: re-lex yields the same Kind sequence.
    std::vector<int> k1, k2;
    for (auto const& tok : lexer) {
        k1.push_back(static_cast<int>(tok.kind));
    }
    for (auto const& tok : lexer) {
        k2.push_back(static_cast<int>(tok.kind));
    }
    if (k1 != k2) {
        fail("non-deterministic re-lex");
    }
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(unsigned char const* data, unsigned long size) {
    // Shape bytes into argv: split on NUL, cap 64 args / 512B each (PR bounds).
    std::vector<std::string> storage;
    std::string              cur;
    for (unsigned long i = 0; i < size && storage.size() < 64; ++i) {
        if (data[i] == 0) {
            storage.push_back(cur);
            cur.clear();
        } else {
            if (cur.size() < 512) {
                cur.push_back(static_cast<char>(data[i]));
            }
        }
    }
    storage.push_back(cur);

    reopts::LexerConfig gnu{
        .long_prefix = "--",
        .short_prefix = '-',
        .param_value_separator = '=',
        .trailing_delimiter = "--",
    };
    check_span_lexer<char>(storage, gnu);

    // Wide parity: widen ASCII storage, require identical Kind sequences.
    std::vector<std::wstring> wstorage;
    wstorage.reserve(storage.size());
    for (auto const& s : storage) {
        wstorage.emplace_back(s.begin(), s.end());
    }
    reopts::WLexerConfig wgnu{
        .long_prefix = L"--",
        .short_prefix = L'-',
        .param_value_separator = L'=',
        .trailing_delimiter = L"--",
    };
    check_span_lexer<wchar_t>(wstorage, wgnu);

    // Narrow/wide Kind-sequence agreement.
    std::vector<int> kn, kw;
    {
        std::vector<char const*> ptrs;
        for (auto const& s : storage) {
            ptrs.push_back(s.c_str());
        }
        reopts::detail::BasicLexer<char> lx{{ptrs.data(), ptrs.size()}, gnu};
        for (auto const& t : lx) {
            kn.push_back(static_cast<int>(t.kind));
        }
    }
    {
        std::vector<wchar_t const*> ptrs;
        for (auto const& s : wstorage) {
            ptrs.push_back(s.c_str());
        }
        reopts::detail::BasicLexer<wchar_t> lx{{ptrs.data(), ptrs.size()}, wgnu};
        for (auto const& t : lx) {
            kw.push_back(static_cast<int>(t.kind));
        }
    }
    if (kn != kw) {
        fail("narrow/wide kind divergence");
    }
    return 0;
}
