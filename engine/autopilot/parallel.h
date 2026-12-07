#pragma once
// Die Probefahrten der Fahrer sind voneinander unabhängig und lesen nur: auf mehrere Kerne verteilt. Jede schreibt
// ihr Ergebnis an ihren Platz, der Lauf hängt deshalb nicht von der Reihenfolge der Threads ab.
#include <algorithm>
#include <atomic>
#include <thread>
#include <vector>

namespace nfsu::autopilot {

constexpr unsigned kProbeThreads = 6;  // höchstens so viele Kerne

// task(i) für i = 0 .. count - 1; kehrt zurück, wenn alle fertig sind.
template <class Task>
void parallel_probes(size_t count, const Task& task) {
    std::atomic<size_t> next{0};
    auto work = [&] {
        for (size_t i; (i = next++) < count;) task(i);
    };
    std::vector<std::thread> helpers;
    const unsigned threads = (std::min)(kProbeThreads, (std::max)(1u, std::thread::hardware_concurrency()));
    for (unsigned k = 1; k < threads; ++k) helpers.emplace_back(work);
    work();
    for (std::thread& t : helpers) t.join();
}

}  // namespace nfsu::autopilot
