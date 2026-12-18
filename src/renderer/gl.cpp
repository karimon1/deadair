#include "renderer/gl.h"

namespace da::gl {
#define DA_GL_DEFINE(type, name) type name = nullptr;
DA_GL_FUNCS(DA_GL_DEFINE)
#undef DA_GL_DEFINE

bool load(void* (*getProc)(const char*), const char** missing) {
#define DA_GL_LOAD(type, fn)                       \
    fn = reinterpret_cast<type>(getProc(#fn));     \
    if (!fn) {                                     \
        if (missing) *missing = #fn;               \
        return false;                              \
    }
    DA_GL_FUNCS(DA_GL_LOAD)
#undef DA_GL_LOAD
    return true;
}
}  // namespace da::gl
