# LRU cache

A fixed-size C++20 cache that removes the least recently used item when it is
full, with O(1) average `get`, `put` and `erase`. It comes as a single-threaded
`LruCache` and a `ThreadSafeLruCache` that wraps it with a mutex.

```cpp
LruCache<std::string, int> cache(2);
cache.put("a", 1);
cache.put("b", 2);
cache.get("a");     // 1, and now "b" is the oldest
cache.put("c", 3);  // removes "b"
cache.get("b");     // std::nullopt, counted as a miss
```

## Build, test and benchmark

Needs CMake 3.20, a C++20 compiler and, for the first configure, internet access
to fetch GoogleTest.

```bash
# Tests with AddressSanitizer and UBSan
cmake -B build -DASAN=ON && cmake --build build && ctest --test-dir build --output-on-failure
# Tests with ThreadSanitizer
cmake -B build-tsan -DTSAN=ON && cmake --build build-tsan && ctest --test-dir build-tsan --output-on-failure
# Benchmark
cmake -B build-release -DCMAKE_BUILD_TYPE=Release && cmake --build build-release && build-release/benchmark
```

If ThreadSanitizer reports an "unexpected memory mapping", run ctest through
`setarch -R`.

## Design

- **List and hash map.** The list keeps the items in order of use but can't find
  a key without scanning. The map finds a key at once but has no order. The map
  stores each key's position in the list, so together they do both in O(1).
- **Moving an item** uses `std::list::splice`, which relinks the node. Nothing is
  copied and the iterators in the map stay valid.
- **A failed `put` changes nothing.** The new item is built in a separate list
  and added to the map first, because those steps can throw. Then it is spliced
  in, which can't throw, and only then is the oldest item removed.
- **No copy or move.** A copied map would point into the original's list, so both
  are deleted. Use `std::unique_ptr` if a cache has to change hands.
- **Every method of `ThreadSafeLruCache` locks the same mutex**, including `size`
  and the counters. A shared (reader) lock wouldn't work for `get`, because `get`
  reorders the list and counts a hit.

The main tests compare 100,000 random operations with a slow vector version, at
capacities 1, 2, 10 and 100, and run 8 threads of mixed operations on one cache.

## Results

8 million operations in total, split evenly between the threads: 80% `get`, 20%
`put`, `int` keys and values, 20,000 keys, capacity 10,000, 50% hits. Median of 7
runs. "Private" gives each thread its own cache, as a control. "Waits" are voluntary
context switches: a thread giving up its core because the lock was taken.

| Cache | Threads | Million ops/s | Time (s) | CPU time (s) | of which kernel (s) | Waits per op |
|---|---|---|---|---|---|---|
| No lock | 1 | 36.1 | 0.22 | 0.22 | 0.00 | 0 |
| Shared | 1 | 29.0 | 0.28 | 0.27 | 0.00 | 0 |
| Shared | 2 | 6.7 | 1.19 | 1.91 | 0.76 | 0.04 |
| Shared | 4 | 3.4 | 2.36 | 6.84 | 4.36 | 0.20 |
| Shared | 8 | 2.0 | 4.03 | 25.44 | 20.72 | 0.40 |
| Private | 1 | 28.8 | 0.28 | 0.28 | 0.00 | 0 |
| Private | 2 | 51.5 | 0.16 | 0.30 | 0.00 | 0 |
| Private | 4 | 96.0 | 0.08 | 0.31 | 0.00 | 0 |
| Private | 8 | 137.6 | 0.06 | 0.36 | 0.00 | 0 |

Intel Core i7-14700HX (mixed performance and efficiency cores), Linux 7.3.8,
g++ 16.2.1, `-O3 -DNDEBUG`, threads not pinned, desktop session running. Runs
varied by up to about 40% from the median for private caches with 4 threads, and
by less than 13% for a shared cache with 2 or more. A second run pinned to the 8
performance cores gave the same picture (shared: 29.2, 6.9, 3.2, 2.0).

### Why more threads don't make it faster

**Only one thread can work at a time.** Almost everything an operation does
happens while holding the lock, so extra threads queue instead of helping. The
best possible result for a shared cache would be a flat line at 29 million.

**It gets slower than that, because waiting isn't free.** With 8 threads the same
work takes 15 times longer and burns 25 seconds of CPU time instead of 0.27. Over
80% of it is spent in the kernel, putting threads to sleep and waking them: there
were 0.4 waits per operation, while the operation itself takes about 35 ns.

**The lock is the cause, not the machine.** With private caches the lock is still
taken on every operation, but no other thread wants it. The same work then runs
4.8 times faster on 8 threads. An uncontended lock is cheap: it costs about 7 ns
per operation (29.0 against 36.1 million).

At 2 threads there are few waits, yet it is already 4 times slower. The likely
reason is that the mutex and the list nodes keep moving between the two cores'
caches. I didn't measure that directly.

## Known limits

- One lock for the whole cache, so it doesn't scale with threads, as shown above.
  A real program does other work between calls, so it would suffer less than this
  benchmark, which does nothing else.
- LRU does badly when a program loops over more items than fit: each one is
  evicted just before it is needed again.
- Each key is stored twice, once in the list and once in the map.
- `put` holds one item over capacity for a moment before it removes the oldest.
- The key's hash and `==` must not throw.
- `hits()` and `misses()` lock separately, so other threads can run in between.
