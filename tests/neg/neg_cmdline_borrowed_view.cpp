#include <reopts/reopts.hpp>
#include <string_view>

struct S {
    std::string_view input;
};

int main() {
    auto r = reopts::detail::parse_cmdline<S>(std::string_view{"--input=x"});
    (void)r;
}
