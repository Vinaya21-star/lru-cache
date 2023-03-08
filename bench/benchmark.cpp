// Measures how the thread-safe cache behaves as threads are added.
//
// The total amount of work is fixed: the same operations are shared out between
// 1, 2, 4 or 8 threads. If threads helped, the same work would finish sooner.
//
// Three set-ups:
//   no lock  - a plain LruCache on one thread, to show what the lock costs
//   shared   - all threads use one ThreadSafeLruCache
//   private  - each thread has its own ThreadSafeLruCache, so nobody waits.
//              The control: it shows whether the machine and the workload can
//              scale once the shared lock is out of the way.

#include <sys/resource.h>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdio>
#include <latch>
#include <memory>
#include <random>
#include <string>
#include <thread>
#include <vector>

#include "lru_cache.hpp"
#include "thread_safe_lru_cache.hpp"

namespace {

constexpr std::size_t kOperations = 8'000'000;
constexpr std::size_t kCapacity = 10'000;
constexpr int kKeys = 20'000;
constexpr int kGetPercent = 80;
constexpr int kRepeats = 7;

struct Operation {
  int key;
  bool is_get;
};

struct Result {
  double wall_seconds = 0;
  double cpu_seconds = 0;       // summed over all threads
  double kernel_seconds = 0;    // the part of cpu_seconds spent in the kernel
  double context_switches = 0;  // times a thread gave up its core to wait
  double hit_rate = 0;
};

// Gives each cache its own cache lines. Two caches side by side in memory could
// share one, and then even private caches would slow each other down.
template <typename Cache>
struct alignas(64) Separate {
  Cache cache{kCapacity};
};

// Generated up front so that the random number generator isn't measured.
std::vector<Operation> make_operations() {
  std::mt19937 random(42);
  std::uniform_int_distribution<int> any_key(0, kKeys - 1);
  std::uniform_int_distribution<int> percent(0, 99);
  std::vector<Operation> operations(kOperations);
  for (Operation& operation : operations) {
    operation = {any_key(random), percent(random) < kGetPercent};
  }
  return operations;
}

double seconds(const timeval& time) {
  return static_cast<double>(time.tv_sec) +
         static_cast<double>(time.tv_usec) / 1e6;
}

// Runs all operations once. Thread t uses cache t % cache_count, so
// cache_count is 1 for a shared cache and thread_count for private ones.
template <typename Cache>
Result run(const std::vector<Operation>& operations, std::size_t thread_count,
           std::size_t cache_count) {
  // An array, because a cache can't be moved and a vector would need that.
  const auto caches = std::make_unique<Separate<Cache>[]>(cache_count);

  std::latch ready(static_cast<std::ptrdiff_t>(thread_count));
  std::latch go(1);
  std::vector<std::thread> threads;
  for (std::size_t t = 0; t < thread_count; ++t) {
    threads.emplace_back([&, t] {
      Cache& cache = caches[t % cache_count].cache;
      // Start from a full cache, so that filling it isn't measured.
      if (t < cache_count) {
        for (std::size_t key = 0; key < kCapacity; ++key) {
          cache.put(static_cast<int>(key), 0);
        }
      }
      const std::size_t begin = operations.size() * t / thread_count;
      const std::size_t end = operations.size() * (t + 1) / thread_count;
      ready.count_down();
      go.wait();

      for (std::size_t i = begin; i < end; ++i) {
        const Operation& operation = operations[i];
        if (operation.is_get) {
          cache.get(operation.key);
        } else {
          cache.put(operation.key, operation.key);
        }
      }
    });
  }

  ready.wait();
  rusage usage_before{};
  getrusage(RUSAGE_SELF, &usage_before);
  const auto start = std::chrono::steady_clock::now();
  go.count_down();
  for (std::thread& thread : threads) thread.join();
  const auto stop = std::chrono::steady_clock::now();
  rusage usage_after{};
  getrusage(RUSAGE_SELF, &usage_after);

  Result result;
  result.wall_seconds = std::chrono::duration<double>(stop - start).count();
  result.kernel_seconds =
      seconds(usage_after.ru_stime) - seconds(usage_before.ru_stime);
  result.cpu_seconds = seconds(usage_after.ru_utime) -
                       seconds(usage_before.ru_utime) + result.kernel_seconds;
  result.context_switches =
      static_cast<double>(usage_after.ru_nvcsw - usage_before.ru_nvcsw);
  std::size_t hits = 0;
  std::size_t misses = 0;
  for (std::size_t c = 0; c < cache_count; ++c) {
    hits += caches[c].cache.hits();
    misses += caches[c].cache.misses();
  }
  result.hit_rate =
      static_cast<double>(hits) / static_cast<double>(hits + misses);
  return result;
}

struct Setup {
  std::string name;
  std::size_t threads;
  std::size_t caches;
  bool locked;
  std::vector<Result> results = {};
};

double throughput(const Result& result) {  // million operations per second
  return static_cast<double>(kOperations) / result.wall_seconds / 1e6;
}

}  // namespace

int main() {
#ifndef __OPTIMIZE__
  std::puts("WARNING: built without optimisation, the numbers mean nothing");
#endif
  std::vector<Setup> setups = {{"no lock", 1, 1, false}};
  for (std::size_t n : {1, 2, 4, 8}) setups.push_back({"shared", n, 1, true});
  for (std::size_t n : {1, 2, 4, 8}) setups.push_back({"private", n, n, true});

  const std::vector<Operation> operations = make_operations();

  // Each repeat goes through every set-up, so that a slow moment on the
  // machine is spread over all of them.
  for (int repeat = 0; repeat < kRepeats; ++repeat) {
    for (Setup& setup : setups) {
      setup.results.push_back(
          setup.locked ? run<ThreadSafeLruCache<int, int>>(
                             operations, setup.threads, setup.caches)
                       : run<LruCache<int, int>>(operations, setup.threads,
                                                 setup.caches));
    }
  }

  std::printf("%zu operations in total, %d%% get, capacity %zu, %d keys\n",
              kOperations, kGetPercent, kCapacity, kKeys);
  std::printf("median of %d runs, with the slowest and fastest in brackets\n\n",
              kRepeats);
  std::printf("%-8s %7s  %-22s %7s %7s %9s %11s %6s\n", "cache", "threads",
              "million ops/s", "wall s", "CPU s", "kernel s", "switches/op",
              "hits");
  for (Setup& setup : setups) {
    std::sort(setup.results.begin(), setup.results.end(),
              [](const Result& a, const Result& b) {
                return a.wall_seconds < b.wall_seconds;
              });
    const Result& median = setup.results[setup.results.size() / 2];
    std::printf("%-8s %7zu  %6.2f (%6.2f-%6.2f) %7.2f %7.2f %9.2f %11.4f %5.1f%%\n",
                setup.name.c_str(), setup.threads, throughput(median),
                throughput(setup.results.back()),
                throughput(setup.results.front()), median.wall_seconds,
                median.cpu_seconds, median.kernel_seconds,
                median.context_switches / static_cast<double>(kOperations),
                100 * median.hit_rate);
  }
}
