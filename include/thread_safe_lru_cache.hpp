#pragma once

#include <cstddef>
#include <mutex>
#include <optional>
#include <utility>

#include "lru_cache.hpp"

// An LruCache that many threads can use at once. One mutex guards everything.
//
// A reader lock (std::shared_mutex) would be wrong for get, because get moves
// the item to the front of the list and counts a hit. It is a write.
//
// size, hits and misses only read, but they lock too: reading a number while
// another thread changes it is a data race.
template <typename K, typename V>
class ThreadSafeLruCache {
 public:
  explicit ThreadSafeLruCache(std::size_t capacity) : cache_(capacity) {}

  std::optional<V> get(const K& key) {
    const std::lock_guard lock(mutex_);
    return cache_.get(key);
  }

  void put(const K& key, V value) {
    const std::lock_guard lock(mutex_);
    cache_.put(key, std::move(value));
  }

  bool erase(const K& key) {
    const std::lock_guard lock(mutex_);
    return cache_.erase(key);
  }

  std::size_t size() const {
    const std::lock_guard lock(mutex_);
    return cache_.size();
  }

  std::size_t hits() const {
    const std::lock_guard lock(mutex_);
    return cache_.hits();
  }

  std::size_t misses() const {
    const std::lock_guard lock(mutex_);
    return cache_.misses();
  }

 private:
  mutable std::mutex mutex_;  // mutable so that const methods can lock it
  LruCache<K, V> cache_;
};
