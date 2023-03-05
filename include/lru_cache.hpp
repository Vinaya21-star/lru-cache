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

  // The default copy would copy the map's iterators, which would still point
  // into the original's list. A correct copy has to rebuild the map, and
  // nothing here needs one. Moving is deleted too: the iterators would survive
  // it, but the standard leaves the contents of the moved-from list and map
  // unspecified, so the old cache could no longer be trusted.
  LruCache(const LruCache&) = delete;
  LruCache& operator=(const LruCache&) = delete;
  LruCache(LruCache&&) = delete;
  LruCache& operator=(LruCache&&) = delete;

  // Returns the value and marks the item as recently used. It is a copy,
  // because a reference could outlive the item it points to.
  std::optional<V> get(const K& key) {
    const auto found = index_.find(key);
    if (found == index_.end()) {
      ++misses_;
      return std::nullopt;
    }
    ++hits_;
    move_to_front(found->second);
    return found->second->second;
  }

  // Adds the item, or replaces the value if the key is already there. Either
  // way it becomes the most recently used item. Adding to a full cache removes
  // the least recently used item.
  //
  // If adding an item throws, for example because memory runs out, the cache is
  // unchanged. The hash and == of K must not throw.
  void put(const K& key, V value) {
    const auto found = index_.find(key);
    if (found != index_.end()) {
      found->second->second = std::move(value);
      move_to_front(found->second);
      return;
    }

    // Everything that can fail happens before items_ changes. If the map can't
    // take the new entry, `added` is thrown away and the list never saw it.
    Items added;
    added.emplace_front(key, std::move(value));
    index_.emplace(key, added.begin());

    // Splicing only relinks the node, so it can't fail, and the iterator in the
    // map now points into items_.
    items_.splice(items_.begin(), added);

    // Evicting last means a failed put doesn't cost an old item. The price is
    // holding one item over capacity for a moment.
    if (items_.size() > capacity_) remove_oldest();
  }

  // Returns whether the key was there.
  bool erase(const K& key) {
    const auto found = index_.find(key);
    if (found == index_.end()) return false;
    items_.erase(found->second);
    index_.erase(found);
    return true;
  }

  std::size_t size() const { return index_.size(); }

  // How many calls to get found their key, and how many didn't.
  std::size_t hits() const { return hits_; }
  std::size_t misses() const { return misses_; }

 private:
  using Items = std::list<std::pair<K, V>>;

  // Relinks the item's list node without copying it. Iterators to it stay
  // valid, so the map needs no change.
  void move_to_front(typename Items::iterator item) {
    items_.splice(items_.begin(), items_, item);
  }

  void remove_oldest() {
    // The map goes first, because the key it needs is stored in the list.
    index_.erase(items_.back().first);
    items_.pop_back();
  }

  std::size_t capacity_;
  Items items_;  // front = most recent
  std::unordered_map<K, typename Items::iterator> index_;
  std::size_t hits_ = 0;
  std::size_t misses_ = 0;
};
