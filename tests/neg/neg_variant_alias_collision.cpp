#include <reopts/reopts.hpp>
#include <variant>

struct Add {
    int x = 0;
};

struct[[= reopts::Alternate{"add"}]] Create {
    int y = 0;
};

using V = std::variant<Add, Create>;

int main() {
    char const* argv[] = {"prog", "add"};
    auto        r      = reopts::parse<V>(2, argv);
    (void)r;
}
