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
    auto options = reopts::parse<ServerOptions>({argv, static_cast<std::size_t>(argc)});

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

`reopts` also acknowledges that Windows is just different and lets you write:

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

> **Note on encoding:** option names are matched against C++ identifiers (always ASCII). On Windows
> the library upscales ASCII to UTF-16 for comparison with zero allocations. Values may use any
> encoding, but flag names must be ASCII.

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
  - `options.value()`, which throws `std::bad_expected_access` if parsing failed.
- **Multi-platform**: `reopts` works on any Unix-like OS and Windows and acknowledges
  platform specificities (`reopts::GNUStyle` / `reopts::PowerShellStyle`).
- **Simple to use**: Just define a struct with your options and call `reopts::parse<YourStruct>(args)`.
- **Strong defaults**: Type conventions infer option names, whether they are named or positional, optional or required, unique or counting flags, enums as choices — all using GNU CLI style by default.
- **Powerful when needed**: Customize runtime parsing via `ParseOptions` and customize reflection via `reopts::help<T>` / `reopts::meta<T>` with `reopts::opt` / `reopts::pos` / `reopts::desc`.
- **Thoughtful compilation design**: While we opted for the legacy header design (no modules), we
designed this header carefully to avoid unnecessary recompilation and binary bloat. It's best used
as an implementation detail of a CLI-specific translation unit, so compilation times remain
controlled.

## Type conventions

<details>
<summary>Click to expand type → CLI mapping</summary>

Fields default to **named options** (`--<member_name>`). Wrap with `reopts::pos` to make them
positional, or use `std::span<const char* const>` for tail/variadic positionals. Plain scalars are
**required**; `std::optional`, `std::vector`, `bool`, `reopts::counter` and `std::span` are
optional.

| C++ Field Type | CLI Kind | Example | Required? |
| --- | --- | --- | --- |
| `bool` | Toggle flag | `--verbose` | No (`false`) |
| `reopts::counter` | Counting flag | `-vvv` | No (`0`) |
| `int`, `double`, `float` | Named scalar | `--port 8080` | **Yes** |
| `std::string_view` | Zero-copy | `--host localhost` | **Yes** |
| `std::string`, `std::filesystem::path` | Owning | `--name "John Doe"` | **Yes** |
| `std::optional<T>` | Optional | `--port 8080` | No (`nullopt`) |
| `std::vector<T>` | Repeated | `-I /include -I /src` | No (empty) |
| `enum` / `enum class` | Choice | `--format json` | **Yes** |
| `std::chrono::duration` | Duration | `--timeout 500ms` | **Yes** |
| `std::chrono::sys_time` | Timestamp | `--date 2026-09-03T23:37:57Z` | **Yes** |
| `reopts::pos<T>` | Positional | `app <file>` | **Yes** |
| `std::span<const char* const>` | Tail / variadic | `app a.txt b.txt` / `-- a b` | No (empty) |

See [`docs/api.md`](docs/api.md) for the full parsing engine and grammar details.

</details>

## Metadata

`reopts` selects metadata at compile time with a layered architecture:

- **Zero config** — just a struct, field names become `--field_name`.
- **`reopts::help<T>`** — ordinal tuple for simple help strings / short flags.
- **`reopts::meta<T>`** — sparse, pointer-to-member descriptors for production CLIs, more resilient
  to refactorings (field renames, reordering, adding/removing fields).

### 1. Zero config

<details>
<summary>Minimal example — no traits</summary>

```cpp
struct ServerOptions {
    std::string_view host; // --host <value>  (required)
    int port;              // --port <value>  (required)
    bool verbose;          // --verbose       (optional, false)
};

// --host localhost --port 8080 --verbose
auto opts = reopts::parse<ServerOptions>({argv, static_cast<std::size_t>(argc)});
```

</details>

### 2. `reopts::help<T>` — ordinal help strings

<details>
<summary>How it works — ordinal tuple, <code>const char*</code> or <code>reopts::desc</code></summary>

Use when every field just needs a help string (and optionally a short flag). The tuple **must** have
exactly one element per struct field, in declaration order. Elements are either a plain `const
char*` or a `reopts::desc`.

<details>
<summary>Plain <code>const char*</code> — one string per field</summary>

```cpp
struct ServerOptions {
    std::string_view host;
    int port;
    bool verbose;
    std::optional<std::filesystem::path> directory;
};

// Plain help strings — one per field, same order as the struct
template <>
inline constexpr auto reopts::help<ServerOptions> = std::tuple{
    "Hostname to bind to",          // host
    "Port to listen on",            // port
    "Enable verbose logging",       // verbose
    "Directory to serve files from" // directory
};

// Now reopts::help_message<ServerOptions>("server") renders:
// Usage: server [options]
// Options:
//   --host <value>       Hostname to bind to
//   --port <value>       Port to listen on
//   --verbose            Enable verbose logging
//   --directory <value>  Directory to serve files from
```

</details>

<details>
<summary>With short flags via <code>reopts::desc</code></summary>

```cpp
struct ServerOptions {
    std::string_view host;
    int port;
    bool verbose;
    std::optional<std::filesystem::path> directory;
};

template <>
inline constexpr auto reopts::help<ServerOptions> = std::tuple{
    reopts::desc{'h', "Hostname to bind to"},
    reopts::desc{'p', "Port to listen on"},
    reopts::desc{'v', "Enable verbose logging"},
    "Directory to serve files from"  // no short flag, just a string
};

// Accepts: --host / -h, --port / -p, --verbose / -v
// Help renders both long and short forms:
//   -h, --host <value>       Hostname to bind to
//   -p, --port <value>       Port to listen on
//   -v, --verbose            Enable verbose logging
//       --directory <value>  Directory to serve files from
```

</details>

> `reopts::desc` is only valid inside `reopts::help<T>`:
> ```cpp
> struct desc {
>     char short_name;
>     std::string_view help;
> };
> // desc(char short_name, std::string_view help)
> ```

</details>

### 3. `reopts::meta<T>` — full customization with `reopts::opt` and `reopts::pos`

<details>
<summary>Trait shape and <code>reopts::opt</code> / <code>reopts::pos</code> constructors</summary>

For production CLIs you need aliases, selective short flags, and positional arguments. Specialize `reopts::meta<T>`:

```cpp
template <typename T>
struct reopts::meta {
    static constexpr std::string_view name;  // subcommand name (defaults to lowercased struct name)
    static constexpr std::string_view help;  // subcommand help
    static constexpr auto fields;            // tuple of reopts::opt / reopts::pos
};
```

`fields` is a tuple of `reopts::opt<MemberPtr>` / `reopts::pos<MemberPtr>` — mapped by
**pointer-to-member**, so order and count don't need to match the struct. Unmentioned fields keep
their default name and no help.

`reopts::opt` constructors (same for `reopts::pos`):

```cpp
opt(char short_name, std::string_view help)
opt(char short_name, std::initializer_list<std::string_view> aliases, std::string_view help)
opt(std::initializer_list<std::string_view> aliases, std::string_view help)
opt(std::string_view help)
```

</details>

<details>
<summary><strong>Example:</strong> aliases, short flags, and help — <code>reopts::opt</code></summary>

```cpp
struct ServerOptions {
    std::string_view host;
    int port;
    bool verbose;
    std::optional<std::filesystem::path> directory;
    std::vector<std::string_view> tags;
};

template <>
struct reopts::meta<ServerOptions> {
    static constexpr std::string_view name = "serve";
    static constexpr std::string_view help = "Run the HTTP server";
    static constexpr auto fields = std::tuple{
        reopts::opt<&ServerOptions::host>{{"hostname", "addr"}, "Hostname to bind to"},
        reopts::opt<&ServerOptions::port>{'p', "Port to listen on"},
        reopts::opt<&ServerOptions::verbose>{'v', "Enable verbose logging"},
        reopts::opt<&ServerOptions::directory>{"Directory to serve files from"},
        reopts::opt<&ServerOptions::tags>{'t', {"tag"}, "Tags to attach (repeatable)"},
    };
};

// Accepts any alias: --host, --hostname, --addr, -p, -v, --directory, -t/--tag
// ./app --hostname localhost -p 8080 -v --tag alpha --tag beta
```

</details>

## Layered architecture

| Level | What you write | When to use |
| --- | --- | --- |
| Zero config | `struct T { ... };` | Prototypes, internal tools |
| `reopts::help<T>` | `inline constexpr auto help<T> = tuple{...}` | Simple CLIs where every field has help |
| `reopts::meta<T>` | `struct meta<T> { name, help, fields{ opt<...>, pos<...>} };` | Production CLIs with aliases, short flags, positionals |

`reopts` picks the available layer at compile time, so you can start zero-config and grow into `help<T>` then `meta<T>` without changing call sites.

<details>
<summary><strong>Example:</strong> positional arguments — <code>reopts::pos</code> and tail <code>span</code></summary>

```cpp
struct Copy {
    std::string_view src;   // required positional
    std::string_view dst;   // required positional
    bool force;
    std::span<const char* const> extra; // tail / variadic (captures -- or trailing args)
};

template <>
struct reopts::meta<Copy> {
    static constexpr std::string_view help = "Copy a file";
    static constexpr auto fields = std::tuple{
        reopts::pos<&Copy::src>{"Source file"},
        reopts::pos<&Copy::dst>{"Destination file"},
        reopts::opt<&Copy::force>{'f', "Overwrite existing file"},
        // extra is automatically variadic — no descriptor needed, or:
        // reopts::pos<&Copy::extra>{"Extra arguments after --"}
    };
};

// Usage: app <src> <dst> [options] [-- <extra>...]
// app notes.txt notes.bak -f -- extra1 extra2
// help_message<Copy>("app") renders a "Positional Arguments:" section.
```

</details>

<details>
<summary><strong>Example:</strong> mixing <code>opt</code> and <code>pos</code> with rich types (enum, duration, counter)</summary>

```cpp
enum class Format { json, yaml, toml };

struct Convert {
    std::filesystem::path input;          // required positional
    std::optional<std::filesystem::path> output;
    Format format = Format::json;         // choice via reflection, O(log N)
    std::chrono::milliseconds timeout{500};
    reopts::counter verbosity;            // -v, -vv, -vvv
    std::vector<std::string_view> include;
};

template <>
struct reopts::meta<Convert> {
    static constexpr auto fields = std::tuple{
        reopts::pos<&Convert::input>{"Input file"},
        reopts::opt<&Convert::output>{'o', {"out"}, "Output file (default: stdout)"},
        reopts::opt<&Convert::format>{"Output format: json, yaml, toml"},
        reopts::opt<&Convert::timeout>{"Timeout (e.g. 500ms, 2s, 1min)"},
        reopts::opt<&Convert::verbosity>{'v', "Increase verbosity (repeatable)"},
        reopts::opt<&Convert::include>{'I', "Additional include path (repeatable)"},
    };
};

// app input.txt -o out.json --format yaml --timeout 2s -vv -I /include -I /src
```

</details>

### 4. Generating help text

<details>
<summary>Compile-time <code>help_message&lt;T&gt;</code> with <code>help</code> / <code>meta</code></summary>

```cpp
#include <reopts/reopts.hpp>
#include <print>

struct ServerOptions {
    std::string_view host;
    int port;
    bool verbose;
};

template <>
inline constexpr auto reopts::help<ServerOptions> = std::tuple{
    reopts::desc{'h', "Hostname to bind to"},
    reopts::desc{'p', "Port to listen on"},
    reopts::desc{'v', "Enable verbose output"},
};

int main(int argc, char** argv) {
    if (argc == 1) {
        std::print("{}", reopts::help_message<ServerOptions>("server"));
        // Usage: server [options]
        // Options:
        //   -h, --host <value>    Hostname to bind to
        //   -p, --port <value>    Port to listen on
        //   -v, --verbose         Enable verbose output
        return 0;
    }
    auto opts = reopts::parse<ServerOptions>({argv, static_cast<std::size_t>(argc)});
    // ...
}
```

`reopts::help_message<T>(program_name)` is generated at compile time from reflection and `help`/`meta`. With `meta` it also prints `name`/`help` and a `Positional Arguments:` section for `reopts::pos` fields.

</details>

## More examples

### Git subcommands as `std::variant`

<details>
<summary>Variant of structs — subcommand name defaults to lowercased struct name</summary>

Subcommand name defaults to the lowercased struct name; override with `reopts::meta<T>::name`.

```cpp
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

template <>
struct reopts::meta<Commit> {
    static constexpr std::string_view help = "Record changes to the repository";
    static constexpr auto fields = std::tuple{
        reopts::opt<&Commit::message>{'m', "Commit message"},
    };
};

using GitOptions = std::variant<Commit, Push, Stage, Checkout>;

template <typename... Ts>
struct overloads : Ts... { using Ts::operator()...; };

int main(int argc, char** argv) {
    auto options = reopts::parse<GitOptions>({argv, static_cast<std::size_t>(argc)});

    if (!options) {
        std::print("Error: {}\n",options.error().message());
        std::print("{}", reopts::help_message<GitOptions>("git"));
        return 1;
    }

    // Using the std::variant::visit member function.
    options->visit(overloads{
        [](const Commit& o) { std::print("Committing: {}\n", o.message); },
        [](const Push& o)   { std::print("Pushing {} -> {}\n", o.remote, o.branch); },
        [](const Stage& o)  {
            std::print("Staging {} files\n", o.files.size());
            for (auto const& f : o.files) std::print("  {}\n", f.string());
        },
        [](const Checkout& o) {
            std::print("Checkout {}", o.ref);
            if (o.path) std::print(" -> {}", o.path->string());
            std::print("\n");
        }
    });
}
```

```sh
# git commit -m "initial"
# git push origin main
# git stage file1.txt file2.txt
```

</details>

### Custom `ParseOptions`

<details>
<summary>Runtime prefix / separator control — <code>GNUStyle</code> vs <code>PowerShellStyle</code> vs custom</summary>

`reopts::parse` takes an optional `ParseOptions` to control prefix/separator handling at runtime.
Two presets are provided — `reopts::GNUStyle` (default) and `reopts::PowerShellStyle` — or you can build
your own.

```cpp
template <typename CharT>
struct ParseOptions {
    std::inplace_vector<std::basic_string_view<CharT>, 4> long_prefixes;  // e.g. "--", "/"
    std::inplace_vector<std::basic_string_view<CharT>, 4> short_prefixes; // e.g. "-"
    std::inplace_vector<std::basic_string_view<CharT>, 4> kv_separators;  // e.g. "=", ":"
    bool allow_short_attachments; // -p8080 as -p 8080
    bool allow_short_clustering;  // -abc as -a -b -c
    bool allow_tail_arguments;    // -- to end options
    bool case_sensitive;          // --Port vs --port
};

static constexpr ParseOptions<char> GNUStyle = {
    .long_prefixes = {"--"},
    .short_prefixes = {"-"},
    .kv_separators = {"="},
    .allow_short_attachments = true,
    .allow_short_clustering = true,
    .allow_tail_arguments = true,
    .case_sensitive = true,
};

static constexpr ParseOptions<wchar_t> PowerShellStyle = {
    .long_prefixes = {L"-"},              // -NoProfile, -Path (never "/": in PowerShell, / starts a path)
    .short_prefixes = {},
    .kv_separators = {L":"},             // -Path:C:\Temp
    .allow_short_attachments = false,
    .allow_short_clustering = false,     // -abc is one name, not -a -b -c
    .allow_tail_arguments = true,         // -- ends parameter parsing
    .case_sensitive = false,             // PowerShell parameters are case-insensitive
};
```

Custom example — a taskwarrior-like CLI with `:` as separator and case-insensitive keys:

```cpp
struct Mod {
    std::vector<std::string_view> ids;
    std::optional<std::string_view> project;
    std::optional<std::string_view> description;
    std::vector<std::string_view> tags_to_add;
};

template <>
struct reopts::meta<Mod> {
    static constexpr auto fields = std::tuple{
        reopts::pos<&Mod::ids>{"IDs to modify"},
        reopts::opt<&Mod::project>{{"proj"}, "Project name"},
        reopts::opt<&Mod::description>{{"desc"}, "Task description"},
        reopts::opt<&Mod::tags_to_add>{{"tag"}, "Tags to add (repeatable)"},
    };
};

int main(int argc, char** argv) {
    reopts::ParseOptions<char> taskStyle{
        .long_prefixes = {""},      // no prefix: proj:Home
        .short_prefixes = {},
        .kv_separators = {":"},     // proj:Home, description:"Fix bug"
        .allow_short_attachments = false,
        .allow_short_clustering = false,
        .allow_tail_arguments = true,
        .case_sensitive = false,
    };

    // task mod 1 proj:Home desc:"Fix the bug" tag:urgent
    auto opts = reopts::parse<Mod>({argv, static_cast<std::size_t>(argc)}, taskStyle);
    // ...
}
```

On Windows, prefer the `wstring_view` overload and `PowerShellStyle`:

```cpp
// Automatically splits GetCommandLineW() into tokens, no argv needed
auto opts = reopts::parse<ServerOptions>(GetCommandLineW(), reopts::PowerShellStyle);
// Accepts: -host:localhost -port:8080 (case-insensitive; `/` never starts a parameter)
```

</details>

### Error handling

<details>
<summary><code>ParseError</code> handling — switch or monadic</summary>

```cpp
auto opts = reopts::parse<ServerOptions>({argv, static_cast<std::size_t>(argc)});

opts.and_then([](ServerOptions o) {
    std::print("Listening on {}:{}\n", o.host, o.port);
}).or_else([](reopts::ParseError e) {
    std::print("Parse error {}\n", e.message());
});
```

</details>

---

See [`docs/api.md`](docs/api.md) for the complete API reference.
