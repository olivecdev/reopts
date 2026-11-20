#include <reopts/reopts.hpp>
#include <variant>

struct[[= reopts::Alternate{"-rm"}]] Remove {
    int x = 0;
};

struct Add {
    int y = 0;
};

struct Tool {
    std::variant<Remove, Add> sub;
};

int main() {
    char const* argv[] = {"prog", "add"};
    auto        r      = reopts::parse<Tool>(2, argv);
    (void)r;
}
