#include <reopts/chrono.hpp>
#include <reopts/reopts.hpp>

struct S {
    std::optional<std::vector<std::chrono::milliseconds>> nested;
    std::vector<std::optional<std::chrono::seconds>>      nested2;
};

int main() {
    char const* argv[] = {"prog"};
    auto r             = reopts::parse<S>(1, argv);
    (void)r;
}
