# reopts packaging

Header-only, CMake-first. No generated code, no bundled dependencies;
consumers need only the headers and a reflection-capable compiler
(GCC 16+ with `-freflection`).

## Install

```sh
cmake --preset default        # or your own configure
cmake --build --preset default
cmake --install build --prefix /your/prefix
```

What lands under `<prefix>`:

| path | what |
|---|---|
| `include/reopts/*.hpp`, `include/reopts/detail/*.hpp` | the library (single `FILE_SET HEADERS`) |
| `lib[64]/cmake/reopts/reoptsConfig.cmake` | classic CMake-script export (`reopts::reopts`) |
| `lib[64]/cmake/reopts/reoptsConfigVersion.cmake` | version file (`find_package(reopts 0.0.1 CONFIG)`; `ARCH_INDEPENDENT`, header-only) |
| `lib[64]/cps/reopts/reopts.cps` | CPS package file (see below; CMake ≥ 4.3 only) |

## Consuming via CMake

```cmake
cmake_minimum_required(VERSION 3.26)
project(my_app LANGUAGES CXX)
find_package(reopts CONFIG REQUIRED)

add_executable(my_app main.cpp)
target_link_libraries(my_app PRIVATE reopts::reopts)
target_compile_options(my_app PRIVATE -freflection)  # P2996
```

Set `CMAKE_PREFIX_PATH` to the install prefix (or install to a prefix
already on it). The imported target is `reopts::reopts` either way and
carries `c++26` as a compile feature.

## The CPS file (`install(PACKAGE_INFO)`)

`CMakeLists.txt` exports a [Common Package Specification](https://cps-org.github.io/cps/)
file via the newest `install(PACKAGE_INFO ...)` form (CMake 4.3+):

```cmake
install(PACKAGE_INFO reopts
    EXPORT reoptsTargets
    VERSION ${PROJECT_VERSION}
    COMPAT_VERSION ${PROJECT_VERSION}
    DEFAULT_TARGETS reopts
    LICENSE "Apache-2.0"
)
```

The package name matches `PROJECT_NAME`, so version/description metadata
is inherited from `project()`; targets import as `reopts::reopts`,
identical to the CMake-script export. A minimal installed `reopts.cps`
looks like this:

```json
{
  "name" : "reopts",
  "version" : "0.0.1",
  "compat_version" : "0.0.1",
  "description" : "C++26 static-reflection command line parser",
  "license" : "Apache-2.0",
  "components" : {
    "reopts" : {
      "type" : "interface",
      "includes" : [ "@prefix@/include" ],
      "compile_features" : [ "c++26" ]
    }
  },
  "default_components" : [ "reopts" ]
}
```

Why both exports: `reoptsConfig.cmake` keeps every CMake back to 3.26
working; `reopts.cps` lets non-CMake tooling — and CMake ≥ 4.3
`find_package`, which reads CPS directly — consume the package without
evaluating CMake script (verified: with the `cmake/` dir removed,
`find_package(reopts CONFIG)` still resolves, builds, and runs against
the `.cps` alone).

The `PACKAGE_INFO` call is guarded on `CMAKE_VERSION >= 4.3`: older
CMake configures and installs everything except the `.cps`, so the
3.26 floor in `cmake_minimum_required` (and the stock-Ubuntu CI) keeps
working.
