#include <boost/ut.hpp>
#include <optional>
#include <reopts/help.hpp>
#include <reopts/reopts.hpp>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace {
    struct Globals {
        std::optional<std::string>                           repo;
        [[= reopts::Remainder]] std::span<char const* const> rest;
    };

    struct RequiredGlobals {
        std::string                                          repo;
        [[= reopts::Remainder]] std::span<char const* const> rest;
    };

    struct FlagGlobals {
        bool                                                 verbose = false;
        std::optional<std::string>                           repo;
        [[= reopts::Remainder]] std::span<char const* const> rest;
    };

    struct CounterGlobals {
        [[= reopts::Count]] int                              level = 0;
        std::optional<std::string>                           repo;
        [[= reopts::Remainder]] std::span<char const* const> rest;
    };

    struct ShortGlobals {
        [[= reopts::Short{'v'}]] bool                        verbose = false;
        std::optional<std::string>                           repo;
        [[= reopts::Remainder]] std::span<char const* const> rest;
    };

    struct ExplicitGlobals {
        [[= reopts::Explicit]] bool                          sync = false;
        std::optional<std::string>                           repo;
        [[= reopts::Remainder]] std::span<char const* const> rest;
    };

    struct NegGlobals {
        [[= reopts::No]] bool                                cache = true;
        std::optional<std::string>                           repo;
        [[= reopts::Remainder]] std::span<char const* const> rest;
    };

    struct VerbArgs {
        [[= reopts::Pos]] std::string verb;
        [[= reopts::Pos]] std::string extra;
    };

    struct PayloadArgs {
        [[= reopts::Pos]] std::string verb;
        std::span<char const* const>  tail;
    };

    struct WGlobals {
        std::optional<std::wstring>                             repo;
        [[= reopts::Remainder]] std::span<wchar_t const* const> rest;
    };

    struct ViewGlobals {
        std::optional<std::string_view>                      repo;
        [[= reopts::Remainder]] std::span<char const* const> rest;
    };

    struct Add {
        std::string file;
    };

    struct Rm {
        std::string file;
    };

    using Verbs = std::variant<Add, Rm>;

    struct[[= reopts::Help{"Top globals"}]] HelpGlobals {
        [[= reopts::Help{"Repo name"}]] std::optional<std::string> repo;
        [[= reopts::Help{"Verb and payload"}]][[= reopts::Remainder]] std::span<char const* const>
            rest;
    };

    struct HelpBare {
        std::optional<std::string>                           repo;
        [[= reopts::Remainder]] std::span<char const* const> rest;
    };

    struct AllOptional {
        std::optional<std::string> opt;
    };

    struct NeedOne {
        std::string req;
    };

    bool views_equal(std::span<char const* const> got, std::vector<std::string_view> want) {
        if (got.size() != want.size()) {
            return false;
        }
        for (std::size_t i = 0; i < got.size(); ++i) {
            if (std::string_view{got[i]} != want[i]) {
                return false;
            }
        }
        return true;
    }
} // namespace

int main() {
    using namespace boost::ut;

    "remainder_starts_at_verb"_test = [] {
        char const* argv[] = {"tyr", "--repo", "work", "add", "project=CoolProj"};
        auto        res    = reopts::parse<Globals>(std::span<char const* const>{argv, 5});
        expect(res.has_value());
        expect(res->value.repo.has_value());
        expect(res->value.repo.value() == "work");
        expect(views_equal(res->value.rest, {"add", "project=CoolProj"}));
    };

    "remainder_equals_form"_test = [] {
        char const* argv[] = {"tyr", "--repo=work", "add", "x"};
        auto        res    = reopts::parse<Globals>(std::span<char const* const>{argv, 4});
        expect(res.has_value());
        expect(res->value.repo.value() == "work");
        expect(views_equal(res->value.rest, {"add", "x"}));
    };

    "remainder_value_greedy"_test = [] {
        char const* argv[] = {"tyr", "--repo", "add", "add", "x"};
        auto        res    = reopts::parse<Globals>(std::span<char const* const>{argv, 5});
        expect(res.has_value());
        expect(res->value.repo.value() == "add");
        expect(views_equal(res->value.rest, {"add", "x"}));
    };

    "remainder_flag_before_verb"_test = [] {
        char const* argv[] = {"tyr", "--verbose", "--repo", "work", "add", "x"};
        auto        res    = reopts::parse<FlagGlobals>(std::span<char const* const>{argv, 6});
        expect(res.has_value());
        expect(res->value.verbose);
        expect(res->value.repo.value() == "work");
        expect(views_equal(res->value.rest, {"add", "x"}));
    };

    "remainder_counter_short_explicit_negatable"_test = [] {
        char const* argv1[] = {"tyr", "--level", "--level", "add", "x"};
        auto        r1      = reopts::parse<CounterGlobals>(std::span<char const* const>{argv1, 5});
        expect(r1.has_value());
        expect(r1->value.level == 2);
        expect(views_equal(r1->value.rest, {"add", "x"}));
        char const* argv2[] = {"tyr", "-v", "add", "x"};
        auto        r2      = reopts::parse<ShortGlobals>(std::span<char const* const>{argv2, 4});
        expect(r2.has_value());
        expect(r2->value.verbose);
        expect(views_equal(r2->value.rest, {"add", "x"}));
        char const* argv3[] = {"tyr", "--sync=false", "add", "x"};
        auto        r3 = reopts::parse<ExplicitGlobals>(std::span<char const* const>{argv3, 4});
        expect(r3.has_value());
        expect(!r3->value.sync);
        expect(views_equal(r3->value.rest, {"add", "x"}));
        char const* argv4[] = {"tyr", "--no-cache", "add", "x"};
        auto        r4      = reopts::parse<NegGlobals>(std::span<char const* const>{argv4, 4});
        expect(r4.has_value());
        expect(!r4->value.cache);
        expect(views_equal(r4->value.rest, {"add", "x"}));
    };

    "remainder_leading_delimiter_consumed"_test = [] {
        char const* argv[] = {"tyr", "--repo", "work", "--", "add", "x"};
        auto        res    = reopts::parse<Globals>(std::span<char const* const>{argv, 6});
        expect(res.has_value());
        expect(views_equal(res->value.rest, {"add", "x"}));
    };

    "remainder_unknown_before_verb_errors"_test = [] {
        char const* argv[] = {"tyr", "--bogus", "add"};
        auto        res    = reopts::parse<Globals>(std::span<char const* const>{argv, 3});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::InvalidParam);
        char const* argv2[] = {"tyr", "-x", "add"};
        auto        res2    = reopts::parse<ShortGlobals>(std::span<char const* const>{argv2, 3});
        expect(!res2.has_value());
        expect(res2.error().code == reopts::ParseErrc::InvalidParam);
    };

    "remainder_empty_when_no_verb"_test = [] {
        char const* argv[] = {"tyr", "--repo", "work"};
        auto        res    = reopts::parse<Globals>(std::span<char const* const>{argv, 3});
        expect(res.has_value());
        expect(res->value.rest.empty());
    };

    "remainder_payload_delimiter_stays"_test = [] {
        char const* argv[] = {"tyr", "--repo", "work", "add", "--", "x"};
        auto        res    = reopts::parse<Globals>(std::span<char const* const>{argv, 6});
        expect(res.has_value());
        expect(views_equal(res->value.rest, {"add", "--", "x"}));
    };

    "remainder_payload_dash_token_stays"_test = [] {
        char const* argv[] = {"tyr", "add", "-x", "y"};
        auto        res    = reopts::parse<Globals>(std::span<char const* const>{argv, 4});
        expect(res.has_value());
        expect(!res->value.repo.has_value());
        expect(views_equal(res->value.rest, {"add", "-x", "y"}));
    };

    "remainder_post_verb_global_stays"_test = [] {
        char const* argv[] = {"tyr", "--repo", "work", "add", "--repo", "other"};
        auto        res    = reopts::parse<Globals>(std::span<char const* const>{argv, 6});
        expect(res.has_value());
        expect(res->value.repo.value() == "work");
        expect(views_equal(res->value.rest, {"add", "--repo", "other"}));
    };

    "remainder_required_still_enforced"_test = [] {
        char const* argv[] = {"tyr", "add", "x"};
        auto        res    = reopts::parse<RequiredGlobals>(std::span<char const* const>{argv, 3});
        expect(!res.has_value());
        expect(res.error().code == reopts::ParseErrc::MissingRequiredParam);
    };

    "remainder_wide"_test = [] {
        wchar_t const* argv[] = {L"tyr", L"--repo", L"work", L"add", L"x"};
        auto           res    = reopts::parse<WGlobals>(std::span<wchar_t const* const>{argv, 5});
        expect(res.has_value());
        expect(res->value.repo.value() == L"work");
        expect(res->value.rest.size() == 2u);
        expect(std::wstring_view{res->value.rest[0]} == L"add");
        expect(std::wstring_view{res->value.rest[1]} == L"x");
    };

    "remainder_cmdline_trailing_errors_empty_ok"_test = [] {
        auto bad = reopts::detail::parse_cmdline<Globals>(std::string_view{"--repo work add x"});
        expect(!bad.has_value());
        expect(bad.error().code == reopts::ParseErrc::TrailingArgsNotSupported);
        auto ok = reopts::detail::parse_cmdline<Globals>(std::string_view{"--repo work"});
        expect(ok.has_value());
        expect(ok->rest.empty());
    };

    "parse_args_struct_chaining"_test = [] {
        char const* argv[] = {"tyr", "--repo", "work", "add", "project=CoolProj"};
        auto        g      = reopts::parse<Globals>(std::span<char const* const>{argv, 5});
        expect(g.has_value());
        auto v = reopts::parse_args<VerbArgs>(g->value.rest);
        expect(v.has_value());
        expect(v->verb == "add");
        expect(v->extra == "project=CoolProj");
    };

    "parse_args_second_plain_span"_test = [] {
        char const* argv[] = {"tyr", "--repo", "work", "add", "--", "x"};
        auto        g      = reopts::parse<Globals>(std::span<char const* const>{argv, 6});
        expect(g.has_value());
        auto v = reopts::parse_args<PayloadArgs>(g->value.rest);
        expect(v.has_value());
        expect(v->verb == "add");
        expect(v->tail.size() == 1u);
        expect(std::string_view{v->tail[0]} == "x");
    };

    "parse_args_variant_dispatch"_test = [] {
        char const* argv[] = {"add", "--file=x"};
        auto        v      = reopts::parse_args<Verbs>(std::span<char const* const>{argv, 2});
        expect(v.has_value());
        expect(std::holds_alternative<Add>(*v));
        expect(std::get<Add>(*v).file == "x");
        auto e = reopts::parse_args<Verbs>(std::span<char const* const>{});
        expect(!e.has_value());
        expect(e.error().code == reopts::ParseErrc::MissingRequiredParam);
    };

    "parse_args_empty_rules"_test = [] {
        auto ok = reopts::parse_args<AllOptional>(std::span<char const* const>{});
        expect(ok.has_value());
        expect(!ok->opt.has_value());
        auto bad = reopts::parse_args<NeedOne>(std::span<char const* const>{});
        expect(!bad.has_value());
        char const* argv[] = {"--req", "x"};
        auto        good   = reopts::parse_args<NeedOne>(std::span<char const* const>{argv, 2});
        expect(good.has_value());
        expect(good->req == "x");
    };

    "parse_args_argc_argv"_test = [] {
        char const* argv[] = {"add", "extra"};
        auto        v      = reopts::parse_args<VerbArgs>(2, argv);
        expect(v.has_value());
        expect(v->verb == "add");
        expect(v->extra == "extra");
    };

    "remainder_no_heap_for_borrowed"_test = [] {
        char const* argv[] = {"--repo", "work", "add", "x"};
        auto res = reopts::detail::parse_struct<ViewGlobals>(std::span<char const* const>{argv, 4});
        expect(res.has_value());
        expect(res->repo.value() == "work");
        expect(res->rest.size() == 2u);
    };

    "remainder_help_renders_placeholder"_test = [] {
        std::string m   = reopts::help_message<Globals>("tyr");
        auto        has = [&](std::string_view n) { return m.find(n) != std::string::npos; };
        expect(has("Usage: tyr [options] [<args...>]"));
        expect(has("[<args...>]"));
        expect(!has("-- rest"));
        expect(!has("[-- args...]"));
    };

    "remainder_help_uses_member_text"_test = [] {
        std::string m   = reopts::help_message<HelpGlobals>("tyr");
        auto        has = [&](std::string_view n) { return m.find(n) != std::string::npos; };
        expect(has("Top globals"));
        expect(has("Verb and payload"));
        expect(has("[<args...>]"));
    };

    "remainder_help_bare_placeholder"_test = [] {
        std::string m   = reopts::help_message<HelpBare>("tyr");
        auto        has = [&](std::string_view n) { return m.find(n) != std::string::npos; };
        expect(has("[<args...>]"));
    };
}
