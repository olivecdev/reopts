#include <reopts/reopts.hpp>

struct S {
    [[= reopts::Rename{"fast"}]][[= reopts::No]] bool sync = false;
};

int main() {
    char const* argv[] = {"prog"};
    auto        r      = reopts::parse<S>(1, argv);
    (void)r;
}
