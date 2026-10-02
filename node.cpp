// Node.cpp - Cache entry with lifecycle and eviction policy state
#include <atomic>
#include <cstdint>

template<typename K, typename V>
struct Node {
    static constexpr int ALIVE = 0;
    static constexpr int RETIRED = 1;
    static constexpr int DEAD = 2;
    
    static constexpr int NONE = 0;
    static constexpr int WINDOW = 1;
    static constexpr int PROBATION = 2;
    static constexpr int PROTECTED = 3;
    
    K key;
    std::atomic<V*> value;
    std::atomic<int64_t> writeTime;
    std::atomic<int64_t> accessTime;
    std::atomic<int> state;
    
    // Eviction-policy state: guarded by eviction lock
    Node<K, V>* prev;
    Node<K, V>* next;
    int queueType;
    
    Node(const K& k, V* val, int64_t now) 
        : key(k), 
          value(val),
          writeTime(now),
          accessTime(now),
          state(ALIVE),
          prev(nullptr),
          next(nullptr),
          queueType(NONE) {}
    
    ~Node() {
        V* val = value.load(std::memory_order_relaxed);
        delete val;
    }
    
    bool isAlive() const {
        return state.load(std::memory_order_relaxed) == ALIVE;
    }
    
    bool isDead() const {
        return state.load(std::memory_order_relaxed) == DEAD;
    }
    
    void retire() {
        state.store(RETIRED, std::memory_order_release);
    }
    
    void die() {
        state.store(DEAD, std::memory_order_release);
    }
};
