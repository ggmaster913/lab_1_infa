#include "AvlTree.h"

#include <gtest/gtest.h>

#include <limits>
#include <random>
#include <set>

namespace {

using Tree = AvlTree<int>;

Tree make_tree(std::initializer_list<int> values) {
    Tree tree;
    for (auto value : values) {
        tree.insert(value);
    }
    return tree;
}

std::vector<int> threaded_values(const Tree& tree) {
    std::vector<int> values;
    tree.for_each_threaded([&](int value) { values.push_back(value); });
    return values;
}

struct TraversalExample {
    Order order;
    const char* name;
    std::vector<int> expected;
};

const TraversalExample traversals[] = {
    {Order::KLR, "КЛП", {4, 2, 1, 3, 6, 7}},
    {Order::KRL, "КПЛ", {4, 6, 7, 2, 3, 1}},
    {Order::LRK, "ЛПК", {1, 3, 2, 7, 6, 4}},
    {Order::LKR, "ЛКП", {1, 2, 3, 4, 6, 7}},
    {Order::RLK, "ПЛК", {7, 6, 3, 1, 2, 4}},
    {Order::RKL, "ПКЛ", {7, 6, 4, 3, 2, 1}},
};

TEST(Avl, InsertAndDuplicate) {
    Tree tree;
    EXPECT_TRUE(tree.empty());
    EXPECT_EQ(tree.height(), 0);
    EXPECT_FALSE(tree.contains(5));
    EXPECT_TRUE(tree.insert(5));
    EXPECT_TRUE(tree.insert(2));
    EXPECT_FALSE(tree.insert(5));
    EXPECT_TRUE(tree.contains(5));
    EXPECT_FALSE(tree.contains(3));
    EXPECT_EQ(tree.size(), 2u);
    EXPECT_TRUE(tree.check_invariants());
}

TEST(Avl, DeleteLeafOneChildAndAbsentKey) {
    auto tree = make_tree({4, 2, 6, 7});
    EXPECT_FALSE(tree.erase(99));
    EXPECT_TRUE(tree.erase(2));
    EXPECT_TRUE(tree.erase(6));
    EXPECT_EQ(tree.values(Order::LKR), (std::vector<int>{4, 7}));
    EXPECT_TRUE(tree.erase(4));
    EXPECT_TRUE(tree.erase(7));
    EXPECT_TRUE(tree.empty());
    EXPECT_EQ(tree.height(), 0);
    EXPECT_TRUE(tree.check_invariants());
}

TEST(Avl, DeleteTwoChildrenWithDirectSuccessor) {
    auto tree = make_tree({2, 1, 3, 4});
    EXPECT_TRUE(tree.erase(2));
    EXPECT_EQ(tree.values(Order::KLR), (std::vector<int>{3, 1, 4}));
    EXPECT_TRUE(tree.check_invariants());
}

TEST(Avl, DeleteTwoChildrenWithDeepSuccessorAndItsRightChild) {
    auto tree = make_tree({8, 4, 12, 2, 6, 10, 14, 11});
    EXPECT_TRUE(tree.erase(8));
    EXPECT_EQ(tree.values(Order::KLR), (std::vector<int>{10, 4, 2, 6, 12, 11, 14}));
    EXPECT_TRUE(tree.check_invariants());
}

TEST(Avl, FourRotationCases) {
    for (const auto& keys : std::vector<std::vector<int>>{
             {3, 2, 1}, {1, 2, 3}, {3, 1, 2}, {1, 3, 2}}) {
        Tree tree;
        for (auto key : keys) {
            ASSERT_TRUE(tree.insert(key));
            ASSERT_TRUE(tree.check_invariants());
        }
        EXPECT_EQ(tree.height(), 2);
        EXPECT_EQ(tree.values(Order::KLR), (std::vector<int>{2, 1, 3}));
    }
}

TEST(Avl, DeletionTriggersRotation) {
    auto tree = make_tree({4, 2, 5, 1, 3});
    EXPECT_TRUE(tree.erase(5));
    EXPECT_EQ(tree.values(Order::KLR), (std::vector<int>{2, 1, 4, 3}));
    EXPECT_TRUE(tree.check_invariants());
}

TEST(Avl, MixedEditsAgreeWithStdSet) {
    Tree tree;
    std::set<int> expected;
    std::mt19937 engine(923);
    for (int step = 0; step < 3000; ++step) {
        SCOPED_TRACE(step);
        const auto key = static_cast<int>(engine() % 401) - 200;
        if (engine() % 2 == 0) {
            ASSERT_EQ(tree.insert(key), expected.insert(key).second);
        } else {
            ASSERT_EQ(tree.erase(key), expected.erase(key) == 1);
        }
        ASSERT_EQ(tree.size(), expected.size());
        ASSERT_TRUE(tree.check_invariants());
    }
    EXPECT_EQ(tree.values(Order::LKR), (std::vector<int>(expected.begin(), expected.end())));
}

TEST(Traversal, SixOrdersAndRealThreadLinks) {
    auto tree = make_tree({4, 2, 6, 1, 3, 7});
    for (const auto& example : traversals) {
        SCOPED_TRACE(example.name);
        EXPECT_EQ(parse_order(example.name), example.order);
        EXPECT_EQ(tree.values(example.order), example.expected);
        tree.thread(example.order);
        EXPECT_EQ(threaded_values(tree), example.expected);
    }
    EXPECT_EQ(parse_order("lKr"), Order::LKR);
    EXPECT_THROW(parse_order("ККП"), std::invalid_argument);
    EXPECT_THROW(parse_order("КЛПЛ"), std::invalid_argument);
    EXPECT_THROW(tree.thread(static_cast<Order>(42)), std::invalid_argument);
    EXPECT_EQ(threaded_values(tree), traversals[5].expected);
    EXPECT_THROW(tree.visit_structure(0, [](int, int, Part) {}), std::invalid_argument);
}

TEST(Traversal, ThreadResetsOnlyAfterSuccessfulEdit) {
    auto tree = make_tree({4, 2, 6, 1, 3, 7});
    EXPECT_THROW(threaded_values(tree), std::logic_error);
    tree.thread(Order::LKR);
    EXPECT_FALSE(tree.insert(3));
    EXPECT_FALSE(tree.erase(19));
    EXPECT_EQ(threaded_values(tree), traversals[3].expected);
    ASSERT_TRUE(tree.erase(4));
    EXPECT_FALSE(tree.has_thread());
    EXPECT_THROW(threaded_values(tree), std::logic_error);

    tree.thread(Order::KRL);
    EXPECT_EQ(threaded_values(tree), tree.values(Order::KRL));
    ASSERT_TRUE(tree.insert(4));
    EXPECT_FALSE(tree.has_thread());

    Tree empty;
    empty.thread(Order::LRK);
    EXPECT_TRUE(empty.has_thread());
    EXPECT_TRUE(threaded_values(empty).empty());
    empty.insert(0);
    EXPECT_FALSE(empty.has_thread());
}

TEST(Traversal, MovingTransfersThreadAndLeavesSourceReusable) {
    auto tree = make_tree({2, 3, 1});
    tree.thread(Order::LKR);
    auto moved = std::move(tree);
    EXPECT_EQ(threaded_values(moved), (std::vector<int>{1, 2, 3}));
    EXPECT_TRUE(tree.empty());
    EXPECT_FALSE(tree.has_thread());
    EXPECT_TRUE(tree.insert(9));
    tree = std::move(moved);
    EXPECT_EQ(threaded_values(tree), (std::vector<int>{1, 2, 3}));
    EXPECT_TRUE(moved.empty());
    EXPECT_TRUE(tree.check_invariants());
}

TEST(Functional, MapUsesResultTypeAndMergesEquivalentKeys) {
    auto tree = make_tree({4, 1, 2, 3});
    auto as_strings = tree.map([](int key) { return std::to_string(key % 2); });
    EXPECT_EQ(as_strings.values(Order::LKR), (std::vector<std::string>{"0", "1"}));
    EXPECT_TRUE(as_strings.check_invariants());
    EXPECT_EQ(tree.size(), 4u);
}

TEST(Functional, WhereAndOrderSensitiveReduce) {
    auto tree = make_tree({4, 1, 2, 3});
    const auto evens = tree.where([](int key) { return key % 2 == 0; });
    EXPECT_EQ(evens.values(Order::LKR), (std::vector<int>{2, 4}));
    EXPECT_TRUE(evens.check_invariants());
    const auto append = [](std::string value, int key) { return value + std::to_string(key); };
    EXPECT_EQ(tree.reduce(std::string(":"), append), ":1234");
    EXPECT_EQ(Tree{}.reduce(std::string(":"), append), ":");
    EXPECT_TRUE(tree.where([](int) { return false; }).empty());
}

TEST(Functional, CustomComparatorControlsBstAndFiltering) {
    AvlTree<int, std::greater<int>> tree;
    for (int n : {1, 2, 3, 4}) tree.insert(n);
    EXPECT_EQ(tree.values(Order::LKR), (std::vector<int>{4, 3, 2, 1}));
    EXPECT_EQ(tree.where([](int n) { return n != 2; }).values(Order::LKR), (std::vector<int>{4, 3, 1}));
    const auto format = TreeFormat::parse("{К}(Л)[П]");
    const auto restored = decltype(tree)::deserialize(tree.serialize(format), format);
    EXPECT_TRUE(restored.check_invariants());
    EXPECT_TRUE(tree.contains_subtree(restored));
}

TEST(Serialization, SixFormatsPreserveExactShape) {
    auto tree = make_tree({4, 2, 6, 1, 3, 7, std::numeric_limits<int>::min()});
    const char* formats[] = {
        "{К}(Л)[П]", "{К}[П](Л)", "(Л)[П]{К}", "(Л){К}[П]", "[П](Л){К}", "[П]{К}(Л)",
        "{Л]К[П}", "K(L)[R]", "(L)[R]K", "(R)(K)(L)"
    };
    for (const auto* text : formats) {
        SCOPED_TRACE(text);
        const auto format = TreeFormat::parse(text);
        const auto snapshot = tree.serialize(format);
        const auto restored = Tree::deserialize(snapshot, format);
        EXPECT_EQ(restored.serialize(format), snapshot);
        EXPECT_EQ(restored.size(), tree.size());
        EXPECT_TRUE(tree.contains_subtree(restored));
        EXPECT_TRUE(restored.contains_subtree(tree));
        EXPECT_FALSE(restored.has_thread());
    }
    const auto format = TreeFormat::parse("{К}(Л)[П]");
    EXPECT_EQ(Tree{}.serialize(format), "#");
    EXPECT_TRUE(Tree::deserialize("#", format).empty());
    EXPECT_EQ(make_tree({4, 2, 6}).serialize(format), "{1:4}({1:2}(#)[#])[{1:6}(#)[#]]");
}

TEST(Serialization, StringPayloadsCanContainAnyBytes) {
    AvlTree<std::string> tree;
    const std::string binary("a\0\nb", 4);
    for (const auto& key : std::vector<std::string>{"", "#< ]>:\\", binary, "слово с пробелами"}) {
        tree.insert(key);
    }
    EXPECT_TRUE(tree.contains(""));
    EXPECT_TRUE(tree.contains(binary));
    const auto format = TreeFormat::parse("[П}<К>(Л]");
    const auto snapshot = tree.serialize(format);
    const auto restored = decltype(tree)::deserialize(snapshot, format);
    EXPECT_EQ(restored.values(Order::LKR), tree.values(Order::LKR));
    EXPECT_TRUE(tree.contains_subtree(restored));
    EXPECT_TRUE(restored.check_invariants());
}

TEST(Serialization, RejectsInvalidFormatAndData) {
    for (const auto* text : {"", "КЛП", "{К}(К)[П]", "{К}(Л)[П]!", "{К(Л)[П]", "{К}(Л)[П", "@К@(Л)[П]", "([R])"}) {
        SCOPED_TRACE(text);
        EXPECT_THROW(TreeFormat::parse(text), std::invalid_argument);
    }
    const auto format = TreeFormat::parse("{К}(Л)[П]");
    const auto other_order = TreeFormat::parse("(Л){К}[П]");
    EXPECT_THROW(Tree::deserialize("{1:4}(#)[#]", other_order), std::invalid_argument);
    for (const auto* text : {"", "##", "{1:x}(#)[#]", "{0:}(#)[#]", "{1:4}(#)[#]x", "{1:4}(#)[#",
                            "{1000:4}(#)[#]", "{99999999999999999999999:4}(#)[#]", "{10:9999999999}(#)[#]",
                            "{1:2}({1:2}(#)[#])[#]", "{1:2}({1:3}(#)[#])[#]",
                            "{1:4}({1:2}(#)[{1:5}(#)[#]])[{1:6}(#)[#]]",
                            "{1:1}(#)[{1:2}(#)[{1:3}(#)[#]]]"}) {
        SCOPED_TRACE(text);
        EXPECT_THROW(Tree::deserialize(text, format), std::invalid_argument);
    }
    std::string deep;
    for (int i = 0; i < 200; ++i) deep += "{1:1}(#)[";
    deep += "#";
    deep.append(200, ']');
    EXPECT_THROW(Tree::deserialize(deep, format), std::invalid_argument);
}

TEST(Subtree, ExtractionIsIndependentAndMissingRootIsAnError) {
    auto tree = make_tree({4, 2, 6, 1, 3, 7});
    auto left = tree.subtree(2);
    EXPECT_EQ(left.values(Order::KLR), (std::vector<int>{2, 1, 3}));
    EXPECT_TRUE(tree.contains_subtree(left));
    EXPECT_TRUE(left.erase(1));
    EXPECT_TRUE(left.check_invariants());
    EXPECT_TRUE(tree.contains(1));
    EXPECT_FALSE(tree.contains_subtree(left));
    EXPECT_THROW(tree.subtree(10), std::out_of_range);
}

TEST(Subtree, EqualKeySetsAndRootsAreInsufficient) {
    const auto first = make_tree({4, 2, 5, 1, 3, 6});
    const auto second = make_tree({4, 2, 6, 1, 3, 5});
    EXPECT_EQ(first.values(Order::KLR).front(), second.values(Order::KLR).front());
    EXPECT_EQ(first.values(Order::LKR), second.values(Order::LKR));
    EXPECT_FALSE(first.contains_subtree(second));
    EXPECT_FALSE(first.contains_subtree(make_tree({4})));
    EXPECT_FALSE(first.contains_subtree(make_tree({99})));
    EXPECT_TRUE(first.contains_subtree(Tree{}));
    EXPECT_TRUE(Tree{}.contains_subtree(Tree{}));
    EXPECT_FALSE(Tree{}.contains_subtree(first));
}

}  // namespace
