// FrequencySketch.cpp - Count-Min Sketch with 4-bit counters for frequency estimation
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <vector>

class FrequencySketch {
private:
    static constexpr int ROWS = 4;
    static const uint64_t SEEDS[ROWS];
    static constexpr uint64_t RESET_MASK = 0x7777777777777777ULL;
    
    std::vector<uint64_t> table;
    int longsPerRow;
    int counterMask;
    int sampleSize;
    int size;
    
    static int ceilingPowerOfTwo(int x) {
        if (x <= 1) return 1;
        return 1 << (32 - __builtin_clz(x - 1));
    }
    
    static uint64_t mix(int hash, uint64_t seed) {
        uint64_t h = seed ^ ((static_cast<uint64_t>(hash) & 0xFFFFFFFFULL) * 0x9E3779B97F4A7C15ULL);
        h ^= h >> 33;
        h *= 0xff51afd7ed558ccdULL;
        h ^= h >> 33;
        h *= 0xc4ceb9fe1a85ec53ULL;
        h ^= h >> 33;
        return h;
    }
    
public:
    FrequencySketch(int64_t capacity) : size(0) {
        int cap = static_cast<int>(capacity);
        cap = std::max(16, std::min(cap, 1 << 26));
        int counters = ceilingPowerOfTwo(cap);
        longsPerRow = counters >> 4;
        counterMask = counters - 1;
        table.resize(ROWS * longsPerRow, 0);
        sampleSize = std::min(static_cast<int64_t>(10 * capacity), 
                             static_cast<int64_t>(std::numeric_limits<int>::max() >> 1));
    }
    
    int frequency(int hash) const {
        int min = std::numeric_limits<int>::max();
        for (int row = 0; row < ROWS; row++) {
            uint64_t h = mix(hash, SEEDS[row]);
            int counter = static_cast<int>(h & counterMask);
            int index = row * longsPerRow + (counter >> 4);
            int shift = (counter & 15) << 2;
            int value = static_cast<int>((table[index] >> shift) & 0xFULL);
            min = std::min(min, value);
        }
        return min;
    }
    
    void increment(int hash) {
        bool added = false;
        for (int row = 0; row < ROWS; row++) {
            uint64_t h = mix(hash, SEEDS[row]);
            int counter = static_cast<int>(h & counterMask);
            int index = row * longsPerRow + (counter >> 4);
            int shift = (counter & 15) << 2;
            uint64_t value = (table[index] >> shift) & 0xFULL;
            if (value < 15) {
                table[index] += 1ULL << shift;
                added = true;
            }
        }
        if (added && (++size >= sampleSize)) {
            reset();
        }
    }
    
private:
    void reset() {
        for (size_t i = 0; i < table.size(); i++) {
            table[i] = (table[i] >> 1) & RESET_MASK;
        }
        size >>= 1;
    }
};

// Define the static member outside the class
const uint64_t FrequencySketch::SEEDS[4] = {
    0xc3a5c85c97cb3127ULL, 0xb492b66fbe98f273ULL, 
    0x9ae16a3b2f90404fULL, 0xcbf29ce484222325ULL
};
