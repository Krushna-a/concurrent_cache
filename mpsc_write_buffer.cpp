// MpscWriteBuffer.cpp - Bounded multi-producer single-consumer queue
#include <atomic>
#include <memory>
#include <stdexcept>
#include <cstdint>

#ifdef _WIN32
#include "compat.h"
#else
#include <thread>
#endif

template<typename E>
class MpscWriteBuffer {
private:
    std::unique_ptr<std::atomic<E*>[]> slots;
    int capacity;
    int64_t mask;
    PaddedAtomicLong tail;
    PaddedAtomicLong head;
    
public:
    MpscWriteBuffer(int cap) : capacity(cap), mask(cap - 1), tail(), head(), 
                                slots(new std::atomic<E*>[cap]) {
        if ((cap & (cap - 1)) != 0) {
            throw std::invalid_argument("capacity must be a power of two");
        }
        for (int i = 0; i < capacity; i++) {
            slots[i].store(nullptr, std::memory_order_relaxed);
        }
    }
    
    bool offer(E* e) {
        while (true) {
            int64_t t = tail.get();
            int64_t h = head.get();
            if (t - h >= capacity) {
                return false;
            }
            if (tail.compareAndSet(t, t + 1)) {
                slots[static_cast<int>(t & mask)].store(e, std::memory_order_relaxed);
                return true;
            }
        }
    }
    
    E* poll() {
        int64_t h = head.get();
        if (h >= tail.get()) {
            return nullptr;
        }
        int index = static_cast<int>(h & mask);
        E* e;
        while ((e = slots[index].load(std::memory_order_acquire)) == nullptr) {
            std::this_thread::yield();
        }
        slots[index].store(nullptr, std::memory_order_relaxed);
        head.lazySet(h + 1);
        return e;
    }
    
    int size() const {
        return static_cast<int>(tail.get() - head.get());
    }
};
