#include <reopts/chrono.hpp>
#include <reopts/reopts.hpp>

struct lame_clock {
    using duration = std::chrono::milliseconds;
};

struct S {
    std::optional<std::chrono::time_point<lame_clock, std::chrono::seconds>> tick;
};

int main() {
    char const* argv[] = {"prog"};
    auto        r      = reopts::parse<S>(1, argv);
    (void)r;
}
