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
    Lexer lexer{span, cfg};

    auto token_aliases_argv_element = [&](auto token_text) {
        if (token_text.empty()) {
            return true;
        }
        for (auto const& arg : storage) {
            std::basic_string_view<Char> view{arg.data(), arg.size()};
            if (!view.empty() && token_text.data() >= view.data() &&
                token_text.data() + token_text.size() <= view.data() + view.size()) {
                return true;
            }
        }
        return false;
    };
    auto separator_present_in_argv = [&] {
        for (auto const& arg : storage) {
            if (arg.find(cfg.param_value_separator) != std::basic_string<Char>::npos) {
                return true;
            }
        }
        return false;
    };

    std::size_t token_count = 0;
    for (auto const& tok : lexer) {
        for (auto token_text : {tok.name, tok.value}) {
            if (!token_aliases_argv_element(token_text)) {
                fail("token does not alias argv");
            }
        }
        if (tok.has_value) {
            if (!separator_present_in_argv() && cfg.param_value_separator != Char{}) {
                fail("has_value without separator in argv");
            }
        }
        if (++token_count > storage.size()) {
            fail("more tokens than argv elements");
        }
    }
    auto collect_kinds = [&] {
        std::vector<int> kinds;
        for (auto const& tok : lexer) {
            kinds.push_back(static_cast<int>(tok.kind));
        }
        return kinds;
    };
    std::vector<int> first_kinds = collect_kinds();
    std::vector<int> second_kinds = collect_kinds();
    if (first_kinds != second_kinds) {
        fail("non-deterministic re-lex");
    }
}

}

extern "C" int LLVMFuzzerTestOneInput(unsigned char const* data, unsigned long size) {
    std::vector<std::string> storage;
    std::string current_arg;
    for (unsigned long i = 0; i < size && storage.size() < 64; ++i) {
        if (data[i] == 0) {
            storage.push_back(current_arg);
            current_arg.clear();
        } else {
            if (current_arg.size() < 512) {
                current_arg.push_back(static_cast<char>(data[i]));
            }
        }
    }
    storage.push_back(current_arg);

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
    reopts::LexerConfig no_sep{
        .long_prefix = "--",
        .short_prefix = '-',
        .param_value_separator = '\0',
        .trailing_delimiter = "",
    };
    reopts::LexerConfig cfgs[] = {gnu, powershell, long_only, bare_kv, no_sep};
    for (auto const& cfg : cfgs) {
        check_span_lexer<char>(storage, cfg);
    }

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
    reopts::WLexerConfig wno_sep{
        .long_prefix = L"--",
        .short_prefix = L'-',
        .param_value_separator = L'\0',
        .trailing_delimiter = L"",
    };
    reopts::WLexerConfig wcfgs[] = {wgnu, wpowershell, wlong_only, wbare_kv, wno_sep};
    for (auto const& cfg : wcfgs) {
        check_span_lexer<wchar_t>(wstorage, cfg);
    }

    for (std::size_t c = 0; c < 5; ++c) {
        std::vector<int> narrow_kinds, wide_kinds;
        {
            std::vector<char const*> ptrs;
            for (auto const& s : storage) {
                ptrs.push_back(s.c_str());
            }
            reopts::detail::BasicLexer<char> lx{{ptrs.data(), ptrs.size()}, cfgs[c]};
            for (auto const& t : lx) {
                narrow_kinds.push_back(static_cast<int>(t.kind));
            }
        }
        {
            std::vector<wchar_t const*> ptrs;
            for (auto const& s : wstorage) {
                ptrs.push_back(s.c_str());
            }
            reopts::detail::BasicLexer<wchar_t> lx{{ptrs.data(), ptrs.size()}, wcfgs[c]};
            for (auto const& t : lx) {
                wide_kinds.push_back(static_cast<int>(t.kind));
            }
        }
        if (narrow_kinds != wide_kinds) {
            fail("narrow/wide kind divergence");
        }
    }
    return 0;
}
