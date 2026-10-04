// CacheStats.cpp - Immutable snapshot of cache statistics
#include <cstdint>

struct CacheStats {
    int64_t hitCount;
    int64_t missCount;
    int64_t evictionCount;
    int64_t expirationCount;
    
    CacheStats(int64_t hits, int64_t misses, int64_t evictions, int64_t expirations)
        : hitCount(hits), missCount(misses), evictionCount(evictions), expirationCount(expirations) {}
    
    int64_t requestCount() const {
        return hitCount + missCount;
    }
    
    double hitRate() const {
        int64_t requests = requestCount();
        return requests == 0 ? 1.0 : static_cast<double>(hitCount) / requests;
    }
};
