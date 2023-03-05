#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <optional>
#include <random>
#include <utility>
#include <vector>

#include "lru_cache.hpp"

namespace {

// Does the same job as LruCache by scanning a vector. Slow, but simple enough
// to be believed by reading it.
class SlowLruCache {
 public:
  explicit SlowLruCache(std::size_t capacity) : capacity_(capacity) {}

  std::optional<int> get(int key) {
    const auto found = find(key);
    if (found == items_.end()) {
      ++misses;
      return std::nullopt;
    }
    ++hits;
    const int value = found->second;
    items_.erase(found);
    items_.emplace_back(key, value);
    return value;
  }

  void put(int key, int value) {
    if (!erase(key) && items_.size() == capacity_) items_.erase(items_.begin());
    items_.emplace_back(key, value);
  }

  bool erase(int key) {
    const auto found = find(key);
    if (found == items_.end()) return false;
    items_.erase(found);
    return true;
  }

  std::size_t size() const { return items_.size(); }

  std::size_t hits = 0;
  std::size_t misses = 0;

 private:
  std::vector<std::pair<int, int>>::iterator find(int key) {
    return std::find_if(items_.begin(), items_.end(),
                        [key](const auto& item) { return item.first == key; });
  }

  std::size_t capacity_;
  std::vector<std::pair<int, int>> items_;  // back = most recent
};

class RandomOperations : public testing::TestWithParam<std::size_t> {};

}  // namespace

TEST_P(RandomOperations, MatchTheSlowVersion) {
  const std::size_t capacity = GetParam();
  LruCache<int, int> cache(capacity);
  SlowLruCache expected(capacity);

  // A fixed seed makes a failure repeatable. Twice as many keys as places
  // gives a mix of hits, misses, updates and evictions.
  std::mt19937 random(42);
  std::uniform_int_distribution<int> any_key(0, static_cast<int>(2 * capacity));
  std::uniform_int_distribution<int> percent(0, 99);

  for (int i = 0; i < 100'000; ++i) {
    SCOPED_TRACE(i);
    const int key = any_key(random);
    const int choice = percent(random);
    if (choice < 50) {
      ASSERT_EQ(cache.get(key), expected.get(key));
    } else if (choice < 90) {
      cache.put(key, i);
      expected.put(key, i);
    } else {
      ASSERT_EQ(cache.erase(key), expected.erase(key));
    }
    ASSERT_EQ(cache.size(), expected.size());
  }
  EXPECT_EQ(cache.hits(), expected.hits);
  EXPECT_EQ(cache.misses(), expected.misses);
}

INSTANTIATE_TEST_SUITE_P(Capacities, RandomOperations,
                         testing::Values(1, 2, 10, 100));
