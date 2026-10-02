// compat.h - Compatibility layer for older/broken compilers
#ifndef COMPAT_H
#define COMPAT_H

#include <windows.h>
#include <process.h>
#include <cstdint>
#include <functional>

// Minimal mutex implementation using Windows API
namespace std {

class mutex {
private:
    CRITICAL_SECTION cs;
public:
    mutex() { InitializeCriticalSection(&cs); }
    ~mutex() { DeleteCriticalSection(&cs); }
    void lock() { EnterCriticalSection(&cs); }
    void unlock() { LeaveCriticalSection(&cs); }
    bool try_lock() { return TryEnterCriticalSection(&cs) != 0; }
};

template<typename Mutex>
class lock_guard {
private:
    Mutex& m;
public:
    explicit lock_guard(Mutex& mutex) : m(mutex) { m.lock(); }
    ~lock_guard() { m.unlock(); }
    lock_guard(const lock_guard&) = delete;
    lock_guard& operator=(const lock_guard&) = delete;
};

namespace this_thread {
    inline void yield() { Sleep(0); }
    
    struct thread_id_type {
        uint32_t id;
        thread_id_type() : id(GetCurrentThreadId()) {}
        bool operator==(const thread_id_type& other) const { return id == other.id; }
        bool operator!=(const thread_id_type& other) const { return id != other.id; }
    };
    
    inline thread_id_type get_id() { return thread_id_type(); }
}

class thread {
private:
    HANDLE handle;
    std::function<void()>* func;
    
    static unsigned __stdcall thread_proc(void* arg) {
        auto* f = static_cast<std::function<void()>*>(arg);
        (*f)();
        delete f;
        return 0;
    }
    
public:
    using id = this_thread::thread_id_type;
    
    thread() : handle(nullptr), func(nullptr) {}
    
    template<typename F>
    explicit thread(F&& f) : func(new std::function<void()>(std::forward<F>(f))) {
        handle = reinterpret_cast<HANDLE>(_beginthreadex(nullptr, 0, thread_proc, func, 0, nullptr));
    }
    
    ~thread() {
        if (handle) {
            CloseHandle(handle);
        }
    }
    
    thread(thread&& other) : handle(other.handle), func(other.func) {
        other.handle = nullptr;
        other.func = nullptr;
    }
    
    thread& operator=(thread&& other) {
        if (this != &other) {
            if (handle) CloseHandle(handle);
            handle = other.handle;
            func = other.func;
            other.handle = nullptr;
            other.func = nullptr;
        }
        return *this;
    }
    
    void join() {
        if (handle) {
            WaitForSingleObject(handle, INFINITE);
        }
    }
    
    static unsigned int hardware_concurrency() {
        SYSTEM_INFO sysinfo;
        GetSystemInfo(&sysinfo);
        return sysinfo.dwNumberOfProcessors;
    }
    
    thread(const thread&) = delete;
    thread& operator=(const thread&) = delete;
};

} // namespace std

// Add hash specialization
namespace std {
    template<>
    struct hash<std::this_thread::thread_id_type> {
        size_t operator()(const std::this_thread::thread_id_type& tid) const {
            return std::hash<uint32_t>{}(tid.id);
        }
    };
}

#endif // COMPAT_H
