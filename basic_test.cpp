// BasicTest.cpp - Basic functionality tests for the cache
#include "concurrent_cache.cpp"
#include <iostream>
#include <string>
#include <cassert>

#ifdef _WIN32
#include "compat.h"
#else
#include <thread>
#endif

void testBasicOperations() {
    std::cout << "Testing basic operations..." << std::endl;
    
    auto* cache = ConcurrentCache<int, std::string>::builder()
        .maximumSize(100)
        .build();
    
    // Test put and get
    cache->put(1, new std::string("one"));
    cache->put(2, new std::string("two"));
    cache->put(3, new std::string("three"));
    
    std::string* val1 = cache->get(1);
    assert(val1 != nullptr && *val1 == "one");
    
    std::string* val2 = cache->get(2);
    assert(val2 != nullptr && *val2 == "two");
    
    std::string* val3 = cache->get(3);
    assert(val3 != nullptr && *val3 == "three");
    
    // Test update
    std::string* old = cache->put(1, new std::string("ONE"));
    assert(old != nullptr && *old == "one");
    delete old;
    
    std::string* updated = cache->get(1);
    assert(updated != nullptr && *updated == "ONE");
    
    // Test remove
    std::string* removed = cache->remove(2);
    assert(removed != nullptr && *removed == "two");
    delete removed;
    
    std::string* notFound = cache->get(2);
    assert(notFound == nullptr);
    
    // Test stats
    CacheStats stats = cache->stats();
    assert(stats.hitCount > 0);
    assert(stats.requestCount() > 0);
    
    std::cout << "  Hits: " << stats.hitCount << ", Misses: " << stats.missCount << std::endl;
    std::cout << "  Hit rate: " << (stats.hitRate() * 100.0) << "%" << std::endl;
    
    delete cache;
    std::cout << "Basic operations test PASSED" << std::endl;
}

void testEviction() {
    std::cout << "\nTesting eviction..." << std::endl;
    
    auto* cache = ConcurrentCache<int, int>::builder()
        .maximumSize(10)
        .build();
    
    // Fill cache
    for (int i = 0; i < 10; i++) {
        cache->put(i, new int(i * 100));
    }
    
    cache->cleanUp();
    assert(cache->estimatedSize() <= 10);
    
    // Add more to trigger eviction
    for (int i = 10; i < 20; i++) {
        cache->put(i, new int(i * 100));
    }
    
    cache->cleanUp();
    assert(cache->estimatedSize() <= 10);
    
    CacheStats stats = cache->stats();
    std::cout << "  Evictions: " << stats.evictionCount << std::endl;
    assert(stats.evictionCount > 0);
    
    delete cache;
    std::cout << "Eviction test PASSED" << std::endl;
}

void testWindowTinyLFU() {
    std::cout << "\nTesting Window-TinyLFU behavior..." << std::endl;
    
    auto* cache = ConcurrentCache<int, int>::builder()
        .maximumSize(100)
        .build();
    
    // Create a hot set
    for (int round = 0; round < 10; round++) {
        for (int i = 0; i < 20; i++) {
            int* val = cache->get(i);
            if (val == nullptr) {
                cache->put(i, new int(i));
            }
        }
    }
    
    // Add scan traffic
    for (int i = 1000; i < 1200; i++) {
        cache->put(i, new int(i));
    }
    
    cache->cleanUp();
    
    // Hot keys should still be present
    int hotKeysFound = 0;
    for (int i = 0; i < 20; i++) {
        if (cache->get(i) != nullptr) {
            hotKeysFound++;
        }
    }
    
    std::cout << "  Hot keys retained: " << hotKeysFound << " / 20" << std::endl;
    assert(hotKeysFound > 10);  // Most hot keys should survive
    
    CacheStats stats = cache->stats();
    std::cout << "  Total requests: " << stats.requestCount() << std::endl;
    std::cout << "  Hit rate: " << (stats.hitRate() * 100.0) << "%" << std::endl;
    
    delete cache;
    std::cout << "Window-TinyLFU test PASSED" << std::endl;
}

class FakeTicker : public Ticker {
private:
    mutable int64_t time;
public:
    FakeTicker() : time(0) {}
    int64_t read() const override { return time; }
    void advance(int64_t nanos) { time += nanos; }
};

void testTTL() {
    std::cout << "\nTesting TTL (expire after write)..." << std::endl;
    
    FakeTicker* fakeTicker = new FakeTicker();
    
    auto* cache = ConcurrentCache<int, std::string>::builder()
        .maximumSize(100)
        .expireAfterWrite(1000000000L)  // 1 second
        .ticker(fakeTicker)
        .build();
    
    cache->put(1, new std::string("value1"));
    
    std::string* val = cache->get(1);
    assert(val != nullptr && *val == "value1");
    
    // Advance time beyond expiry
    fakeTicker->advance(2000000000L);
    
    std::string* expired = cache->get(1);
    assert(expired == nullptr);
    
    CacheStats stats = cache->stats();
    std::cout << "  Expirations: " << stats.expirationCount << std::endl;
    assert(stats.expirationCount > 0);
    
    delete cache;
    delete fakeTicker;
    std::cout << "TTL test PASSED" << std::endl;
}

int main() {
    std::cout << "=== ConcurrentCache C++ Test Suite ===" << std::endl;
    std::cout << std::endl;
    
    testBasicOperations();
    testEviction();
    testWindowTinyLFU();
    testTTL();
    
    std::cout << "\n=== All tests PASSED ===" << std::endl;
    return 0;
}
