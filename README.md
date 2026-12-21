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

`hash::Hasher<>` accumulates state. `current()` reads that state, `finalize()` asks
the algorithm for its result, and `reset()` starts over. Use the result of these
functions to compare hashes. Each string or span includes its length, so
`"aaa"sv` and the two arguments `"a"sv, "aa"sv` hash differently.

For independent keys and unordered associative containers, use `hash::Hash<>`:

```cpp
#include <hash_append.hpp>
#include <unordered_map>

int main() {
    using Key = std::pair<int, std::string>;
    std::unordered_map<Key, int, hash::Hash<>> counts;
    ++counts[{42, "hello"}];
}
```

`Hash<>` constructs a fresh algorithm for every call and returns the finalized
result as `std::size_t`. It also accepts a custom algorithm through
`hash::Hash<MyAlgorithm>`. Keep the fields used for hashing consistent with the
container's equality predicate and stable while a key is in the container.
This applies to data referenced by views and smart pointers as well. Use
`Hasher<>` when you need the full algorithm result or incremental hashing.

Supported values can also be hashed in constant expressions:

```cpp
constexpr auto value = hash::Hasher(42, "hello").finalize();
constexpr std::size_t key_hash = hash::Hash<>{}(42);
static_assert(hash::Hasher("a", "b").finalize() !=
              hash::Hasher("b", "a").finalize());
```

Scalar representations are copied into byte arrays using `std::bit_cast`.
Unpadded integral ranges use a contiguous byte view at runtime and encode each
element during constant evaluation. Both paths use the same native byte order
and sizes. Floating-point hashing supports unpadded IEEE binary32, binary64 and
binary128 representations, and positive and negative zero use the same encoding.
Other values retain their representation, including NaNs, which compare unequal.
Padded representations, such as x87 `long double`,
are rejected. Filesystem path hashing remains a runtime operation.

String literals, `std::string`, and `std::string_view` hash alike when they
contain the same characters. Character arrays omit one final null terminator
and preserve embedded nulls. Use an explicit string view for a character
pointer or to supply an exact length. Paths append the standard library's
`std::filesystem::hash_value` result, which can vary across implementations.

Vectors (including `std::vector<bool>` and custom allocators), arrays, and
spans of either fixed or dynamic extent hash their length and elements. A
`std::unique_ptr<T>` or `std::shared_ptr<T>` to a single object hashes a presence
flag followed by the pointed-to value when present. To hash an owned array,
provide a span with the element count. For a `std::weak_ptr`, lock it first to
hash the current snapshot of the value. `std::shared_ptr` hashing requires runtime
evaluation in C++23.

A variant hashes its alternative index followed by the value. A valueless
variant appends `std::variant_npos` alone. An active `std::monostate` has no
payload beyond its alternative index.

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
    bool operator==(const Record&) const = default;

    template<class Hasher>
    friend constexpr void hash_append(Hasher& h, const Record& record) noexcept {
        using hash::hash_append;
        hash_append(h, record.id);
        hash_append(h, record.name);
    }
};

// Inside a function:
auto value = hash::Hasher(Record{}).finalize();
```

The overload receives the underlying algorithm. The same definition works with
`Hasher<>` and `Hash<>`. Append each member participating in equality through
`hash_append`. Contiguous ranges of custom types also use their element
overloads, so padding and unrelated fields are excluded from the hash. Built-in
overloads work recursively with algorithms in other namespaces and still use
argument-dependent lookup to find custom overloads.

## Custom algorithms

The default algorithm is `hash::fnv1a` (the original name `hash::fn1va` is still
an alias). `hash::Hasher<Algorithm>` accepts algorithms satisfying
`hash::HashAlgorithm`:

```cpp
struct MyAlgorithm {
    using result_type = std::uint64_t;

    void append_bytes(std::span<const std::byte> bytes) noexcept;
    result_type current() const noexcept;
    result_type finalize() const noexcept;
    void reset() noexcept;
};
```

Algorithms need a default constructor that cannot throw. For `hash::Hash<Algorithm>`,
the result type must be integral and fresh instances must produce the same result
for a given input during the program. Wider results are converted to `std::size_t`.
The test suite includes an independent byte-counting backend to check algorithm
selection and forwarding.
`append_bytes` consumes its entire buffer before returning and must accept
empty buffers. Appending a byte sequence in several calls must produce the
same final hash as appending it in one call. A backend with constexpr operations
can be used during constant evaluation.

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

- Decide on portable byte order and size conventions. Hash values should not
  yet be treated as a portable storage format.

Reference for the byte-access work: Mateusz Pusz,
[Type punning done right](https://train-it.eu/blog/type-punning-done-right/).

## License

[MIT](LICENSE).
