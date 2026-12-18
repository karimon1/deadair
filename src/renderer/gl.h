// DEAD AIR - OpenGL 3.3 core function loader. Function pointers are resolved at runtime through
// SDL_GL_GetProcAddress, so no GLEW/glad dependency is required.
#pragma once

#include <GL/glcorearb.h>

#define DA_GL_FUNCS(X)                                                                                  \
    X(PFNGLGETSTRINGPROC, glGetString) X(PFNGLGETINTEGERVPROC, glGetIntegerv)                           \
    X(PFNGLGETERRORPROC, glGetError) X(PFNGLVIEWPORTPROC, glViewport) X(PFNGLCLEARPROC, glClear)        \
    X(PFNGLCLEARCOLORPROC, glClearColor) X(PFNGLENABLEPROC, glEnable) X(PFNGLDISABLEPROC, glDisable)    \
    X(PFNGLBLENDFUNCPROC, glBlendFunc) X(PFNGLDEPTHFUNCPROC, glDepthFunc)                               \
    X(PFNGLDEPTHMASKPROC, glDepthMask) X(PFNGLCULLFACEPROC, glCullFace)                                 \
    X(PFNGLFRONTFACEPROC, glFrontFace) X(PFNGLPOLYGONOFFSETPROC, glPolygonOffset)                       \
    X(PFNGLCOLORMASKPROC, glColorMask) X(PFNGLSCISSORPROC, glScissor) X(PFNGLREADPIXELSPROC, glReadPixels) X(PFNGLREADBUFFERPROC, glReadBuffer) \
    X(PFNGLGENBUFFERSPROC, glGenBuffers) X(PFNGLDELETEBUFFERSPROC, glDeleteBuffers)                     \
    X(PFNGLBINDBUFFERPROC, glBindBuffer) X(PFNGLBUFFERDATAPROC, glBufferData)                           \
    X(PFNGLBUFFERSUBDATAPROC, glBufferSubData) X(PFNGLGENVERTEXARRAYSPROC, glGenVertexArrays)           \
    X(PFNGLDELETEVERTEXARRAYSPROC, glDeleteVertexArrays) X(PFNGLBINDVERTEXARRAYPROC, glBindVertexArray) \
    X(PFNGLENABLEVERTEXATTRIBARRAYPROC, glEnableVertexAttribArray)                                      \
    X(PFNGLVERTEXATTRIBPOINTERPROC, glVertexAttribPointer) X(PFNGLDRAWARRAYSPROC, glDrawArrays)         \
    X(PFNGLDRAWELEMENTSPROC, glDrawElements) X(PFNGLCREATESHADERPROC, glCreateShader)                   \
    X(PFNGLSHADERSOURCEPROC, glShaderSource) X(PFNGLCOMPILESHADERPROC, glCompileShader)                 \
    X(PFNGLGETSHADERIVPROC, glGetShaderiv) X(PFNGLGETSHADERINFOLOGPROC, glGetShaderInfoLog)             \
    X(PFNGLDELETESHADERPROC, glDeleteShader) X(PFNGLCREATEPROGRAMPROC, glCreateProgram)                 \
    X(PFNGLATTACHSHADERPROC, glAttachShader) X(PFNGLLINKPROGRAMPROC, glLinkProgram)                     \
    X(PFNGLGETPROGRAMIVPROC, glGetProgramiv) X(PFNGLGETPROGRAMINFOLOGPROC, glGetProgramInfoLog)         \
    X(PFNGLDELETEPROGRAMPROC, glDeleteProgram) X(PFNGLUSEPROGRAMPROC, glUseProgram)                     \
    X(PFNGLGETUNIFORMLOCATIONPROC, glGetUniformLocation) X(PFNGLUNIFORM1IPROC, glUniform1i)             \
    X(PFNGLUNIFORM1FPROC, glUniform1f) X(PFNGLUNIFORM2FPROC, glUniform2f)                               \
    X(PFNGLUNIFORM3FPROC, glUniform3f) X(PFNGLUNIFORM4FPROC, glUniform4f)                               \
    X(PFNGLUNIFORM3FVPROC, glUniform3fv) X(PFNGLUNIFORM4FVPROC, glUniform4fv)                           \
    X(PFNGLUNIFORMMATRIX4FVPROC, glUniformMatrix4fv) X(PFNGLBINDATTRIBLOCATIONPROC, glBindAttribLocation) \
    X(PFNGLGENTEXTURESPROC, glGenTextures) X(PFNGLDELETETEXTURESPROC, glDeleteTextures)                 \
    X(PFNGLBINDTEXTUREPROC, glBindTexture) X(PFNGLTEXIMAGE2DPROC, glTexImage2D)                         \
    X(PFNGLTEXIMAGE3DPROC, glTexImage3D) X(PFNGLTEXSUBIMAGE3DPROC, glTexSubImage3D)                     \
    X(PFNGLTEXSUBIMAGE2DPROC, glTexSubImage2D) X(PFNGLTEXPARAMETERIPROC, glTexParameteri)               \
    X(PFNGLACTIVETEXTUREPROC, glActiveTexture) X(PFNGLGENERATEMIPMAPPROC, glGenerateMipmap)             \
    X(PFNGLPIXELSTOREIPROC, glPixelStorei) X(PFNGLGENFRAMEBUFFERSPROC, glGenFramebuffers)               \
    X(PFNGLDELETEFRAMEBUFFERSPROC, glDeleteFramebuffers) X(PFNGLBINDFRAMEBUFFERPROC, glBindFramebuffer) \
    X(PFNGLFRAMEBUFFERTEXTURE2DPROC, glFramebufferTexture2D)                                            \
    X(PFNGLCHECKFRAMEBUFFERSTATUSPROC, glCheckFramebufferStatus)                                        \
    X(PFNGLGENRENDERBUFFERSPROC, glGenRenderbuffers) X(PFNGLDELETERENDERBUFFERSPROC, glDeleteRenderbuffers) \
    X(PFNGLBINDRENDERBUFFERPROC, glBindRenderbuffer) X(PFNGLRENDERBUFFERSTORAGEPROC, glRenderbufferStorage) \
    X(PFNGLFRAMEBUFFERRENDERBUFFERPROC, glFramebufferRenderbuffer)                                      \
    X(PFNGLBLITFRAMEBUFFERPROC, glBlitFramebuffer)

namespace da::gl {
#define DA_GL_DECLARE(type, name) extern type name;
DA_GL_FUNCS(DA_GL_DECLARE)
#undef DA_GL_DECLARE
// Loads all entry points. Returns false and names the first missing function on failure.
bool load(void* (*getProc)(const char*), const char** missing);
}  // namespace da::gl

using namespace da::gl;  // GL calls read naturally: glDrawArrays(...)
