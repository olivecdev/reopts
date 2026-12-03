#include <reopts/reopts.hpp>
#include <span>
#include <string>

struct S {
    std::string                                          mode;
    [[= reopts::Remainder]] std::span<char const* const> first;
    [[= reopts::Remainder]] std::span<char const* const> second;
};

int main() {
    char const* argv[] = {"prog", "--mode=x", "add"};
    auto        r      = reopts::parse<S>(3, argv);
    (void)r;
}
