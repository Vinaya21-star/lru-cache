# LRU cache

A fixed-size C++20 cache that removes the least recently used item when it is
full. Work in progress.

## Build and test

```bash
cmake -B build -DASAN=ON && cmake --build build && ctest --test-dir build --output-on-failure
```
