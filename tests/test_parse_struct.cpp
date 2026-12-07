#include <boost/ut.hpp>
#include <chrono>
#include <cstdlib>
#include <expected>
#include <filesystem>
#include <initializer_list>
#include <locale>
#include <memory_resource>
#include <new>
#include <reopts/reopts.hpp>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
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

    struct StrictEmptyArgs {
        std::optional<std::string>                          name;
        [[= reopts::AllowEmpty]] std::optional<std::string> nick;
    };

    struct LenientEmptyArgs {
        [[= reopts::AllowEmpty]] std::optional<std::string> name;
        [[= reopts::AllowEmpty]] std::optional<std::string> nick;
    };

    struct StrictVectorArgs {
        std::vector<std::string> tags;
    };

    struct LenientVectorArgs {
        [[= reopts::AllowEmpty]] std::vector<std::string> tags;
    };

    struct StrictDurationArgs {
        std::optional<std::chrono::seconds> wait;
        std::string                         input;
    };

    struct LenientDurationArgs {
        [[= reopts::AllowEmpty]] std::optional<std::chrono::seconds> wait;
        std::string                                                  input;
    };

    struct LenientStringArgs {
        [[= reopts::AllowEmpty]] std::string input;
        int                                  count;
    };

    struct OnceScalarArgs {
        [[= reopts::Once]] std::string input;
        int                            count;
    };

    struct OnceFlagArgs {
        [[= reopts::Once]] bool verbose = false;
        std::string             input;
    };

    struct OnceVecArgs {
        [[= reopts::Once]] std::vector<std::string> include;
        std::string                                 input;
    };

    struct OnceAliasArgs {
        [[= reopts::Alternate{"in-file"}]][[= reopts::Once]] std::string input;
        std::string                                                      mode;
    };

    struct NonOwningViewArgs {
        std::string_view input;
        int              count;
    };

    struct CounterArgs {
        [[= reopts::Count]] int verbosity = 0;
        std::string             input     = {};
    };

    struct VerboseCopy {
        [[= reopts::Count]] int            verbosity = 0;
        [[= reopts::Pos]] std::string_view src;
        [[= reopts::Pos]] std::string_view dst;
    };

    struct FlagArgs {
        [[= reopts::No]] bool sync  = false;
        bool                  force = true;
        std::string           input;
    };

    struct FlagPosArgs {
        [[= reopts::No]] bool              flag = false;
        [[= reopts::Pos]] std::string_view file;
    };

    struct ExplicitBoolArgs {
        [[= reopts::Explicit]][[= reopts::No]] bool sync = false;
        std::string                                 input;
    };

    struct OptBoolArgs {
        [[= reopts::No]] std::optional<bool> sync;
        std::string                          input;
    };

    struct CacheArgs {
        [[= reopts::No]] bool cache = true;
        std::string           input;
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
        [[= reopts::Pos]] std::vector<unsigned> ids;
        std::string                             cmd;
    };

    struct PosFileIdsArgs {
        [[= reopts::Pos]] std::string_view      file;
        [[= reopts::Pos]] std::vector<unsigned> ids;
        std::string                             cmd;
    };

    struct ShortArgs {
        [[= reopts::Short{'v'}]] bool                  verbose = false;
        [[= reopts::Short{'n'}]] int                   count   = 0;
        [[= reopts::Short{'o'}]] std::string           output;
        [[= reopts::Alternate{"in-file"}]] std::string input;
        [[= reopts::Short{'s'}]][[= reopts::No]] bool  sync = true;
    };

    struct ClusterArgs {
        [[= reopts::Short{'a'}]] bool                       a = false;
        [[= reopts::Short{'b'}]] bool                       b = false;
        [[= reopts::Short{'I'}]] std::string                inc;
        [[= reopts::Short{'v'}]][[= reopts::Count]] int     verbose = 0;
        [[= reopts::Short{'s'}]][[= reopts::Explicit]] bool sync    = false;
        std::string                                         input;
    };

    struct WShortArgs {
        [[= reopts::Short{'v'}]] bool         verbose = false;
        [[= reopts::Short{'o'}]] std::wstring output;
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
        [[= reopts::Format{"%Y-%m-%d"}]] std::chrono::sys_days date;
        std::string                                            input;
    };

    struct WDateArgs {
        [[= reopts::Format{"%Y-%m-%d"}]] std::chrono::sys_days date;
        std::wstring                                           input;
    };

    struct DurationArgs {
        std::chrono::milliseconds timeout;
        std::string               input;
    };

    struct OptDurationArgs {
        std::optional<std::chrono::seconds> wait;
        std::string                         input;
    };

    struct VecDurationArgs {
        std::vector<std::chrono::milliseconds> timeout;
        std::string                            input;
    };

    struct WDurationArgs {
        std::chrono::milliseconds timeout;
        std::wstring              input;
    };

    struct U64DurationArgs {
        std::chrono::duration<unsigned long long, std::milli> timeout;
        std::string                                           input;
    };

    struct NanosArgs {
        std::chrono::nanoseconds timeout;
        std::string              input;
    };

    struct FDurationArgs {
        std::chrono::duration<double, std::milli> timeout;
        std::string                               input;
    };

    struct WeekdayArgs {
        std::chrono::weekday day;
        std::string          input;
    };

    struct DefaultDateArgs {
        std::chrono::sys_days date;
        std::string           input;
    };

    struct WDefaultDateArgs {
        std::chrono::sys_days date;
        std::wstring          input;
    };

    struct PmrVectorsLikeDefaultArgs {
        std::pmr::vector<int>                  tags;
        std::pmr::vector<std::optional<int>>   maybe_nums;
        std::pmr::vector<std::chrono::seconds> timeouts;
        std::string                            input;
    };

    struct DefaultStampArgs {
        std::chrono::sys_seconds stamp;
        std::string              input;
    };

    struct OverrideDateArgs {
        [[= reopts::Format{"%d.%m.%Y"}]] std::chrono::sys_days date;
        std::string                                            input;
    };

    struct YmdArgs {
        std::chrono::year_month_day ymd;
        std::string                 input;
    };

    struct PathArgs {
        std::filesystem::path input;
        std::string           mode;
    };

    struct WPathArgs {
        std::filesystem::path input;
        std::wstring          mode;
    };

    struct OptPathArgs {
        std::optional<std::filesystem::path> input;
        std::string                          mode;
    };

    struct UlidStandin {
        std::string text;

        bool operator==(UlidStandin const& other) const { return text == other.text; }
    };

    constexpr bool is_crockford(char c) {
        return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'H') || (c >= 'J' && c <= 'K') ||
               (c >= 'M' && c <= 'N') || (c >= 'P' && c <= 'T') || (c >= 'V' && c <= 'Z');
    }

    struct UlidStandinArgs {
        UlidStandin id;
        std::string input;
    };

    struct OptUlidStandinArgs {
        std::optional<UlidStandin> id;
        std::string                input;
    };

    struct LenientUlidStandinArgs {
        [[= reopts::AllowEmpty]] std::optional<UlidStandin> id;
        std::string                                         input;
    };

    struct LenientVecOptArgs {
        [[= reopts::AllowEmpty]] std::pmr::vector<std::optional<int>> maybe_nums;
        std::string                                                   input;
    };

    struct VecUlidStandinArgs {
        std::vector<UlidStandin> id;
        std::string              input;
    };

    struct WUlidStandinArgs {
        UlidStandin  id;
        std::wstring input;
    };

    struct BadSentinel {
        std::string text;
    };

    struct BadSentinelArgs {
        BadSentinel v;
        std::string input;
    };

    struct PowerArgs {
        int                   port;
        bool                  verbose = false;
        [[= reopts::No]] bool sync    = true;
        std::string           input;
    };

    struct PsAdd {
        std::string file = {};
    };

    struct[[= reopts::Alternate{"rm"}]] PsRemove {
        std::string file;
    };

    struct PowerTool {
        std::variant<PsAdd, PsRemove> cmd;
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
        std::wstring                    input;
        std::span<wchar_t const* const> rest;
    };

    struct WFlagArgs {
        [[= reopts::No]] bool sync = false;
        std::wstring          input;
    };

    struct WServerArgs {
        std::wstring input_path;
        int          count = 0;
    };

    enum class Format { Json, Yaml };

    struct FormatArgs {
        std::optional<Format> format;
    };

    template <typename Struct>
    class OwnedParseResult {
      public:
        OwnedParseResult(
            std::vector<char const*> storage, std::expected<Struct, reopts::ParseError> result
        ) : storage_(std::move(storage)), result_(std::move(result)) {}

        OwnedParseResult(OwnedParseResult const&)            = delete;
        OwnedParseResult& operator=(OwnedParseResult const&) = delete;
        OwnedParseResult(OwnedParseResult&&)                 = default;
        OwnedParseResult& operator=(OwnedParseResult&&)      = default;

        [[nodiscard]]
        bool has_value() const noexcept {
            return result_.has_value();
        }

        explicit operator bool() const noexcept { return has_value(); }

        Struct& operator*() { return *result_; }

        Struct const& operator*() const { return *result_; }

        Struct* operator->() { return &*result_; }

        Struct const* operator->() const { return &*result_; }

        Struct& value() & { return result_.value(); }

        Struct const& value() const& { return result_.value(); }

        reopts::ParseError& error() & { return result_.error(); }

        reopts::ParseError const& error() const& { return result_.error(); }

      private:
        std::vector<char const*>                  storage_;
        std::expected<Struct, reopts::ParseError> result_;
    };

    template <typename Struct>
    [[nodiscard]]
    OwnedParseResult<Struct> parse(std::initializer_list<char const*> argv) {
        std::vector<char const*>     storage{argv};
        std::span<char const* const> span{storage.data(), storage.size()};
        auto                         result = reopts::detail::parse_struct<Struct>(span);
        return OwnedParseResult<Struct>{std::move(storage), std::move(result)};
    }
} // namespace

template <>
struct reopts::value_parser<UlidStandin, char> {
    static std::expected<UlidStandin, reopts::ParseErrc> parse(std::string_view text) {
        if (text.size() != 26) {
            return std::unexpected(reopts::ParseErrc::InvalidFormat);
        }
        for (char c : text) {
            if (!is_crockford(c)) {
                return std::unexpected(reopts::ParseErrc::InvalidFormat);
            }
        }
        return UlidStandin{std::string{text}};
    }
};

template <>
struct reopts::value_parser<UlidStandin, wchar_t> {
    static std::expected<UlidStandin, reopts::ParseErrc> parse(std::wstring_view text) {
        char buf[32] = {};
        if (text.size() != 26) {
            return std::unexpected(reopts::ParseErrc::InvalidFormat);
        }
        for (std::size_t i = 0; i < text.size(); ++i) {
            if (text[i] > 127) {
                return std::unexpected(reopts::ParseErrc::InvalidFormat);
            }
            buf[i] = static_cast<char>(text[i]);
        }
        return reopts::value_parser<UlidStandin, char>::parse(std::string_view{buf, text.size()});
    }
};

template <>
struct reopts::value_parser<BadSentinel, char> {
    static std::expected<BadSentinel, reopts::ParseErrc> parse(std::string_view) {
        return std::unexpected(reopts::ParseErrc::NoArguments);
    }
};

template <>
struct reopts::value_parser<BadSentinel, wchar_t> {
    static std::expected<BadSentinel, reopts::ParseErrc> parse(std::wstring_view) {
        return std::unexpected(reopts::ParseErrc::NoArguments);
    }
};

int main() {
    using namespace boost::ut;
    using namespace boost::ut::literals;

    "named_required_happy_order_independent"_test = [] {
        auto res = parse<ServerArgs>({"--input-path=data.csv", "--count=42"});
        expect(res.has_value());
        expect(res->input_path == "data.csv");
        expect(res->count == 42);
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

    "wide_non_ascii_values_rejected_without_truncation_including_negative_wchar"_test = [] {
        auto bad = reopts::parse_value<int, wchar_t>(L"\u00e9");
        expect(!bad.has_value());
        expect(bad.error() == reopts::ParseErrc::InvalidFormat);
        wchar_t const neg[] = {static_cast<wchar_t>(-1)};
        auto          bad2  = reopts::parse_value<int, wchar_t>(std::wstring_view{neg, 1});
        expect(!bad2.has_value());
        expect(bad2.error() == reopts::ParseErrc::InvalidFormat);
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

    "named_strict_default_optional_is_error"_test = [] {
        auto res = parse<StrictEmptyArgs>({"--name=", "--nick=x"});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::EmptyValue);
        expect(res.error().argv == "name");
    };

    "named_strict_default_absent_stays_absent"_test = [] {
        auto res = parse<StrictEmptyArgs>({"--nick=x"});
        expect(res.has_value());
        expect(!res->name.has_value());
        expect(res->nick.value() == "x");
    };

    "named_allow_empty_optional_string_is_empty"_test = [] {
        auto res = parse<StrictEmptyArgs>({"--name=x", "--nick="});
        expect(res.has_value());
        expect(res->name.value() == "x");
        expect(res->nick.has_value());
        expect(res->nick->empty());
    };

    "named_allow_empty_both_empty_stays_engaged"_test = [] {
        auto res = parse<LenientEmptyArgs>({"--name=", "--nick="});
        expect(res.has_value());
        expect(res->name.has_value());
        expect(res->name->empty());
        expect(res->nick.has_value());
        expect(res->nick->empty());
    };

    "named_allow_empty_optional_string_tristate"_test = [] {
        auto absent = parse<LenientEmptyArgs>({});
        expect(absent.has_value());
        expect(!absent->name.has_value());
        expect(!absent->nick.has_value());
        auto empty = parse<LenientEmptyArgs>({"--name=", "--nick=x"});
        expect(empty.has_value());
        expect(empty->name.has_value());
        expect(empty->name->empty());
        expect(empty->nick.value() == "x");
        auto filled = parse<LenientEmptyArgs>({"--name=x", "--nick=y"});
        expect(filled.has_value());
        expect(filled->name.value() == "x");
        expect(filled->nick.value() == "y");
    };

    "named_allow_empty_required_string_is_empty"_test = [] {
        auto res = parse<LenientStringArgs>({"--input=", "--count=1"});
        expect(res.has_value());
        expect(res->input.empty());
        expect(res->count == 1);
    };

    "once_single_ok"_test = [] {
        auto res = parse<OnceScalarArgs>({"--input=a", "--count=1"});
        expect(res.has_value());
        expect(res->input == "a");
        expect(res->count == 1);
    };

    "once_duplicate_fails"_test = [] {
        auto res = parse<OnceScalarArgs>({"--input=a", "--count=1", "--input=b"});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::DuplicateParam);
        expect(res.error().argv == "input");
    };

    "once_spaced_duplicate_fails"_test = [] {
        auto res = parse<OnceScalarArgs>({"--input", "a", "--count=1", "--input", "b"});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::DuplicateParam);
    };

    "once_alias_counts_as_duplicate"_test = [] {
        auto res = parse<OnceAliasArgs>({"--input=a", "--in-file=b", "--mode=x"});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::DuplicateParam);
    };

    "once_flag_duplicate_fails"_test = [] {
        auto res = parse<OnceFlagArgs>({"--verbose", "--input=x", "--verbose"});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::DuplicateParam);
    };

    "once_vector_second_occurrence_fails"_test = [] {
        auto res = parse<OnceVecArgs>({"--include=a", "--input=x", "--include=b"});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::DuplicateParam);
    };

    "named_strict_default_vector_element_is_error"_test = [] {
        auto res = parse<StrictVectorArgs>({"--tags=a", "--tags="});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::EmptyValue);
        expect(res.error().argv == "tags");
    };

    "named_allow_empty_vector_element_is_empty"_test = [] {
        auto res = parse<LenientVectorArgs>({"--tags=a", "--tags="});
        expect(res.has_value());
        expect(res->tags.size() == 2u);
        expect(res->tags[0] == "a");
        expect(res->tags[1].empty());
    };

    "named_strict_default_vector_absent_is_empty"_test = [] {
        auto res = parse<StrictVectorArgs>({});
        expect(res.has_value());
        expect(res->tags.empty());
    };

    "named_strict_default_duration_is_error"_test = [] {
        auto res = parse<StrictDurationArgs>({"--input=a", "--wait="});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::EmptyValue);
        expect(res.error().argv == "wait");
    };

    "named_allow_empty_duration_stays_absent"_test = [] {
        auto res = parse<LenientDurationArgs>({"--input=a", "--wait="});
        expect(res.has_value());
        expect(!res->wait.has_value());
    };

    "named_strict_default_duration_absent_stays_absent"_test = [] {
        auto res = parse<StrictDurationArgs>({"--input=a"});
        expect(res.has_value());
        expect(!res->wait.has_value());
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
        auto res = parse<ServerArgs>({"--input-path=", "stray", "--count=1"});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::EmptyValue);
        expect(res.error().argv == "input-path");
    };

    "spaced_negative_number_claimed_as_positional"_test = [] {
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

    "positional_vector_accumulates_bare_positionals_in_order"_test = [] {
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

    "pmr_vector_repeatable"_test = [] {
        auto res =
            parse<PmrVectorsLikeDefaultArgs>({"--input=a", "--tags=1", "--tags", "2", "--tags=3"});
        expect(res.has_value());
        expect(res->tags == std::pmr::vector<int>({1, 2, 3}));
        expect(res->maybe_nums.empty());
        expect(res->timeouts.empty());
    };

    "pmr_vector_absent_is_empty_and_optional"_test = [] {
        auto res = parse<PmrVectorsLikeDefaultArgs>({"--input=a"});
        expect(res.has_value());
        expect(res->tags.empty());
        expect(res->maybe_nums.empty());
        expect(res->timeouts.empty());
    };

    "pmr_vector_optional_elements_strict_by_default"_test = [] {
        auto res =
            parse<PmrVectorsLikeDefaultArgs>({"--input=a", "--maybe-nums=1", "--maybe-nums="});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::EmptyValue);
        expect(res.error().argv == "maybe-nums");
    };

    "pmr_vector_optional_elements_allow_empty"_test = [] {
        auto res = parse<LenientVecOptArgs>({"--input=a", "--maybe-nums=1", "--maybe-nums="});
        expect(res.has_value());
        expect(res->maybe_nums.size() == 2u);
        expect(res->maybe_nums[0] == std::optional<int>{1});
        expect(!res->maybe_nums[1].has_value());
    };

    "pmr_vector_bad_element"_test = [] {
        auto res = parse<PmrVectorsLikeDefaultArgs>({"--input=a", "--tags=1", "--tags=x"});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::InvalidFormat);
        expect(res.error().argv == "tags");
    };

    "pmr_vector_chrono"_test = [] {
        auto res =
            parse<PmrVectorsLikeDefaultArgs>({"--input=a", "--timeouts=1500ms", "--timeouts=2s"});
        expect(res.has_value());
        expect(
            res->timeouts == std::pmr::vector<std::chrono::seconds>(
                                 {std::chrono::seconds{1}, std::chrono::seconds{2}}
                             )
        );
    };

    "pmr_vector_chrono_bad_element"_test = [] {
        auto res =
            parse<PmrVectorsLikeDefaultArgs>({"--input=a", "--timeouts=500ms", "--timeouts=xyz"});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::InvalidFormat);
        expect(res.error().argv == "timeouts");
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

    "cluster_explicit_bool_stays_presence_and_trailing_true_errors"_test = [] {
        auto res = parse<ClusterArgs>({"-vs", "--inc=z", "--input=y"});
        expect(res.has_value());
        expect(res->verbose == 1 && res->sync == true);
        auto res2 = parse<ClusterArgs>({"-vs", "--inc=z", "true", "--input=y"});
        expect(!res2.has_value());
        expect(res2.error().code == reopts::ParseErrc::TrailingArgsNotSupported);
    };

    "cluster_value_taker_consumes_rest_instead_of_bundling"_test = [] {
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
        expect(
            res->date == sys_days{
                             year_month_day{year{2026}, month{11}, day{18}}
        }
        );
        auto res2 = parse<DateArgs>({"--date", "2026-11-18", "--input=a"});
        expect(res2.has_value());
        expect(
            res2->date == sys_days{
                              year_month_day{year{2026}, month{11}, day{18}}
        }
        );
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

    "chrono_default_format_sys_days_uses_ymd"_test = [] {
        using namespace std::chrono;
        auto res = parse<DefaultDateArgs>({"--input=a", "--date=2026-11-18"});
        expect(res.has_value());
        expect(
            res->date == sys_days{
                             year_month_day{year{2026}, month{11}, day{18}}
        }
        );
        auto bad = parse<DefaultDateArgs>({"--input=a", "--date=2026-13-01"});
        expect(!bad.has_value());
        expect(bad.error().code == reopts::ParseErrc::InvalidFormat);
    };

    "chrono_default_format_wide"_test = [] {
        using namespace std::chrono;
        wchar_t const*                  wargv[] = {L"--date=2026-11-18", L"--input=a"};
        std::span<wchar_t const* const> span{wargv, 2};
        auto                            res = reopts::detail::parse_struct<WDefaultDateArgs>(span);
        expect(res.has_value());
        expect(
            res->date == sys_days{
                             year_month_day{year{2026}, month{11}, day{18}}
        }
        );
    };

    "chrono_default_datetime"_test = [] {
        using namespace std::chrono;
        auto res = parse<DefaultStampArgs>({"--input=a", "--stamp=2026-11-18T12:34:56"});
        expect(res.has_value());
        expect(
            res->stamp ==
            sys_days{
                year_month_day{year{2026}, month{11}, day{18}}
        } + 12h +
                34min + 56s
        );
    };

    "chrono_default_calendrical"_test = [] {
        using namespace std::chrono;
        auto res = parse<YmdArgs>({"--input=a", "--ymd=2026-11-18"});
        expect(res.has_value());
        expect(res->ymd == year_month_day{year{2026}, month{11}, day{18}});
    };

    "chrono_explicit_format_overrides_default"_test = [] {
        using namespace std::chrono;
        auto res = parse<OverrideDateArgs>({"--input=a", "--date=18.11.2026"});
        expect(res.has_value());
        expect(
            res->date == sys_days{
                             year_month_day{year{2026}, month{11}, day{18}}
        }
        );
        auto bad = parse<OverrideDateArgs>({"--input=a", "--date=2026-11-18"});
        expect(!bad.has_value());
        expect(bad.error().code == reopts::ParseErrc::InvalidFormat);
    };

    "duration_suffix_units_with_truncation_toward_zero"_test = [] {
        using namespace std::chrono;
        auto ms = [](std::initializer_list<char const*> a) {
            auto res = parse<DurationArgs>(a);
            expect(res.has_value());
            return res->timeout;
        };
        expect(ms({"--timeout=500ms", "--input=a"}) == milliseconds(500));
        expect(ms({"--timeout=2s", "--input=a"}) == milliseconds(2000));
        expect(ms({"--timeout=1.5s", "--input=a"}) == milliseconds(1500));
        expect(ms({"--timeout=1min", "--input=a"}) == milliseconds(60000));
        expect(ms({"--timeout=2m", "--input=a"}) == milliseconds(120000));
        expect(ms({"--timeout=2h", "--input=a"}) == milliseconds(7200000));
        expect(ms({"--timeout=1d", "--input=a"}) == milliseconds(86400000));
        expect(ms({"--timeout=1w", "--input=a"}) == milliseconds(604800000));
        expect(ms({"--timeout=250us", "--input=a"}) == milliseconds(0));
        expect(ms({"--timeout=42ns", "--input=a"}) == milliseconds(0));
        expect(ms({"--timeout=5", "--input=a"}) == milliseconds(5));
        expect(ms({"--timeout=-5s", "--input=a"}) == milliseconds(-5000));
        expect(ms({"--timeout=+3s", "--input=a"}) == milliseconds(3000));
        expect(ms({"--timeout", "500ms", "--input=a"}) == milliseconds(500));
        auto secs = parse<OptDurationArgs>({"--wait=1500ms", "--input=a"});
        expect(secs.has_value());
        expect(secs->wait == seconds(1));
    };

    "duration_suffix_wide"_test = [] {
        using namespace std::chrono;
        wchar_t const*                  wargv[] = {L"--timeout=2s", L"--input=a"};
        std::span<wchar_t const* const> span{wargv, 2};
        auto                            res = reopts::detail::parse_struct<WDurationArgs>(span);
        expect(res.has_value());
        expect(res->timeout == milliseconds(2000));
        auto direct = reopts::parse_value<std::chrono::milliseconds, wchar_t>(L"500ms");
        expect(direct.has_value());
        expect(*direct == milliseconds(500));
    };

    "duration_suffix_invalid"_test = [] {
        auto bad = [](std::initializer_list<char const*> a) {
            auto res = parse<DurationArgs>(a);
            expect(!res.has_value());
            return res.error().code;
        };
        using reopts::ParseErrc;
        expect(bad({"--timeout=ms", "--input=a"}) == ParseErrc::InvalidFormat);
        expect(bad({"--timeout=5MS", "--input=a"}) == ParseErrc::InvalidFormat);
        expect(bad({"--timeout=10x", "--input=a"}) == ParseErrc::InvalidFormat);
        expect(bad({"--timeout=1.2.3s", "--input=a"}) == ParseErrc::InvalidFormat);
        expect(bad({"--timeout=5 s", "--input=a"}) == ParseErrc::InvalidFormat);
        expect(bad({"--timeout=5.", "--input=a"}) == ParseErrc::InvalidFormat);
        expect(bad({"--timeout=.5s", "--input=a"}) == ParseErrc::InvalidFormat);
        expect(bad({"--timeout=", "--input=a"}) == ParseErrc::EmptyValue);
        expect(
            bad({"--timeout=99999999999999999999999s", "--input=a"}) == ParseErrc::InvalidFormat
        );
        expect(bad({"--timeout"}) == ParseErrc::EmptyValue);
    };

    "duration_direct_parse_value"_test = [] {
        using namespace std::chrono;
        auto ok = reopts::parse_value<milliseconds>("500ms");
        expect(ok.has_value());
        expect(*ok == milliseconds(500));
        auto bad = reopts::parse_value<milliseconds>("10x");
        expect(!bad.has_value());
        expect(bad.error() == reopts::ParseErrc::InvalidFormat);
    };

    "duration_optional_and_vector"_test = [] {
        using namespace std::chrono;
        auto absent = parse<OptDurationArgs>({"--input=a"});
        expect(absent.has_value());
        expect(!absent->wait.has_value());
        auto present = parse<OptDurationArgs>({"--wait=90s", "--input=a"});
        expect(present.has_value());
        expect(present->wait == seconds(90));
        auto vec = parse<VecDurationArgs>({"--timeout=1s", "--timeout=500ms", "--input=a"});
        expect(vec.has_value());
        expect(vec->timeout.size() == 2ul);
        expect(vec->timeout[0] == milliseconds(1000));
        expect(vec->timeout[1] == milliseconds(500));
    };

    "duration_int64_boundaries_exact_without_float_rounding"_test = [] {
        using namespace std::chrono;
        auto ok = parse<DurationArgs>({"--timeout=9223372036854775807ms", "--input=a"});
        expect(ok.has_value());
        expect(ok->timeout == milliseconds(9223372036854775807LL));
        auto over = parse<DurationArgs>({"--timeout=9223372036854775808ms", "--input=a"});
        expect(!over.has_value());
        expect(over.error().code == reopts::ParseErrc::InvalidFormat);
        auto neg = parse<DurationArgs>({"--timeout=-9223372036854775808ms", "--input=a"});
        expect(neg.has_value());
        expect(neg->timeout == milliseconds(-9223372036854775807LL - 1));
        auto under = parse<DurationArgs>({"--timeout=-9223372036854775809ms", "--input=a"});
        expect(!under.has_value());
        expect(under.error().code == reopts::ParseErrc::InvalidFormat);
        auto s_ok = parse<OptDurationArgs>({"--wait=9223372036854775807s", "--input=a"});
        expect(s_ok.has_value());
        expect(s_ok->wait == seconds(9223372036854775807LL));
        auto s_over = parse<OptDurationArgs>({"--wait=9223372036854775808s", "--input=a"});
        expect(!s_over.has_value());
        expect(s_over.error().code == reopts::ParseErrc::InvalidFormat);
    };

    "duration_uint64_boundaries_pow2_fits_unsigned_and_negative_zero_is_zero"_test = [] {
        using namespace std::chrono;
        using ums = duration<unsigned long long, std::milli>;
        auto max  = parse<U64DurationArgs>({"--timeout=18446744073709551615ms", "--input=a"});
        expect(max.has_value());
        expect(max->timeout == ums(18446744073709551615ULL));
        auto over = parse<U64DurationArgs>({"--timeout=18446744073709551616ms", "--input=a"});
        expect(!over.has_value());
        expect(over.error().code == reopts::ParseErrc::InvalidFormat);
        auto pow2 = parse<U64DurationArgs>({"--timeout=9223372036854775808ms", "--input=a"});
        expect(pow2.has_value());
        expect(pow2->timeout == ums(9223372036854775808ULL));
        auto neg = parse<U64DurationArgs>({"--timeout=-5ms", "--input=a"});
        expect(!neg.has_value());
        expect(neg.error().code == reopts::ParseErrc::InvalidFormat);
        auto negfrac = parse<U64DurationArgs>({"--timeout=-0.5ms", "--input=a"});
        expect(!negfrac.has_value());
        expect(negfrac.error().code == reopts::ParseErrc::InvalidFormat);
        auto negzero = parse<U64DurationArgs>({"--timeout=-0ms", "--input=a"});
        expect(negzero.has_value());
        expect(negzero->timeout == ums(0));
        auto negzerofrac = parse<U64DurationArgs>({"--timeout=-0.0ms", "--input=a"});
        expect(negzerofrac.has_value());
        expect(negzerofrac->timeout == ums(0));
    };

    "duration_nanos_large_exact_beyond_double_precision"_test = [] {
        using namespace std::chrono;
        auto exact = parse<NanosArgs>({"--timeout=9007199254740993ns", "--input=a"});
        expect(exact.has_value());
        expect(exact->timeout == nanoseconds(9007199254740993LL));
        auto max = parse<NanosArgs>({"--timeout=9223372036854775807ns", "--input=a"});
        expect(max.has_value());
        expect(max->timeout == nanoseconds::max());
        auto over = parse<NanosArgs>({"--timeout=9223372036854775808ns", "--input=a"});
        expect(!over.has_value());
        expect(over.error().code == reopts::ParseErrc::InvalidFormat);
    };

    "duration_fraction_truncation_toward_zero_pinned_with_extra_digits_dropped"_test = [] {
        using namespace std::chrono;
        auto down = parse<DurationArgs>({"--timeout=1.999s", "--input=a"});
        expect(down.has_value());
        expect(down->timeout == milliseconds(1999));
        auto dropped = parse<DurationArgs>({"--timeout=1.00000000000000000001s", "--input=a"});
        expect(dropped.has_value());
        expect(dropped->timeout == milliseconds(1000));
        auto sub = parse<NanosArgs>({"--timeout=0.00000000000000000001s", "--input=a"});
        expect(sub.has_value());
        expect(sub->timeout == nanoseconds(0));
        auto negfrac = parse<DurationArgs>({"--timeout=-1.5s", "--input=a"});
        expect(negfrac.has_value());
        expect(negfrac->timeout == milliseconds(-1500));
        auto negsub = parse<DurationArgs>({"--timeout=-0.5ms", "--input=a"});
        expect(negsub.has_value());
        expect(negsub->timeout == milliseconds(0));
    };

    "duration_boundaries_wide"_test = [] {
        using namespace std::chrono;
        wchar_t const* wargv[] = {L"--timeout=9223372036854775807ms", L"--input=a"};
        std::span<wchar_t const* const> span{wargv, 2};
        auto                            res = reopts::detail::parse_struct<WDurationArgs>(span);
        expect(res.has_value());
        expect(res->timeout == milliseconds(9223372036854775807LL));
        auto over = reopts::parse_value<milliseconds, wchar_t>(L"9223372036854775808ms");
        expect(!over.has_value());
        expect(over.error() == reopts::ParseErrc::InvalidFormat);
        auto uok = reopts::parse_value<duration<unsigned long long, std::milli>, wchar_t>(
            L"18446744073709551615ms"
        );
        expect(uok.has_value());
    };

    "duration_floating_rep_approximate_long_double_path"_test = [] {
        using namespace std::chrono;
        auto res = parse<FDurationArgs>({"--timeout=1.5s", "--input=a"});
        expect(res.has_value());
        expect(res->timeout == duration<double, std::milli>(1500.0));
    };

    "chrono_classic_locale_weekday_names_with_numerics_unaffected"_test = [] {
        using namespace std::chrono;
        struct GlobalGuard {
            std::locale prev      = {};
            bool        installed = false;
            GlobalGuard() {
                try {
                    prev      = std::locale::global(std::locale("pt_BR.utf8"));
                    installed = true;
                } catch (...) {}
            }
            ~GlobalGuard() {
                if (installed) {
                    std::locale::global(prev);
                }
            }
        };
        GlobalGuard guard;
        if (!guard.installed) {
            return;
        }
        auto res = parse<WeekdayArgs>({"--day=Wed", "--input=a"});
        expect(res.has_value());
        expect(res->day == Wednesday);
        auto date = parse<DefaultDateArgs>({"--input=a", "--date=2026-11-18"});
        expect(date.has_value());
        expect(
            date->date == sys_days{
                              year_month_day{year{2026}, month{11}, day{18}}
        }
        );
    };

    "message_phrases_narrow_and_wide_borrows_view"_test = [] {
        using reopts::BasicParseError;
        using reopts::ParseErrc;
        expect(
            reopts::message(BasicParseError<char>{ParseErrc::NoArguments}) ==
            "no arguments provided"
        );
        expect(
            reopts::message(BasicParseError<char>{ParseErrc::MissingRequiredParam, "port"}) ==
            "missing required parameter 'port'"
        );
        expect(
            reopts::message(BasicParseError<char>{ParseErrc::InvalidParam, "verbose"}) ==
            "unknown parameter 'verbose'"
        );
        expect(
            reopts::message(BasicParseError<char>{ParseErrc::InvalidSubcommand, "add"}) ==
            "unknown subcommand 'add'"
        );
        expect(
            reopts::message(BasicParseError<char>{ParseErrc::HelpRequested, "--help"}) ==
            "help requested '--help'"
        );
        expect(
            reopts::message(BasicParseError<char>{ParseErrc::InvalidFormat, "port"}) ==
            "invalid value for 'port'"
        );
        expect(
            reopts::message(BasicParseError<char>{ParseErrc::InvalidChoice, "format"}) ==
            "invalid choice for 'format'"
        );
        expect(
            reopts::message(BasicParseError<char>{ParseErrc::EmptyValue, "port"}) ==
            "empty value for 'port'"
        );
        expect(
            reopts::message(BasicParseError<char>{ParseErrc::TrailingArgsNotSupported, "extra"}) ==
            "trailing arguments not supported 'extra'"
        );
        expect(
            reopts::message(BasicParseError<char>{ParseErrc::NoKVSeparator}) ==
            "missing key/value separator"
        );
        expect(
            reopts::message(BasicParseError<char>{ParseErrc::MissingParamPrefix}) ==
            "missing parameter prefix"
        );
        expect(
            reopts::message(
                reopts::BasicParseError<wchar_t>{ParseErrc::InvalidParam, L"verbose"}
            ) == L"unknown parameter 'verbose'"
        );
        expect(
            reopts::message(reopts::BasicParseError<wchar_t>{ParseErrc::MissingRequiredParam}) ==
            L"missing required parameter"
        );
        expect(
            reopts::message(BasicParseError<char>{ParseErrc::InvalidChoice, "format", "yaml"}) ==
            "invalid choice 'yaml' for 'format'"
        );
        expect(
            reopts::message(BasicParseError<char>{ParseErrc::InvalidFormat, "count", "abc"}) ==
            "invalid value 'abc' for 'count'"
        );
        expect(
            reopts::message(
                BasicParseError<wchar_t>{ParseErrc::InvalidChoice, L"format", L"yaml"}
            ) == L"invalid choice 'yaml' for 'format'"
        );
    };

    "choice_failure_names_value_attached_and_spaced"_test = [] {
        auto attached = parse<FormatArgs>({"--format=yaml"});
        expect(!attached.has_value());
        expect(attached.error().code == reopts::ParseErrc::InvalidChoice);
        expect(attached.error().argv == "format");
        expect(attached.error().value == "yaml");
        expect(reopts::message(attached.error()) == "invalid choice 'yaml' for 'format'");
        auto spaced = parse<FormatArgs>({"--format", "yaml"});
        expect(!spaced.has_value());
        expect(spaced.error().code == reopts::ParseErrc::InvalidChoice);
        expect(spaced.error().argv == "format");
        expect(spaced.error().value == "yaml");
        expect(reopts::message(spaced.error()) == "invalid choice 'yaml' for 'format'");
        auto valid = parse<FormatArgs>({"--format=Json"});
        expect(valid.has_value());
        expect(valid->format == Format::Json);
    };

    "format_failure_names_value"_test = [] {
        auto res = parse<ServerArgs>({"--input-path=a", "--count=abc"});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::InvalidFormat);
        expect(res.error().argv == "count");
        expect(res.error().value == "abc");
        expect(reopts::message(res.error()) == "invalid value 'abc' for 'count'");
    };

    "choices_for_lists_enumerators"_test = [] {
        expect(reopts::choices_for<Format>() == "Json, Yaml");
    };

    "path_member"_test = [] {
        auto res = parse<PathArgs>({"--input=/tmp/foo.txt", "--mode=x"});
        expect(res.has_value());
        expect(res->input == "/tmp/foo.txt");
        expect(res->input.filename() == "foo.txt");
        auto absent = parse<OptPathArgs>({"--mode=x"});
        expect(absent.has_value());
        expect(!absent->input.has_value());
        auto present = parse<OptPathArgs>({"--input=rel/bar.txt", "--mode=x"});
        expect(present.has_value());
        expect(present->input == "rel/bar.txt");
    };

    "path_member_wide"_test = [] {
        wchar_t const*                  wargv[] = {L"--input=/tmp/x", L"--mode=y"};
        std::span<wchar_t const* const> span{wargv, 2};
        auto                            res = reopts::detail::parse_struct<WPathArgs>(span);
        expect(res.has_value());
        expect(res->input == L"/tmp/x");
        expect(res->mode == L"y");
    };

    "powershell_names_pascalcase_colon_separator_dash_longs_case_insensitive_with_equals_rejected"_test =
        [] {
            auto ps = [](std::initializer_list<char const*> a) {
                std::vector<char const*>     storage{a};
                std::span<char const* const> span{storage.data(), storage.size()};
                return reopts::detail::parse_struct<PowerArgs, reopts::PowerShellStyle>(span);
            };
            auto res = ps({"-Port:8080", "-Input:a"});
            expect(res.has_value());
            expect(res->port == 8080);
            expect(res->input == "a");
            expect(res->verbose == false);
            expect(res->sync == true);
            auto folded = ps({"-port", "8080", "-input:a", "-VERBOSE", "-nosync"});
            expect(folded.has_value());
            expect(folded->port == 8080);
            expect(folded->verbose == true);
            expect(folded->sync == false);
            auto bad = ps({"-Port=8080", "-Input:a"});
            expect(!bad.has_value());
            expect(bad.error().code == reopts::ParseErrc::InvalidParam);
            auto unknown = ps({"-Foo=1", "-Port:1", "-Input=a"});
            expect(!unknown.has_value());
            expect(unknown.error().code == reopts::ParseErrc::InvalidParam);
            expect(
                reopts::PowerShellStyle::convert_identifier_to_cli_case("input_path") == "InputPath"
            );
            expect(
                reopts::PowerShellStyle::convert_identifier_to_cli_case("inputPath") == "InputPath"
            );
        };

    "powershell_subcommand_pascalcase_primary_names_case_insensitive_dispatch_with_type_alias"_test =
        [] {
            char const* argv[] = {"tool", "psadd", "-File:x"};
            auto        res    = reopts::parse<PowerTool, reopts::PowerShellStyle>(
                std::span<char const* const>{argv, 3}
            );
            expect(res.has_value());
            expect(std::holds_alternative<PsAdd>(res->value.cmd));
            expect(std::get<PsAdd>(res->value.cmd).file == "x");
            char const* argv2[] = {"tool", "PSREMOVE", "-File:y"};
            auto        res2    = reopts::parse<PowerTool, reopts::PowerShellStyle>(
                std::span<char const* const>{argv2, 3}
            );
            expect(res2.has_value());
            expect(std::holds_alternative<PsRemove>(res2->value.cmd));
            char const* argv3[] = {"tool", "RM", "-File:z"};
            auto        res3    = reopts::parse<PowerTool, reopts::PowerShellStyle>(
                std::span<char const* const>{argv3, 3}
            );
            expect(res3.has_value());
            expect(std::holds_alternative<PsRemove>(res3->value.cmd));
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

    "span_cmdline_no_capture_remainder_stays_error"_test = [] {
        auto res = reopts::detail::parse_cmdline<TrailArgs>(std::string_view{"--mode=x -- a b"});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::TrailingArgsNotSupported);
        expect(res.error().argv == "a");
    };

    "cmdline_error_borrows_raw_name"_test = [] {
        std::string_view cmdline{R"(--input-path=x "--count=oops")"};
        auto             res = reopts::detail::parse_cmdline<ServerArgs>(cmdline);
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::InvalidFormat);
        expect(res.error().argv == "count");
        auto offset = static_cast<std::size_t>(res.error().argv.data() - cmdline.data());
        expect(offset + res.error().argv.size() <= cmdline.size());
    };

    "cmdline_unknown_borrows_raw_name"_test = [] {
        std::string_view cmdline{R"("--bogus" x)"};
        auto             res = reopts::detail::parse_cmdline<ServerArgs>(cmdline);
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::InvalidParam);
        expect(res.error().argv == "bogus");
        auto offset = static_cast<std::size_t>(res.error().argv.data() - cmdline.data());
        expect(offset + res.error().argv.size() <= cmdline.size());
    };

    "cmdline_error_after_lookahead_borrows_raw_name"_test = [] {
        std::string_view cmdline{R"(--input-path=x "--count" oops)"};
        auto             res = reopts::detail::parse_cmdline<ServerArgs>(cmdline);
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::InvalidFormat);
        expect(res.error().argv == "count");
        auto offset = static_cast<std::size_t>(res.error().argv.data() - cmdline.data());
        expect(offset + res.error().argv.size() <= cmdline.size());
    };

    "cmdline_error_borrows_raw_cluster_char"_test = [] {
        std::string_view cmdline{R"("-ax")"};
        auto             res = reopts::detail::parse_cmdline<ClusterArgs>(cmdline);
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::InvalidParam);
        expect(res.error().argv == "x");
        auto offset = static_cast<std::size_t>(res.error().argv.data() - cmdline.data());
        expect(offset + res.error().argv.size() <= cmdline.size());
    };

    "cmdline_trailing_error_borrows_raw_value"_test = [] {
        std::string_view cmdline{R"(--mode=x -- "a b")"};
        auto             res = reopts::detail::parse_cmdline<TrailArgs>(cmdline);
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::TrailingArgsNotSupported);
        expect(res.error().argv == "a b");
        auto offset = static_cast<std::size_t>(res.error().argv.data() - cmdline.data());
        expect(offset + res.error().argv.size() <= cmdline.size());
    };

    "cmdline_quoted_prog_is_raw"_test = [] {
        auto res =
            reopts::parse<ServerArgs>(std::string_view{R"("my prog" --input-path=x --count=1)"});
        expect(res.has_value());
        expect(res->prog == "\"my prog\"");
        expect(res->value.input_path == "x");
        expect(res->value.count == 1);
    };

    "span_cmdline_empty_ok"_test = [] {
        auto res = reopts::detail::parse_cmdline<TrailArgs>(std::string_view{"--mode=x"});
        expect(res.has_value());
        expect(res->rest.empty());
    };

    "custom_ulid_direct_wrong_alphabet_length_empty_never_reaches_parser_wide_delegates_ascii_buffer"_test =
        [] {
            auto ok = reopts::parse_value<UlidStandin>("01J9ZQ7K5T3M8P2R6X0W4V6Y8A");
            expect(ok.has_value());
            expect(ok->text == "01J9ZQ7K5T3M8P2R6X0W4V6Y8A");
            auto bad_alpha = reopts::parse_value<UlidStandin>("01J9ZQ7K5T3M8P2R6X0W4V6Y8U");
            expect(!bad_alpha.has_value());
            expect(bad_alpha.error() == reopts::ParseErrc::InvalidFormat);
            auto bad_len = reopts::parse_value<UlidStandin>("01J9ZQ");
            expect(!bad_len.has_value());
            expect(bad_len.error() == reopts::ParseErrc::InvalidFormat);
            auto empty = reopts::parse_value<UlidStandin>("");
            expect(!empty.has_value());
            expect(empty.error() == reopts::ParseErrc::EmptyValue);
            auto wok = reopts::parse_value<UlidStandin, wchar_t>(L"01J9ZQ7K5T3M8P2R6X0W4V6Y8A");
            expect(wok.has_value());
            expect(wok->text == "01J9ZQ7K5T3M8P2R6X0W4V6Y8A");
            auto wbad = reopts::parse_value<UlidStandin, wchar_t>(L"01J9ZQ7K5T3M8P2R6X0W4V6Y8A!");
            expect(!wbad.has_value());
            expect(wbad.error() == reopts::ParseErrc::InvalidFormat);
        };

    "custom_ulid_member_spaced_lookahead_bad_reports_member_spelling_required"_test = [] {
        auto res = parse<UlidStandinArgs>({"--id=01J9ZQ7K5T3M8P2R6X0W4V6Y8A", "--input=x"});
        expect(res.has_value());
        expect(res->id.text == "01J9ZQ7K5T3M8P2R6X0W4V6Y8A");
        expect(res->input == "x");
        auto spaced = parse<UlidStandinArgs>({"--id", "01J9ZQ7K5T3M8P2R6X0W4V6Y8A", "--input=x"});
        expect(spaced.has_value());
        expect(spaced->id.text == "01J9ZQ7K5T3M8P2R6X0W4V6Y8A");
        auto bad = parse<UlidStandinArgs>({"--id=not-a-ulid", "--input=x"});
        expect(!bad.has_value());
        expect(bad.error().code == reopts::ParseErrc::InvalidFormat);
        expect(bad.error().argv == "id");
        auto missing = parse<UlidStandinArgs>({"--input=x"});
        expect(!missing.has_value());
        expect(missing.error().code == reopts::ParseErrc::MissingRequiredParam);
    };

    "custom_ulid_wrappers_optional_clears_vector_accumulates_wide_member"_test = [] {
        auto absent = parse<OptUlidStandinArgs>({"--input=x"});
        expect(absent.has_value());
        expect(!absent->id.has_value());
        auto empty = parse<OptUlidStandinArgs>({"--id=", "--input=x"});
        expect(!empty.has_value());
        expect(empty.error().code == reopts::ParseErrc::EmptyValue);
        auto lenient = parse<LenientUlidStandinArgs>({"--id=", "--input=x"});
        expect(lenient.has_value());
        expect(!lenient->id.has_value());
        auto bad = parse<OptUlidStandinArgs>({"--id=xyz", "--input=x"});
        expect(!bad.has_value());
        expect(bad.error().code == reopts::ParseErrc::InvalidFormat);
        auto vec = parse<VecUlidStandinArgs>(
            {"--id=01J9ZQ7K5T3M8P2R6X0W4V6Y8A", "--id=01J9ZQ7K5T3M8P2R6X0W4V6Y8A", "--input=x"}
        );
        expect(vec.has_value());
        expect(vec->id.size() == 2ul);
        expect(vec->id[0].text == "01J9ZQ7K5T3M8P2R6X0W4V6Y8A");
        wchar_t const* wargv[] = {L"--id=01J9ZQ7K5T3M8P2R6X0W4V6Y8A", L"--input=x"};
        std::span<wchar_t const* const> span{wargv, 2};
        auto                            wres = reopts::detail::parse_struct<WUlidStandinArgs>(span);
        expect(wres.has_value());
        expect(wres->id.text == "01J9ZQ7K5T3M8P2R6X0W4V6Y8A");
        expect(wres->input == L"x");
    };

    "parse_allocates_no_heap_using_stack_array_with_warmup"_test = [] {
        char const*                  argv[] = {"--input=hello", "--count=42"};
        std::span<char const* const> span{argv, 2};
        auto                         warm = reopts::detail::parse_struct<NonOwningViewArgs>(span);
        expect(warm.has_value());

        g_count_allocs = true;
        g_alloc_count  = 0;
        auto res       = reopts::detail::parse_struct<NonOwningViewArgs>(span);
        g_count_allocs = false;

        expect(res.has_value());
        expect(res->input == "hello");
        expect(res->count == 42);
        expect(g_alloc_count == 0ul);
    };

    "wide_argv_and_cmdline_wmain_style_gnu_ascii_names"_test = [] {
        {
            wchar_t const*                  wargv[] = {L"--input-path=data.csv", L"--count=42"};
            std::span<wchar_t const* const> span{wargv, 2};
            auto                            res = reopts::detail::parse_struct<WServerArgs>(span);
            expect(res.has_value());
            expect(res->input_path == L"data.csv");
            expect(res->count == 42);
        }
        {
            auto res = reopts::detail::parse_cmdline<WServerArgs>(
                std::wstring_view{L"--input-path \"my data.csv\" --count=7"}
            );
            expect(res.has_value());
            expect(res->input_path == L"my data.csv");
            expect(res->count == 7);
        }
        {
            wchar_t const*                  wargv[] = {L"--input-path=a", L"--bogus=x"};
            std::span<wchar_t const* const> span{wargv, 2};
            auto                            res = reopts::detail::parse_struct<WServerArgs>(span);
            expect(!res.has_value());
            expect(res.error().code == reopts::ParseErrc::InvalidParam);
            expect(res.error().argv == L"bogus");
        }
        {
            wchar_t const*                  wargv[] = {L"--sync", L"--input=a"};
            std::span<wchar_t const* const> span{wargv, 2};
            auto                            res = reopts::detail::parse_struct<WFlagArgs>(span);
            expect(res.has_value());
            expect(res->sync == true);
            expect(res->input == L"a");
        }
        {
            wchar_t const*                  wargv[] = {L"--no-sync", L"--input=a"};
            std::span<wchar_t const* const> span{wargv, 2};
            auto                            res = reopts::detail::parse_struct<WFlagArgs>(span);
            expect(res.has_value());
            expect(res->sync == false);
            expect(res->input == L"a");
        }
        {
            wchar_t const* wargv[] = {L"--include=a", L"--include=b", L"--input=c"};
            std::span<wchar_t const* const> span{wargv, 3};
            auto                            res = reopts::detail::parse_struct<WMultiArgs>(span);
            expect(res.has_value());
            expect(res->include == std::vector<std::wstring>{L"a", L"b"});
            expect(res->input == L"c");
        }
        {
            wchar_t const* wargv[] = {L"--include=a", L"--include", L"b", L"--input=c"};
            std::span<wchar_t const* const> span{wargv, 4};
            auto                            res = reopts::detail::parse_struct<WViewVecArgs>(span);
            expect(res.has_value());
            expect(res->include == std::vector<std::wstring_view>{L"a", L"b"});
            expect(res->input == L"c");
        }
        {
            wchar_t const*                  wargv[] = {L"-v", L"-o", L"out", L"--input=x"};
            std::span<wchar_t const* const> span{wargv, 4};
            auto                            res = reopts::detail::parse_struct<WShortArgs>(span);
            expect(res.has_value());
            expect(res->verbose == true);
            expect(res->output == L"out");
            expect(res->input == L"x");
        }
        {
            wchar_t const*                  wargv[] = {L"-vo", L"out", L"--input=x"};
            std::span<wchar_t const* const> span{wargv, 3};
            auto                            res = reopts::detail::parse_struct<WShortArgs>(span);
            expect(res.has_value());
            expect(res->verbose == true);
            expect(res->output == L"out");
        }
        {
            using namespace std::chrono;
            wchar_t const*                  wargv[] = {L"--date=2026-11-18", L"--input=a"};
            std::span<wchar_t const* const> span{wargv, 2};
            auto                            res = reopts::detail::parse_struct<WDateArgs>(span);
            expect(res.has_value());
            expect(
                res->date == sys_days{
                                 year_month_day{year{2026}, month{11}, day{18}}
            }
            );
        }
        {
            wchar_t const*                  wargv[] = {L"--input=a", L"--", L"x"};
            std::span<wchar_t const* const> span{wargv, 3};
            auto                            res = reopts::detail::parse_struct<WTrailArgs>(span);
            expect(res.has_value());
            expect(res->input == L"a");
            expect(res->rest.size() == 1ul);
            expect(std::wstring_view{res->rest[0]} == L"x");
        }
    };

    "lookahead_does_not_cross_delimiter_attached_value_still_works"_test = [] {
        auto res = parse<TrailArgs>({"--mode", "--", "a"});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::EmptyValue);
        auto res2 = parse<TrailArgs>({"--mode", "--", "a", "b"});
        expect(!res2.has_value());
        expect(res2.error().code == reopts::ParseErrc::EmptyValue);
        auto ok = parse<TrailArgs>({"--mode=x", "--", "a"});
        expect(ok.has_value());
        expect(ok->mode == "x");
        expect(ok->rest.size() == 1ul);
        expect(std::string_view{ok->rest[0]} == "a");
    };

    "cmdline_lookahead_does_not_cross_delimiter"_test = [] {
        auto res = reopts::detail::parse_cmdline<TrailArgs>(std::string_view{"--mode -- a"});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::EmptyValue);
        auto res2 = reopts::detail::parse_cmdline<TrailArgs>(std::string_view{"--mode -- a b"});
        expect(!res2.has_value());
        expect(res2.error().code == reopts::ParseErrc::EmptyValue);
    };

    "custom_parser_no_arguments_is_error"_test = [] {
        auto res = parse<BadSentinelArgs>({"--v=x", "--input=y"});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::NoArguments);
        expect(res.error().argv == "v");
    };

    "null_prog_and_argc_form_are_no_arguments"_test = [] {
        char const*                  argv[] = {nullptr};
        std::span<char const* const> span{argv, 1};
        auto                         res = reopts::parse<ServerArgs>(span);
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::NoArguments);
        auto res2 = reopts::parse<ServerArgs>(1, argv);
        expect(!res2.has_value());
        expect(res2.error().code == reopts::ParseErrc::NoArguments);
    };

    "counter_saturates_at_max_and_one_below_increments"_test = [] {
        CounterArgs a;
        a.verbosity = std::numeric_limits<int>::max();
        auto err    = reopts::detail::assign_counter<CounterArgs, ^^CounterArgs::verbosity, char>(
            &a, std::string_view{}, false
        );
        expect(!err.has_value());
        expect(a.verbosity == std::numeric_limits<int>::max());
        a.verbosity = std::numeric_limits<int>::max() - 1;
        auto err2   = reopts::detail::assign_counter<CounterArgs, ^^CounterArgs::verbosity, char>(
            &a, std::string_view{}, false
        );
        expect(!err2.has_value());
        expect(a.verbosity == std::numeric_limits<int>::max());
    };

    "missing_positional_names_member"_test = [] {
        auto res = parse<CopyArgs>({"--mode=fast"});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::MissingRequiredParam);
        expect(res.error().argv == "src");
    };

    "message_default_arm"_test = [] {
        auto err =
            reopts::BasicParseError<char>{static_cast<reopts::ParseErrc>(99), std::string_view{}};
        expect(reopts::message(err) == "error");
    };

    "leading_plus_counts_are_accepted"_test = [] {
        auto res = parse<ServerArgs>({"--input-path=a", "--count", "+42"});
        expect(res.has_value());
        expect(res->count == 42);
        auto res2 = parse<ServerArgs>({"--input-path=a", "--count=+42"});
        expect(res2.has_value());
        expect(res2->count == 42);
    };

    "cmdline_quoted_value_with_spaces"_test = [] {
        auto res = reopts::detail::parse_cmdline<ServerArgs>(
            std::string_view{"--input-path=\"my data.csv\" --count=7"}
        );
        expect(res.has_value());
        expect(res->input_path == "my data.csv");
        expect(res->count == 7);
        auto res2 = reopts::detail::parse_cmdline<ServerArgs>(
            std::string_view{"--input-path=\"a b\" --count=\"+42\""}
        );
        expect(res2.has_value());
        expect(res2->input_path == "a b");
        expect(res2->count == 42);
    };

    return 0;
}
