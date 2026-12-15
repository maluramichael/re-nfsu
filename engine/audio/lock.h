#pragma once
// Sperre für Mischer und Tonfaden. Unter Windows bewusst CRITICAL_SECTION statt SRW-Sperren (die gibt es erst ab
// Vista), sonst std::mutex.
#ifdef _WIN32
#include <windows.h>
#else
#include <mutex>
#endif

namespace nfsu::audio {

class CriticalSection {
public:
#ifdef _WIN32
    CriticalSection() { InitializeCriticalSection(&cs_); }
    ~CriticalSection() { DeleteCriticalSection(&cs_); }
    void lock() { EnterCriticalSection(&cs_); }
    void unlock() { LeaveCriticalSection(&cs_); }
#else
    void lock() { mutex_.lock(); }
    void unlock() { mutex_.unlock(); }
#endif
    CriticalSection(const CriticalSection&) = delete;
    CriticalSection& operator=(const CriticalSection&) = delete;
#ifndef _WIN32
    CriticalSection() = default;
#endif

private:
#ifdef _WIN32
    CRITICAL_SECTION cs_;
#else
    std::mutex mutex_;
#endif
};

class ScopedLock {
public:
    explicit ScopedLock(CriticalSection& cs) : cs_(cs) { cs_.lock(); }
    ~ScopedLock() { cs_.unlock(); }
    ScopedLock(const ScopedLock&) = delete;
    ScopedLock& operator=(const ScopedLock&) = delete;

private:
    CriticalSection& cs_;
};

}  // namespace nfsu::audio
