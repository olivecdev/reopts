#include <reopts/reopts.hpp>
#include <variant>

struct FooBar {
    int a = 0;
};

struct Foo_bar {
    int b = 0;
};

using V = std::variant<FooBar, Foo_bar>;

int main() {
    char const* argv[] = {"prog", "foo-bar"};
    auto        r      = reopts::parse<V>(2, argv);
    (void)r;
}
