#include <reopts/reopts.hpp>
#include <string>

struct Empty {};

int main() {
    std::string m = reopts::help_message<Empty>("prog");
    (void)m;
}
