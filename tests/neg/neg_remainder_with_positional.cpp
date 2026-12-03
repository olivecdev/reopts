#include <reopts/reopts.hpp>
#include <span>
#include <string>

struct S {
    [[= reopts::Pos]] std::string                        file;
    [[= reopts::Remainder]] std::span<char const* const> rest;
};

int main() {
    char const* argv[] = {"prog", "a.txt", "add"};
    auto        r      = reopts::parse<S>(3, argv);
    (void)r;
}
