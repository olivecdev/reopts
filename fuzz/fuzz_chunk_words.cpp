// PR fuzz harness: ChunkWordsView (char + wchar_t).
// Invariants: termination, non-empty words, source aliasing, multipass
// equality, narrow/wide agreement on ASCII.
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <string_view>
#include <vector>

#include <reopts/detail/chunk_words_view.hpp>

namespace {

[[noreturn]] void fail(char const* what) {
    std::fprintf(stderr, "INVARIANT FAILED: %s\n", what);
    std::fflush(stderr);
    __builtin_trap();
}

template <typename Char>
void check_view(std::basic_string_view<Char> id) {
    using View = reopts::detail::BasicChunkWordsView<Char>;
    View view{id};
    // Termination bound + aliasing + non-empty.
    std::size_t n = 0;
    for (auto w : view) {
        if (w.empty()) {
            fail("empty word");
        }
        if (w.data() < id.data() || w.data() + w.size() > id.data() + id.size()) {
            fail("word does not alias source");
        }
        if (++n > id.size() + 1) {
            fail("no termination");
        }
    }
    // Multipass: two begins stay equal through lockstep increments.
    auto a = view.begin();
    auto b = view.begin();
    for (;;) {
        bool ea = (a == view.end());
        bool eb = (b == view.end());
        if (ea != eb) {
            fail("multipass end mismatch");
        }
        if (ea) {
            break;
        }
        if (*a != *b) {
            fail("multipass value mismatch");
        }
        ++a;
        ++b;
    }
    // Post-increment coherence.
    auto it = view.begin();
    if (it != view.end()) {
        auto old = it++;
        (void)old;
    }
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(unsigned char const* data, unsigned long size) {
    if (size > 512) {
        size = 512;
    }
    std::string_view id{reinterpret_cast<char const*>(data), size};
    check_view<char>(id);
    // Widen ASCII bytes to wchar_t and require the same word count.
    std::vector<wchar_t> wbuf(size);
    for (unsigned long i = 0; i < size; ++i) {
        wbuf[i] = static_cast<wchar_t>(data[i]);
    }
    std::wstring_view wid{wbuf.data(), size};
    std::size_t       nn = 0, nw = 0;
    for ([[maybe_unused]] auto w : reopts::detail::BasicChunkWordsView<char>{id}) {
        ++nn;
    }
    for ([[maybe_unused]] auto w : reopts::detail::BasicChunkWordsView<wchar_t>{wid}) {
        ++nw;
    }
    if (nn != nw) {
        fail("narrow/wide word-count divergence");
    }
    check_view<wchar_t>(wid);
    return 0;
}
