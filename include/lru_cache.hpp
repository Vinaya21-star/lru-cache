#pragma once

#include <cstddef>
#include <list>
#include <optional>
#include <stdexcept>
#include <unordered_map>
#include <utility>

// A cache that holds at most `capacity` items.
//
// Two structures work together. The list holds the keys and values in order of
// use. The hash map finds a key's place in that list, so nothing is ever
// scanned.
//
// Not thread-safe.
template <typename K, typename V>
class LruCache {
 public:
  explicit LruCache(std::size_t capacity) : capacity_(capacity) {
    if (capacity == 0) {
      throw std::invalid_argument("capacity must be at least 1");
    }
  }

  // Returns a copy, because a reference could outlive the item it points to.
  std::optional<V> get(const K& key) {
    const auto found = index_.find(key);
    if (found == index_.end()) return std::nullopt;
    return found->second->second;
  }

  // Adds the item, or replaces the value if the key is already there.
  void put(const K& key, V value) {
    const auto found = index_.find(key);
    if (found != index_.end()) {
      found->second->second = std::move(value);
      return;
    }
    items_.emplace_front(key, std::move(value));
    index_.emplace(key, items_.begin());
  }

  std::size_t size() const { return index_.size(); }

 private:
  using Items = std::list<std::pair<K, V>>;

  std::size_t capacity_;
  Items items_;  // front = most recent
  std::unordered_map<K, typename Items::iterator> index_;
};
