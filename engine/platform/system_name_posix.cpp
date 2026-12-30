#include "platform/system_name.h"

#include <sys/utsname.h>

namespace nfsu {

std::string system_name() {
    utsname info = {};
    if (uname(&info) != 0) return "unknown system";
    return std::string(info.sysname) + " " + info.release + " " + info.machine;
}

}  // namespace nfsu
