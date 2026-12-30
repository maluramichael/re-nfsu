#include "platform/system_name.h"

#include "platform/os.h"

namespace nfsu {

std::string system_name() {
    // RtlGetVersion: GetVersionEx says 6.2 on Windows 10 and 11 to a program without a manifest that names them.
    using RtlGetVersion = LONG(WINAPI*)(OSVERSIONINFOW*);
    const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    // NOLINTNEXTLINE(bugprone-casting-through-void): through void* for GetProcAddress, otherwise C4191
    const auto get = reinterpret_cast<RtlGetVersion>(reinterpret_cast<void*>(GetProcAddress(ntdll, "RtlGetVersion")));
    OSVERSIONINFOW v = {};
    v.dwOSVersionInfoSize = sizeof(v);
    if (!get || get(&v) != 0) return "Windows";
    return "Windows " + std::to_string(v.dwMajorVersion) + "." + std::to_string(v.dwMinorVersion) + "." +
           std::to_string(v.dwBuildNumber);
}

}  // namespace nfsu
