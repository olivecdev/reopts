// PR fuzz harness: CliStyle surface (GNU + PowerShell), no reflection.
// style.hpp is reflection-free, so this builds under Clang like the
// lexer tiers. Invariants: crash-freedom, exact=>fold implication, fold
// reflexivity, narrow/wide naming agreement, naming determinism +
// length bounds.
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

#include <reopts/style.hpp>

namespace {

[[noreturn]] void fail(char const* what) {
    std::fprintf(stderr, "INVARIANT FAILED: %s\n", what);
    std::fflush(stderr);
    __builtin_trap();
}

template <typename Char>
void check_names(std::string_view spec, std::basic_string_view<Char> token) {
    bool exact = reopts::GNUStyle::names_equal<Char>(spec, token);
    bool fold  = reopts::PowerShellStyle::names_equal<Char>(spec, token);
    // Folding only equates more: every exact match is a fold match.
    if (exact && !fold) {
        fail("exact match rejected by fold");
    }
    // Reflexivity on the ASCII-widened spec.
    std::vector<Char> wide(spec.size());
    for (std::size_t i = 0; i < spec.size(); ++i) {
        wide[i] = static_cast<Char>(static_cast<unsigned char>(spec[i]));
    }
    std::basic_string_view<Char> self{wide.data(), wide.size()};
    if (!reopts::GNUStyle::names_equal<Char>(spec, self)) {
        fail("exact not reflexive");
    }
    if (!reopts::PowerShellStyle::names_equal<Char>(spec, self)) {
        fail("fold not reflexive");
    }
}

void check_naming(std::string_view id) {
    // Determinism + length bounds (GNU joins words with '-', PowerShell
    // only capitalizes, so it never grows).
    std::string gnu1 = reopts::GNUStyle::convert_identifier_to_cli_case(id);
    std::string gnu2 = reopts::GNUStyle::convert_identifier_to_cli_case(id);
    std::string ps1  = reopts::PowerShellStyle::convert_identifier_to_cli_case(id);
    std::string ps2  = reopts::PowerShellStyle::convert_identifier_to_cli_case(id);
    if (gnu1 != gnu2 || ps1 != ps2) {
        fail("naming non-deterministic");
    }
    if (gnu1.size() > 2 * id.size() || ps1.size() > id.size()) {
        fail("naming length blowup");
    }
    // Narrow/wide agreement on the same bytes (ASCII widening): the
    // chunker classifies ASCII-only, so widening commutes with naming.
    std::vector<wchar_t> wid(id.size());
    for (std::size_t i = 0; i < id.size(); ++i) {
        wid[i] = static_cast<wchar_t>(static_cast<unsigned char>(id[i]));
    }
    std::wstring_view wview{wid.data(), wid.size()};
    std::wstring      wgnu = reopts::GNUStyle::convert_identifier_to_cli_case(wview);
    std::wstring      wps  = reopts::PowerShellStyle::convert_identifier_to_cli_case(wview);
    if (wgnu.size() != gnu1.size() || wps.size() != ps1.size()) {
        fail("narrow/wide naming size divergence");
    }
    for (std::size_t i = 0; i < wgnu.size(); ++i) {
        if (wgnu[i] != static_cast<wchar_t>(static_cast<unsigned char>(gnu1[i]))) {
            fail("narrow/wide GNU naming divergence");
        }
    }
    for (std::size_t i = 0; i < wps.size(); ++i) {
        if (wps[i] != static_cast<wchar_t>(static_cast<unsigned char>(ps1[i]))) {
            fail("narrow/wide PowerShell naming divergence");
        }
    }
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(unsigned char const* data, unsigned long size) {
    if (size > 1024) {
        size = 1024;
    }
    // Fixed spot checks (once): the fold/exact distinction the styles
    // promise, plus the bundled alphabets.
    static bool once = [] {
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
    (void)once;

    // Shape bytes into (spec, token): split at the midpoint, cap halves.
    // Specs are ASCII by construction (identifiers, validated annotations),
    // so map the spec half into printable ASCII; the token half stays raw —
    // user input is arbitrary bytes, and matching must never crash on it.
    unsigned long mid = size / 2;
    if (mid > 512) {
        mid = 512;
    }
    unsigned long rest = size - mid;
    if (rest > 512) {
        rest = 512;
    }
    std::string specbuf(mid, '\0');
    for (unsigned long i = 0; i < mid; ++i) {
        specbuf[i] = static_cast<char>(32 + (data[i] % 95));
    }
    std::string_view spec{specbuf};
    std::string_view tok{reinterpret_cast<char const*>(data) + mid, rest};

    check_names<char>(spec, tok);
    std::vector<wchar_t> wbuf(rest);
    for (unsigned long i = 0; i < rest; ++i) {
        wbuf[i] = static_cast<wchar_t>(tok[static_cast<std::size_t>(i)]);
    }
    check_names<wchar_t>(spec, std::wstring_view{wbuf.data(), rest});

    // Naming over the whole input plus each half (identifiers vary).
    check_naming({reinterpret_cast<char const*>(data), size});
    check_naming(spec);
    check_naming(tok);
    return 0;
}
