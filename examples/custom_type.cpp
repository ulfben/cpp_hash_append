#include <hash_append.hpp>

#include <iostream>

class MyType {
    bool flag = true;
    float value = 1.2f;
    char letter = 'a';
    std::string_view name{"korvmos"};
    std::array<int, 3> numbers{1, 2, 3};

public:
    template<class Hasher>
    friend void hash_append(Hasher& h, const MyType& object) noexcept {
        using hash::hash_append;
        hash_append(h, object.flag);
        hash_append(h, object.value);
        hash_append(h, object.letter);
        hash_append(h, object.name);
        hash_append(h, object.numbers);
    }
};

int main() {
    auto hasher = hash::Hasher(MyType{});
    std::cout << hasher.current() << '\n';
}
