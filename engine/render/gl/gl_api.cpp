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
    // args is a function parameter list in a declarator, it cannot be parenthesized.
#define NFSU_GL_LOAD(ret, name, args)                                                                         \
    name = reinterpret_cast<ret(NFSU_GL_CALL*) args>(loader(#name)); /* NOLINT(bugprone-macro-parentheses) */ \
    if (!name && !optional_symbol(#name)) {                          /* NOLINT(bugprone-macro-parentheses) */ \
        log_line("GL: Funktion %s fehlt", #name);                                                             \
        ok = false;                                                                                           \
    }
    NFSU_GL_FUNCTIONS(NFSU_GL_LOAD)
#undef NFSU_GL_LOAD
    return ok;
}

bool GlApi::gl_check(const char* where) const {
    bool clean = true;
    for (GLenum e = glGetError(); e != GL_NO_ERROR; e = glGetError()) {
        clean = false;
        log_line("GL-Fehler 0x%x bei %s", e, where);
    }
    return clean;
}

}  // namespace nfsu::render::gl
