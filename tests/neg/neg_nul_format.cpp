#include <reopts/chrono.hpp>
#include <reopts/reopts.hpp>

struct S {
    [[= reopts::Format{"%Y\0-%m-%d"}]] std::chrono::sys_days date;
};

int main() {
    char const* argv[] = {"prog"};
    auto        r      = reopts::parse<S>(1, argv);
    (void)r;
}
