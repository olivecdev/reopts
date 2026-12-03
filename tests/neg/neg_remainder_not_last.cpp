#include <reopts/reopts.hpp>
#include <span>
#include <string>

struct S {
    std::string                                          mode;
    [[= reopts::Remainder]] std::span<char const* const> rest;
    std::string                                          extra;
};

int main() {
    char const* argv[] = {"prog", "--mode=x", "add"};
    auto        r      = reopts::parse<S>(3, argv);
    (void)r;
}
