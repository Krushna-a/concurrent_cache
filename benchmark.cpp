// Benchmark.cpp - Performance benchmark for the cache
#include "concurrent_cache.cpp"
#include "zipfian_generator.cpp"
#include <chrono>
#include <iostream>
#include <vector>
#include <atomic>

#ifdef _WIN32
#include "compat.h"
#else
#include <thread>
#endif

class Benchmark {
private:
    static constexpr int64_t KEYSPACE = 1 << 17;
    static constexpr int CAPACITY = 100000;
    static constexpr int WARMUP_OPS = 100000;
    static constexpr int MEASURE_OPS = 500000;
    
public:
    static void runReadBenchmark(int numThreads) {
        std::cout << "\n=== Read-heavy benchmark (" << numThreads << " threads) ===" << std::endl;
        
        auto* cache = ConcurrentCache<int64_t, int64_t>::builder()
            .maximumSize(CAPACITY)
            .build();
        
        // Warmup
        ZipfianGenerator warmupGen(KEYSPACE, 0.99, 42);
        for (int i = 0; i < WARMUP_OPS; i++) {
            int64_t key = warmupGen.next();
            int64_t* val = cache->get(key);
            if (val == nullptr) {
                cache->put(key, new int64_t(key));
            }
        }
        
        std::cout << "Warmup complete. Cache size: " << cache->estimatedSize() << std::endl;
        
        // Benchmark
        std::atomic<int64_t> totalOps{0};
        std::vector<std::thread> threads;
        
        auto start = std::chrono::steady_clock::now();
        
        for (int t = 0; t < numThreads; t++) {
            threads.emplace_back([&, t]() {
                ZipfianGenerator gen(KEYSPACE, 0.99, 42 + t);
                int opsPerThread = MEASURE_OPS / numThreads;
                
                for (int i = 0; i < opsPerThread; i++) {
                    int64_t key = gen.next();
                    int64_t* val = cache->get(key);
                    if (val == nullptr) {
                        cache->put(key, new int64_t(key));
                    }
                }
                
                totalOps.fetch_add(opsPerThread, std::memory_order_relaxed);
            });
        }
        
        for (auto& thread : threads) {
            thread.join();
        }
        
        auto end = std::chrono::steady_clock::now();
        auto duration = std::chrono::duration_cast<std::chrono::microseconds>(end - start);
        
        double opsPerMicro = static_cast<double>(totalOps.load()) / duration.count();
        double opsPerSecond = opsPerMicro * 1000000.0;
        
        CacheStats stats = cache->stats();
        
        std::cout << "Duration: " << duration.count() << " μs" << std::endl;
        std::cout << "Total ops: " << totalOps.load() << std::endl;
        std::cout << "Throughput: " << opsPerMicro << " ops/μs (" 
                  << opsPerSecond << " ops/sec)" << std::endl;
        std::cout << "Hit rate: " << (stats.hitRate() * 100.0) << "%" << std::endl;
        std::cout << "Cache size: " << cache->estimatedSize() << std::endl;
        std::cout << "Evictions: " << stats.evictionCount << std::endl;
        
        delete cache;
    }
    
    static void runMixedBenchmark(int numThreads) {
        std::cout << "\n=== Mixed workload (75% read, 25% write, " 
                  << numThreads << " threads) ===" << std::endl;
        
        auto* cache = ConcurrentCache<int64_t, int64_t>::builder()
            .maximumSize(CAPACITY)
            .build();
        
        // Warmup
        ZipfianGenerator warmupGen(KEYSPACE, 0.99, 42);
        for (int i = 0; i < WARMUP_OPS; i++) {
            int64_t key = warmupGen.next();
            cache->put(key, new int64_t(key));
        }
        
        std::cout << "Warmup complete. Cache size: " << cache->estimatedSize() << std::endl;
        
        // Benchmark
        std::atomic<int64_t> totalOps{0};
        std::vector<std::thread> threads;
        
        auto start = std::chrono::steady_clock::now();
        
        for (int t = 0; t < numThreads; t++) {
            threads.emplace_back([&, t]() {
                ZipfianGenerator gen(KEYSPACE, 0.99, 42 + t);
                int opsPerThread = MEASURE_OPS / numThreads;
                
                for (int i = 0; i < opsPerThread; i++) {
                    int64_t key = gen.next();
                    if (i % 4 == 0) {
                        // 25% writes
                        cache->put(key, new int64_t(key * 2));
                    } else {
                        // 75% reads
                        cache->get(key);
                    }
                }
                
                totalOps.fetch_add(opsPerThread, std::memory_order_relaxed);
            });
        }
        
        for (auto& thread : threads) {
            thread.join();
        }
        
        auto end = std::chrono::steady_clock::now();
        auto duration = std::chrono::duration_cast<std::chrono::microseconds>(end - start);
        
        double opsPerMicro = static_cast<double>(totalOps.load()) / duration.count();
        double opsPerSecond = opsPerMicro * 1000000.0;
        
        CacheStats stats = cache->stats();
        
        std::cout << "Duration: " << duration.count() << " μs" << std::endl;
        std::cout << "Total ops: " << totalOps.load() << std::endl;
        std::cout << "Throughput: " << opsPerMicro << " ops/μs (" 
                  << opsPerSecond << " ops/sec)" << std::endl;
        std::cout << "Hit rate: " << (stats.hitRate() * 100.0) << "%" << std::endl;
        std::cout << "Cache size: " << cache->estimatedSize() << std::endl;
        std::cout << "Evictions: " << stats.evictionCount << std::endl;
        
        delete cache;
    }
};

int main(int argc, char** argv) {
    std::cout << "=== ConcurrentCache C++ Benchmark ===" << std::endl;
    std::cout << "Hardware concurrency: " << std::thread::hardware_concurrency() << std::endl;
    
    int threads[] = {1, 4, 8};
    for (int t : threads) {
        Benchmark::runReadBenchmark(t);
    }
    
    for (int t : threads) {
        Benchmark::runMixedBenchmark(t);
    }
    
    return 0;
}
