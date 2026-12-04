# cpp_hash_append

[![CI](https://github.com/ulfben/cpp_hash_append/actions/workflows/ci.yml/badge.svg)](https://github.com/ulfben/cpp_hash_append/actions/workflows/ci.yml)

A small, header-only hashing framework for C++23. It combines values through
`hash_append` overloads and a stateful algorithm (currently FNV-1a by default).
This is a work in progress; the API and hash representation may change.

## Usage

Add `include/` to your include path and include `<hash_append.hpp>`:

```cpp
#include <hash_append.hpp>

using namespace std::string_view_literals;

int main() {
    hash::Hasher hasher(42, "hello"sv);
    hasher(true);
    auto value = hasher.finalize();
}
```

The hasher accumulates state. `current()` reads that state, `finalize()` asks the
algorithm for its result, and `reset()` starts over. Each string or span includes
its length, so `"aaa"sv` and the two arguments `"a"sv, "aa"sv` hash differently.

String literals, `std::string`, and `std::string_view` hash alike when they
contain the same characters. Character arrays omit one final null terminator
and preserve embedded nulls. Use an explicit string view for a character
pointer or to supply an exact length. Paths append the standard library's
`std::filesystem::hash_value` result, which can vary across implementations.

With CMake, use the interface target from an existing project:

```cmake
add_subdirectory(path/to/cpp_hash_append)
target_link_libraries(your_target PRIVATE cpp_hash_append::cpp_hash_append)
```

The target supplies the include path and C++23 requirement. Tests and examples
default to off when the library is included as a subdirectory. Using the header
or library target does not require GoogleTest.

## Build and test

You need CMake 3.24 or newer and a compiler with C++23 support. From the repository
root, run:

```sh
cmake -S . -B build
cmake --build build --config Debug --parallel
ctest --test-dir build -C Debug --output-on-failure --no-tests=error
```

For a Release build with a single-configuration generator such as Ninja or
Unix Makefiles, configure with `-DCMAKE_BUILD_TYPE=Release`, then use
`--config Release` and `-C Release` in the build and test commands.

CMake downloads a pinned GoogleTest release on the first test configuration, so
that step needs internet access and Git. Individual tests are registered with
CTest, and their checks remain active in Release builds. To build only the
example without fetching GoogleTest:

```sh
cmake -S . -B build-example -DCPP_HASH_APPEND_BUILD_TESTS=OFF
cmake --build build-example --config Debug
```

`hash_append_example` demonstrates hashing a custom type. The source is in
[`examples/custom_type.cpp`](examples/custom_type.cpp).

GitHub Actions builds and tests Debug and Release configurations on Linux (GCC
and Clang), Windows (MSVC), and macOS (AppleClang).

## Custom types

Define a `hash_append` overload alongside your type, or as a hidden friend:

```cpp
class Record {
    int id = 42;
    std::string_view name = "example";

public:
    template<class Hasher>
    friend void hash_append(Hasher& h, const Record& record) noexcept {
        using hash::hash_append;
        hash_append(h, record.id);
        hash_append(h, record.name);
    }
};

// Inside a function:
auto value = hash::Hasher(Record{}).finalize();
```

The overload receives the underlying algorithm. Append each member through
`hash_append`; the algorithm's call operator consumes a byte buffer and length.

## Custom algorithms

`hash::Hasher<Algorithm>` accepts algorithms satisfying `hash::HashAlgorithm`:

```cpp
struct MyAlgorithm {
    using result_type = std::uint64_t;

    result_type operator()(const void* data, std::size_t length) noexcept;
    result_type current() const noexcept;
    result_type finalize() const noexcept;
    void reset() noexcept;
};
```

Algorithms also need to be default-constructible. The test suite includes an
independent byte-counting backend to check algorithm selection and forwarding.

## Layout

```text
include/hash_append.hpp     Public header
tests/                      GoogleTest tests and header integration check
examples/                   Standalone usage example
.github/workflows/ci.yml    Cross-platform builds and tests
```

The independent `string_hash.hpp` helper has been removed from this project; its
earlier implementation remains available in Git history.

## Work remaining

- Make byte access work during constant evaluation. The current `void*` byte
  path prevents value hashing in `constexpr` contexts.
- Review the standard-library overloads. In particular, vector allocator
  deduction and null smart pointers need work.
- Review raw object representations, including padding,
  floating-point equality, and platform-dependent byte order and sizes. Hash
  values should not yet be treated as a portable storage format.

Reference for the byte-access work: Mateusz Pusz,
[Type punning done right](https://train-it.eu/blog/type-punning-done-right/).
This is background for the next refactor, rather than a completed constexpr
solution.

## License

[MIT](LICENSE).
