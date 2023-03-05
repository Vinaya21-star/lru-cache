#include "lru_cache.hpp"

#include <gtest/gtest.h>

#include <functional>
#include <optional>
#include <stdexcept>
#include <string>
#include <type_traits>

namespace {

// A key whose copy constructor can be told to fail, standing in for running
// out of memory at that point.
struct FragileKey {
  explicit FragileKey(int number) : id(number) {}
  FragileKey(const FragileKey& other) : id(other.id) {
    if (copies_until_failure > 0 && --copies_until_failure == 0) {
      throw std::runtime_error("copy failed");
    }
  }
  FragileKey& operator=(const FragileKey&) = default;
  bool operator==(const FragileKey&) const = default;

  int id;
  static inline int copies_until_failure = 0;  // 0 = never fail
};

}  // namespace

template <>
struct std::hash<FragileKey> {
  std::size_t operator()(const FragileKey& key) const noexcept {
    return std::hash<int>{}(key.id);
  }
};

TEST(LruCache, RejectsZeroCapacity) {
  EXPECT_THROW((LruCache<int, int>(0)), std::invalid_argument);
}

TEST(LruCache, StartsEmpty) {
  LruCache<std::string, int> cache(2);
  EXPECT_EQ(cache.size(), 0u);
  EXPECT_EQ(cache.get("a"), std::nullopt);
}

TEST(LruCache, ReturnsWhatWasPut) {
  LruCache<std::string, int> cache(2);
  cache.put("a", 1);
  cache.put("b", 2);
  EXPECT_EQ(cache.get("a"), 1);
  EXPECT_EQ(cache.get("b"), 2);
  EXPECT_EQ(cache.size(), 2u);
}

TEST(LruCache, PutReplacesTheValueOfAnExistingKey) {
  LruCache<std::string, int> cache(2);
  cache.put("a", 1);
  cache.put("a", 10);
  EXPECT_EQ(cache.get("a"), 10);
  EXPECT_EQ(cache.size(), 1u);
}

TEST(LruCache, GetReturnsACopy) {
  LruCache<std::string, std::string> cache(2);
  cache.put("a", "original");
  std::optional<std::string> value = cache.get("a");
  *value = "changed by the caller";
  EXPECT_EQ(cache.get("a"), "original");
}

TEST(LruCache, CannotBeCopiedOrMoved) {
  using Cache = LruCache<std::string, int>;
  EXPECT_FALSE(std::is_copy_constructible_v<Cache>);
  EXPECT_FALSE(std::is_copy_assignable_v<Cache>);
  EXPECT_FALSE(std::is_move_constructible_v<Cache>);
  EXPECT_FALSE(std::is_move_assignable_v<Cache>);
}

// The order itself can't be seen until items are evicted. This checks that the
// map still finds every item after the list has been reordered.
TEST(LruCache, FindsEveryItemAfterReordering) {
  LruCache<std::string, int> cache(3);
  cache.put("a", 1);
  cache.put("b", 2);
  cache.put("c", 3);
  EXPECT_EQ(cache.get("a"), 1);   // from the back
  EXPECT_EQ(cache.get("a"), 1);   // already at the front
  EXPECT_EQ(cache.get("c"), 3);   // from the middle
  cache.put("b", 20);             // an update moves the item too
  EXPECT_EQ(cache.get("a"), 1);
  EXPECT_EQ(cache.get("b"), 20);
  EXPECT_EQ(cache.get("c"), 3);
  EXPECT_EQ(cache.size(), 3u);
}

TEST(LruCache, EvictsTheLeastRecentlyUsedItem) {
  LruCache<std::string, int> cache(2);
  cache.put("a", 1);
  cache.put("b", 2);
  EXPECT_EQ(cache.get("a"), 1);  // now b is the oldest
  cache.put("c", 3);
  EXPECT_EQ(cache.get("b"), std::nullopt);
  EXPECT_EQ(cache.get("a"), 1);
  EXPECT_EQ(cache.get("c"), 3);
  EXPECT_EQ(cache.size(), 2u);
}

TEST(LruCache, UpdatingAKeyCountsAsUsingIt) {
  LruCache<std::string, int> cache(2);
  cache.put("a", 1);
  cache.put("b", 2);
  cache.put("a", 10);  // now b is the oldest
  cache.put("c", 3);
  EXPECT_EQ(cache.get("b"), std::nullopt);
  EXPECT_EQ(cache.get("a"), 10);
}

TEST(LruCache, UpdatingAKeyInAFullCacheRemovesNothing) {
  LruCache<std::string, int> cache(2);
  cache.put("a", 1);
  cache.put("b", 2);
  cache.put("a", 10);
  EXPECT_EQ(cache.size(), 2u);
  EXPECT_EQ(cache.get("a"), 10);
  EXPECT_EQ(cache.get("b"), 2);
}

TEST(LruCache, GettingAMissingKeyDoesNotChangeTheOrder) {
  LruCache<std::string, int> cache(2);
  cache.put("a", 1);
  cache.put("b", 2);
  EXPECT_EQ(cache.get("missing"), std::nullopt);
  EXPECT_EQ(cache.size(), 2u);
  cache.put("c", 3);  // a is still the oldest
  EXPECT_EQ(cache.get("a"), std::nullopt);
  EXPECT_EQ(cache.get("b"), 2);
}

TEST(LruCache, WorksWithACapacityOfOne) {
  LruCache<std::string, int> cache(1);
  cache.put("a", 1);
  cache.put("a", 10);
  EXPECT_EQ(cache.get("a"), 10);
  cache.put("b", 2);
  EXPECT_EQ(cache.get("a"), std::nullopt);
  EXPECT_EQ(cache.get("b"), 2);
  EXPECT_EQ(cache.size(), 1u);
}

TEST(LruCache, AnEvictedKeyCanBeAddedAgain) {
  LruCache<std::string, int> cache(1);
  cache.put("a", 1);
  cache.put("b", 2);
  cache.put("a", 3);
  EXPECT_EQ(cache.get("a"), 3);
  EXPECT_EQ(cache.get("b"), std::nullopt);
  EXPECT_EQ(cache.size(), 1u);
}

// put copies the key twice: once for the list, then once for the map.
TEST(LruCache, AFailedPutChangesNothing) {
  for (int failing_copy : {1, 2}) {
    SCOPED_TRACE(failing_copy);
    LruCache<FragileKey, int> cache(2);
    cache.put(FragileKey(1), 10);
    cache.put(FragileKey(2), 20);

    FragileKey::copies_until_failure = failing_copy;
    EXPECT_THROW(cache.put(FragileKey(3), 30), std::runtime_error);

    EXPECT_EQ(cache.size(), 2u);
    EXPECT_EQ(cache.get(FragileKey(3)), std::nullopt);
    EXPECT_EQ(cache.get(FragileKey(2)), 20);
    EXPECT_EQ(cache.get(FragileKey(1)), 10);

    // Evicting everything would expose a list item that the map doesn't know.
    cache.put(FragileKey(3), 30);
    cache.put(FragileKey(4), 40);
    EXPECT_EQ(cache.size(), 2u);
    EXPECT_EQ(cache.get(FragileKey(3)), 30);
    EXPECT_EQ(cache.get(FragileKey(4)), 40);
  }
}

TEST(LruCache, EraseRemovesOnlyThatKey) {
  LruCache<std::string, int> cache(3);
  cache.put("a", 1);
  cache.put("b", 2);
  cache.put("c", 3);
  EXPECT_TRUE(cache.erase("b"));
  EXPECT_EQ(cache.size(), 2u);
  EXPECT_EQ(cache.get("a"), 1);
  EXPECT_EQ(cache.get("b"), std::nullopt);
  EXPECT_EQ(cache.get("c"), 3);
}

TEST(LruCache, ErasingAMissingKeyReturnsFalse) {
  LruCache<std::string, int> cache(2);
  cache.put("a", 1);
  EXPECT_FALSE(cache.erase("b"));
  EXPECT_TRUE(cache.erase("a"));
  EXPECT_FALSE(cache.erase("a"));
  EXPECT_EQ(cache.size(), 0u);
}

TEST(LruCache, EraseMakesRoomSoTheNextPutEvictsNothing) {
  LruCache<std::string, int> cache(2);
  cache.put("a", 1);
  cache.put("b", 2);
  cache.erase("b");
  cache.put("b", 20);  // also adds back a key that was erased
  EXPECT_EQ(cache.size(), 2u);
  EXPECT_EQ(cache.get("a"), 1);
  EXPECT_EQ(cache.get("b"), 20);
}

TEST(LruCache, CountsHitsAndMisses) {
  LruCache<std::string, int> cache(1);
  EXPECT_EQ(cache.hits(), 0u);
  EXPECT_EQ(cache.misses(), 0u);
  cache.get("a");  // miss: never added
  cache.put("a", 1);
  cache.get("a");  // hit
  cache.get("a");  // hit
  cache.put("b", 2);
  cache.get("a");  // miss: evicted
  EXPECT_EQ(cache.hits(), 2u);
  EXPECT_EQ(cache.misses(), 2u);
}

TEST(LruCache, OnlyGetIsCounted) {
  LruCache<std::string, int> cache(2);
  cache.put("a", 1);
  cache.put("a", 2);
  cache.erase("a");
  cache.erase("a");
  EXPECT_EQ(cache.hits(), 0u);
  EXPECT_EQ(cache.misses(), 0u);
}
