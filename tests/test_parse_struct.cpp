#include <boost/ut.hpp>
#include <cstdlib>
#include <expected>
#include <initializer_list>
#include <new>
#include <reopts/reopts.hpp>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace {
    bool        g_count_allocs = false;
    std::size_t g_alloc_count  = 0;
} // namespace

void* operator new(std::size_t n) {
    if (g_count_allocs) {
        ++g_alloc_count;
    }
    if (void* p = std::malloc(n)) {
        return p;
    }
    throw std::bad_alloc{};
}

void* operator new[](std::size_t n) {
    if (g_count_allocs) {
        ++g_alloc_count;
    }
    if (void* p = std::malloc(n)) {
        return p;
    }
    throw std::bad_alloc{};
}

void operator delete(void* p) noexcept { std::free(p); }

void operator delete(void* p, std::size_t) noexcept { std::free(p); }

void operator delete[](void* p) noexcept { std::free(p); }

void operator delete[](void* p, std::size_t) noexcept { std::free(p); }

namespace {
    struct ServerArgs {
        std::string input_path;
        int         count;
    };

    struct CopyArgs {
        [[= reopts::Pos]] std::string_view src;
        [[= reopts::Pos]] std::string_view dst;
        std::string                        mode;
    };

    // Non-owning members only, so a successful parse needs no heap at all.
    struct ViewArgs {
        std::string_view input;
        int              count;
    };

    struct CounterArgs {
        [[= reopts::Count]] int verbosity = 0;
        std::string             input;
    };

    struct VerboseCopy {
        [[= reopts::Count]] int            verbosity = 0;
        [[= reopts::Pos]] std::string_view src;
        [[= reopts::Pos]] std::string_view dst;
    };

    struct WServerArgs {
        std::wstring input_path;
        int          count = 0;
    };

    template <typename Struct>
    [[nodiscard]]
    std::expected<Struct, reopts::ParseError> parse(std::initializer_list<char const*> argv) {
        std::vector<char const*>     storage{argv};
        std::span<char const* const> span{storage.data(), storage.size()};
        return reopts::parse_struct<Struct>(span);
    }
} // namespace

int main() {
    using namespace boost::ut;
    using namespace boost::ut::literals;

    "named_required_happy"_test = [] {
        auto res = parse<ServerArgs>({"--input-path=data.csv", "--count=42"});
        expect(res.has_value());
        expect(res->input_path == "data.csv");
        expect(res->count == 42);
        // Order-independent.
        auto res2 = parse<ServerArgs>({"--count=7", "--input-path=a.txt"});
        expect(res2.has_value());
        expect(res2->input_path == "a.txt");
        expect(res2->count == 7);
    };

    "named_unknown_param"_test = [] {
        auto res = parse<ServerArgs>({"--input-path=a", "--bogus=x"});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::InvalidParam);
        expect(res.error().argv == "bogus");
    };

    "named_missing_required"_test = [] {
        auto res = parse<ServerArgs>({"--count=1"});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::MissingRequiredParam);
        expect(res.error().argv == "input-path");
    };

    "named_invalid_format"_test = [] {
        auto res = parse<ServerArgs>({"--input-path=a", "--count=abc"});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::InvalidFormat);
        expect(res.error().argv == "count");
    };

    "named_partial_number_rejected"_test = [] {
        auto res = parse<ServerArgs>({"--input-path=a", "--count=42x"});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::InvalidFormat);
        expect(res.error().argv == "count");
    };

    "named_empty_args"_test = [] {
        auto res = parse<ServerArgs>({});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::NoArguments);
    };

    "named_explicit_empty"_test = [] {
        auto res = parse<ServerArgs>({"--input-path=", "--count=1"});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::EmptyValue);
        expect(res.error().argv == "input-path");
    };

    "named_spaced_value_happy"_test = [] {
        auto res = parse<ServerArgs>({"--input-path", "data.csv", "--count", "42"});
        expect(res.has_value());
        expect(res->input_path == "data.csv");
        expect(res->count == 42);
    };

    "named_spaced_mixed_inline"_test = [] {
        auto res = parse<ServerArgs>({"--count=7", "--input-path", "a.txt"});
        expect(res.has_value());
        expect(res->input_path == "a.txt");
        expect(res->count == 7);
    };

    "positional_happy"_test = [] {
        auto res = parse<CopyArgs>({"a.txt", "b.txt", "--mode=fast"});
        expect(res.has_value());
        expect(res->src == "a.txt");
        expect(res->dst == "b.txt");
        expect(res->mode == "fast");
    };

    "positional_mixed_order"_test = [] {
        auto res = parse<CopyArgs>({"--mode=fast", "a.txt", "b.txt"});
        expect(res.has_value());
        expect(res->src == "a.txt");
        expect(res->dst == "b.txt");
        expect(res->mode == "fast");
    };

    "positional_after_delimiter"_test = [] {
        auto res = parse<CopyArgs>({"--mode=fast", "--", "a.txt", "b.txt"});
        expect(res.has_value());
        expect(res->src == "a.txt");
        expect(res->dst == "b.txt");
    };

    "positional_missing"_test = [] {
        auto res = parse<CopyArgs>({"a.txt", "--mode=fast"});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::MissingRequiredParam);
    };

    "positional_extra"_test = [] {
        auto res = parse<CopyArgs>({"a.txt", "b.txt", "c.txt", "--mode=fast"});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::TrailingArgsNotSupported);
        expect(res.error().argv == "c.txt");
    };

    "positional_named_never_fills_positional"_test = [] {
        auto res = parse<CopyArgs>({"a.txt", "b.txt", "--mode=fast", "--src=x"});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::InvalidParam);
        expect(res.error().argv == "src");
    };

    "spaced_value_not_stolen_by_positional"_test = [] {
        // Without the join, "fast" would fill dst and "b.txt" would be extra.
        auto res = parse<CopyArgs>({"a.txt", "--mode", "fast", "b.txt"});
        expect(res.has_value());
        expect(res->src == "a.txt");
        expect(res->dst == "b.txt");
        expect(res->mode == "fast");
    };

    "spaced_missing_at_end"_test = [] {
        auto res = parse<ServerArgs>({"--input-path=a", "--count"});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::EmptyValue);
        expect(res.error().argv == "count");
    };

    "spaced_next_is_named"_test = [] {
        auto res = parse<ServerArgs>({"--input-path", "--count=1"});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::EmptyValue);
        expect(res.error().argv == "input-path");
    };

    "spaced_explicit_empty_does_not_claim"_test = [] {
        // The inline `=` pins the value to empty; the next token is not consumed.
        auto res = parse<ServerArgs>({"--input-path=", "stray", "--count=1"});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::EmptyValue);
        expect(res.error().argv == "input-path");
    };

    "spaced_negative_number"_test = [] {
        // `-5` lexes as Positional (numbers first), so the parser can claim it.
        auto res = parse<ServerArgs>({"--input-path=a", "--count", "-5"});
        expect(res.has_value());
        expect(res->count == -5);
    };

    "spaced_invalid_format"_test = [] {
        auto res = parse<ServerArgs>({"--input-path=a", "--count", "abc"});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::InvalidFormat);
        expect(res.error().argv == "count");
    };

    "counter_absent_is_zero_and_optional"_test = [] {
        // An unseen counter is not a MissingRequiredParam: it keeps its default.
        auto res = parse<CounterArgs>({"--input=a"});
        expect(res.has_value());
        expect(res->verbosity == 0);
        expect(res->input == "a");
    };

    "counter_single"_test = [] {
        auto res = parse<CounterArgs>({"--input=a", "--verbosity"});
        expect(res.has_value());
        expect(res->verbosity == 1);
    };

    "counter_repeated_interleaved"_test = [] {
        auto res = parse<CounterArgs>({"--verbosity", "--input=a", "--verbosity", "--verbosity"});
        expect(res.has_value());
        expect(res->verbosity == 3);
        expect(res->input == "a");
    };

    "counter_does_not_claim_positional"_test = [] {
        // The counter must not eat "a.txt" as a spaced value.
        auto res = parse<VerboseCopy>({"--verbosity", "a.txt", "b.txt"});
        expect(res.has_value());
        expect(res->verbosity == 1);
        expect(res->src == "a.txt");
        expect(res->dst == "b.txt");
    };

    "counter_rejects_inline_value"_test = [] {
        auto res = parse<CounterArgs>({"--input=a", "--verbosity=2"});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::InvalidFormat);
        expect(res.error().argv == "verbosity");
    };

    "counter_rejects_explicit_empty"_test = [] {
        auto res = parse<CounterArgs>({"--input=a", "--verbosity="});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::InvalidFormat);
        expect(res.error().argv == "verbosity");
    };

    "parse_allocates_no_heap"_test = [] {
        // Stack array, not the vector-based helper: the helper itself allocates.
        char const*                  argv[] = {"--input=hello", "--count=42"};
        std::span<char const* const> span{argv, 2};
        // Warm up one-time static init outside the counting window.
        auto                         warm = reopts::parse_struct<ViewArgs>(span);
        expect(warm.has_value());

        g_count_allocs = true;
        g_alloc_count  = 0;
        auto res       = reopts::parse_struct<ViewArgs>(span);
        g_count_allocs = false;

        expect(res.has_value());
        expect(res->input == "hello");
        expect(res->count == 42);
        expect(g_alloc_count == 0ul);
    };

    "wide_argv_and_cmdline"_test = [] {
        // wmain style: wchar_t argv array, same GNU alphabet, ASCII names.
        {
            wchar_t const*             wargv[] = {L"--input-path=data.csv", L"--count=42"};
            std::span<wchar_t const* const> span{wargv, 2};
            auto res = reopts::parse_struct<WServerArgs>(span);
            expect(res.has_value());
            expect(res->input_path == L"data.csv");
            expect(res->count == 42);
        }
        // Spaced wide values, including a quoted space (grouping quotes stripped).
        {
            auto res = reopts::parse_cmdline<WServerArgs>(
                std::wstring_view{L"--input-path \"my data.csv\" --count=7"});
            expect(res.has_value());
            expect(res->input_path == L"my data.csv");
            expect(res->count == 7);
        }
        // Wide unknown param borrows the offending wide argv.
        {
            wchar_t const*             wargv[] = {L"--input-path=a", L"--bogus=x"};
            std::span<wchar_t const* const> span{wargv, 2};
            auto res = reopts::parse_struct<WServerArgs>(span);
            expect(!res.has_value());
            expect(res.error().code == reopts::ParseErrc::InvalidParam);
            expect(res.error().argv == L"bogus");
        }
    };

    return 0;
}
