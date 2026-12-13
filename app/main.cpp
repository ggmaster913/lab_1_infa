#include "AvlTree.h"
#include "Benchmark.h"
#include "Generate.h"

#include <iomanip>
#include <iostream>
#include <limits>
#include <sstream>

namespace {

constexpr std::size_t preview_size = 30;
constexpr int display_levels = 5;
constexpr unsigned input_limit = 100'000;
struct EndOfInput {};

std::string line(const char* prompt) {
    std::cout << prompt;
    std::string text;
    if (!std::getline(std::cin, text)) {
        throw EndOfInput{};
    }
    return text;
}

int read_int(const char* prompt) {
    std::istringstream input(line(prompt));
    std::string token;
    std::string extra;
    if (!(input >> token) || input >> extra) {
        throw std::invalid_argument("введите одно целое число");
    }
    return ValueCodec<int>::decode(token);
}

int read_range(const char* prompt, int low, int high) {
    const auto value = read_int(prompt);
    if (value < low || value > high) {
        throw std::invalid_argument("ожидалось число от " + std::to_string(low)
                                    + " до " + std::to_string(high));
    }
    return value;
}

std::uint32_t read_seed() {
    std::istringstream input(line("Seed (0…4294967295): "));
    std::string token, extra;
    if (!(input >> token) || input >> extra) {
        throw std::invalid_argument("введите seed одним числом");
    }
    std::uint32_t value{};
    const auto end = token.data() + token.size();
    const auto parsed = std::from_chars(token.data(), end, value);
    if (parsed.ec != std::errc{} || parsed.ptr != end) {
        throw std::invalid_argument("seed вне диапазона uint32");
    }
    return value;
}

template<class T>
T read_value(const char* prompt) {
    if constexpr (std::is_same_v<T, int>) {
        return read_int(prompt);
    } else {
        return line(prompt);
    }
}

template<class T>
void print_value(const T& value) {
    if constexpr (std::is_same_v<T, std::string>) {
        std::cout << std::quoted(value);
    } else {
        std::cout << value;
    }
}

template<class Visit>
void preview(std::size_t size, Visit visit) {
    std::size_t printed = 0;
    visit([&](const auto& value) {
        if (printed < preview_size) {
            std::cout << (printed == 0 ? "" : " ");
            print_value(value);
            ++printed;
        }
    });
    if (size == 0) std::cout << "(пусто)";
    if (size > printed) std::cout << " … ещё " << size - printed;
    std::cout << '\n';
}

template<class T>
void show_structure(const AvlTree<T>& tree) {
    std::cout << "Узлов: " << tree.size() << ", высота: " << tree.height() << '\n';
    if (tree.empty()) std::cout << "(пусто)\n";
    tree.visit_structure(display_levels, [](const T& key, int depth, Part part) {
        const auto label = part == Part::Root ? "К" : part == Part::Left ? "Л" : "П";
        std::cout << std::string(4 * depth, ' ') << label << " ";
        print_value(key);
        std::cout << '\n';
    });
    if (tree.height() > display_levels) {
        std::cout << "Показаны верхние " << display_levels << " уровней.\n";
    }
}

template<class T>
void show_walk(const AvlTree<T>& tree, Order order) {
    preview(tree.size(), [&](auto show) { tree.for_each(order, show); });
}

template<class T>
std::vector<T> read_batch() {
    const auto size = read_range("Количество ключей (0…100000): ", 0, input_limit);
    std::vector<T> values;
    values.reserve(size);
    if constexpr (std::is_same_v<T, int>) {
        if (size == 0) return values;
        std::istringstream input(line("Введите ключи через пробел: "));
        std::string token;
        while (input >> token) {
            if (values.size() == static_cast<std::size_t>(size)) {
                throw std::invalid_argument("в строке больше ключей, чем указано");
            }
            values.push_back(ValueCodec<int>::decode(token));
        }
        if (values.size() != static_cast<std::size_t>(size)) {
            throw std::invalid_argument("в строке меньше ключей, чем указано");
        }
    } else {
        for (int i = 0; i < size; ++i) {
            values.push_back(line("Ключ (одна строка, допустима пустая): "));
        }
    }
    return values;
}

template<class T>
std::string replace_from_values(AvlTree<T>& tree, const std::vector<T>& values) {
    AvlTree<T> replacement;
    for (const auto& value : values) {
        replacement.insert(value);
    }
    const auto duplicates = values.size() - replacement.size();
    tree = std::move(replacement);
    return "Узлов " + std::to_string(tree.size()) + ", пропущено дубликатов " + std::to_string(duplicates);
}

Order read_order() {
    return parse_order(line("Обход (КЛП, КПЛ, ЛПК, ЛКП, ПЛК, ПКЛ): "));
}

TreeFormat read_format() {
    auto text = line("Формат, например (Л){К}[П] (Enter для {К}(Л)[П]): ");
    return TreeFormat::parse(text.empty() ? "{К}(Л)[П]" : text);
}

template<class T>
void show_map(const AvlTree<T>& tree) {
    if constexpr (std::is_same_v<T, int>) {
        std::cout << "map: x → -x\n";
        auto mapped = tree.map([](int value) {
            if (value == std::numeric_limits<int>::min()) {
                throw std::overflow_error("смена знака INT_MIN выходит за диапазон int");
            }
            return -value;
        });
        show_structure(mapped);
    } else {
        auto prefix = line("Префикс для каждого ключа: ");
        auto mapped = tree.map([&](const std::string& value) { return prefix + value; });
        show_structure(mapped);
    }
}

template<class T>
void show_where(const AvlTree<T>& tree) {
    if constexpr (std::is_same_v<T, int>) {
        std::cout << "where: чётные ключи\n";
        show_walk(tree.where([](int value) { return value % 2 == 0; }), Order::LKR);
    } else {
        auto prefix = line("Сохранить строки, начинающиеся с префикса: ");
        auto filtered = tree.where([&](const std::string& value) {
            return value.compare(0, prefix.size(), prefix) == 0;
        });
        show_walk(filtered, Order::LKR);
    }
}

template<class T>
void show_reduce(const AvlTree<T>& tree) {
    if constexpr (std::is_same_v<T, int>) {
        const auto sum = tree.reduce(std::int64_t{}, [](std::int64_t acc, int value) { return acc + value; });
        std::cout << "Сумма: " << sum << '\n';
    } else {
        const auto bytes = tree.reduce(std::size_t{}, [](std::size_t acc, const std::string& value) {
            return acc + value.size();
        });
        std::cout << "Суммарная длина в байтах: " << bytes << '\n';
    }
}

template<class T>
void session() {
    AvlTree<T> tree;
    std::vector<T> source;
    std::string source_name = "пустое дерево";
    for (;;) {
        std::cout << "\nAVL • " << (std::is_same_v<T, int> ? "int" : "строки")
                  << " • " << tree.size() << " узлов\n"
                     " 1. Ввести набор      2. Сгенерировать      3. Данные и структура\n"
                     " 4. Вставить          5. Найти              6. Удалить\n"
                     " 7. Обход            8. Прошить            9. Пройти по прошивке\n"
                     "10. Сохранить       11. Загрузить         12. Извлечь поддерево\n"
                     "13. Найти поддерево 14. Map               15. Where\n"
                     "16. Reduce           0. Назад\n";
        try {
            switch (read_range("Пункт: ", 0, 16)) {
                case 0: return;
                case 1: {
                    auto values = read_batch<T>();
                    std::cout << replace_from_values(tree, values) << '\n';
                    source = std::move(values);
                    source_name = "ввод вручную";
                    break;
                }
                case 2: {
                    const auto size = read_range("Размер (0…100000): ", 0, input_limit);
                    const auto seed = read_seed();
                    auto keys = generate_keys(size, seed);
                    std::vector<T> values;
                    if constexpr (std::is_same_v<T, int>) {
                        values = std::move(keys);
                    } else {
                        values.reserve(keys.size());
                        for (auto key : keys) values.push_back("key_" + std::to_string(key));
                    }
                    std::cout << replace_from_values(tree, values) << '\n';
                    source = std::move(values);
                    source_name = "генерация, seed=" + std::to_string(seed);
                    break;
                }
                case 3:
                    std::cout << "Исходный набор (" << source_name << "): ";
                    preview(source.size(), [&](auto show) {
                        for (std::size_t i = 0; i < std::min(source.size(), preview_size); ++i) show(source[i]);
                    });
                    show_structure(tree);
                    std::cout << "Текущие ключи (ЛКП): ";
                    show_walk(tree, Order::LKR);
                    break;
                case 4:
                    if (tree.size() == input_limit) {
                        throw std::length_error("достигнут лимит консоли в 100000 узлов");
                    }
                    std::cout << (tree.insert(read_value<T>("Ключ для вставки: "))
                                  ? "Вставлен.\n" : "Ключ уже есть.\n");
                    break;
                case 5:
                    std::cout << (tree.contains(read_value<T>("Искомый ключ: "))
                                  ? "Ключ найден.\n" : "Ключ отсутствует.\n");
                    break;
                case 6:
                    std::cout << (tree.erase(read_value<T>("Ключ для удаления: "))
                                  ? "Ключ удалён.\n" : "Ключ отсутствует.\n");
                    break;
                case 7: show_walk(tree, read_order()); break;
                case 8:
                    tree.thread(read_order());
                    std::cout << "Прошивка построена. Пункт 9 проходит по её связям.\n";
                    break;
                case 9:
                    preview(tree.size(), [&](auto show) { tree.for_each_threaded(show); });
                    break;
                case 10: {
                    const auto format = read_format();
                    std::cout << tree.serialize(format) << '\n';
                    break;
                }
                case 11: {
                    const auto format = read_format();
                    auto replacement = AvlTree<T>::deserialize(line("Снимок: "), format);
                    if (replacement.size() > input_limit) {
                        throw std::length_error("снимок превышает лимит консоли в 100000 узлов");
                    }
                    auto values = replacement.values(Order::KLR);
                    tree = std::move(replacement);
                    source = std::move(values);
                    source_name = "загруженный снимок, ключи по КЛП";
                    show_structure(tree);
                    break;
                }
                case 12: {
                    auto branch = tree.subtree(read_value<T>("Корень ветви: "));
                    show_structure(branch);
                    std::cout << "Снимок ветви для поиска ({К}(Л)[П]): "
                              << branch.serialize(TreeFormat::parse("{К}(Л)[П]")) << '\n';
                    break;
                }
                case 13: {
                    const auto format = read_format();
                    auto pattern = AvlTree<T>::deserialize(line("Снимок образца: "), format);
                    std::cout << (tree.contains_subtree(pattern) ? "Поддерево найдено.\n"
                                                               : "Поддерево отсутствует.\n");
                    break;
                }
                case 14: show_map(tree); break;
                case 15: show_where(tree); break;
                case 16: show_reduce(tree); break;
            }
        } catch (const std::exception& error) {
            std::cout << "Ошибка: " << error.what() << '\n';
        }
    }
}

void quick_benchmark() {
    BenchmarkOptions options;
    options.quick = true;
    options.limit = 100'000;
    options.seed = read_seed();
    options.repeats = read_range("Повторы (1…10): ", 1, 10);
    auto path = line("Имя CSV (Enter для benchmark_quick.csv): ");
    if (path.empty()) path = "benchmark_quick.csv";
    run_benchmarks(path, options, std::cout);
    std::cout << "Замеры записаны в " << path << '\n';
}

}  // namespace

int main() {
    try {
        for (;;) {
            std::cout << "\nЛР №1. Бинарное дерево поиска с AVL-балансировкой\n"
                         "1. Целые числа   2. Строки   3. Быстрые замеры   0. Выход\n";
            try {
                switch (read_range("Пункт: ", 0, 3)) {
                    case 0: return 0;
                    case 1: session<int>(); break;
                    case 2: session<std::string>(); break;
                    case 3: quick_benchmark(); break;
                }
            } catch (const std::exception& error) {
                std::cout << "Ошибка: " << error.what() << '\n';
            }
        }
    } catch (const EndOfInput&) {
        std::cout << "\nВвод завершён.\n";
    }
}
