#pragma once

#include "TreeFormat.h"

#include <algorithm>
#include <functional>
#include <memory>
#include <optional>
#include <type_traits>
#include <utility>
#include <vector>

template<class T, class Compare = std::less<T>>
class AvlTree {
    struct Node {
        T value;
        int height = 1;
        std::unique_ptr<Node> left;
        std::unique_ptr<Node> right;
        Node* next = nullptr;

        explicit Node(const T& value) : value(value) {}
        explicit Node(T&& value) : value(std::move(value)) {}
    };

    using Link = std::unique_ptr<Node>;

public:
    explicit AvlTree(Compare compare = Compare{}) : compare(std::move(compare)) {}

    AvlTree(const AvlTree&) = delete;
    AvlTree& operator=(const AvlTree&) = delete;

    AvlTree(AvlTree&& other) noexcept(std::is_nothrow_copy_constructible_v<Compare>)
        : compare(other.compare), root(std::move(other.root)),
          count(std::exchange(other.count, 0)),
          thread_head(std::exchange(other.thread_head, nullptr)),
          threaded(std::exchange(other.threaded, false)) {}

    AvlTree& operator=(AvlTree&& other) {
        static_assert(std::is_nothrow_swappable_v<Compare>,
                      "Move assignment needs a nothrow-swappable comparator");
        if (this != &other) {
            AvlTree replacement(std::move(other));
            using std::swap;
            swap(compare, replacement.compare);
            swap(root, replacement.root);
            swap(count, replacement.count);
            swap(thread_head, replacement.thread_head);
            swap(threaded, replacement.threaded);
        }
        return *this;
    }

    std::size_t size() const { return count; }
    bool empty() const { return count == 0; }
    int height() const { return node_height(root); }
    bool has_thread() const { return threaded; }

    bool insert(const T& value) { return insert_at(root, value); }
    bool erase(const T& value) { return erase_at(root, value); }
    bool contains(const T& value) const { return find_node(value) != nullptr; }

    template<class Action>
    void for_each(Order order, Action action) const {
        const auto parts = order_parts(order);
        walk(static_cast<const Node*>(root.get()), parts,
             [&](const Node* node) { action(node->value); });
    }

    std::vector<T> values(Order order) const {
        std::vector<T> result;
        result.reserve(count);
        for_each(order, [&](const T& value) { result.push_back(value); });
        return result;
    }

    // Начинает обход с правой ветви, чтобы дерево читалось боком.
    template<class Action>
    void visit_structure(int levels, Action action) const {
        if (levels < 1) {
            throw std::invalid_argument("число отображаемых уровней должно быть положительным");
        }
        visit_branch(root.get(), 0, levels, Part::Root, action);
    }

    void thread(Order order) {
        const auto parts = order_parts(order);
        Node** link = &thread_head;
        walk(root.get(), parts, [&](Node* node) {
            *link = node;
            link = &node->next;
        });
        *link = nullptr;
        threaded = true;
    }

    template<class Action>
    void for_each_threaded(Action action) const {
        if (!threaded) {
            throw std::logic_error("сначала постройте прошивку");
        }
        for (const Node* node = thread_head; node; node = node->next) {
            action(node->value);
        }
    }

    template<class Transform, class U = std::decay_t<std::invoke_result_t<Transform&, const T&>>,
             class ResultCompare = std::less<U>>
    AvlTree<U, ResultCompare> map(Transform transform, ResultCompare result_compare = {}) const {
        AvlTree<U, ResultCompare> result(std::move(result_compare));
        for_each(Order::LKR, [&](const T& value) { result.insert(transform(value)); });
        return result;
    }

    template<class Predicate>
    AvlTree where(Predicate keep) const {
        std::vector<const T*> selected;
        for_each(Order::LKR, [&](const T& value) {
            if (keep(value)) {
                selected.push_back(&value);
            }
        });
        AvlTree result(compare);
        result.root = build_sorted(selected, 0, selected.size());
        result.count = selected.size();
        return result;
    }

    template<class R, class Combine>
    R reduce(R accumulator, Combine combine) const {
        for_each(Order::LKR, [&](const T& value) {
            accumulator = combine(std::move(accumulator), value);
        });
        return accumulator;
    }

    AvlTree subtree(const T& key) const {
        const auto* node = find_node(key);
        if (!node) {
            throw std::out_of_range("корень поддерева не найден");
        }
        AvlTree result(compare);
        result.root = clone(node, result.count);
        return result;
    }

    bool contains_subtree(const AvlTree& pattern) const {
        return pattern.empty() || same_branch(find_node(pattern.root->value), pattern.root.get());
    }

    template<class Codec = ValueCodec<T>>
    std::string serialize(const TreeFormat& format) const {
        std::string text;
        write_node<Codec>(root.get(), format, text);
        return text;
    }

    template<class Codec = ValueCodec<T>>
    static AvlTree deserialize(std::string_view text, const TreeFormat& format,
                               Compare compare = Compare{}) {
        AvlTree result(std::move(compare));
        std::size_t pos = 0;
        result.root = read_node<Codec>(text, pos, format, 0, result.count);
        if (pos != text.size()) {
            throw std::invalid_argument("лишние символы после дерева");
        }
        if (!result.check_invariants()) {
            throw std::invalid_argument("запись нарушает порядок BST, уникальность ключей или баланс AVL");
        }
        return result;
    }

    bool check_invariants() const {
        std::size_t visited = 0;
        return check_branch(root.get(), nullptr, nullptr, visited) && visited == count;
    }

private:
    Compare compare;
    Link root;
    std::size_t count = 0;
    Node* thread_head = nullptr;
    bool threaded = false;

    static int node_height(const Link& node) { return node ? node->height : 0; }

    static void update_height(Node& node) {
        node.height = 1 + std::max(node_height(node.left), node_height(node.right));
    }

    static int balance(const Node& node) {
        return node_height(node.left) - node_height(node.right);
    }

    static void rotate_left(Link& node) {
        auto top = std::move(node->right);
        node->right = std::move(top->left);
        top->left = std::move(node);
        // Нижний узел уже получил новых детей. Его высота нужна для нового корня.
        update_height(*top->left);
        update_height(*top);
        node = std::move(top);
    }

    static void rotate_right(Link& node) {
        auto top = std::move(node->left);
        node->left = std::move(top->right);
        top->right = std::move(node);
        update_height(*top->right);
        update_height(*top);
        node = std::move(top);
    }

    static void rebalance(Link& node) {
        if (!node) {
            return;
        }
        update_height(*node);
        if (balance(*node) > 1) {
            if (balance(*node->left) < 0) {
                rotate_left(node->left);
            }
            rotate_right(node);
        } else if (balance(*node) < -1) {
            if (balance(*node->right) > 0) {
                rotate_right(node->right);
            }
            rotate_left(node);
        }
    }

    bool insert_at(Link& node, const T& value) {
        if (!node) {
            auto leaf = std::make_unique<Node>(value);
            clear_thread();
            node = std::move(leaf);
            ++count;
            return true;
        }

        bool inserted;
        if (compare(value, node->value)) {
            inserted = insert_at(node->left, value);
        } else if (compare(node->value, value)) {
            inserted = insert_at(node->right, value);
        } else {
            return false;
        }
        if (inserted) {
            rebalance(node);
        }
        return inserted;
    }

    bool erase_at(Link& node, const T& value) {
        if (!node) {
            return false;
        }
        bool erased;
        if (compare(value, node->value)) {
            erased = erase_at(node->left, value);
        } else if (compare(node->value, value)) {
            erased = erase_at(node->right, value);
        } else {
            clear_thread();  // Убрать ссылки на удаляемый узел до освобождения памяти.
            auto removed = std::move(node);
            if (!removed->left) {
                node = std::move(removed->right);
            } else if (!removed->right) {
                node = std::move(removed->left);
            } else {
                node = detach_min(removed->right);
                node->left = std::move(removed->left);
                node->right = std::move(removed->right);
            }
            --count;
            erased = true;
        }
        if (erased) {
            rebalance(node);
        }
        return erased;
    }

    static Link detach_min(Link& node) {
        // Минимум в этой ветви не имеет левого ребёнка.
        if (!node->left) {
            auto minimum = std::move(node);
            node = std::move(minimum->right);
            return minimum;
        }
        auto minimum = detach_min(node->left);
        rebalance(node);
        return minimum;
    }

    const Node* find_node(const T& value) const {
        const Node* node = root.get();
        while (node) {
            if (compare(value, node->value)) {
                node = node->left.get();
            } else if (compare(node->value, value)) {
                node = node->right.get();
            } else {
                return node;
            }
        }
        return nullptr;
    }

    void clear_thread() {
        while (thread_head) {
            thread_head = std::exchange(thread_head->next, nullptr);
        }
        threaded = false;
    }

    template<class NodePtr, class Action>
    static void walk(NodePtr node, const Parts& parts, const Action& visit) {
        if (!node) {
            return;
        }
        for (auto part : parts) {
            switch (part) {
                case Part::Root: visit(node); break;
                case Part::Left: walk<NodePtr>(node->left.get(), parts, visit); break;
                case Part::Right: walk<NodePtr>(node->right.get(), parts, visit); break;
            }
        }
    }

    template<class Action>
    static void visit_branch(const Node* node, int depth, int levels, Part part, Action& action) {
        if (!node || depth == levels) {
            return;
        }
        visit_branch(node->right.get(), depth + 1, levels, Part::Right, action);
        action(node->value, depth, part);
        visit_branch(node->left.get(), depth + 1, levels, Part::Left, action);
    }

    static Link build_sorted(const std::vector<const T*>& values, std::size_t begin, std::size_t end) {
        if (begin == end) {
            return nullptr;
        }
        const auto middle = begin + (end - begin) / 2;
        auto node = std::make_unique<Node>(*values[middle]);
        node->left = build_sorted(values, begin, middle);
        node->right = build_sorted(values, middle + 1, end);
        update_height(*node);
        return node;
    }

    static Link clone(const Node* node, std::size_t& visited) {
        if (!node) {
            return nullptr;
        }
        auto copy = std::make_unique<Node>(node->value);
        copy->left = clone(node->left.get(), visited);
        copy->right = clone(node->right.get(), visited);
        copy->height = node->height;
        ++visited;
        return copy;
    }

    static bool same_branch(const Node* first, const Node* second) {
        if (!first || !second) {
            return first == second;
        }
        return first->value == second->value
            && same_branch(first->left.get(), second->left.get())
            && same_branch(first->right.get(), second->right.get());
    }

    template<class Codec>
    static void write_node(const Node* node, const TreeFormat& format, std::string& text) {
        if (!node) {
            text += '#';
            return;
        }
        for (const auto& field : format.parts()) {
            if (field.open) {
                text += field.open;
            }
            switch (field.part) {
                case Part::Root: {
                    const auto& encoded = Codec::encode(node->value);
                    text += std::to_string(encoded.size());
                    text += ':';
                    text += encoded;
                    break;
                }
                case Part::Left: write_node<Codec>(node->left.get(), format, text); break;
                case Part::Right: write_node<Codec>(node->right.get(), format, text); break;
            }
            if (field.close) {
                text += field.close;
            }
        }
    }

    static void expect(std::string_view text, std::size_t& pos, char token) {
        if (pos == text.size() || text[pos] != token) {
            throw std::invalid_argument("ожидался символ " + std::string(1, token)
                                        + " у байта " + std::to_string(pos));
        }
        ++pos;
    }

    template<class Codec>
    static T read_key(std::string_view text, std::size_t& pos) {
        std::size_t length = 0;
        const auto end = text.data() + text.size();
        const auto parsed = std::from_chars(text.data() + pos, end, length);
        if (parsed.ec != std::errc{} || parsed.ptr == end || *parsed.ptr != ':') {
            throw std::invalid_argument("ожидалась длина ключа и двоеточие у байта " + std::to_string(pos));
        }
        pos = static_cast<std::size_t>(parsed.ptr - text.data()) + 1;
        if (length > text.size() - pos) {
            throw std::invalid_argument("длина ключа превышает остаток строки");
        }
        const auto key = text.substr(pos, length);
        pos += length;
        return Codec::decode(key);
    }

    template<class Codec>
    static Link read_node(std::string_view text, std::size_t& pos, const TreeFormat& format,
                          unsigned depth, std::size_t& visited) {
        if (pos == text.size()) {
            throw std::invalid_argument("ожидался узел или #, строка закончилась");
        }
        if (text[pos] == '#') {
            ++pos;
            return nullptr;
        }
        // Ограничивает стек на повреждённой записи, ещё до проверки AVL.
        if (depth >= 96) {
            throw std::invalid_argument("достигнут предел глубины при чтении");
        }
        std::optional<T> value;
        Link left;
        Link right;
        for (const auto& field : format.parts()) {
            if (field.open) {
                expect(text, pos, field.open);
            }
            switch (field.part) {
                case Part::Root: value.emplace(read_key<Codec>(text, pos)); break;
                case Part::Left: left = read_node<Codec>(text, pos, format, depth + 1, visited); break;
                case Part::Right: right = read_node<Codec>(text, pos, format, depth + 1, visited); break;
            }
            if (field.close) {
                expect(text, pos, field.close);
            }
        }
        auto node = std::make_unique<Node>(std::move(*value));
        node->left = std::move(left);
        node->right = std::move(right);
        update_height(*node);
        ++visited;
        return node;
    }

    bool check_branch(const Node* node, const T* low, const T* high, std::size_t& visited) const {
        if (!node) {
            return true;
        }
        ++visited;
        return (!low || compare(*low, node->value)) && (!high || compare(node->value, *high))
            && node->height == 1 + std::max(node_height(node->left), node_height(node->right))
            && balance(*node) >= -1 && balance(*node) <= 1
            && check_branch(node->left.get(), low, &node->value, visited)
            && check_branch(node->right.get(), &node->value, high, visited);
    }
};
