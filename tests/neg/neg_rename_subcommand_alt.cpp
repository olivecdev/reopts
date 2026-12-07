#include <reopts/reopts.hpp>
#include <variant>

struct Add {
    int x = 0;
};

struct[[= reopts::Rename{"mod"}]] Modify {
    int y = 0;
};

using V = std::variant<Add, Modify>;

int main() {
    char const* argv[] = {"prog", "add"};
    auto        r      = reopts::parse<V>(2, argv);
    (void)r;
}
