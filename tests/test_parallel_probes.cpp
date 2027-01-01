// The probe runs of the autopilot compute the same in every thread (autopilot/parallel.h).
#include <atomic>
#include <chrono>
#include <string>
#include <thread>
#include <vector>

#include "autopilot/parallel.h"
#include "check.h"
#include "core/float_unit.h"
#include "fpu24.h"

using namespace nfsu;
using nfsu::test::check;

// On Windows a new thread starts with the x87 unit at 53 bits. The probes then differed from the race at 24 bits, and
// which probe did depended on the thread that took it (NFS-6934).
NFSU_TEST(parallel_probes_precision) {
    const Fpu24 fpu;
    const FloatPrecision wanted = float_precision();
    constexpr size_t kTasks = 60;
    std::vector<char> same(kTasks, 0);
    std::vector<std::thread::id> threads(kTasks);
    autopilot::ProbeThreads probes;
    probes.run(kTasks, [&](size_t i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));  // long enough for the helpers to take some
        same[i] = float_precision() == wanted;
        threads[i] = std::this_thread::get_id();
    });
    int wrong = 0, helped = 0;
    for (size_t i = 0; i < kTasks; ++i) {
        wrong += !same[i];
        helped += threads[i] != std::this_thread::get_id();
    }
    check(wrong == 0, "every probe has the precision of the caller, wrong: " + std::to_string(wrong));
    check(helped > 0 || std::thread::hardware_concurrency() < 2, "helpers took " + std::to_string(helped));
}

// The helpers live on between the batches of a planner: every batch runs each of its tasks once, also when the one
// before was larger or smaller, and no helper still works on a batch when run returns.
NFSU_TEST(parallel_probes_batches) {
    autopilot::ProbeThreads probes;
    for (const size_t tasks : {size_t{40}, size_t{3}, size_t{0}, size_t{25}, size_t{1}}) {
        std::vector<std::atomic<int>> runs(tasks);
        probes.run(tasks, [&](size_t i) {
            std::this_thread::sleep_for(std::chrono::microseconds(200));
            ++runs[i];
        });
        int wrong = 0;
        for (const std::atomic<int>& r : runs) wrong += r.load() != 1;
        check(wrong == 0, std::to_string(tasks) + " tasks, not run exactly once: " + std::to_string(wrong));
    }
}
