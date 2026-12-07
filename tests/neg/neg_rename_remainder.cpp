#include <reopts/reopts.hpp>
#include <span>
#include <string>

struct S {
    std::string                                                                      mode;
    [[= reopts::Rename{"rest"}]][[= reopts::Remainder]] std::span<char const* const> rest;
};

int main() {
    char const* argv[] = {"prog", "--mode=x"};
    auto        r      = reopts::parse<S>(2, argv);
    (void)r;
}
