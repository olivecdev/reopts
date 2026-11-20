# reopts packaging

Header-only, CMake-first. No generated code, no bundled dependencies;
consumers need only the headers and a reflection-capable compiler
(GCC 16+). `-freflection` propagates automatically via
`reopts::reopts` on GCC 16+ — CMake consumers on the classic
`reoptsConfig.cmake` path never pass it by hand (non-CMake builds pass
it manually; the CPS-only case is noted below).

No `__cpp_lib_reflection` / `__cpp_lib_define_static` branching:
neither library feature-test macro exists on the supported GCC 16 P2996
implementation. The headers gate on the feature macro instead:
`detail/reflection.hpp` fails fast unless `__cpp_lib_reflection` or
`__cpp_impl_reflection` is defined (the latter covers the GCC 16 P2996
implementation, defined only under `-freflection`), so reflection is a
hard requirement enforced at include time, not a fallback path.

## Install

```sh
cmake --preset prod            # or default, or your own configure
cmake --build --preset prod
cmake --install build/prod --prefix /your/prefix
```

What lands under `<prefix>`:

| path | what |
|---|---|
| `include/reopts/*.hpp`, `include/reopts/detail/*.hpp` | the library (single `FILE_SET HEADERS`) |
| `lib[64]/cmake/reopts/reoptsConfig.cmake` | classic CMake-script export (`reopts::reopts`) |
| `lib[64]/cmake/reopts/reoptsConfigVersion.cmake` | version file (`find_package(reopts 0.0.1 CONFIG)`; `ARCH_INDEPENDENT`, header-only, `SameMajorVersion`) |
| `lib[64]/cps/reopts/reopts.cps` | CPS package file (see below; CMake ≥ 4.3 only) |

## Consuming via CMake

```cmake
cmake_minimum_required(VERSION 3.30)
project(my_app LANGUAGES CXX)
find_package(reopts CONFIG REQUIRED)

add_executable(my_app main.cpp)
target_link_libraries(my_app PRIVATE reopts::reopts)
```

Set `CMAKE_PREFIX_PATH` to the install prefix (or install to a prefix
already on it). The imported target is `reopts::reopts` either way and
carries `c++26` as a compile feature plus `-freflection` as a compile
option (present when the package was built with GCC 16+; a consumer on
a toolchain without reflection fails regardless — the headers require
P2996).

Compatibility is `SameMajorVersion`: a request is satisfied by any
installed version with the same major number. While the major is 0 this
does not distinguish minors (`0.5.0` satisfies `0.0.1`), so treat every
`0.x` bump as potentially breaking; the gate engages at the `1.0`
boundary (`1.x` never satisfies a `0.x` request, and vice versa).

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
      "compile_features" : [ "c++26" ],
      "compile_flags" : [ "-freflection" ]
    }
  },
  "default_components" : [ "reopts" ]
}
```

Why both exports: `reoptsConfig.cmake` keeps every CMake back to 3.30
working; `reopts.cps` lets non-CMake tooling — and CMake ≥ 4.3
`find_package`, which reads CPS directly — consume the package without
evaluating CMake script (verified: with the `cmake/` dir removed,
`find_package(reopts CONFIG)` still resolves against the `.cps` alone).

One gap, verified on CMake 4.3.4: its CPS reader drops
`compile_flags`, so a CPS-only consumer does not inherit
`-freflection` (the compile line lacks the flag and the headers fail
with the compiler's own diagnostic). Until the reader handles flags,
CPS-only consumers pass `-freflection` manually; classic-config
consumers get it automatically from the target.

The `PACKAGE_INFO` call is guarded on `CMAKE_VERSION >= 4.3`: older
CMake configures and installs everything except the `.cps`, so the
3.30 floor in `cmake_minimum_required` (and the trixie-based CI, whose
apt cmake is 3.31) keeps working.
