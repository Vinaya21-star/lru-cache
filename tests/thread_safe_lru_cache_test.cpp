#include "thread_safe_lru_cache.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <cstddef>
#include <latch>
#include <optional>
#include <random>
#include <stdexcept>
#include <string>
#include <thread>
#include <type_traits>
#include <vector>

TEST(ThreadSafeLruCache, BehavesLikeLruCache) {
  ThreadSafeLruCache<std::string, int> cache(2);
  cache.put("a", 1);
  cache.put("b", 2);
  EXPECT_EQ(cache.get("a"), 1);
  cache.put("c", 3);
  EXPECT_EQ(cache.get("b"), std::nullopt);
  EXPECT_TRUE(cache.erase("c"));
  EXPECT_FALSE(cache.erase("c"));
  EXPECT_EQ(cache.size(), 1u);
  EXPECT_EQ(cache.hits(), 1u);
  EXPECT_EQ(cache.misses(), 1u);
}

TEST(ThreadSafeLruCache, RejectsZeroCapacity) {
  EXPECT_THROW((ThreadSafeLruCache<int, int>(0)), std::invalid_argument);
}

TEST(ThreadSafeLruCache, CannotBeCopiedOrMoved) {
  using Cache = ThreadSafeLruCache<std::string, int>;
  EXPECT_FALSE(std::is_copy_constructible_v<Cache>);
  EXPECT_FALSE(std::is_copy_assignable_v<Cache>);
  EXPECT_FALSE(std::is_move_constructible_v<Cache>);
  EXPECT_FALSE(std::is_move_assignable_v<Cache>);
}

TEST(ThreadSafeLruCache, EightThreadsOfMixedOperations) {
  constexpr int kThreads = 8;
  constexpr int kOperationsPerThread = 20'000;
  constexpr int kKeys = 200;
  constexpr std::size_t kCapacity = 100;

  ThreadSafeLruCache<int, int> cache(kCapacity);
  std::atomic<std::size_t> gets = 0;
  std::latch start(kThreads);

  std::vector<std::thread> threads;
  for (int t = 0; t < kThreads; ++t) {
    threads.emplace_back([&, t] {
      std::mt19937 random(static_cast<unsigned>(t));
      std::uniform_int_distribution<int> any_key(0, kKeys - 1);
      std::uniform_int_distribution<int> percent(0, 99);
      start.arrive_and_wait();  // so that the threads really overlap

      for (int i = 0; i < kOperationsPerThread; ++i) {
        const int key = any_key(random);
        const int choice = percent(random);
        if (choice < 50) {
          ++gets;
          // Every put stores key * 10, so any other value means corruption.
          const std::optional<int> value = cache.get(key);
          if (value) {
            EXPECT_EQ(*value, key * 10);
          }
        } else if (choice < 90) {
          cache.put(key, key * 10);
        } else {
          cache.erase(key);
        }
        EXPECT_LE(cache.size(), kCapacity);
        // `gets` has to be read last. The other threads keep running, so read
        // any earlier it could already be behind the counters.
        const std::size_t counted = cache.hits() + cache.misses();
        EXPECT_LE(counted, gets.load());
      }
    });
  }
  for (std::thread& thread : threads) thread.join();

  EXPECT_LE(cache.size(), kCapacity);
  // A lost update to a counter would show up here.
  EXPECT_EQ(cache.hits() + cache.misses(), gets.load());
}
