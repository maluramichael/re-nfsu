#pragma once
// The probe runs of the drivers are independent of each other and only read: spread over several cores. Each writes its
// result to a place of its own and every thread computes with the precision of the caller, so the result does not
// depend on which thread takes which run.
#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <thread>
#include <vector>

#include "core/float_unit.h"

namespace nfsu::autopilot {

constexpr unsigned kProbeThreads = 12;  // at most this many cores, 16 were no faster (NFS-6534)

// Helper threads that live as long as their planner. A planner probes four times in 0.2 s of driving; a new thread for
// each batch cost more than the probes on a busy machine (the std::thread of the v141_xp runtime waits until the new
// thread runs).
class ProbeThreads {
public:
    ProbeThreads() = default;
    ~ProbeThreads();
    ProbeThreads(const ProbeThreads&) = delete;
    ProbeThreads& operator=(const ProbeThreads&) = delete;
    ProbeThreads(ProbeThreads&&) = delete;
    ProbeThreads& operator=(ProbeThreads&&) = delete;

    // task(i) for i = 0 .. count - 1 on the calling thread and the helpers; returns when all are done. Only one thread
    // may call it at a time. An exception of a task on the calling thread leaves run once the helpers are out of the
    // batch, the remaining tasks do not run. One on a helper ends the program.
    template <class Task>
    void run(size_t count, const Task& task) {
        run_batch(count, [](const void* t, size_t i) { (*static_cast<const Task*>(t))(i); }, &task);
    }

private:
    using Call = void (*)(const void* task, size_t i);
    void run_batch(size_t count, Call call, const void* task);
    void take_tasks();
    void wait_for_helpers();
    void help();

    std::vector<std::thread> helpers_;  // started by the first batch
    std::mutex mutex_;
    std::condition_variable wake_;  // a new batch or the end
    std::condition_variable done_;  // the last helper has left the batch
    // The batch, set under mutex_ before the helpers wake.
    Call call_ = nullptr;
    const void* task_ = nullptr;
    size_t count_ = 0;
    FloatPrecision precision_{};
    std::atomic<size_t> next_{0};
    uint32_t batch_ = 0;    // counts the batches, a helper takes each once
    unsigned working_ = 0;  // helpers still in the batch
    bool stop_ = false;
};

}  // namespace nfsu::autopilot
