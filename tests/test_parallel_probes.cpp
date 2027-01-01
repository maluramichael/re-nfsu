// The probe runs of the autopilot compute the same in every thread (autopilot/parallel.h).
#include <atomic>
#include <chrono>
#include <stdexcept>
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

namespace {

void check_batch(autopilot::ProbeThreads& probes, size_t tasks) {
    const FloatPrecision wanted = float_precision();
    std::vector<std::atomic<int>> runs(tasks);
    std::atomic<int> other_precision{0};
    probes.run(tasks, [&](size_t i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));  // long enough for the helpers to take some
        ++runs[i];
        if (!(float_precision() == wanted)) ++other_precision;
    });
    int wrong = 0;
    for (const std::atomic<int>& r : runs) wrong += r.load() != 1;
    check(wrong == 0, std::to_string(tasks) + " tasks, not run exactly once: " + std::to_string(wrong));
    check(other_precision == 0, std::to_string(tasks) + " tasks, not at the precision of the caller: " +
                                    std::to_string(other_precision.load()));
}

}  // namespace

// The helpers live on between the batches of a planner: every batch runs each of its tasks once, also when the one
// before was larger or smaller, and no helper still works on a batch when run returns. The caller's precision changes
// between batches (a Direct3D device made after the first probe), so each batch has to hand it over again.
NFSU_TEST(parallel_probes_batches) {
    autopilot::ProbeThreads probes;
    bool at_24_bits = false;
    for (const size_t tasks : {size_t{40}, size_t{25}, size_t{3}, size_t{0}, size_t{40}, size_t{1}}) {
        if (at_24_bits) {
            const Fpu24 fpu;
            check_batch(probes, tasks);
        } else {
            check_batch(probes, tasks);
        }
        at_24_bits = !at_24_bits;
    }
}

// A task that throws on the calling thread: run waits for the helpers before the exception leaves it, since they call
// the task and its captures, and hands out no further tasks.
NFSU_TEST(parallel_probes_exception) {
    constexpr size_t kTasks = 1000;
    const std::thread::id caller = std::this_thread::get_id();
    std::atomic<int> started{0}, ended{0};
    autopilot::ProbeThreads probes;
    bool thrown = false;
    try {
        probes.run(kTasks, [&](size_t) {
            ++started;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            ++ended;
            if (std::this_thread::get_id() == caller) throw std::runtime_error("probe failed");
        });
    } catch (const std::runtime_error&) {
        thrown = true;
    }
    const int at_return = started;
    check(thrown, "the exception of the task leaves run");
    check(ended == at_return, "helpers still in a task when run returned: " + std::to_string(at_return - ended));
    check(at_return < static_cast<int>(kTasks), "tasks after the exception: " + std::to_string(at_return));
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    check(started == at_return, "tasks begun after run returned: " + std::to_string(started - at_return));
    // The helpers still take the next batch. One still in the old batch would leave this one for ever.
    if (ended == started) check_batch(probes, 25);
}
