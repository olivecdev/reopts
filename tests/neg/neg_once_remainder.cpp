#include <reopts/reopts.hpp>
#include <span>
#include <string>

struct S {
    std::string                                                            mode;
    [[= reopts::Once]][[= reopts::Remainder]] std::span<char const* const> rest;
};

int main() {
    char const* argv[] = {"prog", "--mode=x", "a"};
    auto        r      = reopts::parse<S>(3, argv);
    (void)r;
}
