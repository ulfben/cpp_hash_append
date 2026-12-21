/**
 *
 * This file implements a small and flexible generic hashing framework that allows:
 * 1. Easy swapping of hash algorithms via template parameters
 * 2. Extensible hashing for custom types through hash_append overloads
 * 3. Stateful hashing to combine multiple values
 *
 * The default hash algorithm provided is FNV-1a (Fowler-Noll-Vo hash).
 *
 * //Ulf Benjaminsson, 2025
 */
#ifndef CPP_HASH_APPEND_HPP
#define CPP_HASH_APPEND_HPP

#include <array>
#include <bit>
#include <climits>
#include <compare>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace hash {
    static_assert(CHAR_BIT == 8, "The portable encoding requires 8-bit bytes");
    static_assert(std::numeric_limits<std::size_t>::digits <= 64,
        "The portable encoding stores lengths as 64-bit integers");

    namespace detail {
        // Define recursive dispatch after all built-in overloads are visible.
        template<class Hasher, typename T>
        constexpr void append_value(Hasher& h, const T& value) noexcept;

        // Map integers and character code units to architecture-independent widths.
        template<std::integral T>
        constexpr auto canonical_integer(T value) noexcept{
            if constexpr(std::same_as<T, bool> || std::same_as<T, char> ||
                         std::same_as<T, unsigned char> || std::same_as<T, signed char> ||
                         std::same_as<T, char8_t>){
                return static_cast<std::uint8_t>(value);
            } else if constexpr(std::same_as<T, char16_t>){
                static_assert(std::numeric_limits<T>::digits == 16);
                return static_cast<std::uint16_t>(value);
            } else if constexpr(std::same_as<T, char32_t> || std::same_as<T, wchar_t>){
                static_assert(std::numeric_limits<T>::digits <= 32 - std::is_signed_v<T>);
                return static_cast<std::uint32_t>(value);
            } else{
                static_assert(std::numeric_limits<T>::digits <= 64 - std::is_signed_v<T>);
                return static_cast<std::uint64_t>(value);
            }
        }

        template<class Hasher, std::unsigned_integral UInt>
        constexpr void append_little_endian(Hasher& h, UInt value) noexcept{
            std::array<std::byte, sizeof(UInt)> bytes{};
            for(auto& byte : bytes){
                byte = static_cast<std::byte>(value & UInt{0xff});
                value >>= 8;
            }
            h.append_bytes(bytes);
        }

        template<std::unsigned_integral UInt>
        constexpr UInt canonical_float_bits(UInt bits, UInt infinity, UInt quiet_nan) noexcept{
            // Strip the sign for classification. All zeros and NaNs have one encoding.
            const auto magnitude = bits & (std::numeric_limits<UInt>::max() >> 1);
            if(magnitude == 0){
                return UInt{0};
            }
            return magnitude > infinity ? quiet_nan : bits;
        }
    }

//-----------------------------------------------------------------------------
// Examples of how to write hash function overloads and teach any type to hash
//-----------------------------------------------------------------------------

    // Integers use fixed encoding widths, in little-endian order.
    template<class Hasher, std::integral T>
    constexpr void hash_append(Hasher& h, T n) noexcept{
        detail::append_little_endian(h, detail::canonical_integer(n));
    }

    // IEEE binary32 and binary64 are the portable floating-point representations.
    template<class Hasher, typename T> requires (std::same_as<T, float> || std::same_as<T, double>)
    constexpr void hash_append(Hasher& h, T n) noexcept{
        using limits = std::numeric_limits<T>;
        static_assert(limits::is_iec559 && limits::radix == 2);
        static_assert(std::endian::native == std::endian::little ||
                      std::endian::native == std::endian::big);
        if constexpr(std::same_as<T, float>){
            static_assert(sizeof(T) == 4 && limits::digits == 24 && limits::max_exponent == 128);
            const auto bits = detail::canonical_float_bits<std::uint32_t>(
                std::bit_cast<std::uint32_t>(n), 0x7f800000, 0x7fc00000);
            detail::append_little_endian(h, bits);
        } else{
            static_assert(sizeof(T) == 8 && limits::digits == 53 && limits::max_exponent == 1024);
            const auto bits = detail::canonical_float_bits<std::uint64_t>(
                std::bit_cast<std::uint64_t>(n), 0x7ff0000000000000ULL, 0x7ff8000000000000ULL);
            detail::append_little_endian(h, bits);
        }
    }

    // enums
    template<class Hasher, typename E> requires std::is_enum_v<E>
    constexpr void hash_append(Hasher& h, E e) noexcept{
        if constexpr(std::same_as<E, std::byte>){
            detail::append_little_endian(h, std::to_integer<std::uint8_t>(e));
        } else{
            using Underlying = std::underlying_type_t<E>;
            static_assert(std::numeric_limits<Underlying>::digits <= 64 - std::is_signed_v<Underlying>);
            // Enum representation can vary even for the same enumerator value.
            detail::append_little_endian(h, static_cast<std::uint64_t>(std::to_underlying(e)));
        }
    }

    // std::pair
    template<class Hasher, typename T1, typename T2>
    constexpr void hash_append(Hasher& h, const std::pair<T1, T2>& p) noexcept{
        detail::append_value(h, p.first);
        detail::append_value(h, p.second);
    }

    // std::tuple
    template<class Hasher, typename... Types>
    constexpr void hash_append(Hasher& h, const std::tuple<Types...>& t) noexcept{
        std::apply([&h](const auto&... args){
            (detail::append_value(h, args), ...);
            }, t);
    }

    // std::optional
    // Hashes whether the optional contains a value and if so, hashes the value
    template<class Hasher, typename T>
    constexpr void hash_append(Hasher& h, const std::optional<T>& opt) noexcept{
        const bool has_value = opt.has_value();
        detail::append_value(h, has_value);
        if(has_value){
            detail::append_value(h, *opt);
        }
    }

    // std::monostate has a single possible value and no payload.
    template<class Hasher>
    constexpr void hash_append(Hasher&, const std::monostate&) noexcept{}

    // std::variant: append its index and the value, if one is present.
    template<class Hasher, typename... Types>
    constexpr void hash_append(Hasher& h, const std::variant<Types...>& v) noexcept{
        if(v.valueless_by_exception()){
            detail::append_value(h, std::numeric_limits<std::uint64_t>::max());
            return;
        }
        detail::append_value(h, static_cast<std::uint64_t>(v.index()));
        std::visit([&h](const auto& value){
            detail::append_value(h, value);
            }, v);
    }

    // Owning pointers to single objects encode presence and pointee value.
    template<class Hasher, typename T, typename Deleter>
        requires (std::is_object_v<T> && !std::is_array_v<T>)
    constexpr void hash_append(Hasher& h, const std::unique_ptr<T, Deleter>& ptr) noexcept{
        const bool has_value = static_cast<bool>(ptr);
        detail::append_value(h, has_value);
        if(has_value){
            detail::append_value(h, *ptr);
        }
    }

    template<class Hasher, typename T>
        requires (std::is_object_v<T> && !std::is_array_v<T>)
    void hash_append(Hasher& h, const std::shared_ptr<T>& ptr) noexcept{
        const bool has_value = static_cast<bool>(ptr);
        detail::append_value(h, has_value);
        if(has_value){
            detail::append_value(h, *ptr);
        }
    }

    // Hash overload for contiguous containers using std::span
    // Works with any contiguous container (array, vector, string, etc.)
    template<class Hasher, typename T, std::size_t Extent>
        requires (!std::is_volatile_v<T>)
    constexpr void hash_append(Hasher& h, std::span<T, Extent> data) noexcept{
        using Element = std::remove_const_t<T>;
        detail::append_value(h, static_cast<std::uint64_t>(data.size())); // fixed-width size prefix
        if(data.empty()){
            return;
        }
        if constexpr(std::same_as<Element, std::byte>){
            h.append_bytes(data);
        } else{
            // Read memory directly only when it already matches the portable encoding.
            if constexpr(std::integral<Element> && !std::same_as<Element, bool>){
                using Encoded = decltype(detail::canonical_integer(Element{}));
                if constexpr(sizeof(Element) == sizeof(Encoded) &&
                             std::has_unique_object_representations_v<Element> &&
                             (sizeof(Element) == 1 || std::endian::native == std::endian::little)){
                    if !consteval {
                        h.append_bytes(std::as_bytes(data));
                        return;
                    }
                }
            }
            for(const auto& elem : data){
                detail::append_value(h, elem);
            }
        }
    }

    // Convenience overloads for common container types
    // std::array
    template<class Hasher, typename T, std::size_t N>
    constexpr void hash_append(Hasher& h, const std::array<T, N>& arr) noexcept{
        detail::append_value(h, std::span<const T>{arr});
    }

    // std::vector
    template<class Hasher, typename T, typename Allocator>
    constexpr void hash_append(Hasher& h, const std::vector<T, Allocator>& vec) noexcept{
        if constexpr(std::same_as<T, bool>){
            // vector<bool> stores bits through proxies, so it has no bool span.
            detail::append_value(h, static_cast<std::uint64_t>(vec.size()));
            for(const bool value : vec){
                detail::append_value(h, value);
            }
        } else{
            detail::append_value(h, std::span<const T>{vec});
        }
    }

    // all specialization of basic_string_view
    // such as string_view, wstring_view, u8string_view, u16string_view, etc
    template<class Hasher, typename CharT, typename Traits>
    constexpr void hash_append(Hasher& h, std::basic_string_view<CharT, Traits> sv) noexcept{
        detail::append_value(h, std::span<const CharT>{sv});
    }

    template<class Hasher, typename CharT, typename Traits, typename Allocator>
    constexpr void hash_append(Hasher& h, const std::basic_string<CharT, Traits, Allocator>& text) noexcept{
        detail::append_value(h, std::basic_string_view<CharT, Traits>{text.data(), text.size()});
    }

    template<class Hasher, typename CharT, std::size_t N>
        requires (std::same_as<CharT, char> || std::same_as<CharT, wchar_t> ||
                  std::same_as<CharT, char8_t> || std::same_as<CharT, char16_t> ||
                  std::same_as<CharT, char32_t>)
    constexpr void hash_append(Hasher& h, const CharT (&text)[N]) noexcept{
        const auto size = text[N - 1] == CharT{} ? N - 1 : N;
        detail::append_value(h, std::basic_string_view<CharT>{text, size});
    }

    namespace detail {
        // Check whether overload resolution succeeds for an individual value.
        template<class Hasher, typename T>
        concept HasHashAppendOverload = requires(Hasher& h, const T& value){
            hash_append(h, value);
        };

        template<class Hasher, typename T>
        constexpr void append_value(Hasher& h, const T& value) noexcept{
            // Ordinary lookup sees the complete library overload set, while
            // ADL finds custom overloads in the value's associated namespaces.
            using hash::hash_append;
            hash_append(h, value);
        }
    }

    /**
     * Concept defining requirements for hash algorithms
     * Any hash algorithm used with Hasher must satisfy these requirements
     */
    template<typename T>
    concept HashAlgorithm = std::is_nothrow_default_constructible_v<T> &&
        requires(T& h, const T& ch, std::span<const std::byte> bytes){
            typename T::result_type;
            { h.append_bytes(bytes) } noexcept -> std::same_as<void>;
            { ch.current() } noexcept -> std::same_as<typename T::result_type>;
            { ch.finalize() } noexcept -> std::same_as<typename T::result_type>;
            { h.reset() } noexcept;
        };

    /**
     * FNV-1a hash algorithm implementation
     * Reference: http://www.isthe.com/chongo/tech/comp/fnv/
     * For a minimal implementation see: https://github.com/ulfben/cpp_prngs/blob/main/string_hash.hpp
     * The core feature of this class is making the algorithm stateful
     * Thus enabling hashing multiple values in sequence, including aggregate and custom types.
     */
    class fnv1a{
        using u64 = std::uint64_t;
        static constexpr u64 FNV_64_PRIME = 1099511628211ULL;
        static constexpr u64 FNV_64_OFFSET_BASIS = 14695981039346656037ULL;
        u64 hash = FNV_64_OFFSET_BASIS;

    public:
        using result_type = u64;

        constexpr fnv1a() noexcept = default;

        constexpr explicit fnv1a(std::span<const std::byte> bytes) noexcept{
            append_bytes(bytes);
        }

        // Consume a chunk of bytes, including an empty chunk.
        constexpr void append_bytes(std::span<const std::byte> bytes) noexcept{
            for(const auto byte : bytes){
                hash ^= std::to_integer<u64>(byte);
                hash *= FNV_64_PRIME;
            }
        }

        [[nodiscard]] constexpr result_type current() const noexcept{ return hash; }
        [[nodiscard]] constexpr result_type finalize() const noexcept{ return current(); }
        constexpr void reset() noexcept{ hash = FNV_64_OFFSET_BASIS; }

        explicit constexpr operator std::size_t() const noexcept{
            return current();
        }

        constexpr auto operator<=>(const fnv1a& other) const noexcept = default;
    };

    /**
     * Generic hasher wrapper that can work with any algorithm satisfying HashAlgorithm
     * Provides a convenient interface for hashing single or multiple values
     */
    template<HashAlgorithm Algo = fnv1a>
    class Hasher{
        Algo hasher{};

    public:
        using result_type = typename Algo::result_type;

        constexpr Hasher() noexcept = default;

        // Variadic constructor that immediately hashes all arguments
        template<typename... Args>
            requires (detail::HasHashAppendOverload<Algo, Args> && ...)
        constexpr explicit Hasher(const Args&... args) noexcept{
            (detail::append_value(hasher, args), ...);
        }

        /**
         * Hash multiple arguments in sequence
         * Returns current hash value after processing all arguments
         */
        template<typename... Args>
            requires (detail::HasHashAppendOverload<Algo, Args> && ...)
        constexpr result_type operator()(const Args&... args) noexcept{
            (detail::append_value(hasher, args), ...);
            return current();
        }

        [[nodiscard]] constexpr result_type current() const noexcept{ return hasher.current(); }
        [[nodiscard]] constexpr result_type finalize() const noexcept{ return hasher.finalize(); }
        constexpr void reset() noexcept{ hasher.reset(); }
    };

    // Stateless hash function object for unordered associative containers.
    // Each call starts with fresh algorithm state and returns a finalized hash.
    template<HashAlgorithm Algo = fnv1a>
        requires std::integral<typename Algo::result_type>
    struct Hash{
        using result_type = std::size_t;

        template<typename T> requires detail::HasHashAppendOverload<Algo, T>
        [[nodiscard]] constexpr result_type operator()(const T& key) const noexcept{
            Algo algorithm{};
            detail::append_value(algorithm, key);
            return static_cast<result_type>(algorithm.finalize());
        }
    };

} // namespace hash

#endif // CPP_HASH_APPEND_HPP
