#include <reopts/reopts.hpp>
#include <string>

struct S {
    [[= reopts::AllowEmpty]][[= reopts::Pos]] std::string name;
};

int main() {
    char const* argv[] = {"prog", "x"};
    auto        r      = reopts::parse<S>(2, argv);
    (void)r;
}
