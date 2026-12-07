#include <reopts/reopts.hpp>
#include <string>

struct S {
    [[= reopts::Rename{"count"}]] std::string label;
    int                                       count = 0;
};

int main() {
    char const* argv[] = {"prog"};
    auto        r      = reopts::parse<S>(1, argv);
    (void)r;
}
