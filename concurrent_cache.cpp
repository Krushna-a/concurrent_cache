// ConcurrentCache.cpp - Thread-safe bounded cache with Window-TinyLFU eviction
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <stdexcept>
#include <unordered_map>
#include <vector>

#ifdef _WIN32
#include "compat.h"
#else
#include <mutex>
#include <thread>
#endif

// Forward declarations and includes for components
#include "cache_stats.cpp"
#include "ticker.cpp"
#include "padded_atomic_long.cpp"
#include "node.cpp"
#include "access_order_deque.cpp"
#include "frequency_sketch.cpp"
#include "mpsc_write_buffer.cpp"
#include "striped_read_buffer.cpp"

template<typename K, typename V>
class ConcurrentCache {
private:
    static constexpr int WRITE_BUFFER_SIZE = 1024;
    static constexpr int SWEEP_INTERVAL = 16;
    
    struct Task {
        static constexpr int ADD = 0;
        static constexpr int UPDATE = 1;
        static constexpr int REMOVE = 2;
        
        int type;
        Node<K, V>* node;
        
        Task(int t, Node<K, V>* n) : type(t), node(n) {}
    };
    
    struct HashFunc {
        size_t operator()(const K& key) const {
            return std::hash<K>{}(key);
        }
    };
    
    std::unordered_map<K, Node<K, V>*, HashFunc> map;
    std::mutex evictionLock;
    StripedReadBuffer<Node<K, V>> readBuffer;
    MpscWriteBuffer<Task> writeBuffer;
    FrequencySketch sketch;
    
    // Policy state: guarded by evictionLock
    AccessOrderDeque<K, V> window;
    AccessOrderDeque<K, V> probation;
    AccessOrderDeque<K, V> protectedDeque;
    int64_t maximumSize;
    int64_t windowMaxSize;
    int64_t mainMaxSize;
    int64_t protectedMaxSize;
    int64_t windowSize;
    int64_t probationSize;
    int64_t protectedSize;
    int drainsSinceSweep;
    
    const Ticker* ticker;
    bool ownsTicker;
    int64_t expireAfterWriteNanos;
    int64_t expireAfterAccessNanos;
    bool expires;
    
    std::atomic<int64_t> hits;
    std::atomic<int64_t> misses;
    std::atomic<int64_t> evictions;
    std::atomic<int64_t> expirations;
    
public:
    class Builder {
    private:
        int64_t maximumSize_ = -1;
        int64_t expireAfterWriteNanos_ = 0;
        int64_t expireAfterAccessNanos_ = 0;
        const Ticker* ticker_ = nullptr;
        bool ownsTicker_ = false;
        
    public:
        Builder() = default;
        
        Builder& maximumSize(int64_t size) {
            if (size < 1) {
                throw std::invalid_argument("maximumSize must be at least 1");
            }
            maximumSize_ = size;
            return *this;
        }
        
        Builder& expireAfterWrite(int64_t nanos) {
            if (nanos <= 0) {
                throw std::invalid_argument("duration must be positive");
            }
            expireAfterWriteNanos_ = nanos;
            return *this;
        }
        
        Builder& expireAfterAccess(int64_t nanos) {
            if (nanos <= 0) {
                throw std::invalid_argument("duration must be positive");
            }
            expireAfterAccessNanos_ = nanos;
            return *this;
        }
        
        Builder& ticker(const Ticker* t) {
            ticker_ = t;
            ownsTicker_ = false;
            return *this;
        }
        
        ConcurrentCache<K, V>* build() {
            if (maximumSize_ < 1) {
                throw std::invalid_argument("maximumSize is required");
            }
            const Ticker* t = ticker_;
            bool owns = ownsTicker_;
            if (!t) {
                t = new SystemTicker();
                owns = true;
            }
            return new ConcurrentCache<K, V>(maximumSize_, expireAfterWriteNanos_, 
                                            expireAfterAccessNanos_, t, owns);
        }
        
        friend class ConcurrentCache;
    };
    
private:
    ConcurrentCache(int64_t maxSize, int64_t expireWrite, int64_t expireAccess, 
                   const Ticker* t, bool owns)
        : maximumSize(maxSize),
          windowMaxSize(std::max(1LL, maxSize / 100)),
          mainMaxSize(maxSize - windowMaxSize),
          protectedMaxSize(static_cast<int64_t>(mainMaxSize * 0.8)),
          windowSize(0),
          probationSize(0),
          protectedSize(0),
          sketch(maxSize),
          writeBuffer(WRITE_BUFFER_SIZE),
          drainsSinceSweep(0),
          ticker(t),
          ownsTicker(owns),
          expireAfterWriteNanos(expireWrite),
          expireAfterAccessNanos(expireAccess),
          expires(expireWrite > 0 || expireAccess > 0),
          hits(0),
          misses(0),
          evictions(0),
          expirations(0) {
        map.reserve(std::min(maxSize * 2, static_cast<int64_t>(1 << 20)));
    }
    
public:
    ~ConcurrentCache() {
        // Clean up all nodes
        for (auto& pair : map) {
            delete pair.second;
        }
        if (ownsTicker) {
            delete ticker;
        }
    }
    
    static Builder builder() {
        return Builder();
    }
    
    V* get(const K& key) {
        auto it = map.find(key);
        if (it == map.end()) {
            misses.fetch_add(1, std::memory_order_relaxed);
            return nullptr;
        }
        
        Node<K, V>* node = it->second;
        if (expires) {
            int64_t now = ticker->read();
            if (isExpired(node, now)) {
                misses.fetch_add(1, std::memory_order_relaxed);
                // Lazy expiry
                auto mapIt = map.find(key);
                if (mapIt != map.end() && mapIt->second == node) {
                    map.erase(mapIt);
                    node->retire();
                    expirations.fetch_add(1, std::memory_order_relaxed);
                    afterWrite(new Task(Task::REMOVE, node));
                }
                return nullptr;
            }
            if (expireAfterAccessNanos > 0) {
                node->accessTime.store(now, std::memory_order_relaxed);
            }
        }
        
        V* value = node->value.load(std::memory_order_acquire);
        hits.fetch_add(1, std::memory_order_relaxed);
        afterRead(node);
        return value;
    }
    
    V* put(const K& key, V* value) {
        if (value == nullptr) {
            throw std::invalid_argument("value cannot be null");
        }
        
        int64_t now = expires ? ticker->read() : 0L;
        V* prior = nullptr;
        bool added = false;
        
        auto it = map.find(key);
        if (it == map.end()) {
            Node<K, V>* node = new Node<K, V>(key, value, now);
            map[key] = node;
            added = true;
            afterWrite(new Task(Task::ADD, node));
        } else {
            Node<K, V>* existing = it->second;
            if (!expires || !isExpired(existing, now)) {
                prior = existing->value.exchange(value, std::memory_order_acq_rel);
            }
            existing->writeTime.store(now, std::memory_order_relaxed);
            existing->accessTime.store(now, std::memory_order_relaxed);
            afterWrite(new Task(Task::UPDATE, existing));
        }
        
        return prior;
    }
    
    V* remove(const K& key) {
        auto it = map.find(key);
        if (it == map.end()) {
            return nullptr;
        }
        
        Node<K, V>* node = it->second;
        map.erase(it);
        
        V* value = nullptr;
        if (!expires || !isExpired(node, ticker->read())) {
            value = node->value.load(std::memory_order_acquire);
        }
        
        node->retire();
        afterWrite(new Task(Task::REMOVE, node));
        return value;
    }
    
    int64_t estimatedSize() const {
        return map.size();
    }
    
    CacheStats stats() const {
        return CacheStats(
            hits.load(std::memory_order_relaxed),
            misses.load(std::memory_order_relaxed),
            evictions.load(std::memory_order_relaxed),
            expirations.load(std::memory_order_relaxed)
        );
    }
    
    void cleanUp() {
        std::lock_guard<std::mutex> lock(evictionLock);
        maintenance(true);
    }
    
private:
    void afterRead(Node<K, V>* node) {
        if (readBuffer.offer(node) == StripedReadBuffer<Node<K, V>>::FULL) {
            tryMaintenance();
        }
    }
    
    void afterWrite(Task* task) {
        while (!writeBuffer.offer(task)) {
            std::lock_guard<std::mutex> lock(evictionLock);
            maintenance(false);
        }
        tryMaintenance();
    }
    
    void tryMaintenance() {
        if (evictionLock.try_lock()) {
            maintenance(false);
            evictionLock.unlock();
        }
    }
    
    void maintenance(bool forceSweep) {
        readBuffer.drainTo([this](Node<K, V>* node) { onAccess(node); });
        
        Task* task;
        while ((task = writeBuffer.poll()) != nullptr) {
            runTask(task);
            delete task;
        }
        
        if (expires) {
            if (forceSweep || ++drainsSinceSweep >= SWEEP_INTERVAL) {
                drainsSinceSweep = 0;
                sweepExpired();
            }
        }
        
        evictEntries();
    }
    
    void onAccess(Node<K, V>* node) {
        sketch.increment(std::hash<K>{}(node->key));
        
        switch (node->queueType) {
            case Node<K, V>::WINDOW:
                window.moveToBack(node);
                break;
            case Node<K, V>::PROBATION:
                probation.unlink(node);
                probationSize--;
                node->queueType = Node<K, V>::PROTECTED;
                protectedDeque.linkLast(node);
                protectedSize++;
                demoteProtected();
                break;
            case Node<K, V>::PROTECTED:
                protectedDeque.moveToBack(node);
                break;
            default:
                break;
        }
    }
    
    void runTask(Task* task) {
        Node<K, V>* node = task->node;
        
        switch (task->type) {
            case Task::ADD:
                if (node->isAlive() && node->queueType == Node<K, V>::NONE) {
                    sketch.increment(std::hash<K>{}(node->key));
                    node->queueType = Node<K, V>::WINDOW;
                    window.linkLast(node);
                    windowSize++;
                    evictEntries();
                }
                break;
            case Task::UPDATE:
                if (node->isAlive()) {
                    onAccess(node);
                }
                break;
            case Task::REMOVE:
                unlinkFromQueue(node);
                node->die();
                break;
        }
    }
    
    void unlinkFromQueue(Node<K, V>* node) {
        switch (node->queueType) {
            case Node<K, V>::WINDOW:
                window.unlink(node);
                windowSize--;
                break;
            case Node<K, V>::PROBATION:
                probation.unlink(node);
                probationSize--;
                break;
            case Node<K, V>::PROTECTED:
                protectedDeque.unlink(node);
                protectedSize--;
                break;
        }
        node->queueType = Node<K, V>::NONE;
    }
    
    void evictEntries() {
        while (windowSize > windowMaxSize) {
            Node<K, V>* candidate = window.pollFirst();
            if (candidate == nullptr) {
                windowSize = 0;
                break;
            }
            windowSize--;
            candidate->queueType = Node<K, V>::NONE;
            
            if (mainMaxSize == 0) {
                evictNode(candidate);
                continue;
            }
            
            if (probationSize + protectedSize < mainMaxSize) {
                candidate->queueType = Node<K, V>::PROBATION;
                probation.linkLast(candidate);
                probationSize++;
                continue;
            }
            
            Node<K, V>* victim = probation.peekFirst();
            if (victim == nullptr) {
                victim = protectedDeque.peekFirst();
            }
            
            if (victim == nullptr) {
                candidate->queueType = Node<K, V>::PROBATION;
                probation.linkLast(candidate);
                probationSize++;
            } else if (admit(candidate, victim)) {
                unlinkFromQueue(victim);
                evictNode(victim);
                candidate->queueType = Node<K, V>::PROBATION;
                probation.linkLast(candidate);
                probationSize++;
            } else {
                evictNode(candidate);
            }
        }
    }
    
    bool admit(Node<K, V>* candidate, Node<K, V>* victim) {
        return sketch.frequency(std::hash<K>{}(candidate->key)) > 
               sketch.frequency(std::hash<K>{}(victim->key));
    }
    
    void demoteProtected() {
        while (protectedSize > protectedMaxSize) {
            Node<K, V>* demoted = protectedDeque.pollFirst();
            if (demoted == nullptr) {
                break;
            }
            protectedSize--;
            demoted->queueType = Node<K, V>::PROBATION;
            probation.linkLast(demoted);
            probationSize++;
        }
    }
    
    void evictNode(Node<K, V>* node) {
        auto it = map.find(node->key);
        if (it != map.end() && it->second == node) {
            map.erase(it);
            evictions.fetch_add(1, std::memory_order_relaxed);
        }
        node->die();
    }
    
    void sweepExpired() {
        int64_t now = ticker->read();
        std::vector<K> toRemove;
        
        for (auto& pair : map) {
            Node<K, V>* node = pair.second;
            if (isExpired(node, now)) {
                toRemove.push_back(pair.first);
            }
        }
        
        for (const K& key : toRemove) {
            auto it = map.find(key);
            if (it != map.end()) {
                Node<K, V>* node = it->second;
                if (isExpired(node, now)) {
                    map.erase(it);
                    unlinkFromQueue(node);
                    node->die();
                    expirations.fetch_add(1, std::memory_order_relaxed);
                }
            }
        }
    }
    
    bool isExpired(Node<K, V>* node, int64_t now) const {
        return (expireAfterWriteNanos > 0 && 
                now - node->writeTime.load(std::memory_order_relaxed) >= expireAfterWriteNanos) ||
               (expireAfterAccessNanos > 0 && 
                now - node->accessTime.load(std::memory_order_relaxed) >= expireAfterAccessNanos);
    }
};
