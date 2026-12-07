#include <reopts/reopts.hpp>

struct S {
    [[= reopts::AllowEmpty]][[= reopts::Count]] int verbosity = 0;
};

int main() {
    char const* argv[] = {"prog", "--verbosity"};
    auto        r      = reopts::parse<S>(2, argv);
    (void)r;
}
