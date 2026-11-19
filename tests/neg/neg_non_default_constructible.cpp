#include <reopts/reopts.hpp>
#include <string>

struct S {
    S() = delete;
    std::string mode;
};

int main() {
    char const* argv[] = {"prog", "--mode=x"};
    auto        r      = reopts::parse<S>(2, argv);
    (void)r;
}
