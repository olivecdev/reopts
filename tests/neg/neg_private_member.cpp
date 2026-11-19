#include <reopts/reopts.hpp>
#include <string>

struct S {
    std::string mode;

  private:
    int hidden = 0;
};

int main() {
    char const* argv[] = {"prog", "--mode=x"};
    auto        r      = reopts::parse<S>(2, argv);
    (void)r;
}
