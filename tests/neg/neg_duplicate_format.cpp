#include <reopts/chrono.hpp>
#include <reopts/reopts.hpp>

struct S {
    [[= reopts::Format{"%Y-%m-%d"}]][[= reopts::Format{"%d.%m.%Y"}]] std::chrono::sys_days date;
};

int main() {
    char const* argv[] = {"prog"};
    auto        r      = reopts::parse<S>(1, argv);
    (void)r;
}
