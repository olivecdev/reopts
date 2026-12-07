#include <reopts/reopts.hpp>
#include <string>

struct S {
    [[= reopts::Rename{"in-file"}]][[= reopts::Alternate{"input"}]] std::string input;
};

int main() {
    char const* argv[] = {"prog"};
    auto        r      = reopts::parse<S>(1, argv);
    (void)r;
}
