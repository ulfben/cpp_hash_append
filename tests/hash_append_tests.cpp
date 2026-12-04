#include <hash_append.hpp>

#include <gtest/gtest.h>

using namespace std::string_view_literals;

std::uint64_t hash_append_header_smoke();

namespace {

TEST(Fnv1a, MatchesKnownByteVectors) {
    EXPECT_EQ(hash::fn1va{}.current(), 0xcbf29ce484222325ULL);
    EXPECT_EQ(hash::fn1va("", 0).finalize(), 0xcbf29ce484222325ULL);
    EXPECT_EQ(hash::fn1va("a", 1).finalize(), 0xaf63dc4c8601ec8cULL);
    EXPECT_EQ(hash::fn1va("hello", 5).finalize(), 0xa430d84680aabd0bULL);
    EXPECT_EQ(hash::fn1va("foobar", 6).finalize(), 0x85944171f73967e8ULL);
}

TEST(Fnv1a, AppendsByteChunksAndResets) {
    hash::fn1va algorithm("foo", 3);
    EXPECT_EQ(algorithm("bar", 3), hash::fn1va("foobar", 6).current());
    EXPECT_EQ(algorithm.current(), algorithm.finalize());
    algorithm.reset();
    EXPECT_EQ(algorithm.current(), hash::fn1va{}.current());
}

TEST(Hasher, EqualStringsProduceEqualHashes) {
    EXPECT_EQ(hash::Hasher("test"sv).current(), hash::Hasher("test"sv).current());
}

TEST(Hasher, ArgumentOrderMatters) {
    EXPECT_NE(hash::Hasher("a"sv, "b"sv).current(), hash::Hasher("b"sv, "a"sv).current());
}

TEST(Hasher, LengthPrefixesDistinguishStringBoundaries) {
    EXPECT_NE(hash::Hasher("aaa"sv).current(), hash::Hasher("a"sv, "aa"sv).current());
    EXPECT_NE(hash::Hasher("a"sv, "aa"sv).current(), hash::Hasher("aa"sv, "a"sv).current());
}

TEST(Hasher, IncrementalHashingMatchesVariadicConstruction) {
    hash::Hasher hasher("a"sv);
    const auto result = hasher("aa"sv);
    EXPECT_EQ(result, hash::Hasher("a"sv, "aa"sv).current());
    EXPECT_EQ(result, hasher.current());
    EXPECT_EQ(result, hasher.finalize());
}

TEST(Hasher, ResetRestoresInitialState) {
    hash::Hasher hasher(42, "abc"sv);
    hasher.reset();
    EXPECT_EQ(hasher.current(), hash::Hasher{}.current());
    EXPECT_EQ(hasher(42, "abc"sv), hash::Hasher(42, "abc"sv).current());
}

TEST(Hasher, BooleanUsesOneNormalizedByte) {
    const unsigned char zero = 0;
    const unsigned char one = 1;
    EXPECT_EQ(hash::Hasher(false).current(), hash::fn1va(&zero, 1).current());
    EXPECT_EQ(hash::Hasher(true).current(), hash::fn1va(&one, 1).current());
}

enum class Answer : std::uint16_t { yes = 42 };

TEST(HashAppend, EnumUsesUnderlyingValue) {
    EXPECT_EQ(hash::Hasher(Answer::yes).current(), hash::Hasher(std::uint16_t{42}).current());
}

TEST(HashAppend, PairAndTupleAppendTheirElements) {
    const auto expected = hash::Hasher(42, "abc"sv).current();
    EXPECT_EQ(hash::Hasher(std::pair{42, "abc"sv}).current(), expected);
    EXPECT_EQ(hash::Hasher(std::tuple{42, "abc"sv}).current(), expected);
}

TEST(HashAppend, OptionalIncludesPresenceFlag) {
    EXPECT_EQ(hash::Hasher(std::optional<int>{}).current(), hash::Hasher(false).current());
    EXPECT_EQ(hash::Hasher(std::optional{42}).current(), hash::Hasher(true, 42).current());
    EXPECT_NE(hash::Hasher(std::optional<int>{}).current(), hash::Hasher(std::optional{0}).current());
}

TEST(HashAppend, VariantIncludesAlternativeIndex) {
    const std::variant<int, std::string_view> number = 42;
    const std::variant<int, std::string_view> text = "abc"sv;
    EXPECT_EQ(hash::Hasher(number).current(), hash::Hasher(std::size_t{0}, 42).current());
    EXPECT_EQ(hash::Hasher(text).current(), hash::Hasher(std::size_t{1}, "abc"sv).current());
}

TEST(HashAppend, ArrayAndSpanHashTheSameSequence) {
    const std::array values{1, 2, 3};
    const std::span<const int> view{values};
    EXPECT_EQ(hash::Hasher(values).current(), hash::Hasher(view).current());

    hash::fn1va expected;
    hash::hash_append(expected, values.size());
    expected(values.data(), values.size() * sizeof(int));
    EXPECT_EQ(hash::Hasher(view).current(), expected.current());
}

TEST(HashAppend, StringViewUsesACharacterSpan) {
    const auto text = "hello"sv;
    EXPECT_EQ(hash::Hasher(text).current(), hash::Hasher(std::span<const char>{text}).current());
}

template<class T>
concept CanAppend = requires(hash::fn1va& sink, const T& value) {
    hash::hash_append(sink, value);
};

static_assert(!CanAppend<const char*>);
static_assert(!CanAppend<int*>);

TEST(HashAppend, StringLiteralsAndArraysUseTheirContents) {
    EXPECT_EQ(hash::Hasher("a").current(), hash::Hasher("a"sv).current());
    EXPECT_EQ(hash::Hasher("b").current(), hash::Hasher("b"sv).current());
    EXPECT_EQ(hash::Hasher("a\0b").current(), hash::Hasher("a\0b"sv).current());
    EXPECT_EQ(hash::Hasher(L"hello").current(), hash::Hasher(L"hello"sv).current());
    EXPECT_EQ(hash::Hasher(u8"hello").current(), hash::Hasher(u8"hello"sv).current());
    EXPECT_EQ(hash::Hasher(u"hello").current(), hash::Hasher(u"hello"sv).current());
    EXPECT_EQ(hash::Hasher(U"hello").current(), hash::Hasher(U"hello"sv).current());

    const char array[]{'a', 'b'};
    EXPECT_EQ(hash::Hasher(array).current(), hash::Hasher("ab"sv).current());
}

TEST(HashAppend, OwningStringsHashLikeViews) {
    EXPECT_EQ(hash::Hasher(std::string("a\0b", 3)).current(), hash::Hasher("a\0b"sv).current());
    EXPECT_EQ(hash::Hasher(std::wstring(L"hello")).current(), hash::Hasher(L"hello"sv).current());
}

TEST(HashAppend, EmptyStringsAndSpansAppendOnlyTheLength) {
    const auto expected = hash::Hasher(std::size_t{0}).current();
    EXPECT_EQ(hash::Hasher("").current(), expected);
    EXPECT_EQ(hash::Hasher(std::string{}).current(), expected);
    EXPECT_EQ(hash::Hasher(std::string_view{}).current(), expected);
    EXPECT_EQ(hash::Hasher(std::span<const int>{}).current(), expected);
}

TEST(HashAppend, EqualPathsHashAlikeWithDifferentSeparatorSpellings) {
    const std::filesystem::path path("dir/file");
    const std::filesystem::path repeated_separator("dir//file");
    ASSERT_EQ(path, repeated_separator);
    EXPECT_EQ(hash::Hasher(path).current(), hash::Hasher(repeated_separator).current());
}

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

TEST(HashAppend, FindsCustomTypeOverloadsThroughAdl) {
    EXPECT_EQ(hash::Hasher(Record{}).current(), hash::Hasher(42, "example"sv).current());
}

// A deliberately different backend makes accidental use of FNV-1a observable.
struct ByteCounter {
    using result_type = std::size_t;
    result_type bytes = 0;

    result_type operator()(const void*, std::size_t length) noexcept {
        bytes += length;
        return bytes;
    }
    result_type current() const noexcept { return bytes; }
    result_type finalize() const noexcept { return bytes + 1000; }
    void reset() noexcept { bytes = 0; }
};

static_assert(hash::HashAlgorithm<ByteCounter>);

TEST(Hasher, UsesTheSelectedAlgorithmForAllOperations) {
    hash::Hasher<ByteCounter> hasher(42);
    EXPECT_EQ(hasher.current(), sizeof(int));
    EXPECT_EQ(hasher(true), sizeof(int) + 1);
    EXPECT_EQ(hasher.finalize(), sizeof(int) + 1 + 1000);
    hasher.reset();
    EXPECT_EQ(hasher.current(), 0U);
    EXPECT_EQ(hasher(Record{}), sizeof(int) + sizeof(std::size_t) + "example"sv.size());
}

TEST(Integration, HeaderWorksInMultipleTranslationUnits) {
    EXPECT_EQ(hash_append_header_smoke(), hash::Hasher(42).current());
}

} // namespace
