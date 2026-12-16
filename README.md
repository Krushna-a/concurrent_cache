# ConcurrentCache - High-Performance Thread-Safe Cache

A production-ready, thread-safe, bounded cache implementation in C++ featuring **Window-TinyLFU** eviction policy for optimal hit rates under diverse workloads.

## Why This Project?

Traditional LRU caches have a critical flaw: **every read is a write**. Each `get()` operation must update the recency list under a global lock, causing threads to serialize even on read-heavy workloads. This cache solves that problem.
<img width="5100" height="3496" alt="krushna-a-concurrent_cache-diagram" src="https://github.com/user-attachments/assets/a22c1969-6fbe-43ff-90ac-3b1a9fee73ec" />


## Key Features

🚀 **Lock-Free Reads** - Get operations never block  
📊 **Window-TinyLFU Eviction** - Scan-resistant with frequency-based admission  
⏰ **TTL Support** - Expire entries by write time or access time  
🔧 **Thread-Safe** - Full concurrent access without data races  
📈 **High Performance** - Striped buffers prevent false sharing  
✅ **Zero Dependencies** - Pure C++14 standard library  

## Architecture

```
 get(key) ──► unordered_map ──► value        (lock-free, returns immediately)
                 │                │
                 │                └─► Striped Read Buffer (lossy, never blocks)
 put(key,v) ───► map.insert ─────────► MPSC Write Buffer (bounded, backpressure)
                                              │
                                   tryLock ─► Maintenance Thread
                                              Drain & Replay Events
                                              Apply W-TinyLFU Policy
```

### Core Design Principles

1. **Separation of Concerns**: Storage (hash map) and eviction metadata (deques) are independent
2. **Lossy Reads, Lossless Writes**: Dropped read events only affect eviction quality; write events cannot be lost
3. **Buffer-Replay Pattern**: Events are buffered and replayed by one thread at a time
4. **Opportunistic Maintenance**: No dedicated thread - callers opportunistically drain buffers

## Eviction Policy: Window-TinyLFU

New entries land in a **small window** (~1% capacity). When the window overflows:

1. The victim doesn't get evicted immediately
2. It duels the main region's eviction candidate
3. **Higher estimated frequency wins admission**

The main region is segmented:
- **Protected** (80%): Frequently accessed entries
- **Probation** (20%): Recently admitted entries

A second hit on a probation entry promotes it to protected. This design combines:
- **LRU's recency bias** (via the window)
- **LFU's frequency awareness** (via the admission filter)
- **Scan resistance** (one-shot entries lose the admission duel)

### Frequency Estimation

A **Count-Min Sketch** with 4-bit saturating counters tracks access frequencies:
- 4 hash functions (independent rows)
- Minimum of 4 counters = estimated frequency
- Aging: counters halve after ~10× capacity accesses (keeps estimates recent)

## Performance Characteristics

- **Get**: O(1) hash lookup + at most one CAS
- **Put**: O(1) hash insert + buffer append
- **Eviction**: Amortized O(1) per operation
- **Memory**: ~2-3× key/value size (metadata overhead)

### Concurrency Optimizations

- **Cache-line padding** (64 bytes) prevents false sharing
- **Striped read buffers** reduce contention across threads
- **Thread-local striping** based on thread ID hashing
- **Lock-free hot path** for the common case (reads)

## Usage

```cpp
#include "concurrent_cache.cpp"

// Create cache with size limit and TTL
auto* cache = ConcurrentCache<std::string, User>::builder()
    .maximumSize(100000)
    .expireAfterWrite(600000000000L)  // 10 minutes in nanoseconds
    .expireAfterAccess(120000000000L) // 2 minutes in nanoseconds
    .build();

// Put entry (cache takes ownership of pointer)
cache->put("user123", new User("Alice", 30));

// Get entry (returns nullptr if absent/expired)
User* user = cache->get("user123");
if (user) {
    std::cout << user->name << std::endl;
}

// Update entry
User* oldValue = cache->put("user123", new User("Alice Smith", 31));
delete oldValue;  // Caller must free returned value

// Remove entry
User* removed = cache->remove("user123");
delete removed;

// Get statistics
CacheStats stats = cache->stats();
std::cout << "Hit rate: " << (stats.hitRate() * 100.0) << "%" << std::endl;
std::cout << "Evictions: " << stats.evictionCount << std::endl;

// Manual cleanup
cache->cleanUp();
delete cache;
```

## Building

### Windows
```batch
build.bat
```

### Linux/macOS
```bash
make
make test
```

### Requirements
- C++14 compiler (GCC 5+, Clang 3.5+, MSVC 2015+)
- Standard library only
- No external dependencies

## Running Tests

```bash
# Correctness tests
./basic_test

# Performance benchmarks
./benchmark

# Usage examples
./example_usage
```

## Project Structure

```
ConcurrentCache/
├── concurrent_cache.cpp       # Main cache implementation
├── frequency_sketch.cpp       # Count-Min Sketch for frequency estimation
├── striped_read_buffer.cpp    # Lossy read event buffer
├── mpsc_write_buffer.cpp      # Bounded MPSC write queue
├── access_order_deque.cpp     # Intrusive LRU deque
├── node.cpp                   # Cache entry with lifecycle
├── padded_atomic_long.cpp     # Cache-line padded atomics
├── ticker.cpp                 # Time source abstraction
├── cache_stats.cpp            # Statistics snapshot
├── zipfian_generator.cpp      # Benchmark workload generator
├── compat.h                   # Windows threading compatibility
├── basic_test.cpp             # Test suite
├── benchmark.cpp              # Performance benchmarks
├── example_usage.cpp          # Usage examples
├── Makefile                   # Unix build
├── build.bat                  # Windows build
└── README.md                  # This file
```

## Implementation Details

### Memory Management
Values are stored as pointers (`V*`). The cache does **not** own values:
- `put()` returns the old value pointer (caller must delete)
- `remove()` returns the value pointer (caller must delete)
- Cache destructor deletes all remaining values

### Thread Safety
- **Lock-free reads**: `get()` never acquires a lock
- **Striped writes**: Multiple threads can record events concurrently
- **Single-threaded policy**: Eviction logic has no internal locks
- **Atomic counters**: Statistics use lock-free atomics

### TTL Implementation
- **Lazy expiry**: Checked at read time (correctness)
- **Periodic sweep**: Cleans up expired entries during maintenance (optimization)
- **Nanosecond precision**: Uses system steady clock

### Bounded Size
- Maximum size is enforced after maintenance runs
- May transiently exceed by write buffer size + in-flight writers
- Call `cleanUp()` for immediate enforcement

## Benchmarks

The included benchmark suite tests:
- **Read-heavy workload** (100% reads, Zipfian distribution)
- **Mixed workload** (75% reads, 25% writes)
- **Scalability** (1, 4, 8 threads)
- **Hit rate** under various access patterns

Run `./benchmark` to see performance on your hardware.

## Design Rationale

### Why Buffer-Replay?
Eviction metadata doesn't need strict consistency. We exploit this:
- Reads can drop records (slightly worse eviction, never incorrect)
- Policy logic stays single-threaded (no complex concurrent data structures)
- Writers help drain when buffer is full (automatic backpressure)

### Why Window-TinyLFU?
- **Pure LRU**: One scan evicts the entire working set
- **Pure LFU**: Yesterday's keys hold counts forever
- **W-TinyLFU**: Window absorbs bursts, frequency filter blocks scan pollution

### Why Count-Min Sketch?
- Exact counters would require `O(capacity)` memory
- Sketch uses `O(1)` memory per key with probabilistic guarantees
- 4-bit counters + aging keeps memory tight and estimates recent

## Limitations

By design, this cache does **not** include:
- Async loading
- Weak/soft references
- Removal listeners
- Automatic refresh
- Persistent storage

These are framework features; this is a core caching primitive.

## Technical References

This implementation is based on the Window-TinyLFU algorithm:
- Paper: "TinyLFU: A Highly Efficient Cache Admission Policy" (Einziger et al.)
- Inspiration: Caffeine cache (Java)
- Original research on frequency-based admission and scan resistance

## License

MIT License - See LICENSE file for details

## Author

Built with C++14, optimized for production use.

---

For questions or issues, please open an issue on the repository.
