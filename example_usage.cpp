// ExampleUsage.cpp - Example demonstrating cache usage
#include "concurrent_cache.cpp"
#include <iostream>
#include <string>
#include <chrono>
#include <vector>

#ifdef _WIN32
#include "compat.h"
#include <windows.h>
inline void sleep_seconds(int s) { Sleep(s * 1000); }
#else
#include <thread>
inline void sleep_seconds(int s) { std::this_thread::sleep_for(std::chrono::seconds(s)); }
#endif

struct User {
    std::string name;
    int age;
    
    User(const std::string& n, int a) : name(n), age(a) {}
};

void basicExample() {
    std::cout << "=== Basic Usage Example ===" << std::endl;
    
    // Create a cache with maximum size
    auto* cache = ConcurrentCache<std::string, User>::builder()
        .maximumSize(10000)
        .build();
    
    // Put some entries
    cache->put("alice", new User("Alice", 30));
    cache->put("bob", new User("Bob", 25));
    cache->put("charlie", new User("Charlie", 35));
    
    // Get an entry
    User* alice = cache->get("alice");
    if (alice) {
        std::cout << "Found user: " << alice->name << ", age " << alice->age << std::endl;
    }
    
    // Update an entry
    User* oldBob = cache->put("bob", new User("Bob Smith", 26));
    if (oldBob) {
        std::cout << "Updated Bob, old age was: " << oldBob->age << std::endl;
        delete oldBob;
    }
    
    // Check stats
    CacheStats stats = cache->stats();
    std::cout << "Hits: " << stats.hitCount << ", Misses: " << stats.missCount << std::endl;
    std::cout << "Hit rate: " << (stats.hitRate() * 100.0) << "%" << std::endl;
    
    delete cache;
    std::cout << std::endl;
}

void ttlExample() {
    std::cout << "=== TTL (Time-To-Live) Example ===" << std::endl;
    
    // Create cache with 2-second expiry after write
    auto* cache = ConcurrentCache<int, std::string>::builder()
        .maximumSize(100)
        .expireAfterWrite(2000000000L)  // 2 seconds in nanoseconds
        .build();
    
    cache->put(1, new std::string("This will expire in 2 seconds"));
    
    std::string* val1 = cache->get(1);
    if (val1) {
        std::cout << "Immediately after write: " << *val1 << std::endl;
    }
    
    std::cout << "Sleeping 3 seconds..." << std::endl;
    sleep_seconds(3);
    
    std::string* val2 = cache->get(1);
    if (val2 == nullptr) {
        std::cout << "After 3 seconds: entry has expired (correctly)" << std::endl;
    }
    
    CacheStats stats = cache->stats();
    std::cout << "Expirations: " << stats.expirationCount << std::endl;
    
    delete cache;
    std::cout << std::endl;
}

void concurrentExample() {
    std::cout << "=== Concurrent Access Example ===" << std::endl;
    
    auto* cache = ConcurrentCache<int, int>::builder()
        .maximumSize(1000)
        .build();
    
    std::cout << "Starting " << 4 << " threads..." << std::endl;
    
    std::vector<std::thread> threads;
    for (int t = 0; t < 4; t++) {
        threads.emplace_back([cache, t]() {
            for (int i = 0; i < 10000; i++) {
                int key = (t * 10000 + i) % 500;  // Create some overlap
                int* val = cache->get(key);
                if (val == nullptr) {
                    cache->put(key, new int(key * 100));
                }
            }
        });
    }
    
    for (auto& thread : threads) {
        thread.join();
    }
    
    std::cout << "All threads complete" << std::endl;
    std::cout << "Final cache size: " << cache->estimatedSize() << std::endl;
    
    CacheStats stats = cache->stats();
    std::cout << "Total requests: " << stats.requestCount() << std::endl;
    std::cout << "Hits: " << stats.hitCount << ", Misses: " << stats.missCount << std::endl;
    std::cout << "Hit rate: " << (stats.hitRate() * 100.0) << "%" << std::endl;
    std::cout << "Evictions: " << stats.evictionCount << std::endl;
    
    delete cache;
    std::cout << std::endl;
}

int main() {
    basicExample();
    ttlExample();
    concurrentExample();
    
    std::cout << "=== All examples complete ===" << std::endl;
    return 0;
}
