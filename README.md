# LRU Cache

A small C++ exercise in combining a linked list and a hash map. The cache keeps a fixed number of items and removes the one used least recently.

## Run it

Use a C++20 compiler and CMake 3.20 or newer. The first build fetches GoogleTest.

```bash
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

## How it works

Start with [lru_cache.hpp](include/lru_cache.hpp). The list keeps the most recently used item at the front. The hash map points to each item’s place in the list, so a lookup does not need to scan it.

```cpp
LruCache<int, int> cache(2);
cache.put(1, 10);
cache.put(2, 20);
cache.get(1);
cache.put(3, 30);  // Key 2 was used least recently.
```

## Try changing it

Add a test that updates an existing key in a full cache. Check which key is evicted the next time you insert.

## Scope

Single-threaded and in memory. The cache supports lookup, update, erase, and hit and miss counts.
