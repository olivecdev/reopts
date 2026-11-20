#include <reopts/reopts.hpp>

struct S {
    int café = 0;
};

int main() {
    char const* argv[] = {"prog"};
    auto        r      = reopts::parse<S>(1, argv);
    (void)r;
}
