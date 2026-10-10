// StripedReadBuffer.cpp - Striped lossy buffer for read access tracking
#include <atomic>
#include <cstdint>
#include <functional>
#include <vector>
#include <memory>
#include <algorithm>

#ifdef _WIN32
#include "compat.h"
#else
#include <thread>
#endif

template<typename E>
class StripedReadBuffer {
public:
    static constexpr int SUCCESS = 0;
    static constexpr int FAILED = 1;
    static constexpr int FULL = 2;
    
private:
    static constexpr int RING_SIZE = 32;
    static constexpr int64_t RING_MASK = RING_SIZE - 1;
    
    struct Ring {
        std::unique_ptr<std::atomic<E*>[]> slots;
        PaddedAtomicLong read;
        PaddedAtomicLong write;
        
        Ring() : slots(new std::atomic<E*>[RING_SIZE]), read(), write() {
            for (int i = 0; i < RING_SIZE; i++) {
                slots[i].store(nullptr, std::memory_order_relaxed);
            }
        }
        
        int offer(E* e) {
            int64_t head = read.get();
            int64_t tail = write.get();
            if (tail - head >= RING_SIZE) {
                return FULL;
            }
            if (write.compareAndSet(tail, tail + 1)) {
                slots[static_cast<int>(tail & RING_MASK)].store(e, std::memory_order_relaxed);
                return SUCCESS;
            }
            return FAILED;
        }
        
        void drainTo(std::function<void(E*)> consumer) {
            int64_t head = read.get();
            int64_t tail = write.get();
            while (head != tail) {
                int index = static_cast<int>(head & RING_MASK);
                E* e = slots[index].load(std::memory_order_acquire);
                if (e == nullptr) {
                    break;
                }
                slots[index].store(nullptr, std::memory_order_relaxed);
                read.lazySet(++head);
                consumer(e);
            }
        }
    };
    
    std::vector<Ring*> rings;
    int stripeMask;
    
    static int ceilingPowerOfTwo(int x) {
        if (x <= 1) return 1;
        return 1 << (32 - __builtin_clz(x - 1));
    }
    
    int stripeIndex() const {
        uint64_t h = std::hash<std::thread::id>{}(std::this_thread::get_id());
        h *= 0x9E3779B97F4A7C15ULL;
        h ^= h >> 32;
        return static_cast<int>(h) & stripeMask;
    }
    
public:
    StripedReadBuffer() {
        int stripes = ceilingPowerOfTwo(std::min(static_cast<int>(std::thread::hardware_concurrency()), 64));
        if (stripes == 0) stripes = 4;
        stripeMask = stripes - 1;
        rings.resize(stripes);
        for (int i = 0; i < stripes; i++) {
            rings[i] = new Ring();
        }
    }
    
    ~StripedReadBuffer() {
        for (Ring* ring : rings) {
            delete ring;
        }
    }
    
    int offer(E* e) {
        return rings[stripeIndex()]->offer(e);
    }
    
    void drainTo(std::function<void(E*)> consumer) {
        for (Ring* ring : rings) {
            ring->drainTo(consumer);
        }
    }
};
