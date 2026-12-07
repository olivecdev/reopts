#include <reopts/reopts.hpp>
#include <string>
#include <variant>

struct Add {
    std::string file = {};
};

struct S {
    int                                           verbose = 0;
    [[= reopts::Rename{"cmd"}]] std::variant<Add> cmd;
};

int main() {
    char const* argv[] = {"prog", "--verbose=1"};
    auto        r      = reopts::parse<S>(2, argv);
    (void)r;
}
