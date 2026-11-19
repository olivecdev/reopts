#include <reopts/reopts.hpp>
#include <span>
#include <string>

struct S {
    std::wstring                 input;
    std::span<char const* const> rest;
};

int main() {
    wchar_t const* argv[] = {L"prog", L"--input=a", L"--", L"x"};
    auto r                = reopts::parse<S>(4, argv);
    (void)r;
}
