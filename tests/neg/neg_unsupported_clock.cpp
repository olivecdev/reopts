#include <reopts/chrono.hpp>
#include <reopts/reopts.hpp>

struct S {
    std::chrono::time_point<std::chrono::steady_clock, std::chrono::seconds> tick;
};

int main() {
    char const* argv[] = {"prog"};
    auto r             = reopts::parse<S>(1, argv);
    (void)r;
}
