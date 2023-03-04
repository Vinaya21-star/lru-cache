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
