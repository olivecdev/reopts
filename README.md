                                                             ░██               
                                                             ░██               
                ░██░████  ░███████   ░███████  ░████████  ░████████  ░███████  
░██████ ░██████ ░███     ░██    ░██ ░██    ░██ ░██    ░██    ░██    ░██        
                ░██      ░█████████ ░██    ░██ ░██    ░██    ░██     ░███████  
                ░██      ░██        ░██    ░██ ░███   ░██    ░██           ░██ 
                ░██       ░███████   ░███████  ░██░█████      ░████  ░███████  
                                               ░██                             
                                               ░██                             


> C++26 Static Reflection-based command line parser.

## Why?

C++ has good command line parsers from all ages, from `Boost.Program_options` to `bfgroup::lyra`.
But none of them are able to operate without allocating memory for the intermediary steps and
produce a struct value in a simple way like this:

```cpp
// 1. Define a simple struct with your options
struct ServerOptions {
    std::string_view host;
    int port;
    bool verbose;
    // Beware that operating systems don't require paths to be valid text, so let's treat it
    // differently from just a string_view.
    std::optional<std::filesystem::path> directory;
};

int main(int argc, char** argv) {
    // 2. Parsing creates a value of type std::expected<ServerOptions, reopts::ParseError>.
    auto options = reopts::parse<ServerOptions>(argc, argv);

    // Value semantics: you don't have to use const& everywhere.
    // You don't have to use the monadic interface if you don't like it.
    options.and_then([](ServerOptions opts) {
        // 3. Use the value.
        std::cout << "Server will run on " << opts.host << ":" << opts.port << "\n";
        if (opts.verbose) {
            std::cout << "Verbose mode enabled\n";
        }
        if (opts.directory) {
            std::cout << "Serving files from: " << *opts.directory << "\n";
        }
    }).or_else([](reopts::ParseError err) {
        // 4. Handle errors.
        std::cerr << "Error parsing command line: " << err.message() << "\n";
    });


    return 0;
}
```

`reopts` also acknowledges that Windows is just different and let us write:

```cpp
#include <reopts/reopts.hpp>
#include <Windows.h>

int main() {
    auto options = reopts::parse<ServerOptions>(GetCommandLineW());

    options.and_then([](const ServerOptions& opts) {
        // Use the value.
    }).or_else([](const reopts::ParseError& err) {
        // Handle errors.
    });

    return 0;
}
```

## Features

- **No intermediary allocations, no heap usage**: If you use owning types in your parsed structs, then
their allocations are unavoidable (and desired, right?). The parser itself is heap-allocation-free.
- **No external dependencies**: `reopts` is a single header library with no dependencies other than the C++
standard library and a fresh enough compiler that supports C++26 reflection.
- **Type-safe, macro-free**: The parser uses C++26 reflection to infer option attributes and
translate them into your desired struct. No macros, no code generation, no boilerplate, just simple
aggregate types and value semantics.
- **Flexible error handling**: The parser returns a `std::expected<YourStruct, reopts::ParseError>`, so
you can handle errors as you wish: 
  - `if (options) { ... } else { ... }`
  - `options.and_then(...).or_else(...)`
  - `options.value_or(...)`
  - `options.value()`, which throws a `std::bad_expected_access` if the parsing failed.
- **Multi-platform**: `reopts` works on any Unix like operating system and Windows and acknowledges
  platform specificities.
- **Simple to use**: Just define a struct with your options and call `reopts::parse<YourStruct>(argc, argv)`.
- **Strong defaults**: Our type convention allows inferring option names, whether they are named or
positional, optional or required, unique or counting flags, enums as choices, all using the GNU CLI
style by default.
- **Powerfull when needed**: You can customize the parser runtime behaviour via `ParseOptions` if GNU is
not enough for your use case. You can also attach some type traits to your structs to give them alternate
names, help messages, mark them as positional etc, influencing the reflection step.
- **Thoughtful compilation design**: While we opted for the legacy header design (no modules), we
designed this header carefully to avoid unnecessary recompilation and binary bloat. It's best used
as an implementation detail of a CLI-specific translation unit, so compilation times remain
controlled.

## Examples

Git subcommands as std::variant:

```cpp
// 1. Define a variant of structs for each subcommand. The subcommand name defaults to the
// lowercased struct name, but you can override it with a type trait.
struct Commit {
    std::string message;
};

struct Push {
    std::string remote;
    std::string branch;
};

struct Stage {
    std::vector<std::filesystem::path> files;
};

struct Checkout {
    std::string ref;
    std::optional<std::filesystem::path> path;
};

using GitOptions = std::variant<Commit, Push, Stage, Checkout>;
template <typename... Ts>
struct overloads : Ts... { using Ts::operator()...; };
void match(GitOptions o) {
    return o.visit(overloads{
        [](Commit opts) {
            std::cout << "Committing with message: " << opts.message << "\n";
        },
        [](Push opts) {
            std::cout << "Pushing to remote: " << opts.remote << " branch: " << opts.branch << "\n";
        },
        [](Stage opts) {
            std::cout << "Staging files:\n";
            for (const auto& file : opts.files) {
                std::cout << "  " << file << "\n";
            }
        },
        [](Checkout opts) {
            std::cout << "Checking out ref: " << opts.ref;
            if (opts.path) {
                std::cout << " to path: " << *opts.path;
            }
            std::cout << "\n";
        }
    });
}

  int main (int argc, char** argv) {
    auto options = reopts::parse<GitOptions>(argc, argv);

    options.and_then([](GitOptions opts) {
        opts.match();
    }).or_else([](reopts::ParseError err) {
        std::cerr << "Error parsing command line: " << err.message() << "\n";
    });

    return 0;
};
```

Custom style CLI, like taskwarrior:

```cpp
struct Mod {
std::vector<std::string_view> ids;
std::optional<std::string_view> project;
std::optional<std::string_view> description;
std::vector<std::string_view> tags_to_add;
// etc...
};

template <>
struct reopts::meta<Mod> {
    static constexpr auto aliases() {
        return std::tuple{
            reopts::alias<&Mod::project>("proj"),
            reopts::alias<&Mod::description>("desc"),
            reopts::alias<&Mod::tags_to_add>("tag"),
        };
    }
};

int main(int argc, char** argv) {
    // Supports empty option prefix, alternate names (proj vs project) and ':' as a separator for key-value pairs, like
    // task mod 1 proj:Home description:"Fix the bug" +urgent +kids
    auto options = reopts::parse<Mod>(argc, argv, reopts::ParseOptions{
        .prefix = "",
        .separator = ':',
    });

    options.and_then([](Mod opts) {
        // Use the value.
    }).or_else([](reopts::ParseError err) {
        // Handle errors.
    });

    return 0;
}
```

The examples show multiple ways to describe your CLI options, ranging from no description at all
(just a struct with fields, enough for prototyping), to the complete `reopts::meta<T>` description
with short names, multiple aliases and help strings, passing by the simple `reopts::help<T>` tuple
where every field has a help string. The parser selects at compile time which description to use, so
you can start with a simple struct and later add more metadata as your CLI grows in complexity.
Adopting a layered architecture gives you the best of both worlds:
- Zero config for quick prototypes (`reopts::parse<T>(args)`).
- Ordinal tuples (`reopts::help<T>`) for simple structs where every field has a help string.
- Sparse member pointers for production CLIs with aliases, short names, help strings and more (`reopts::meta<T>`).
