#include <reopts/reopts.hpp>
#include <span>
#include <string>
#include <variant>

struct Add {
    std::string file;
};

struct S {
    std::string                                          mode;
    std::variant<Add>                                    cmd;
    [[= reopts::Remainder]] std::span<char const* const> rest;
};

int main() {
    char const* argv[] = {"prog", "--mode=x", "add", "--file=y"};
    auto        r      = reopts::parse<S>(4, argv);
    (void)r;
}
