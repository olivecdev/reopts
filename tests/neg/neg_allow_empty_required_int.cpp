#include <reopts/reopts.hpp>

struct S {
    [[= reopts::AllowEmpty]] int count = 0;
};

int main() {
    char const* argv[] = {"prog", "--count=1"};
    auto        r      = reopts::parse<S>(2, argv);
    (void)r;
}
