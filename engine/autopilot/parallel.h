#pragma once
// The probe runs of the drivers are independent of each other and only read: spread over several cores. Each writes its
// result to a place of its own and every thread computes with the precision of the caller, so the result does not
// depend on which thread takes which run.
#include <algorithm>
#include <atomic>
#include <thread>
#include <vector>

#include "core/float_unit.h"

namespace nfsu::autopilot {

constexpr unsigned kProbeThreads = 12;  // at most this many cores, 16 were no faster (NFS-6534)

// task(i) for i = 0 .. count - 1; returns when all are done.
template <class Task>
void parallel_probes(size_t count, const Task& task) {
    std::atomic<size_t> next{0};
    auto work = [&] {
        for (size_t i; (i = next++) < count;) task(i);
    };
    std::vector<std::thread> helpers;
    const unsigned threads = (std::min)(kProbeThreads, (std::max)(1u, std::thread::hardware_concurrency()));
    const FloatPrecision precision = float_precision();
    for (unsigned k = 1; k < threads; ++k)
        helpers.emplace_back([&work, precision] {
            set_float_precision(precision);
            work();
        });
    work();
    for (std::thread& t : helpers) t.join();
}

}  // namespace nfsu::autopilot
