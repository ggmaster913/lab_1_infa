#include "Benchmark.h"

#include "AvlTree.h"
#include "Generate.h"

#include <chrono>
#include <fstream>
#include <iomanip>
#include <locale>

namespace {

constexpr const char* operations[] = {
    "insert", "find_mix", "walk", "thread_build", "thread_walk", "reduce",
    "map", "where", "serialize", "deserialize", "subtree_copy", "subtree_match", "erase"
};

template<class Action>
auto timed(Action action) {
    using Clock = std::chrono::steady_clock;
    const auto start = Clock::now();
    auto result = action();
    const auto stop = Clock::now();
    const auto elapsed = std::chrono::duration<double, std::milli>(stop - start).count();
    return std::make_pair(std::move(result), elapsed);
}

void measure(std::ostream& csv, std::size_t size, std::uint32_t seed, unsigned repeat,
             const TreeFormat& format) {
    AvlTree<int> tree;
    const auto keys = generate_keys(size, seed);
    const auto erase_keys = generate_keys(size, seed ^ 0x9E3779B9u);
    std::vector<int> queries = keys;
    for (std::size_t i = 1; i < size; i += 2) {
        queries[i] += static_cast<int>(size);  // Чередуем попадания с промахами.
    }

    auto write = [&](const char* operation, double ms, std::size_t work, std::uint64_t check) {
        csv << operation << ',' << size << ',' << seed << ',' << repeat << ',' << work
            << ',' << ms << ',' << check << ",ok,\n";
    };

    auto [inserted, insert_ms] = timed([&] {
        for (auto key : keys) {
            tree.insert(key);
        }
        return tree.size();
    });
    write("insert", insert_ms, size, inserted);

    auto [found, find_ms] = timed([&] {
        std::size_t hits = 0;
        for (auto key : queries) {
            hits += tree.contains(key);
        }
        return hits;
    });
    write("find_mix", find_ms, size, found);

    auto [ordered, walk_ms] = timed([&] { return tree.values(Order::KLR); });
    write("walk", walk_ms, size, ordered.size());

    auto [threaded, build_ms] = timed([&] {
        tree.thread(Order::LKR);
        return tree.has_thread();
    });
    write("thread_build", build_ms, size, threaded);

    auto [thread_sum, chain_ms] = timed([&] {
        std::uint64_t sum = 0;
        tree.for_each_threaded([&](int value) { sum += value; });
        return sum;
    });
    write("thread_walk", chain_ms, size, thread_sum);

    auto [sum, reduce_ms] = timed([&] {
        return tree.reduce(std::uint64_t{}, [](std::uint64_t acc, int key) { return acc + key; });
    });
    write("reduce", reduce_ms, size, sum);

    {
        auto [mapped, ms] = timed([&] { return tree.map([](int key) { return -key; }); });
        write("map", ms, size, mapped.size());

        auto [filtered, filter_ms] = timed([&] {
            return tree.where([](int key) { return key % 2 == 0; });
        });
        write("where", filter_ms, size, filtered.size());
    }

    {
        auto saved = timed([&] { return tree.serialize(format); });
        write("serialize", saved.second, size, saved.first.size());

        auto [loaded, read_ms] = timed([&] { return AvlTree<int>::deserialize(saved.first, format); });
        write("deserialize", read_ms, size, loaded.size());
    }

    int subtree_root = ordered.front();
    tree.visit_structure(2, [&](int value, int, Part part) {
        if (part == Part::Left) {
            subtree_root = value;
        }
    });
    auto copy = timed([&] { return tree.subtree(subtree_root); });
    write("subtree_copy", copy.second, copy.first.size(), copy.first.size());

    auto [matches, match_ms] = timed([&] { return tree.contains_subtree(copy.first); });
    write("subtree_match", match_ms, copy.first.size(), matches);

    // Удаления измеряются без одноразового сброса прошивки.
    auto unthreaded = tree.subtree(ordered.front());
    auto [remaining, erase_ms] = timed([&] {
        for (auto key : erase_keys) {
            unthreaded.erase(key);
        }
        return unthreaded.size();
    });
    write("erase", erase_ms, size, size - remaining);

    const auto expected_sum = std::uint64_t{size} * (size - 1) / 2;
    if (inserted != size || found != (size + 1) / 2 || !threaded
        || sum != expected_sum || thread_sum != expected_sum || !matches || remaining != 0) {
        throw std::runtime_error("контрольный результат замера не совпал");
    }
}

}  // namespace

void run_benchmarks(const std::string& path, const BenchmarkOptions& options, std::ostream& progress) {
    if (options.limit == 0 || options.limit > max_benchmark_size) {
        throw std::invalid_argument("лимит замеров должен быть от 1 до "
                                    + std::to_string(max_benchmark_size));
    }
    if (options.repeats == 0 || options.repeats > 10) {
        throw std::invalid_argument("число повторов должно быть от 1 до 10");
    }
    std::ofstream csv(path);
    csv.exceptions(std::ios::failbit | std::ios::badbit);
    csv.imbue(std::locale::classic());
    csv << "operation,size,seed,repeat,work_items,elapsed_ms,check,status,reason\n";
    csv << std::fixed << std::setprecision(6);

    const auto format = TreeFormat::parse("{К}(Л)[П]");
    const std::vector<std::size_t> sizes = options.quick
        ? std::vector<std::size_t>{1'000, 10'000, 100'000}
        : std::vector<std::size_t>{10'000, 30'000, 100'000, 300'000, 1'000'000,
                                  3'000'000, 10'000'000, 100'000'000};
    for (auto size : sizes) {
        if (size > options.limit) {
            progress << "n=" << size << " пропущен (лимит " << options.limit << ")\n";
            for (const auto* operation : operations) {
                csv << operation << ',' << size << ',' << options.seed
                    << ",,,,,skipped,above_limit_" << options.limit << '\n';
            }
            continue;
        }
        for (unsigned repeat = 1; repeat <= options.repeats; ++repeat) {
            progress << "n=" << size << ", повтор " << repeat << '/' << options.repeats
                     << '\n' << std::flush;
            measure(csv, size, options.seed, repeat, format);
            csv.flush();
        }
    }
    csv.close();
}
