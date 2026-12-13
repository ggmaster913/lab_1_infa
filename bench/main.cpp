#include "Benchmark.h"

#include <charconv>
#include <iostream>
#include <stdexcept>
#include <string_view>

template<class T>
T number(std::string_view text) {
    T value{};
    const auto end = text.data() + text.size();
    const auto parsed = std::from_chars(text.data(), end, value);
    if (parsed.ec != std::errc{} || parsed.ptr != end) {
        throw std::invalid_argument("ожидалось неотрицательное целое число в допустимом диапазоне");
    }
    return value;
}

int main(int argc, char** argv) {
    if (argc < 2 || argc > 5) {
        std::cerr << "Запуск: avl_bench <CSV> [лимит [seed [повторы]]]\n";
        return 2;
    }
    try {
        BenchmarkOptions options;
        if (argc >= 3) options.limit = number<std::size_t>(argv[2]);
        if (argc >= 4) options.seed = number<std::uint32_t>(argv[3]);
        if (argc >= 5) options.repeats = number<unsigned>(argv[4]);
        run_benchmarks(argv[1], options, std::cerr);
        std::cout << "Замеры записаны в " << argv[1] << '\n';
    } catch (const std::exception& error) {
        std::cerr << "Ошибка: " << error.what() << '\n';
        return 1;
    }
}
