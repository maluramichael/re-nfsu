// Äußeres Zeitlimit für den ganzen Testlauf: ein hängender Fall beendet den Prozess mit Code 124, statt Stunden zu
// warten. NFSU_TEST_TIMEOUT_S in Sekunden, Vorgabe 1800 (voller Lauf rund 7 Minuten, mit ASan länger), 0 schaltet ab.
// Welcher Fall hing, steht in der letzten Zeile "== <name>" davor.
#include <windows.h>

#include <cstdio>
#include <cstdlib>

namespace {

DWORD WINAPI watch(void* seconds) {
    const auto limit = static_cast<DWORD>(reinterpret_cast<ULONG_PTR>(seconds));
    Sleep(limit * 1000);
    std::printf("\nFAIL Zeitlimit von %lu s überschritten, Testlauf abgebrochen\n", limit);
    std::fflush(stdout);
    TerminateProcess(GetCurrentProcess(), 124);
    return 0;
}

const bool started = [] {
    const char* env = std::getenv("NFSU_TEST_TIMEOUT_S");
    const ULONG_PTR seconds = env && *env ? std::strtoul(env, nullptr, 10) : 1800;
    if (seconds == 0) return false;
    const HANDLE thread = CreateThread(nullptr, 0, watch, reinterpret_cast<void*>(seconds), 0, nullptr);
    if (thread) CloseHandle(thread);
    return thread != nullptr;
}();

}  // namespace
