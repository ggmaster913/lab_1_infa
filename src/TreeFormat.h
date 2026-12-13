#pragma once

#include <array>
#include <charconv>
#include <cstddef>
#include <stdexcept>
#include <string>
#include <string_view>

enum class Part { Root, Left, Right };

enum class Order { KLR, KRL, LRK, LKR, RLK, RKL };

using Parts = std::array<Part, 3>;
inline constexpr Parts in_order{Part::Left, Part::Root, Part::Right};

inline Parts order_parts(Order order) {
    using P = Part;
    switch (order) {
        case Order::KLR: return {P::Root, P::Left, P::Right};
        case Order::KRL: return {P::Root, P::Right, P::Left};
        case Order::LRK: return {P::Left, P::Right, P::Root};
        case Order::LKR: return in_order;
        case Order::RLK: return {P::Right, P::Left, P::Root};
        case Order::RKL: return {P::Right, P::Root, P::Left};
    }
    throw std::invalid_argument("неизвестный обход");
}

namespace tree_format_detail {
inline Part read_part(std::string_view text, std::size_t& pos) {
    const std::string_view names[][4] = {
        {"К", "к", "K", "k"}, {"Л", "л", "L", "l"}, {"П", "п", "R", "r"}
    };
    for (std::size_t i = 0; i < 3; ++i) {
        for (auto name : names[i]) {
            if (text.substr(pos, name.size()) == name) {
                pos += name.size();
                return static_cast<Part>(i);
            }
        }
    }
    throw std::invalid_argument("ожидалась буква К, Л или П");
}

inline void mark_part(Part part, std::array<bool, 3>& seen) {
    auto& used = seen[static_cast<std::size_t>(part)];
    if (used) {
        throw std::invalid_argument("каждая из букв К, Л, П нужна ровно один раз");
    }
    used = true;
}

inline bool is_bracket(char ch) {
    return std::string_view("()[]{}<>").find(ch) != std::string_view::npos;
}
}  // namespace tree_format_detail

inline Order parse_order(std::string_view text) {
    Parts parts{};
    std::array<bool, 3> seen{};
    std::size_t pos = 0;
    for (auto& part : parts) {
        part = tree_format_detail::read_part(text, pos);
        tree_format_detail::mark_part(part, seen);
    }
    if (pos == text.size()) {
        for (auto order : {Order::KLR, Order::KRL, Order::LRK, Order::LKR, Order::RLK, Order::RKL}) {
            if (order_parts(order) == parts) {
                return order;
            }
        }
    }
    throw std::invalid_argument("обход должен содержать три буквы");
}

class TreeFormat {
public:
    struct Field {
        Part part{};
        char open = '\0';
        char close = '\0';
    };

    static TreeFormat parse(std::string_view text) {
        TreeFormat format;
        std::array<bool, 3> seen{};
        std::size_t pos = 0;
        for (auto& field : format.fields) {
            if (pos < text.size() && tree_format_detail::is_bracket(text[pos])) {
                field.open = text[pos++];
            }
            field.part = tree_format_detail::read_part(text, pos);
            tree_format_detail::mark_part(field.part, seen);
            if (field.open != '\0') {
                if (pos == text.size() || !tree_format_detail::is_bracket(text[pos])) {
                    throw std::invalid_argument("после буквы ожидается ограничитель `()[]{}<>`");
                }
                field.close = text[pos++];
            } else if (field.part != Part::Root) {
                throw std::invalid_argument("части Л и П должны быть ограничены скобками");
            }
        }
        if (pos != text.size()) {
            throw std::invalid_argument("лишние символы в шаблоне");
        }
        return format;
    }

    const std::array<Field, 3>& parts() const { return fields; }

private:
    TreeFormat() = default;
    std::array<Field, 3> fields{};
};

template<class T>
struct ValueCodec;

template<>
struct ValueCodec<int> {
    static std::string encode(int value) { return std::to_string(value); }

    static int decode(std::string_view text) {
        if (text.empty()) {
            throw std::invalid_argument("ожидалось целое число");
        }
        int value{};
        const auto end = text.data() + text.size();
        const auto result = std::from_chars(text.data(), end, value);
        if (result.ec != std::errc{} || result.ptr != end) {
            throw std::invalid_argument("ожидалось целое число в диапазоне int");
        }
        return value;
    }
};

template<>
struct ValueCodec<std::string> {
    static const std::string& encode(const std::string& value) { return value; }
    static std::string decode(std::string_view text) { return std::string(text); }
};
