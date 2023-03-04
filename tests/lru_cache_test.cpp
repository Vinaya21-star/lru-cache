#include "lru_cache.hpp"

#include <gtest/gtest.h>

#include <optional>
#include <stdexcept>
#include <string>
#include <type_traits>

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
