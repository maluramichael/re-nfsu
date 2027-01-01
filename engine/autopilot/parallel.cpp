#include "autopilot/parallel.h"

#include <algorithm>

namespace nfsu::autopilot {

ProbeThreads::~ProbeThreads() {
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        stop_ = true;
    }
    wake_.notify_all();
    for (std::thread& t : helpers_) t.join();
}

void ProbeThreads::run_batch(size_t count, Call call, const void* task) {
    if (helpers_.empty()) {
        const unsigned threads = (std::min)(kProbeThreads, (std::max)(1u, std::thread::hardware_concurrency()));
        for (unsigned k = 1; k < threads; ++k) helpers_.emplace_back([this] { help(); });
    }
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        call_ = call;
        task_ = task;
        count_ = count;
        precision_ = float_precision();
        next_ = 0;
        ++batch_;
        working_ = unsigned(helpers_.size());
    }
    wake_.notify_all();
    try {
        take_tasks();
    } catch (...) {
        next_ = count_;  // the helpers take no further task
        wait_for_helpers();
        throw;
    }
    wait_for_helpers();
}

void ProbeThreads::wait_for_helpers() {
    // A helper that wakes late still takes part: the task must stay alive until every helper has left the batch.
    std::unique_lock<std::mutex> lock(mutex_);
    done_.wait(lock, [this] { return working_ == 0; });
}

void ProbeThreads::take_tasks() {
    for (size_t i = next_++; i < count_; i = next_++) call_(task_, i);
}

void ProbeThreads::help() {
    uint32_t seen = 0;
    for (;;) {
        {
            std::unique_lock<std::mutex> lock(mutex_);
            wake_.wait(lock, [&] { return stop_ || batch_ != seen; });
            if (stop_) return;
            seen = batch_;
        }
        set_float_precision(precision_);
        take_tasks();
        const std::lock_guard<std::mutex> lock(mutex_);
        if (--working_ == 0) done_.notify_one();
    }
}

}  // namespace nfsu::autopilot
