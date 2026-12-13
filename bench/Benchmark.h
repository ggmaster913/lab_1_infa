#pragma once

#include <cstddef>
#include <cstdint>
#include <iosfwd>
#include <string>

inline constexpr std::size_t max_benchmark_size = 10'000'000;

struct BenchmarkOptions {
    std::size_t limit = max_benchmark_size;
    std::uint32_t seed = 42;
    unsigned repeats = 3;
    bool quick = false;
};

void run_benchmarks(const std::string& path, const BenchmarkOptions& options, std::ostream& progress);
