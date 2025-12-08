# hash_append.hpp

A small, header-only hashing framework for Modern C++.
It provides:

* a flexible `hash_append` model for hashing arbitrary types
* stateful, composable hashing
* pluggable backend algorithms (default: [FNV-1a](https://en.wikipedia.org/wiki/Fowler%E2%80%93Noll%E2%80%93Vo_hash_function))
* rich overloads for standard library types
* an easy path for user-defined types to opt into hashing

```cpp
#include "hasher.hpp"

using hash::Hasher;

assert(Hasher("test"sv) == Hasher("test"sv));
assert(Hasher("a"sv, "b"sv) != Hasher("b"sv, "a"sv));
```

---

## Key features

### 1. Header-only

Just drop `hash_append.hpp` into your project. No build system integration required.

### 2. Extensible `hash_append` model

Any type can become hashable by defining:

```cpp
friend void hash_append(Hasher& h, const MyType& x) noexcept;
```

This API ensures your type participates naturally in hashing aggregations:

```cpp
h(x.member1, x.member2, x.member3);
```

Works for nested structures, containers, variants, optionals, tuples, and more.

### 3. Stateful hasher with pluggable backends

Use the generic `Hasher<Algorithm>` to build your own hashing pipeline:

```cpp
Hasher h;
h(42, 3.14f, "abc"sv);
auto value = h.current();
```

The default backend is FNV-1a, but any algorithm satisfying the `HashAlgorithm` concept can be plugged in.

### 4. Rich overloads for STL types

Out of the box, `hash_append` works for:

* arithmetic types
* enums
* `std::pair`, `std::tuple`
* `std::optional`, `std::variant`
* `std::unique_ptr`
* `std::string_view` (and all character variants)
* `std::vector`, `std::array`, and contiguous containers via `std::span`
* `std::filesystem::path`

---

## Example: hashing a custom type

```cpp
class MyType {
    bool flag = true;
    float value = 1.25f;
    std::string_view name{"demo"};

public:
    template<class Hasher>
    constexpr friend void hash_append(Hasher& h, const MyType& mt) noexcept {
        h(mt.flag, mt.value, mt.name);
    }
};

static_assert(
    Hasher(MyType{}) == Hasher(MyType{}),
    "Equal objects should hash to the same value"
);
```

---

## Basic usage

### Hashing independent values

```cpp
auto h1 = Hasher(123, "abc"sv).current();
auto h2 = Hasher(123)("abc"sv).current();
assert(h1 == h2);
```

### Hashing a sequence (stateful)

```cpp
Hasher h;
h(1);
h(2);
h(3);
auto final = h.finalize();
```

### Using a custom backend

```cpp
struct MyAlgo {
    using result_type = std::uint64_t;

    result_type operator()(const void* data, std::size_t len) noexcept;
    result_type current() const noexcept;
    result_type finalize() const noexcept;
    void reset() noexcept;
};

Hasher<MyAlgo> h;
```

The only requirement is that your algorithm satisfies the `HashAlgorithm` concept.

---

## Limitations

* Full `constexpr` hashing is not yet possible because the implementation still uses byte-level access via `void*` (not permitted in constant evaluation).

---

### Additional header: `string_hash.hpp`

This repository also provides a tiny standalone FNV-1a string hashing helper. It is independent of the `hash_append` framework and useful when you need a compile-time hash of a string literal:

```cpp
using namespace std::string_view_literals;
static_assert("hello"_hash == "hello"_hash);
```

It is a `constexpr` implementation of the [FNV-1a (Fowler–Noll–Vo) hash algorithm](https://en.wikipedia.org/wiki/Fowler%E2%80%93Noll%E2%80%93Vo_hash_function), with a convenient string literal operator. Fast string hashing is useful for:

* Replacing slow string comparisons with fast integer comparisons
* Generating compile-time seeds for PRNGs from string literals (e.g. `auto seed = "my game seed"_hash;`)
* Creating deterministic hashes for game content when you need reproducible numbers

The implementation is \~30 lines of code and provides:

* Explicit constructor: `string_hash("some text")`
* String literal operator: `"some text"_hash`
* Full comparison operators for use as keys in STL containers

You can also generate deterministic but unique seeds at compile time using macro expansions:

```cpp
// File/line information
constexpr auto file_seed = __FILE__"_hash";                   // full path of current source file
constexpr auto line_seed = std::string{__FILE__}.append(__LINE__, '_')_hash; // file+line number

// Date/time of compilation
constexpr auto time_seed = __DATE__ " " __TIME__"_hash";      // "Mar 18 2024 15:30:45"

// Function information (compiler-dependent)
constexpr auto func_seed = __FUNCTION__"_hash";               // current function name
constexpr auto pretty_func = __PRETTY_FUNCTION__"_hash";      // detailed function info including namespace/templates
```

Commonly useful for game development:

* `__FILE__ + __LINE__` → per-location seeds
* `__DATE__ + __TIME__` → per-compilation seeds
* `__FUNCTION__`        → function-specific seeds

---
