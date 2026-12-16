#include <reopts/reopts.hpp>
#include <string>
#include <variant>

struct Add {
    std::string file;
};

struct S {
    std::string                          mode;
    [[= reopts::Once]] std::variant<Add> cmd;
};

int main() {
    char const* argv[] = {"prog", "--mode=x", "add", "--file=y"};
    auto        r      = reopts::parse<S>(4, argv);
    (void)r;
}
