#include <reopts/reopts.hpp>

struct Bad {
    union {
        int   i;
        float f;
    };
};

int main() {
    char const* argv[] = {"prog"};
    auto        r      = reopts::parse<Bad>(1, argv);
    (void)r;
}
