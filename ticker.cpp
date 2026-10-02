// Ticker.cpp - Time source abstraction for TTL support
#include <chrono>
#include <cstdint>

class Ticker {
public:
    virtual ~Ticker() = default;
    virtual int64_t read() const = 0;
};

class SystemTicker : public Ticker {
public:
    int64_t read() const override {
        return std::chrono::steady_clock::now().time_since_epoch().count();
    }
};
