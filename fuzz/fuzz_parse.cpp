#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <optional>
#include <reopts/reopts.hpp>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <variant>
#include <vector>

namespace {

    enum class Color { Red, Green, Blue };

    struct GnuArgs {
        bool                                               verbose = false;
        int                                                port;
        std::string                                        host;
        std::optional<int>                                 level;
        std::vector<std::string>                           inc;
        [[= reopts::Short{'t'}]] std::chrono::milliseconds timeout;
        std::chrono::sys_days                              date;
        std::optional<std::chrono::sys_days>               since;
        std::vector<std::chrono::milliseconds>             budgets;
        std::filesystem::path                              out;
        Color                                              color;
        [[= reopts::No]] bool                              sync      = true;
        [[= reopts::Count]] int                            verbosity = 0;
        std::span<char const* const>                       rest;

        friend bool operator==(GnuArgs const& a, GnuArgs const& b) {
            bool rest_equal = a.rest.size() == b.rest.size() &&
                              std::equal(a.rest.begin(), a.rest.end(), b.rest.begin());
            return a.verbose == b.verbose && a.port == b.port && a.host == b.host &&
                   a.level == b.level && a.inc == b.inc && a.timeout == b.timeout &&
                   a.date == b.date && a.since == b.since && a.budgets == b.budgets &&
                   a.out == b.out && a.color == b.color && a.sync == b.sync &&
                   a.verbosity == b.verbosity && rest_equal;
        }
    };

    struct Add {
        std::string file;
        bool        force = false;

        friend bool operator==(Add const&, Add const&) = default;
    };

    struct Rm {
        std::string file;

        friend bool operator==(Rm const&, Rm const&) = default;
    };

    struct GnuTool {
        std::string           mode;
        std::variant<Add, Rm> cmd;

        friend bool operator==(GnuTool const&, GnuTool const&) = default;
    };

    struct PsArgs {
        int                       port;
        std::string               host;
        bool                      verbose = false;
        [[= reopts::No]] bool     sync    = true;
        std::chrono::milliseconds timeout;
        std::chrono::sys_days     date;

        friend bool operator==(PsArgs const&, PsArgs const&) = default;
    };

    struct PsAdd {
        std::string file;

        friend bool operator==(PsAdd const&, PsAdd const&) = default;
    };

    struct PsRm {
        std::string file;

        friend bool operator==(PsRm const&, PsRm const&) = default;
    };

    struct PsTool {
        std::variant<PsAdd, PsRm> cmd;

        friend bool operator==(PsTool const&, PsTool const&) = default;
    };

    struct RemainderArgs {
        std::optional<std::string>                           repo;
        [[= reopts::Remainder]] std::span<char const* const> rest;

        friend bool operator==(RemainderArgs const& a, RemainderArgs const& b) {
            bool rest_equal = a.rest.size() == b.rest.size() &&
                              std::equal(a.rest.begin(), a.rest.end(), b.rest.begin());
            return a.repo == b.repo && rest_equal;
        }
    };

    [[noreturn]]
    void fail(char const* what) {
        std::fprintf(stderr, "INVARIANT FAILED: %s\n", what);
        std::fflush(stderr);
        __builtin_trap();
    }

    template <typename Char>
    void check_span_remainder(
        reopts::BasicParseError<Char> const& err, std::span<Char const* const> args
    ) {
        if (err.depth > args.size()) {
            fail("depth exceeds argv");
        }
        std::visit(
            [&](auto const& rem) {
                using R = std::remove_cvref_t<decltype(rem)>;
                if constexpr (std::is_same_v<R, std::span<Char const* const>>) {
                    if (!rem.empty() && (rem.data() < args.data() ||
                                         rem.data() + rem.size() > args.data() + args.size())) {
                        fail("argv remainder escapes argv");
                    }
                }
            },
            err.remainder
        );
    }

    void
    check_cmdline_remainder(reopts::BasicParseError<char> const& err, std::string_view cmdline) {
        if (err.depth > cmdline.size() + 1) {
            fail("depth exceeds cmdline");
        }
        std::visit(
            [&](auto const& rem) {
                using R = std::remove_cvref_t<decltype(rem)>;
                if constexpr (std::is_same_v<R, std::string_view>) {
                    if (!rem.empty() &&
                        (rem.data() < cmdline.data() ||
                         rem.data() + rem.size() > cmdline.data() + cmdline.size())) {
                        fail("cmdline remainder escapes input");
                    }
                }
            },
            err.remainder
        );
    }

    template <typename T, typename Style, typename Char>
    void check_deterministic(std::span<Char const* const> args) {
        auto first_parse    = reopts::parse<T, Style, Char>(args);
        auto second_parse   = reopts::parse<T, Style, Char>(args);
        auto outcomes_agree = [&] {
            if (first_parse.has_value() != second_parse.has_value()) {
                fail("nondeterministic success");
            }
            if (!first_parse.has_value()) {
                if (first_parse.error().code != second_parse.error().code ||
                    first_parse.error().argv != second_parse.error().argv) {
                    fail("nondeterministic error");
                }
                check_span_remainder(first_parse.error(), args);
                auto volatile error_text = reopts::message(first_parse.error());
                (void)error_text;
                return false;
            }
            if (!(first_parse->value == second_parse->value) ||
                first_parse->prog != second_parse->prog) {
                fail("nondeterministic value");
            }
            auto volatile help_text = reopts::help_message<T, Style>("prog");
            (void)help_text;
            return true;
        };
        (void)outcomes_agree();
    }

    template <typename T, typename Style, typename Char>
    void check_parse_args_deterministic(std::span<Char const* const> args) {
        auto first_parse  = reopts::parse_args<T, Style, Char>(args);
        auto second_parse = reopts::parse_args<T, Style, Char>(args);
        if (first_parse.has_value() != second_parse.has_value()) {
            fail("nondeterministic parse_args success");
        }
        if (!first_parse.has_value()) {
            if (first_parse.error().code != second_parse.error().code ||
                first_parse.error().argv != second_parse.error().argv) {
                fail("nondeterministic parse_args error");
            }
            return;
        }
        if (!(*first_parse == *second_parse)) {
            fail("nondeterministic parse_args value");
        }
    }

    void run_bytes(unsigned char const* data, unsigned long size) {
        if (size > 16384) {
            size = 16384;
        }
        std::vector<std::string> arg_storage;
        std::string              current_arg;
        for (unsigned long i = 0; i < size && arg_storage.size() < 64; ++i) {
            if (data[i] == 0) {
                arg_storage.push_back(current_arg);
                current_arg.clear();
            } else {
                if (current_arg.size() < 512) {
                    current_arg.push_back(static_cast<char>(data[i]));
                }
            }
        }
        arg_storage.push_back(current_arg);

        std::vector<char const*> argv;
        argv.push_back("prog");
        for (auto const& s : arg_storage) {
            argv.push_back(s.c_str());
        }
        std::span<char const* const> args{argv.data(), argv.size()};

        check_deterministic<GnuArgs, reopts::GNUStyle>(args);
        check_deterministic<PsArgs, reopts::PowerShellStyle>(args);
        check_deterministic<GnuTool, reopts::GNUStyle>(args);
        check_deterministic<PsTool, reopts::PowerShellStyle>(args);
        check_deterministic<RemainderArgs, reopts::GNUStyle>(args);
        check_parse_args_deterministic<RemainderArgs, reopts::GNUStyle>(args);

        std::string_view cmdline{reinterpret_cast<char const*>(data), size};
        if (auto pos = cmdline.find('\0'); pos != std::string_view::npos) {
            cmdline.remove_suffix(cmdline.size() - pos);
        }
        {
            auto first_parse  = reopts::parse<GnuArgs>(cmdline);
            auto second_parse = reopts::parse<GnuArgs>(cmdline);
            if (first_parse.has_value() != second_parse.has_value()) {
                fail("nondeterministic cmdline success");
            }
            if (!first_parse.has_value() && first_parse.error().code != second_parse.error().code) {
                fail("nondeterministic cmdline error");
            }
            if (!first_parse.has_value()) {
                check_cmdline_remainder(first_parse.error(), cmdline);
            }
        }
    }

} // namespace

#if defined(__AFL_COMPILER) || !defined(__clang__)
int main() {
    std::string input;
    char        buf[4096];
    while (input.size() < 16384) {
        std::size_t n = std::fread(buf, 1, sizeof(buf), stdin);
        if (n == 0) {
            break;
        }
        input.append(buf, n);
    }
    run_bytes(reinterpret_cast<unsigned char const*>(input.data()), input.size());
    return 0;
}
#else
extern "C" int LLVMFuzzerTestOneInput(unsigned char const* data, unsigned long size) {
    run_bytes(data, size);
    return 0;
}
#endif
