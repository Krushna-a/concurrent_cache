// PaddedAtomicLong.cpp - Cache-line padded atomic counter to avoid false sharing
#include <atomic>
#include <cstdint>

class PaddedAtomicLong {
private:
    alignas(64) std::atomic<int64_t> value;
    volatile int64_t p1, p2, p3, p4, p5, p6, p7;
    
public:
    PaddedAtomicLong() : value(0), p1(0), p2(0), p3(0), p4(0), p5(0), p6(0), p7(0) {}
    
    int64_t get() const {
        return value.load(std::memory_order_acquire);
    }
    
    void set(int64_t val) {
        value.store(val, std::memory_order_release);
    }
    
    void lazySet(int64_t val) {
        value.store(val, std::memory_order_relaxed);
    }
    
    bool compareAndSet(int64_t expected, int64_t desired) {
        return value.compare_exchange_strong(expected, desired, 
                                            std::memory_order_acq_rel,
                                            std::memory_order_acquire);
    }
    
    int64_t padSum() const {
        return p1 + p2 + p3 + p4 + p5 + p6 + p7;
    }
};
