#include <algorithm>
#include <cstdint>
#include <print>
#include <reopts/style.hpp>
#include <string>
#include <string_view>
#include <vector>

namespace {

    [[noreturn]]
    void fail(char const* what) {
        std::println(stderr, "INVARIANT FAILED: {}", what);
        __builtin_trap();
    }

    template <typename Char>
    void check_names(std::string_view spec, std::basic_string_view<Char> token) {
        bool exact_match        = reopts::GNUStyle::names_equal<Char>(spec, token);
        bool folded_match       = reopts::PowerShellStyle::names_equal<Char>(spec, token);
        auto exact_implies_fold = [&] {
            if (exact_match && !folded_match) {
                fail("exact match rejected by fold");
            }
        };
        exact_implies_fold();
        auto styles_stay_reflexive = [&] {
            std::vector<Char> widened(spec.size());
            for (std::size_t i = 0; i < spec.size(); ++i) {
                widened[i] = static_cast<Char>(static_cast<unsigned char>(spec[i]));
            }
            std::basic_string_view<Char> const widened_self{widened.data(), widened.size()};
            if (!reopts::GNUStyle::names_equal<Char>(spec, widened_self)) {
                fail("exact not reflexive");
            }
            if (!reopts::PowerShellStyle::names_equal<Char>(spec, widened_self)) {
                fail("fold not reflexive");
            }
        };
        styles_stay_reflexive();
    }

    void check_naming(std::string_view source) {
        auto naming_stays_deterministic_and_bounded = [&] {
            std::string const gnu_first  = reopts::GNUStyle::convert_identifier_to_cli_case(source);
            std::string const gnu_second = reopts::GNUStyle::convert_identifier_to_cli_case(source);
            std::string const ps_first =
                reopts::PowerShellStyle::convert_identifier_to_cli_case(source);
            std::string const ps_second =
                reopts::PowerShellStyle::convert_identifier_to_cli_case(source);
            if (gnu_first != gnu_second || ps_first != ps_second) {
                fail("naming non-deterministic");
            }
            if (gnu_first.size() > 2 * source.size() || ps_first.size() > source.size()) {
                fail("naming length blowup");
            }
            return std::pair<std::string, std::string>{gnu_first, ps_first};
        };
        auto [gnu_first, ps_first]     = naming_stays_deterministic_and_bounded();
        auto narrow_wide_naming_agrees = [&] {
            std::vector<wchar_t> widened_source(source.size());
            for (std::size_t i = 0; i < source.size(); ++i) {
                widened_source[i] = static_cast<wchar_t>(static_cast<unsigned char>(source[i]));
            }
            std::wstring_view const wide_view{widened_source.data(), widened_source.size()};
            std::wstring wide_gnu = reopts::GNUStyle::convert_identifier_to_cli_case(wide_view);
            std::wstring wide_ps =
                reopts::PowerShellStyle::convert_identifier_to_cli_case(wide_view);
            if (wide_gnu.size() != gnu_first.size() || wide_ps.size() != ps_first.size()) {
                fail("narrow/wide naming size divergence");
            }
            for (std::size_t i = 0; i < wide_gnu.size(); ++i) {
                if (wide_gnu[i] != static_cast<wchar_t>(static_cast<unsigned char>(gnu_first[i]))) {
                    fail("narrow/wide GNU naming divergence");
                }
            }
            for (std::size_t i = 0; i < wide_ps.size(); ++i) {
                if (wide_ps[i] != static_cast<wchar_t>(static_cast<unsigned char>(ps_first[i]))) {
                    fail("narrow/wide PowerShell naming divergence");
                }
            }
        };
        narrow_wide_naming_agrees();
    }

} // namespace

extern "C" int LLVMFuzzerTestOneInput(unsigned char const* data, unsigned long size) {
    constexpr unsigned long kMaxInput  = 1024;
    size                               = std::min(size, kMaxInput);
    static bool const spot_checks_once = [] {
        using reopts::GNUStyle;
        using reopts::PowerShellStyle;
        if (!PowerShellStyle::names_equal<char>("ABC", "abc") ||
            GNUStyle::names_equal<char>("ABC", "abc")) {
            fail("fold/exact case distinction broken");
        }
        if (!GNUStyle::names_equal<char>("no-sync", "no-sync") ||
            !PowerShellStyle::names_equal<char>("NoSync", "nosync")) {
            fail("bundled style match broken");
        }
        if (GNUStyle::convert_identifier_to_cli_case("input_path") != "input-path" ||
            PowerShellStyle::convert_identifier_to_cli_case("input_path") != "InputPath") {
            fail("bundled style naming broken");
        }
        constexpr auto gnu = GNUStyle::lexer_config<char>();
        constexpr auto ps  = PowerShellStyle::lexer_config<char>();
        static_assert(gnu.allow_short_names() && gnu.allow_short_clustering());
        static_assert(!ps.allow_short_names() && !ps.allow_short_clustering());
        static_assert(gnu.allow_trailing_args() && ps.allow_trailing_args());
        if (gnu.param_value_separator != '=' || ps.param_value_separator != ':') {
            fail("bundled style separator broken");
        }
        return true;
    }();
    (void)spot_checks_once;

    constexpr unsigned long kMaxHalfInput       = 512;
    constexpr unsigned long kAsciiPrintableBase = 32;
    constexpr unsigned long kAsciiPrintableSpan = 95;
    unsigned long const     spec_len            = std::min(size / 2, kMaxHalfInput);
    unsigned long const     token_len           = std::min(size - spec_len, kMaxHalfInput);
    std::string             spec_bytes(spec_len, '\0');
    for (unsigned long i = 0; i < spec_len; ++i) {
        spec_bytes[i] = static_cast<char>(kAsciiPrintableBase + (data[i] % kAsciiPrintableSpan));
    }
    std::string_view const spec{spec_bytes};
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
    std::string_view const token_bytes{reinterpret_cast<char const*>(data) + spec_len, token_len};

    check_names<char>(spec, token_bytes);
    std::vector<wchar_t> wide_token(token_len);
    for (unsigned long i = 0; i < token_len; ++i) {
        wide_token[i] = static_cast<wchar_t>(token_bytes[static_cast<std::size_t>(i)]);
    }
    check_names<wchar_t>(spec, std::wstring_view{wide_token.data(), token_len});

    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
    check_naming({reinterpret_cast<char const*>(data), size});
    check_naming(spec);
    check_naming(token_bytes);
    return 0;
}
