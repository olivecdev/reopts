#include <reopts/reopts.hpp>

struct S {
    [[= reopts::Alternate{"café"}]] int verbose = 0;
};

int main() {
    char const* argv[] = {"prog"};
    auto        r      = reopts::parse<S>(1, argv);
    (void)r;
}
