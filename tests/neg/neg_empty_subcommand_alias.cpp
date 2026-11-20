#include <reopts/reopts.hpp>
#include <variant>

struct A {
    int x = 0;
};

struct[[= reopts::Alternate{""}]] B {
    int y = 0;
};

struct Tool {
    std::variant<A, B> sub;
};

int main() {
    char const* argv[] = {"prog", "a"};
    auto        r      = reopts::parse<Tool>(2, argv);
    (void)r;
}
