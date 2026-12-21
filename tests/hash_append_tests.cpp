#include <hash_append.hpp>

#include <gtest/gtest.h>
#include <memory_resource>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>

using namespace std::string_view_literals;

std::uint64_t hash_append_header_smoke();

namespace {

TEST(Fnv1a, MatchesKnownByteVectors) {
    EXPECT_EQ(hash::fnv1a{}.current(), 0xcbf29ce484222325ULL);
    EXPECT_EQ(hash::fnv1a(std::span<const std::byte>{}).finalize(), 0xcbf29ce484222325ULL);
    EXPECT_EQ(hash::fnv1a(std::as_bytes(std::span{"a"sv})).finalize(), 0xaf63dc4c8601ec8cULL);
    EXPECT_EQ(hash::fnv1a(std::as_bytes(std::span{"hello"sv})).finalize(), 0xa430d84680aabd0bULL);
    EXPECT_EQ(hash::fnv1a(std::as_bytes(std::span{"foobar"sv})).finalize(), 0x85944171f73967e8ULL);
}

TEST(Fnv1a, AppendsByteChunksAndResets) {
    hash::fnv1a algorithm(std::as_bytes(std::span{"foo"sv}));
    algorithm.append_bytes({});
    algorithm.append_bytes(std::as_bytes(std::span{"bar"sv}));
    EXPECT_EQ(algorithm.current(), 0x85944171f73967e8ULL);
    EXPECT_EQ(algorithm.current(), algorithm.finalize());
    algorithm.reset();
    EXPECT_EQ(algorithm.current(), hash::fnv1a{}.current());
}

static_assert(hash::fnv1a(std::array{std::byte{0x61}}).finalize() == 0xaf63dc4c8601ec8cULL);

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

static_assert(!std::is_convertible_v<hash::Hasher<>, hash::Hasher<>::result_type>);
static_assert(!std::equality_comparable<hash::Hasher<>>);
static_assert(!std::is_invocable_v<hash::Hasher<>&, const char*>);
static_assert(!std::is_constructible_v<hash::Hasher<>, const char*>);

static_assert(std::is_empty_v<hash::Hash<>>);
static_assert(std::is_copy_constructible_v<hash::Hash<>>);
static_assert(!std::is_invocable_v<const hash::Hash<>&, const char*>);
static_assert(std::same_as<decltype(hash::Hash<>{}(42)), std::size_t>);
static_assert(hash::Hash<>{}("hello") == static_cast<std::size_t>(hash::Hasher("hello").finalize()));

TEST(Hash, RepeatedCallsStartFromFreshState) {
    const hash::Hash<> function;
    const auto expected = static_cast<std::size_t>(hash::Hasher(42).finalize());
    EXPECT_EQ(function(42), expected);
    EXPECT_EQ(function("abc"sv), static_cast<std::size_t>(hash::Hasher("abc"sv).finalize()));
    EXPECT_EQ(function(42), expected);
}

TEST(Hash, WorksWithCompositeKeysInUnorderedMap) {
    using Key = std::pair<int, std::string>;
    std::unordered_map<Key, int, hash::Hash<>> values;
    values[{1, "abc"}] = 10;
    values[{2, "abc"}] = 20;

    const Key first{1, std::string("abc")};
    EXPECT_EQ(values.at(first), 10);
    EXPECT_EQ(values.at(Key{2, "abc"}), 20);
    EXPECT_FALSE(values.contains(Key{3, "abc"}));

    values.rehash(64);
    EXPECT_EQ(values.at(first), 10);
    EXPECT_EQ(values.size(), 2U);
}

TEST(Hash, EquivalentFloatingPointKeysOccupyOneSetEntry) {
    std::unordered_set<double, hash::Hash<>> values;
    EXPECT_TRUE(values.insert(0.0).second);
    EXPECT_FALSE(values.insert(-0.0).second);
    EXPECT_TRUE(values.contains(-0.0));
    EXPECT_EQ(values.size(), 1U);
}

TEST(Hasher, BooleanUsesOneNormalizedByte) {
    EXPECT_EQ(hash::Hasher(false).current(), hash::fnv1a(std::array{std::byte{0}}).current());
    EXPECT_EQ(hash::Hasher(true).current(), hash::fnv1a(std::array{std::byte{1}}).current());
}

static_assert(hash::Hasher(false).finalize() == 0xaf63bd4c8601b7dfULL);
static_assert(hash::Hasher(true).finalize() == 0xaf63bc4c8601b62cULL);

static_assert(hash::Hasher(-0.0f).finalize() == hash::Hasher(0.0f).finalize());
static_assert(hash::Hasher(-0.0).finalize() == hash::Hasher(0.0).finalize());
static_assert(hash::Hasher(std::array{1.25, -0.0}).finalize() ==
              hash::Hasher(std::array{1.25, 0.0}).finalize());

TEST(HashAppend, FloatingPointSignedZerosHashAlike) {
    EXPECT_EQ(hash::Hasher(-0.0f).finalize(), hash::Hasher(0.0f).finalize());
    EXPECT_EQ(hash::Hasher(-0.0).finalize(), hash::Hasher(0.0).finalize());

    const std::array positive{1.25f, 0.0f, -2.5f};
    const std::array negative{1.25f, -0.0f, -2.5f};
    ASSERT_EQ(positive, negative);
    EXPECT_EQ(hash::Hasher(positive).finalize(), hash::Hasher(negative).finalize());
    EXPECT_EQ(hash::Hasher(std::span<const float>{positive}).finalize(),
              hash::Hasher(std::span<const float>{negative}).finalize());
}

TEST(HashAppend, NonzeroFloatingPointValuesKeepTheirRepresentation) {
    const std::array values{1.25, -1.25, std::numeric_limits<double>::denorm_min(),
                            std::numeric_limits<double>::infinity(),
                            -std::numeric_limits<double>::infinity()};
    for (const auto& value : values) {
        const auto expected = hash::fnv1a(std::as_bytes(std::span{&value, 1})).finalize();
        EXPECT_EQ(hash::Hasher(value).finalize(), expected);
    }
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

TEST(HashAppend, MonostateHasNoPayload) {
    const std::variant<std::monostate, int> value;
    EXPECT_EQ(hash::Hasher(std::monostate{}).finalize(), hash::Hasher{}.finalize());
    EXPECT_EQ(hash::Hasher(value).finalize(), hash::Hasher(std::size_t{0}).finalize());
}

struct ThrowingMove {
    ThrowingMove() = default;
    ThrowingMove(ThrowingMove&&) { throw std::runtime_error("move construction failed"); }
    ThrowingMove& operator=(ThrowingMove&&) noexcept = default;

    template<class Hasher>
    friend constexpr void hash_append(Hasher&, const ThrowingMove&) noexcept {}
};

TEST(HashAppend, ValuelessVariantAppendsOnlyTheSentinelIndex) {
    using Variant = std::variant<std::monostate, ThrowingMove, int>;
    Variant value;
    Variant source(std::in_place_type<ThrowingMove>);
    // A throwing move construction during a type-changing move assignment
    // leaves the destination valueless.
    EXPECT_THROW(value = std::move(source), std::runtime_error);
    ASSERT_TRUE(value.valueless_by_exception());
    EXPECT_EQ(hash::Hasher(value).finalize(), hash::Hasher(std::variant_npos).finalize());

    value.emplace<int>(42);
    EXPECT_EQ(hash::Hasher(value).finalize(), hash::Hasher(std::size_t{2}, 42).finalize());
}

TEST(HashAppend, ArrayAndSpanHashTheSameSequence) {
    const std::array values{1, 2, 3};
    const std::span<const int> view{values};
    EXPECT_EQ(hash::Hasher(values).current(), hash::Hasher(view).current());

    hash::fnv1a expected;
    hash::hash_append(expected, values.size());
    expected.append_bytes(std::as_bytes(view));
    EXPECT_EQ(hash::Hasher(view).current(), expected.current());
}

TEST(HashAppend, SpansHashAlikeAcrossConstnessAndExtent) {
    std::array values{1, 2, 3};
    const auto expected = hash::Hasher(values).finalize();
    EXPECT_EQ(hash::Hasher(std::span{values}).finalize(), expected);
    EXPECT_EQ(hash::Hasher(std::span{std::as_const(values)}).finalize(), expected);
    EXPECT_EQ(hash::Hasher(std::span<int>{values}).finalize(), expected);
    EXPECT_EQ(hash::Hasher(std::span<const int>{values}).finalize(), expected);
    EXPECT_EQ(hash::Hasher(std::span{values}.subspan<1, 2>()).finalize(),
              hash::Hasher(std::array{2, 3}).finalize());
    EXPECT_EQ(hash::Hasher(std::span<int, 0>{}).finalize(), hash::Hasher(std::size_t{0}).finalize());

    std::array bytes{std::byte{1}, std::byte{255}};
    EXPECT_EQ(hash::Hasher(std::span{bytes}).finalize(), hash::Hasher(bytes).finalize());
}

static_assert([] {
    std::array values{1, 2, 3};
    return hash::Hasher(std::span{values}).finalize() == hash::Hasher(values).finalize();
}());

TEST(HashAppend, VectorsUseTheSameEncodingWithDifferentAllocators) {
    const std::array values{1, 2, 3};
    const auto expected = hash::Hasher(values).finalize();
    const std::vector<int> ordinary{1, 2, 3};
    std::pmr::monotonic_buffer_resource resource;
    const std::pmr::vector<int> custom({1, 2, 3}, &resource);
    EXPECT_EQ(hash::Hasher(ordinary).finalize(), expected);
    EXPECT_EQ(hash::Hasher(custom).finalize(), expected);
    EXPECT_EQ(hash::Hasher(std::vector<int>{}).finalize(), hash::Hasher(std::size_t{0}).finalize());

    const std::vector<std::string> strings{"abc", "de"};
    EXPECT_EQ(hash::Hasher(strings).finalize(), hash::Hasher(std::array{"abc"sv, "de"sv}).finalize());
}

TEST(HashAppend, VectorBoolEncodesEachValueAsOneByte) {
    const std::vector<bool> bits{true, false, true};
    std::pmr::monotonic_buffer_resource resource;
    const std::pmr::vector<bool> custom({true, false, true}, &resource);
    const auto expected = hash::Hasher(std::size_t{3}, true, false, true).finalize();
    EXPECT_EQ(hash::Hasher(bits).finalize(), expected);
    EXPECT_EQ(hash::Hasher(custom).finalize(), expected);
    EXPECT_EQ(hash::Hasher(bits).finalize(), hash::Hasher(std::array{true, false, true}).finalize());
    EXPECT_EQ(hash::Hasher(std::vector<bool>{}).finalize(), hash::Hasher(std::size_t{0}).finalize());
}

static_assert(hash::Hasher(std::vector{1, 2, 3}).finalize() == hash::Hasher(std::array{1, 2, 3}).finalize());

TEST(HashAppend, OwningSmartPointersHashPresenceAndTheirPointee) {
    const auto empty = hash::Hasher(false).finalize();
    const auto present = hash::Hasher(true, 42).finalize();
    EXPECT_EQ(hash::Hasher(std::unique_ptr<int>{}).finalize(), empty);
    EXPECT_EQ(hash::Hasher(std::shared_ptr<int>{}).finalize(), empty);
    EXPECT_EQ(hash::Hasher(std::make_unique<int>(42)).finalize(), present);
    EXPECT_EQ(hash::Hasher(std::make_shared<int>(42)).finalize(), present);
    EXPECT_NE(hash::Hasher(std::make_unique<bool>(false)).finalize(), empty);
    EXPECT_NE(hash::Hasher(std::make_shared<bool>(false)).finalize(), empty);

    const auto owner = std::make_shared<int>(42);
    const std::shared_ptr<int> null_alias(owner, nullptr);
    EXPECT_EQ(hash::Hasher(null_alias).finalize(), empty);

    const auto nested = std::make_unique<std::vector<std::string_view>>(
        std::initializer_list<std::string_view>{"abc"sv, "de"sv});
    EXPECT_EQ(hash::Hasher(nested).finalize(), hash::Hasher(true, std::array{"abc"sv, "de"sv}).finalize());
}

static_assert(hash::Hasher(std::unique_ptr<int>{}).finalize() == hash::Hasher(false).finalize());
static_assert(hash::Hasher(std::make_unique<int>(42)).finalize() == hash::Hasher(true, 42).finalize());

TEST(Hasher, ConstantAndRuntimeScalarAndRangeEncodingsAgree) {
    constexpr auto expected = hash::Hasher(
        std::int32_t{-42}, std::uint64_t{0x123456789abcdef0}, true, 1.25f, -2.5,
        Answer::yes, std::array{1, 2, 3}, "a\0b"sv, u"hello"sv, U"hello"sv,
        std::array{std::byte{0}, std::byte{255}}, std::array{true, false}).finalize();

    std::array values{1, 2, 3};
    std::string text("a\0b", 3);
    const auto actual = hash::Hasher(
        std::int32_t{-42}, std::uint64_t{0x123456789abcdef0}, true, 1.25f, -2.5,
        Answer::yes, values, text, u"hello"sv, U"hello"sv,
        std::array{std::byte{0}, std::byte{255}}, std::array{true, false}).finalize();
    EXPECT_EQ(actual, expected);
}

static_assert(hash::Hasher("a\0b").finalize() == hash::Hasher("a\0b"sv).finalize());
static_assert(hash::Hasher("a", "b").finalize() != hash::Hasher("b", "a").finalize());
static_assert(hash::Hasher("aaa").finalize() != hash::Hasher("a", "aa").finalize());
static_assert([] {
    hash::Hasher hasher("a");
    hasher("aa");
    return hasher.finalize() == hash::Hasher("a", "aa").finalize();
}());
static_assert(hash::Hasher(std::string_view{}).finalize() == hash::Hasher(std::size_t{0}).finalize());
static_assert(hash::Hasher(std::tuple{42, "abc"sv}).finalize() == hash::Hasher(42, "abc"sv).finalize());
static_assert(hash::Hasher(std::optional{42}).finalize() == hash::Hasher(true, 42).finalize());

TEST(HashAppend, StringViewUsesACharacterSpan) {
    const auto text = "hello"sv;
    EXPECT_EQ(hash::Hasher(text).current(), hash::Hasher(std::span<const char>{text}).current());
}

template<class T>
concept CanAppend = requires(hash::fnv1a& sink, const T& value) {
    hash::hash_append(sink, value);
};

static_assert(!CanAppend<const char*>);
static_assert(!CanAppend<int*>);
static_assert(!CanAppend<std::unique_ptr<int[]>>);
static_assert(!CanAppend<std::shared_ptr<int[]>>);
static_assert(!CanAppend<std::shared_ptr<void>>);
static_assert(!CanAppend<std::weak_ptr<int>>);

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
    friend constexpr void hash_append(Hasher& h, const Record& record) noexcept {
        using hash::hash_append;
        hash_append(h, record.id);
        hash_append(h, record.name);
    }
};

TEST(HashAppend, FindsCustomTypeOverloadsThroughAdl) {
    EXPECT_EQ(hash::Hasher(Record{}).current(), hash::Hasher(42, "example"sv).current());
}

static_assert(hash::Hasher(Record{}).finalize() == hash::Hasher(42, "example"sv).finalize());

TEST(HashAppend, CustomTypesInRangesUseTheirAppendOverloads) {
    // Record contains a string_view and is trivially copyable, but its hash is
    // defined by its members' values, not the address stored in the view.
    static_assert(std::is_trivially_copyable_v<Record>);
    constexpr auto expected = hash::Hasher(std::size_t{2}, Record{}, Record{}).finalize();
    constexpr std::array records{Record{}, Record{}};
    static_assert(hash::Hasher(records).finalize() == expected);
    EXPECT_EQ(hash::Hasher(records).finalize(), expected);
}

namespace model {
    struct Key {
        int id;
        int cached_value;

        constexpr bool operator==(const Key& other) const noexcept {
            return id == other.id;
        }

        template<class Hasher>
        friend constexpr void hash_append(Hasher& h, const Key& key) noexcept {
            using hash::hash_append;
            hash_append(h, key.id);
        }
    };
}

TEST(HashAppend, EqualCustomValuesInRangesCanDifferInIgnoredFields) {
    static_assert(std::is_trivially_copyable_v<model::Key>);
    const std::array left{model::Key{42, 1}};
    const std::array right{model::Key{42, 2}};
    ASSERT_EQ(left, right);
    EXPECT_EQ(hash::Hasher(left).finalize(), hash::Hasher(right).finalize());
    EXPECT_EQ(hash::Hasher(left).finalize(), hash::Hasher(std::size_t{1}, 42).finalize());
}

TEST(Hash, CustomKeyEqualityWorksWithUnorderedSet) {
    std::unordered_set<model::Key, hash::Hash<>> keys;
    EXPECT_TRUE(keys.insert({42, 1}).second);
    EXPECT_FALSE(keys.insert({42, 2}).second);
    EXPECT_TRUE(keys.contains(model::Key{42, 99}));
    EXPECT_TRUE(keys.insert({43, 1}).second);
    EXPECT_EQ(keys.size(), 2U);
}

// A deliberately different backend makes accidental use of FNV-1a observable.
struct ByteCounter {
    using result_type = std::size_t;
    result_type bytes = 0;

    constexpr void append_bytes(std::span<const std::byte> data) noexcept {
        bytes += data.size();
    }
    constexpr result_type current() const noexcept { return bytes; }
    constexpr result_type finalize() const noexcept { return bytes + 1000; }
    constexpr void reset() noexcept { bytes = 0; }
};

static_assert(hash::HashAlgorithm<ByteCounter>);
static_assert(hash::Hasher<ByteCounter>(42, "abc"sv).current() == sizeof(int) + sizeof(std::size_t) + 3);

struct ThrowingDefaultConstructor : ByteCounter {
    ThrowingDefaultConstructor() noexcept(false) {}
};

static_assert(!hash::HashAlgorithm<ThrowingDefaultConstructor>);

static_assert(hash::Hash<ByteCounter>{}(42) == sizeof(int) + 1000);

TEST(Hash, UsesSelectedAlgorithmAndItsFinalizedResult) {
    const hash::Hash<ByteCounter> function;
    EXPECT_EQ(function(42), sizeof(int) + 1000);
    EXPECT_EQ(function(std::pair{42, "abc"sv}), sizeof(int) + sizeof(std::size_t) + 3 + 1000);
    EXPECT_EQ(function(42), sizeof(int) + 1000);
}

TEST(Hasher, UsesTheSelectedAlgorithmForAllOperations) {
    hash::Hasher<ByteCounter> hasher(42);
    EXPECT_EQ(hasher.current(), sizeof(int));
    EXPECT_EQ(hasher(true), sizeof(int) + 1);
    EXPECT_EQ(hasher.finalize(), sizeof(int) + 1 + 1000);
    hasher.reset();
    EXPECT_EQ(hasher.current(), 0U);
    EXPECT_EQ(hasher(Record{}), sizeof(int) + sizeof(std::size_t) + "example"sv.size());
}

// ByteCounter is deliberately outside namespace hash. The built-in overloads
// must remain available when dispatching recursively through a different backend.
static_assert(hash::Hasher<ByteCounter>(std::pair{42, "abc"sv}).current() ==
              sizeof(int) + sizeof(std::size_t) + 3);

TEST(Hasher, CustomAlgorithmHashesNestedStandardTypesAndAdlOverloads) {
    using Counter = hash::Hasher<ByteCounter>;
    const auto nested = std::tuple{
        std::pair{42, std::string("abc")},
        std::optional{std::array{"def"sv, "gh"sv}},
        std::variant<int, std::string_view>{"ij"sv},
        std::array{model::Key{7, 100}, model::Key{8, 200}}
    };

    // Pair members, optional presence flag and array length, variant index,
    // followed by the custom array's length and the two keys' IDs.
    const auto expected = Counter(42, "abc"sv, true, std::size_t{2}, "def"sv, "gh"sv,
                                  std::size_t{1}, "ij"sv, std::size_t{2}, 7, 8).finalize();
    EXPECT_EQ(Counter(nested).finalize(), expected);

    Counter incremental;
    EXPECT_EQ(incremental(nested), Counter(nested).current());
    EXPECT_EQ(incremental.finalize(), expected);

    constexpr std::array keys{std::optional{model::Key{7, 100}},
                              std::optional{model::Key{8, 200}}};
    static_assert(Counter(keys).current() == sizeof(std::size_t) + 2 * (1 + sizeof(int)));
}

TEST(Hasher, CustomAlgorithmHashesNestedVectorsAndOwningPointers) {
    using Counter = hash::Hasher<ByteCounter>;
    const auto nested = std::make_shared<std::vector<std::optional<std::string_view>>>(
        std::initializer_list<std::optional<std::string_view>>{"abc"sv, std::nullopt});
    EXPECT_EQ(Counter(nested).finalize(), Counter(true, std::size_t{2}, true, "abc"sv, false).finalize());
}

TEST(Integration, HeaderWorksInMultipleTranslationUnits) {
    EXPECT_EQ(hash_append_header_smoke(), hash::Hasher(42).current());
}

} // namespace
