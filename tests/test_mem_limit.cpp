// Prüft die harte Speichergrenze des Testprogramms (re/mem_limit.h, re-playbook HANDBUCH.md Abschnitt 18):
// Der Prozess steckt in einem Job Object mit JOB_OBJECT_LIMIT_PROCESS_MEMORY in der Höhe von NFSU_TEST_MEM_MB.
#include "platform/os.h"

#include <cstdlib>

#include "check.h"

namespace nfsu::test {

NFSU_TEST(memory_limit_job) {
    const char* env = std::getenv("NFSU_TEST_MEM_MB");
    unsigned long long mb = 4096;
    if (env && *env) mb = std::strtoull(env, nullptr, 10);
    if (mb == 0) {
        check(true, "Speichergrenze mit NFSU_TEST_MEM_MB=0 abgeschaltet, nichts zu prüfen");
        return;
    }
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION info = {};
    // Griff nullptr = der Job, in dem der aufrufende Prozess steckt (bei geschachtelten Jobs der innerste).
    const BOOL ok = QueryInformationJobObject(nullptr, JobObjectExtendedLimitInformation, &info, sizeof(info), nullptr);
    check(ok != FALSE, "Prozess steckt in einem Job Object");
    if (!ok) return;
    check((info.BasicLimitInformation.LimitFlags & JOB_OBJECT_LIMIT_PROCESS_MEMORY) != 0,
          "Job begrenzt den Speicher je Prozess");
    // Windows rundet auf ganze Seiten ab, im 32-Bit-Build wird 0xFFFFFFFF zu 0xFFFFF000 (Handbuch 18).
    const unsigned long long want =
        (mb << 20) > static_cast<SIZE_T>(-1) ? static_cast<unsigned long long>(static_cast<SIZE_T>(-1)) : (mb << 20);
    const unsigned long long got = info.ProcessMemoryLimit;
    check(got <= want && want - got < 4096, "Speichergrenze entspricht NFSU_TEST_MEM_MB");
}

}  // namespace nfsu::test
