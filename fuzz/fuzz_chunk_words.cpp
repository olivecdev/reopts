#include <algorithm>
#include <cassert>
#include <cstdint>
#include <print>
#include <reopts/detail/chunk_words_view.hpp>
#include <string_view>
#include <vector>

namespace {

    [[noreturn]]
    void fail(char const* what) {
        std::println(stderr, "INVARIANT FAILED: {}", what);
        __builtin_trap();
    }

    template <typename Char>
    void check_chunk_words_invariants(std::basic_string_view<Char> source) {
        using View = reopts::detail::BasicChunkWordsView<Char>;
        View view{source};
        auto words_terminate_alias_and_stay_nonempty = [&] {
            std::size_t word_count = 0;
            for (auto w : view) {
                if (w.empty()) {
                    fail("empty word");
                }
                if (w.data() < source.data() ||
                    w.data() + w.size() > source.data() + source.size()) {
                    fail("word does not alias source");
                }
                if (++word_count > source.size() + 1) {
                    fail("no termination");
                }
            }
        };
        words_terminate_alias_and_stay_nonempty();
        auto multipass_iterators_stay_equal = [&] {
            auto first_pass  = view.begin();
            auto second_pass = view.begin();
            for (;;) {
                bool const first_ended  = (first_pass == view.end());
                bool const second_ended = (second_pass == view.end());
                if (first_ended != second_ended) {
                    fail("multipass end mismatch");
                }
                if (first_ended) {
                    break;
                }
                if (*first_pass != *second_pass) {
                    fail("multipass value mismatch");
                }
                ++first_pass;
                ++second_pass;
            }
        };
        multipass_iterators_stay_equal();
        auto post_increment_stays_coherent = [&] {
            auto it = view.begin();
            if (it != view.end()) {
                auto previous = it++;
                (void)previous;
            }
        };
        post_increment_stays_coherent();
    }

} // namespace

extern "C" int LLVMFuzzerTestOneInput(unsigned char const* data, unsigned long size) {
    constexpr unsigned long kMaxSource = 512;
    size                               = std::min(size, kMaxSource);
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
    std::string_view const source{reinterpret_cast<char const*>(data), size};
    check_chunk_words_invariants<char>(source);
    std::vector<wchar_t> wide_buf(size);
    for (unsigned long i = 0; i < size; ++i) {
        wide_buf[i] = static_cast<wchar_t>(data[i]);
    }
    std::wstring_view const wide_source{wide_buf.data(), size};
    std::size_t             narrow_word_count = 0;
    std::size_t             wide_word_count   = 0;
    for ([[maybe_unused]]
         auto w : reopts::detail::BasicChunkWordsView<char>{source}) {
        ++narrow_word_count;
    }
    for ([[maybe_unused]]
         auto w : reopts::detail::BasicChunkWordsView<wchar_t>{wide_source}) {
        ++wide_word_count;
    }
    if (narrow_word_count != wide_word_count) {
        fail("narrow/wide word-count divergence");
    }
    check_chunk_words_invariants<wchar_t>(wide_source);
    return 0;
}
