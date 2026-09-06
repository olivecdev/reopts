# reopts API Reference

`reopts` makes heavy use of `std::string_view` under the assumption of dealing with string literals,
not necessarily null-terminated as they can be sliced from a larger string.

## Core Parsing Engine

## Error Handling

The library uses `std::expected` to return either a successfully parsed struct or a `reopts::ParseError` detailing the failure reason.

### `reopts::ParseError`

A scoped enum detailing the failure reason from the parser engine.

| Enumerator | Trigger Condition |
| --- | --- |
| `UnknownOption` | An unrecognized long or short flag was provided. |
| `MissingValue` | An option expecting a value was provided at the end of the argument list. |
| `InvalidValue` | The value could not be parsed into the target type (e.g., `std::from_chars` failed). |
| `MissingRequiredOption` | A scalar field without a default container wrapper (`std::optional`, `std::vector`) was omitted. |
| `UnexpectedPositional` | A positional argument was provided, but the struct has no unassigned positional fields. |

```cpp
std::string ParseError::message() const;
```

* **Description:** Returns a human-readable message describing the error, suitable for logging or displaying to the user.

### `reopts::parse`

The primary entry point for parsing command-line arguments into a strongly typed aggregate struct.

```cpp
template <typename TargetStruct>
constexpr std::expected<TargetStruct, reopts::ParseError> parse(std::span<const char* const> args, //<1>
                                                             ParseOptions<char> opts = reopts::GNUStyle);
template <typename TargetStruct>
constexpr std::expected<TargetStruct, reopts::ParseError> parse(std::wstring_view args,           //<2>
                                                             ParseOptions<wchar_t> opts = reopts::WinStyle); 
```

* **Description:** Parses a span of pointers to null-terminated strings arguments into
`TargetStruct` with zero intermediary heap allocations. It uses compile time reflection to map
struct fields to command-line flags, and performs simple looping comparison or $O(\log M)$ binary
search at runtime to match flags to struct members.

* **Parameters:**
* `args`: A contiguous view of arguments, typically `std::span{argv, argc}`.
* `options`: Optional configuration flags for the runtime parsing behavior.

* **Returns:** `std::expected` of the populated `TargetStruct` on success, or a `reopts::ParseError` on failure.

* **1. Overload for `std::span<const char* const>`**: Accepts the traditional `argc` and `argv`
parameters from `main(int argc, char* argv[])`, the most common usage pattern across all platforms.

* **2. Overload for `std::wstring_view`**: Accepts the entire command as a single wide string,
splits into tokens at runtime. Intended for use on Windows, due its native API which provides the
command line as a single string, so callers don't need to manually split it into `argv` tokens or
request the UCRT to do it for them.

**NOTE about encoding**: The library matches command line arguments to valid C++ identifiers
(structs and members names). The ISO standard mandates those identifiers to be ASCII, thus the
parser only supports ASCII for the option names. If the Windows overload is used, the library
upscale ASCII to UTF-16 for the parameter name matching, thus avoiding runtime allocations. The
values may be arbitrarily encoded, but the parameter names must use only characters in the ASCII
range to match a reflected struct member, automatically compatible to UTF-8 and mappable to UTF-16.

### ParseOptions

```cpp
template <typename CharT>
struct ParseOptions {
    std::inplace_vector<std::basic_string_view<CharT>, 4> long_prefixes;
    std::inplace_vector<std::basic_string_view<CharT>, 4> short_prefixes;
    std::inplace_vector<std::basic_string_view<CharT>, 4> kv_separators;

    bool allow_short_attachments;
    bool allow_short_clustering;
    bool allow_tail_arguments;
    bool case_sensitive;
};

static constexpr ParseOptions<char> GNUStyle = {
    .long_prefixes = {"--"},           // --port 8080
    .short_prefixes = {"-"},           // -p 8080
    .kv_separators = {"="},            // --port=8080
    .allow_short_attachments = true,   // -p8080
    .allow_short_clustering = true,    // -abc == -a -b -c
    .allow_tail_arguments = true,      // -- file1.txt file2.txt
    .case_sensitive = true,            // --Port is different from --port
};

static constexpr ParseOptions<wchar_t> WinStyle = {
    .long_prefixes = {L"/", L"-"},      // either /port 8080 or -port 8080
    .short_prefixes = {},               // no short options on Windows
    .kv_separators = {L":"},            // only /port:8080 is valid, not /port=8080
    .allow_short_attachments = false,   // -abc is not -a:bc on idiomatic Windows
    .allow_short_clustering = false,    // -abc is not -a -b -c on idiomatic Windows
    .allow_tail_arguments = true,       // At least PowerShell expects it.
    .case_sensitive = false,            // Windows CLI is case-insensitive as most Windows stuff.
};
```

* **Description**: Operating systems usually split (or require process launcher to split) command
line arguments in null-terminated strings. The `ParseOptions` struct template allows you to
configure how the parser interprets these strings individually at runtime.
* **Fields:**
* **long_prefixes**: The prefixes for long options, up to 4 (e.g. `--` or `/` ). The parser will match them in
order of declaration.
* **short_prefixes**: The valid prefixes for short options, up to 4 (e.g. `-`). The parser will match them in order of declaration.
* **kv_separators**: The separators between a flag and its value, up to 4 (e.g. `=` or `:`). The parser will match them in order of declaration.
* **allow_short_attachments**: Whether the parser should allow short options to be attached to their value (e.g. `-p8080` as `-p 8080`).
* **allow_short_clustering**: Whether the parser should allow short options to be clustered together (e.g. `-abc` as `-a -b -c`).
* **allow_tail_arguments**: Whether the parser should allow tail arguments (e.g. `--` to indicate the end of options).
* **case_sensitive**: Whether the parser should treat option names as case-sensitive.


The library also predefines a few common configurations for convenience:
- GNU: implements the GNU Command Line Interface conventions (e.g. `--option=value`, `-o value`).
- Win: implements the Windows Command Line Interface conventions (e.g. `/option:value`, `/o value`).

Notice that spaces automatically separate tokens, so the `kv_separator` is only used when the flag
and value are in the same token.

## Metadata Traits

### `reopts::help<T>`

The fallback trait for simple metadata mapping.

```cpp
template <>
inline constexpr auto reopts::help<T> = std::tuple{};

```

* **Description:** Users specialize this flat tuple mapping metadata to struct fields by their exact
declaration order, thus the number of members in the struct must match the number of elements in
this tuple. Accepts only plain `const char*` for help strings or `reopts::desc` descriptors for short
flags and help strings.


### `reopts::meta<T>`

The heaviest and more flexible metadata used to customize how a struct of type `T` is translated
from command line options.

```cpp
template <typename T>
struct reopts::meta {
    static constexpr std::string_view name;
    static constexpr std::string_view help;
    static constexpr auto fields;
};

```

* **Description:** Users specialize this trait to provide full customization to the parser engine.
* **Fields:**
* **`name`**: A `std::string_view` representing the subcommand name, unused otherwise. If not set,
it defaults to the lowercase struct name.
* **`name`**: A `std::string_view` representing the subcommand help message, unused otherwise.
* **`fields`**: A flat tuple mapping metadata to struct fields by their exact declaration order.
Accepts only `reopts::opt` and `reopts::pos` descriptors. Since those descriptors are mapped to the
struct members by their pointer-to-member, neither the order nor the number of members in the struct
need to match the number of elements in this tuple.

---

## Field Descriptors

These wrappers are used within `reopts::meta<T>::fields` and `reopts::help<T>` to attach properties to fields.

### `reopts::opt<MemberPtr>`

Binds flags and aliases to a specific struct member.

```cpp
template <auto MemberPtr>
struct opt {
    std::optional<char> short_name;
    std::inplace_vector<const std::string_view, 4> aliases;
    std::string_view help;
};

```

* **Constructors:**
* `opt(char short_name, std::string_view help)`
* `opt(char short_name, std::initializer_list<std::string_view> aliases, std::string_view help)`
* `opt(std::initializer_list<std::string_view> aliases, std::string_view help)`
* `opt(std::string_view help)`

* **Fields:**
* `short_name`: Optional single-character short flag (e.g., `-v`).
* `aliases`: Optional list of long flag aliases (e.g., `--verbose`, `--debug`).
* `help`: Help text describing the option's purpose.


### `reopts::pos<MemberPtr>`

Designates a field strictly as a positional argument.

```cpp
template <auto MemberPtr>
struct pos : opt<MemberPtr>{
    using opt<MemberPtr>::opt;
};

```

* **Constructors:**
* Same as `reopts::opt<MemberPtr>`.


### `reopts::desc`

A lightweight descriptor used exclusively within the `reopts::help<T>` ordinal tuple to provide a short flag alongside help text.

```cpp
struct doc {
    char short_name;
    std::string_view help;
};

```
* **Constructors:**
* `doc(char short_name, std::string_view help)`
* **Fields:**
* `short_name`: Single-character short flag (e.g., `-v`).
* `help`: Help text describing the option's purpose.


---

## Conventional map of C++ types to CLI parameter kinds

This conventional mapping table defines how C++ aggregate field types automatically translate into CLI parameter kinds, grammar rules, and enforcement policies.

| C++ Field Type | CLI Parameter Kind | Grammar / Usage Example | Required by Default? | Behavior & Parsing Engine |
| --- | --- | --- | --- | --- |
| `bool` | Toggle Flag | `--verbose`, `-v` | No (`false`) | Sets value to `true` when present. |
| `reopts::counter` | Counting Flag | `-v`, `-vv`, `-vvv` | No (`0`) | Increments integer value for each occurrence. |
| `int`, `double`, `float` | Named Scalar Option | `--port 8080`, `-p 8080` | **Yes** | Parsed via `std::from_chars`. |
| `std::string_view` | Zero-Copy Named Option | `--host localhost` | **Yes** | Slices non-owning view directly into existing `argv`. |
| `std::string`, `std::filesyste::path` | Allocating Named Option | `--name "John Doe"` | **Yes** | Allocates owned string copy for post-parse modification. |
| `std::optional<T>` | Optional Value Option | `--port 8080` | No (`std::nullopt`) | Bypasses required checks; populates inner type `T` if flag is present. |
| `std::vector<T>` | Repeated Named Option | `-I /include -I /src` | No (empty) | Appends each repeated flag occurrence to vector. Cannot be a `std::span` due to non-contiguous layout. |
| `enum`, `enum class` | Choice Option | `--format json` | **Yes** | Uses static reflection (`std::meta::enumerators_of`) for $O(\log N)$ string-to-enum matching. |
| `std::chrono::duration` | Duration Option | `--timeout 500ms`, `--delay 2s` | **Yes** | Parses numeric value and unit suffix (`ns`, `us`, `ms`, `s`, `min`, `h`, `d`). |
| `std::chrono::sys_time` | Timestamp Option | `--date 2026-09-03T23:37:57Z` | **Yes** | Parses ISO-8601 dates, UTC timestamps (`Z`), and offset timezones (`-03:00`). |
| `T` wrapped with `reopts::pos` | Single Positional Parameter | `app <file_path>` | **Yes** | Parsed by positional ordinal order rather than flag name lookup. |
| `std::span<const char* const>` | Tail / Variadic Positional | `app file1.txt file2.txt` | No (empty) | Slices contiguous trailing `argv` tokens (e.g., arguments following a `--` barrier). |


**Core Classification Rules**

* **Named vs. Positional:** Fields default to named options (`--<member_name>`). They become positional parameters only when designated with `reopts::pos<&T::member>` or wrapped in a `std::span<const char* const>`.
* **Required vs. Optional:** Plain scalar types (`int`, `std::string_view`, `enum`) are strictly required by default. Wrapping a type in `std::optional<T>`, `std::vector<T>`, `std::span`, or using flags (`bool`, `reopts::counter`) marks it as optional.
* **Allocation Boundaries:** Types like `std::string_view` and `std::span` guarantee $0$ heap allocations. Allocating types (`std::string`, `std::vector`) explicitly signal that the caller chooses to own memory.


## Output Generators

### `reopts::help_message<T>`

Returns the complete aligned, formatted help message for a struct based on static reflection.

```cpp
template <typename TargetStruct>
std::string_view help_message(std::string_view program_name = "app");

```

* **Description:** Retrieves the specific help message generated at compile time by iterating over
static metadata to render `Usage:`, `Options:`, and `Positional Arguments:` sections. 

---


