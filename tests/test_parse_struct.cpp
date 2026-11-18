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

    struct FlagArgs {
        [[= reopts::No]] bool sync  = false;
        bool                 force = true;
        std::string          input;
    };

    struct FlagPosArgs {
        [[= reopts::No]] bool           flag = false;
        [[= reopts::Pos]] std::string_view file;
    };

    struct ExplicitBoolArgs {
        [[= reopts::Explicit]] [[= reopts::No]] bool sync = false;
        std::string                                     input;
    };

    struct OptBoolArgs {
        [[= reopts::No]] std::optional<bool> sync;
        std::string                          input;
    };

    struct CacheArgs {
        [[= reopts::No]] bool cache = true;
        std::string            input;
    };

    struct MultiArgs {
        std::vector<std::string> include;
        std::vector<int>         numbers;
        std::string              input;
    };

    struct ViewVecArgs {
        std::vector<std::string_view> include;
        std::string                   input;
    };

    struct PosIdArgs {
        [[=reopts::Pos]] std::vector<unsigned> ids;
        std::string                            cmd;
    };

    struct PosFileIdsArgs {
        [[=reopts::Pos]] std::string_view      file;
        [[=reopts::Pos]] std::vector<unsigned> ids;
        std::string                            cmd;
    };

    struct ShortArgs {
        [[=reopts::Short{'v'}]] bool                          verbose = false;
        [[=reopts::Short{'n'}]] int                           count   = 0;
        [[=reopts::Short{'o'}]] std::string                  output;
        [[=reopts::Alternate{"in-file"}]] std::string        input;
        [[=reopts::Short{'s'}]] [[=reopts::No]] bool         sync = true;
    };

    struct ClusterArgs {
        [[=reopts::Short{'a'}]] bool        a = false;
        [[=reopts::Short{'b'}]] bool        b = false;
        [[=reopts::Short{'I'}]] std::string inc;
        [[=reopts::Short{'v'}]] [[=reopts::Count]] int verbose = 0;
        [[=reopts::Short{'s'}]] [[=reopts::Explicit]] bool sync = false;
        std::string                         input;
    };

    struct WShortArgs {
        [[=reopts::Short{'v'}]] bool         verbose = false;
        [[=reopts::Short{'o'}]] std::wstring output;
        std::wstring                          input;
    };

    struct WMultiArgs {
        std::vector<std::wstring> include;
        std::wstring              input;
    };

    struct WViewVecArgs {
        std::vector<std::wstring_view> include;
        std::wstring                   input;
    };

    struct DateArgs {
        [[=reopts::Format{"%Y-%m-%d"}]] std::chrono::sys_days date;
        std::string                                     input;
    };

    struct WDateArgs {
        [[=reopts::Format{"%Y-%m-%d"}]] std::chrono::sys_days date;
        std::wstring                                     input;
    };

    struct TrailArgs {
        std::string                  mode;
        std::span<char const* const> rest;
    };

    struct TrailMixArgs {
        [[= reopts::Pos]] std::string_view file;
        std::string                        mode;
        std::span<char const* const>       rest;
    };

    struct WTrailArgs {
        std::wstring                     input;
        std::span<wchar_t const* const> rest;
    };

    struct WFlagArgs {
        [[= reopts::No]] bool sync = false;
        std::wstring           input;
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
        return reopts::detail::parse_struct<Struct>(span);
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

    "flag_bare_sets_true"_test = [] {
        auto res = parse<FlagArgs>({"--input=a", "--sync"});
        expect(res.has_value());
        expect(res->sync == true);
        expect(res->input == "a");
    };

    "flag_absent_keeps_default"_test = [] {
        auto res = parse<FlagArgs>({"--input=a"});
        expect(res.has_value());
        expect(res->sync == false);
        expect(res->force == true);
        expect(res->input == "a");
    };

    "flag_does_not_claim_positional"_test = [] {
        // The flag must not eat "out.txt" as a spaced value.
        auto res = parse<FlagPosArgs>({"--flag", "out.txt"});
        expect(res.has_value());
        expect(res->flag == true);
        expect(res->file == "out.txt");
    };

    "flag_rejects_inline_value"_test = [] {
        auto res = parse<FlagArgs>({"--input=a", "--sync=true"});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::InvalidFormat);
        expect(res.error().argv == "sync");
    };

    "flag_spaced_true_is_not_a_value"_test = [] {
        // No consumption: "true" stays a positional and has nowhere to go.
        auto res = parse<FlagArgs>({"--sync", "true", "--input=a"});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::TrailingArgsNotSupported);
        expect(res.error().argv == "true");
    };

    "explicit_bool_bare_is_true"_test = [] {
        auto res = parse<ExplicitBoolArgs>({"--input=a", "--sync"});
        expect(res.has_value());
        expect(res->sync == true);
    };

    "explicit_bool_inline_false"_test = [] {
        auto res = parse<ExplicitBoolArgs>({"--input=a", "--sync=false"});
        expect(res.has_value());
        expect(res->sync == false);
    };

    "explicit_bool_spaced_value"_test = [] {
        auto res = parse<ExplicitBoolArgs>({"--input=a", "--sync", "off"});
        expect(res.has_value());
        expect(res->sync == false);
    };

    "explicit_bool_bad_literal"_test = [] {
        auto res = parse<ExplicitBoolArgs>({"--input=a", "--sync=maybe"});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::InvalidFormat);
        expect(res.error().argv == "sync");
    };

    "opt_bool_absent_is_nullopt"_test = [] {
        auto res = parse<OptBoolArgs>({"--input=a"});
        expect(res.has_value());
        expect(!res->sync.has_value());
    };

    "opt_bool_bare_engages_true"_test = [] {
        auto res = parse<OptBoolArgs>({"--input=a", "--sync"});
        expect(res.has_value());
        expect(res->sync.has_value());
        expect(res->sync.value() == true);
    };

    "opt_bool_rejects_inline_value"_test = [] {
        auto res = parse<OptBoolArgs>({"--input=a", "--sync=false"});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::InvalidFormat);
        expect(res.error().argv == "sync");
    };

    "flag_cmdline_raw"_test = [] {
        auto res = reopts::detail::parse_cmdline<FlagArgs>(std::string_view{"--input=a --sync"});
        expect(res.has_value());
        expect(res->sync == true);
        expect(res->input == "a");
    };

    "negatable_negated_sets_false"_test = [] {
        auto res = parse<FlagArgs>({"--input=a", "--sync", "--no-sync"});
        expect(res.has_value());
        expect(res->sync == false);
        auto res2 = parse<FlagArgs>({"--no-sync", "--input=a"});
        expect(res2.has_value());
        expect(res2->sync == false);
    };

    "negatable_negated_rejects_value"_test = [] {
        auto res = parse<FlagArgs>({"--input=a", "--no-sync=x"});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::InvalidFormat);
        expect(res.error().argv == "no-sync");
    };

    "negation_unknown_without_annotation"_test = [] {
        // `force` is a plain bool: only the positive spelling exists.
        auto res = parse<FlagArgs>({"--input=a", "--no-force"});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::InvalidParam);
        expect(res.error().argv == "no-force");
    };

    "negatable_does_not_claim_positional"_test = [] {
        auto res = parse<FlagPosArgs>({"--no-flag", "out.txt"});
        expect(res.has_value());
        expect(res->flag == false);
        expect(res->file == "out.txt");
    };

    "explicit_negatable_negated"_test = [] {
        auto res = parse<ExplicitBoolArgs>({"--input=a", "--no-sync"});
        expect(res.has_value());
        expect(res->sync == false);
    };

    "explicit_negatable_negated_rejects_value"_test = [] {
        auto res = parse<ExplicitBoolArgs>({"--input=a", "--no-sync=false"});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::InvalidFormat);
        expect(res.error().argv == "no-sync");
    };

    "explicit_negatable_negated_leaves_spaced_alone"_test = [] {
        auto res = parse<ExplicitBoolArgs>({"--no-sync", "false", "--input=a"});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::TrailingArgsNotSupported);
        expect(res.error().argv == "false");
    };

    "opt_bool_negatable_negated"_test = [] {
        auto res = parse<OptBoolArgs>({"--input=a", "--no-sync"});
        expect(res.has_value());
        expect(res->sync.has_value());
        expect(res->sync.value() == false);
    };

    "default_true_negatable"_test = [] {
        auto absent = parse<CacheArgs>({"--input=a"});
        expect(absent.has_value());
        expect(absent->cache == true);
        auto off = parse<CacheArgs>({"--input=a", "--no-cache"});
        expect(off.has_value());
        expect(off->cache == false);
        auto on = parse<CacheArgs>({"--input=a", "--no-cache", "--cache"});
        expect(on.has_value());
        expect(on->cache == true);
    };

    "vector_repeat_mixed"_test = [] {
        auto res = parse<MultiArgs>({"--input=a", "--include=x", "--include", "y", "--include=z"});
        expect(res.has_value());
        expect(res->include == std::vector<std::string>{"x", "y", "z"});
        expect(res->numbers.empty());
    };

    "vector_absent_is_empty"_test = [] {
        auto res = parse<MultiArgs>({"--input=a"});
        expect(res.has_value());
        expect(res->include.empty());
        expect(res->numbers.empty());
    };

    "vector_bad_element"_test = [] {
        auto res = parse<MultiArgs>({"--input=a", "--numbers=1", "--numbers=x"});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::InvalidFormat);
        expect(res.error().argv == "numbers");
    };

    "vector_string_view_borrows"_test = [] {
        auto res = parse<ViewVecArgs>({"--input=a", "--include=x", "--include", "y"});
        expect(res.has_value());
        expect(res->include == std::vector<std::string_view>{"x", "y"});
        expect(res->input == "a");
    };

    "vector_string_view_absent_is_empty"_test = [] {
        auto res = parse<ViewVecArgs>({"--input=a"});
        expect(res.has_value());
        expect(res->include.empty());
    };

    "positional_vector_accumulates"_test = [] {
        // Taskwarrior-style ID lists: bare positionals collect in order.
        auto res = parse<PosIdArgs>({"1", "2", "3", "--cmd=mod"});
        expect(res.has_value());
        expect(res->ids == std::vector<unsigned>{1u, 2u, 3u});
        expect(res->cmd == "mod");
    };

    "positional_vector_after_scalar"_test = [] {
        auto res = parse<PosFileIdsArgs>({"a.txt", "1", "2", "--cmd=mod"});
        expect(res.has_value());
        expect(res->file == "a.txt");
        expect(res->ids == std::vector<unsigned>{1u, 2u});
        expect(res->cmd == "mod");
    };

    "positional_vector_bad_element"_test = [] {
        auto res = parse<PosIdArgs>({"1", "x", "--cmd=mod"});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::InvalidFormat);
        expect(res.error().argv == "x");
    };

    "positional_vector_absent_is_empty"_test = [] {
        auto res = parse<PosIdArgs>({"--cmd=mod"});
        expect(res.has_value());
        expect(res->ids.empty());
    };

    "short_flag_and_values"_test = [] {
        auto res = parse<ShortArgs>({"-v", "-n", "3", "-o", "out", "--input=f"});
        expect(res.has_value());
        expect(res->verbose == true);
        expect(res->count == 3);
        expect(res->output == "out");
        expect(res->input == "f");
    };

    "short_equals_value"_test = [] {
        auto res = parse<ShortArgs>({"-n=5", "-o=out", "--input=f", "-s"});
        expect(res.has_value());
        expect(res->count == 5);
        expect(res->output == "out");
        expect(res->sync == true);
    };

    "short_flag_rejects_value"_test = [] {
        auto res = parse<ShortArgs>({"-v=x", "-n", "1", "-o", "o", "--input=f"});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::InvalidFormat);
        expect(res.error().argv == "v");
    };

    "unknown_short"_test = [] {
        auto res = parse<ShortArgs>({"-x", "-n", "1", "-o", "o", "--input=f"});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::InvalidParam);
        expect(res.error().argv == "x");
    };

    "short_negatable_stays_positive"_test = [] {
        auto res = parse<ShortArgs>({"-s", "-n", "1", "-o", "o", "--input=f"});
        expect(res.has_value());
        expect(res->sync == true);
        auto res2 = parse<ShortArgs>({"--no-sync", "-n", "1", "-o", "o", "--input=f"});
        expect(res2.has_value());
        expect(res2->sync == false);
    };

    "alternate_long_spelling"_test = [] {
        auto res = parse<ShortArgs>({"-n", "1", "-o", "o", "--in-file=f"});
        expect(res.has_value());
        expect(res->input == "f");
    };

    "cluster_flags"_test = [] {
        auto res = parse<ClusterArgs>({"-ab", "--inc=z", "--input=x"});
        expect(res.has_value());
        expect(res->a && res->b);
    };

    "cluster_trailing_value"_test = [] {
        auto res = parse<ClusterArgs>({"-aIx", "--input=y"});
        expect(res.has_value());
        expect(res->a && res->inc == "x");
        auto res2 = parse<ClusterArgs>({"-aI", "/path", "--input=y"});
        expect(res2.has_value());
        expect(res2->a && res2->inc == "/path");
    };

    "cluster_counter"_test = [] {
        auto res = parse<ClusterArgs>({"-vvv", "--inc=z", "--input=y"});
        expect(res.has_value());
        expect(res->verbose == 3);
    };

    "cluster_explicit_bool_stays_presence"_test = [] {
        auto res = parse<ClusterArgs>({"-vs", "--inc=z", "--input=y"});
        expect(res.has_value());
        expect(res->verbose == 1 && res->sync == true);
        // Bundles steal nothing: `true` stays positional and errors loudly.
        auto res2 = parse<ClusterArgs>({"-vs", "--inc=z", "true", "--input=y"});
        expect(!res2.has_value());
        expect(res2.error().code == reopts::ParseErrc::TrailingArgsNotSupported);
    };

    "cluster_value_taker_wins"_test = [] {
        // `a` is a declared short, but the value-taker consumes the rest
        // of the token instead of bundling: `-Ia` is `I="a"`, not `a=true`.
        auto res = parse<ClusterArgs>({"-Ia", "--input=y"});
        expect(res.has_value());
        expect(res->inc == "a");
        expect(res->a == false);
    };

    "cluster_unknown_char"_test = [] {
        auto res = parse<ClusterArgs>({"-ax", "--inc=z", "--input=y"});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::InvalidParam);
        expect(res.error().argv == "x");
    };

    "cluster_equals_rejected"_test = [] {
        auto res = parse<ClusterArgs>({"-an=5", "--inc=z", "--input=y"});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::InvalidFormat);
        expect(res.error().argv == "an");
    };

    "single_explicit_short_value"_test = [] {
        auto res = parse<ClusterArgs>({"-s=false", "--inc=z", "--input=y"});
        expect(res.has_value());
        expect(res->sync == false);
    };

    "chrono_happy"_test = [] {
        using namespace std::chrono;
        auto res = parse<DateArgs>({"--input=a", "--date=2026-11-18"});
        expect(res.has_value());
        expect(res->date == sys_days{year_month_day{year{2026}, month{11}, day{18}}});
        auto res2 = parse<DateArgs>({"--date", "2026-11-18", "--input=a"});
        expect(res2.has_value());
        expect(res2->date == sys_days{year_month_day{year{2026}, month{11}, day{18}}});
    };

    "chrono_bad_month"_test = [] {
        auto res = parse<DateArgs>({"--input=a", "--date=2026-13-01"});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::InvalidFormat);
        expect(res.error().argv == "date");
    };

    "chrono_trailing_junk"_test = [] {
        auto res = parse<DateArgs>({"--input=a", "--date=2026-11-18xyz"});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::InvalidFormat);
        expect(res.error().argv == "date");
    };

    "span_captures_remainder"_test = [] {
        auto res = parse<TrailArgs>({"--mode=x", "--", "a", "b"});
        expect(res.has_value());
        expect(res->mode == "x");
        expect(res->rest.size() == 2ul);
        expect(std::string_view{res->rest[0]} == "a");
        expect(std::string_view{res->rest[1]} == "b");
    };

    "span_empty_without_delimiter"_test = [] {
        auto res = parse<TrailArgs>({"--mode=x"});
        expect(res.has_value());
        expect(res->rest.empty());
    };

    "span_empty_delimiter_only"_test = [] {
        auto res = parse<TrailArgs>({"--mode=x", "--"});
        expect(res.has_value());
        expect(res->rest.empty());
    };

    "span_pre_delimiter_positional_still_errors"_test = [] {
        auto res = parse<TrailArgs>({"--mode=x", "a"});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::TrailingArgsNotSupported);
        expect(res.error().argv == "a");
    };

    "span_mixed_with_positional"_test = [] {
        auto res = parse<TrailMixArgs>({"a.txt", "--mode=x", "--", "b", "c"});
        expect(res.has_value());
        expect(res->file == "a.txt");
        expect(res->mode == "x");
        expect(res->rest.size() == 2ul);
        expect(std::string_view{res->rest[0]} == "b");
        expect(std::string_view{res->rest[1]} == "c");
    };

    "span_cmdline_no_capture"_test = [] {
        // No argv to borrow from: the remainder stays an error, loudly.
        auto res = reopts::detail::parse_cmdline<TrailArgs>(std::string_view{"--mode=x -- a b"});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::TrailingArgsNotSupported);
        expect(res.error().argv == "a");
    };

    "span_cmdline_empty_ok"_test = [] {
        auto res = reopts::detail::parse_cmdline<TrailArgs>(std::string_view{"--mode=x"});
        expect(res.has_value());
        expect(res->rest.empty());
    };

    "parse_allocates_no_heap"_test = [] {
        // Stack array, not the vector-based helper: the helper itself allocates.
        char const*                  argv[] = {"--input=hello", "--count=42"};
        std::span<char const* const> span{argv, 2};
        // Warm up one-time static init outside the counting window.
        auto                         warm = reopts::detail::parse_struct<ViewArgs>(span);
        expect(warm.has_value());

        g_count_allocs = true;
        g_alloc_count  = 0;
        auto res       = reopts::detail::parse_struct<ViewArgs>(span);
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
            auto res = reopts::detail::parse_struct<WServerArgs>(span);
            expect(res.has_value());
            expect(res->input_path == L"data.csv");
            expect(res->count == 42);
        }
        // Spaced wide values, including a quoted space (grouping quotes stripped).
        {
            auto res = reopts::detail::parse_cmdline<WServerArgs>(
                std::wstring_view{L"--input-path \"my data.csv\" --count=7"});
            expect(res.has_value());
            expect(res->input_path == L"my data.csv");
            expect(res->count == 7);
        }
        // Wide unknown param borrows the offending wide argv.
        {
            wchar_t const*             wargv[] = {L"--input-path=a", L"--bogus=x"};
            std::span<wchar_t const* const> span{wargv, 2};
            auto res = reopts::detail::parse_struct<WServerArgs>(span);
            expect(!res.has_value());
            expect(res.error().code == reopts::ParseErrc::InvalidParam);
            expect(res.error().argv == L"bogus");
        }
        // Wide presence-only bool flag.
        {
            wchar_t const*                  wargv[] = {L"--sync", L"--input=a"};
            std::span<wchar_t const* const> span{wargv, 2};
            auto res = reopts::detail::parse_struct<WFlagArgs>(span);
            expect(res.has_value());
            expect(res->sync == true);
            expect(res->input == L"a");
        }
        // Wide negated bool flag.
        {
            wchar_t const*                  wargv[] = {L"--no-sync", L"--input=a"};
            std::span<wchar_t const* const> span{wargv, 2};
            auto res = reopts::detail::parse_struct<WFlagArgs>(span);
            expect(res.has_value());
            expect(res->sync == false);
            expect(res->input == L"a");
        }
        // Wide repeated option.
        {
            wchar_t const* wargv[] = {L"--include=a", L"--include=b", L"--input=c"};
            std::span<wchar_t const* const> span{wargv, 3};
            auto res = reopts::detail::parse_struct<WMultiArgs>(span);
            expect(res.has_value());
            expect(res->include == std::vector<std::wstring>{L"a", L"b"});
            expect(res->input == L"c");
        }
        // Wide repeated borrowed views (wmain style).
        {
            wchar_t const* wargv[] = {L"--include=a", L"--include", L"b", L"--input=c"};
            std::span<wchar_t const* const> span{wargv, 4};
            auto res = reopts::detail::parse_struct<WViewVecArgs>(span);
            expect(res.has_value());
            expect(res->include == std::vector<std::wstring_view>{L"a", L"b"});
            expect(res->input == L"c");
        }
        // Wide short flag and spaced short value.
        {
            wchar_t const* wargv[] = {L"-v", L"-o", L"out", L"--input=x"};
            std::span<wchar_t const* const> span{wargv, 4};
            auto res = reopts::detail::parse_struct<WShortArgs>(span);
            expect(res.has_value());
            expect(res->verbose == true);
            expect(res->output == L"out");
            expect(res->input == L"x");
        }
        // Wide short bundle ending in a value-taker with lookahead.
        {
            wchar_t const* wargv[] = {L"-vo", L"out", L"--input=x"};
            std::span<wchar_t const* const> span{wargv, 3};
            auto res = reopts::detail::parse_struct<WShortArgs>(span);
            expect(res.has_value());
            expect(res->verbose == true);
            expect(res->output == L"out");
        }
        // Wide chrono value.
        {
            using namespace std::chrono;
            wchar_t const*                  wargv[] = {L"--date=2026-11-18", L"--input=a"};
            std::span<wchar_t const* const> span{wargv, 2};
            auto res = reopts::detail::parse_struct<WDateArgs>(span);
            expect(res.has_value());
            expect(res->date == sys_days{year_month_day{year{2026}, month{11}, day{18}}});
        }
        // Wide trailing-args capture.
        {
            wchar_t const* wargv[] = {L"--input=a", L"--", L"x"};
            std::span<wchar_t const* const> span{wargv, 3};
            auto res = reopts::detail::parse_struct<WTrailArgs>(span);
            expect(res.has_value());
            expect(res->input == L"a");
            expect(res->rest.size() == 1ul);
            expect(std::wstring_view{res->rest[0]} == L"x");
        }
    };

    return 0;
}
