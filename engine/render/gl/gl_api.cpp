#include "render/gl/gl_api.h"

#include <cstring>

#include "core/log.h"

namespace nfsu::render::gl {
namespace {

bool optional_symbol(const char* name) {
    return std::strcmp(name, "glGetStringi") == 0;
}

}  // namespace

bool GlApi::load(void* (*loader)(const char*)) {
    bool ok = true;
#define NFSU_GL_LOAD(ret, name, args)                    \
    name = reinterpret_cast<ret(*) args>(loader(#name)); \
    if (!name && !optional_symbol(#name)) {              \
        log_line("GL: Funktion %s fehlt", #name);        \
        ok = false;                                      \
    }
    NFSU_GL_FUNCTIONS(NFSU_GL_LOAD)
#undef NFSU_GL_LOAD
    return ok;
}

bool GlApi::gl_check(const char* where, bool debug) const {
    if (!debug) return true;
    bool clean = true;
    for (GLenum e = glGetError(); e != GL_NO_ERROR; e = glGetError()) {
        clean = false;
        log_line("GL-Fehler 0x%x bei %s", e, where);
    }
    return clean;
}

}  // namespace nfsu::render::gl
