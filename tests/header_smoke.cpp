// The public header must compile on its own and tolerate repeated inclusion.
#include <hash_append.hpp>
#include <hash_append.hpp>

static_assert(hash::HashAlgorithm<hash::fn1va>);

// Linking this separate translation unit also checks header-only usage.
std::uint64_t hash_append_header_smoke() {
    return hash::Hasher(42).current();
}
