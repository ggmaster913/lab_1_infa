#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numeric>
#include <random>
#include <stdexcept>
#include <vector>

inline std::vector<int> generate_keys(std::size_t size, std::uint32_t seed) {
    if (size > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
        throw std::invalid_argument("слишком много ключей для int");
    }
    std::vector<int> keys(size);
    std::iota(keys.begin(), keys.end(), 0);
    std::mt19937 engine(seed);
    std::shuffle(keys.begin(), keys.end(), engine);
    return keys;
}
