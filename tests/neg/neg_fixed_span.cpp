#include <reopts/reopts.hpp>
#include <span>
#include <string>

struct S {
    std::string                     mode;
    std::span<char const* const, 3> rest;
};

int main() {
    char const* argv[] = {"prog", "--mode=x", "--", "a", "b", "c"};
    auto        r      = reopts::parse<S>(6, argv);
    (void)r;
}
