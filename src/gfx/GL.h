#pragma once

// OpenGL access shared by desktop (GL 3.3 core) and Android (GLES 3.0).
// The engine only uses the common subset of the two APIs.
//
// Desktop: types/enums come from the Khronos header; each function is a pointer resolved
// at runtime and exposed under its standard name. Android: linked directly against GLESv3.

#include "core/Platform.h"

#if defined(AW_GLES)
#include <GLES3/gl3.h>
#include <GLES2/gl2ext.h>

namespace ashwa::gl {
using ProcLoader = void* (*)(const char* name);
inline bool load(ProcLoader) { return true; }
}  // namespace ashwa::gl

#else
#include <GL/glcorearb.h>

#define AW_GL_FUNCTIONS(X)                                                                     \
    X(PFNGLGETSTRINGPROC, glGetString)                                                         \
    X(PFNGLGETERRORPROC, glGetError)                                                           \
    X(PFNGLVIEWPORTPROC, glViewport)                                                           \
    X(PFNGLCLEARPROC, glClear)                                                                 \
    X(PFNGLCLEARCOLORPROC, glClearColor)                                                       \
    X(PFNGLENABLEPROC, glEnable)                                                               \
    X(PFNGLDISABLEPROC, glDisable)                                                             \
    X(PFNGLBLENDFUNCPROC, glBlendFunc)                                                         \
    X(PFNGLDEPTHFUNCPROC, glDepthFunc)                                                         \
    X(PFNGLDEPTHMASKPROC, glDepthMask)                                                         \
    X(PFNGLCULLFACEPROC, glCullFace)                                                           \
    X(PFNGLPOLYGONOFFSETPROC, glPolygonOffset)                                                 \
    X(PFNGLDRAWARRAYSPROC, glDrawArrays)                                                       \
    X(PFNGLDRAWARRAYSINSTANCEDPROC, glDrawArraysInstanced)                                     \
    X(PFNGLDRAWELEMENTSINSTANCEDPROC, glDrawElementsInstanced)                                 \
    X(PFNGLREADPIXELSPROC, glReadPixels)                                                       \
    X(PFNGLPIXELSTOREIPROC, glPixelStorei)                                                     \
    X(PFNGLGENTEXTURESPROC, glGenTextures)                                                     \
    X(PFNGLDELETETEXTURESPROC, glDeleteTextures)                                               \
    X(PFNGLBINDTEXTUREPROC, glBindTexture)                                                     \
    X(PFNGLTEXIMAGE2DPROC, glTexImage2D)                                                       \
    X(PFNGLTEXPARAMETERIPROC, glTexParameteri)                                                 \
    X(PFNGLACTIVETEXTUREPROC, glActiveTexture)                                                 \
    X(PFNGLGENFRAMEBUFFERSPROC, glGenFramebuffers)                                             \
    X(PFNGLDELETEFRAMEBUFFERSPROC, glDeleteFramebuffers)                                       \
    X(PFNGLBINDFRAMEBUFFERPROC, glBindFramebuffer)                                             \
    X(PFNGLFRAMEBUFFERTEXTURE2DPROC, glFramebufferTexture2D)                                   \
    X(PFNGLCHECKFRAMEBUFFERSTATUSPROC, glCheckFramebufferStatus)                               \
    X(PFNGLDRAWBUFFERSPROC, glDrawBuffers)                                                     \
    X(PFNGLBLITFRAMEBUFFERPROC, glBlitFramebuffer)                                             \
    X(PFNGLGETINTEGERVPROC, glGetIntegerv)                                                     \
    X(PFNGLGETSTRINGIPROC, glGetStringi)                                                       \
    X(PFNGLCOLORMASKPROC, glColorMask)                                                         \
    X(PFNGLREADBUFFERPROC, glReadBuffer)                                                       \
    X(PFNGLGENBUFFERSPROC, glGenBuffers)                                                       \
    X(PFNGLDELETEBUFFERSPROC, glDeleteBuffers)                                                 \
    X(PFNGLBINDBUFFERPROC, glBindBuffer)                                                       \
    X(PFNGLBUFFERDATAPROC, glBufferData)                                                       \
    X(PFNGLBUFFERSUBDATAPROC, glBufferSubData)                                                 \
    X(PFNGLGENVERTEXARRAYSPROC, glGenVertexArrays)                                             \
    X(PFNGLDELETEVERTEXARRAYSPROC, glDeleteVertexArrays)                                       \
    X(PFNGLBINDVERTEXARRAYPROC, glBindVertexArray)                                             \
    X(PFNGLENABLEVERTEXATTRIBARRAYPROC, glEnableVertexAttribArray)                             \
    X(PFNGLVERTEXATTRIBPOINTERPROC, glVertexAttribPointer)                                     \
    X(PFNGLVERTEXATTRIBDIVISORPROC, glVertexAttribDivisor)                                     \
    X(PFNGLCREATESHADERPROC, glCreateShader)                                                   \
    X(PFNGLDELETESHADERPROC, glDeleteShader)                                                   \
    X(PFNGLSHADERSOURCEPROC, glShaderSource)                                                   \
    X(PFNGLCOMPILESHADERPROC, glCompileShader)                                                 \
    X(PFNGLGETSHADERIVPROC, glGetShaderiv)                                                     \
    X(PFNGLGETSHADERINFOLOGPROC, glGetShaderInfoLog)                                           \
    X(PFNGLCREATEPROGRAMPROC, glCreateProgram)                                                 \
    X(PFNGLDELETEPROGRAMPROC, glDeleteProgram)                                                 \
    X(PFNGLATTACHSHADERPROC, glAttachShader)                                                   \
    X(PFNGLLINKPROGRAMPROC, glLinkProgram)                                                     \
    X(PFNGLGETPROGRAMIVPROC, glGetProgramiv)                                                   \
    X(PFNGLGETPROGRAMINFOLOGPROC, glGetProgramInfoLog)                                         \
    X(PFNGLUSEPROGRAMPROC, glUseProgram)                                                       \
    X(PFNGLGETUNIFORMLOCATIONPROC, glGetUniformLocation)                                       \
    X(PFNGLUNIFORM1IPROC, glUniform1i)                                                         \
    X(PFNGLUNIFORM1FPROC, glUniform1f)                                                         \
    X(PFNGLUNIFORM2FPROC, glUniform2f)                                                         \
    X(PFNGLUNIFORM3FPROC, glUniform3f)                                                         \
    X(PFNGLUNIFORM4FPROC, glUniform4f)                                                         \
    X(PFNGLUNIFORM3FVPROC, glUniform3fv)                                                       \
    X(PFNGLUNIFORM4FVPROC, glUniform4fv)                                                       \
    X(PFNGLUNIFORMMATRIX4FVPROC, glUniformMatrix4fv) \
    X(PFNGLTEXSUBIMAGE2DPROC, glTexSubImage2D) \
    X(PFNGLGENERATEMIPMAPPROC, glGenerateMipmap) \
    X(PFNGLTEXPARAMETERFPROC, glTexParameterf) \
    X(PFNGLDRAWELEMENTSPROC, glDrawElements) \
    X(PFNGLBLENDFUNCSEPARATEPROC, glBlendFuncSeparate) \
    X(PFNGLUNIFORM2FVPROC, glUniform2fv) \
    X(PFNGLUNIFORM1FVPROC, glUniform1fv) \
    X(PFNGLSCISSORPROC, glScissor) \
    X(PFNGLBLENDEQUATIONPROC, glBlendEquation)

#define AW_GL_DECLARE(type, name) extern type aw_##name;
AW_GL_FUNCTIONS(AW_GL_DECLARE)
#undef AW_GL_DECLARE

// Route standard names to our pointers.
#define glGetString aw_glGetString
#define glGetError aw_glGetError
#define glViewport aw_glViewport
#define glClear aw_glClear
#define glClearColor aw_glClearColor
#define glEnable aw_glEnable
#define glDisable aw_glDisable
#define glBlendFunc aw_glBlendFunc
#define glDepthFunc aw_glDepthFunc
#define glDepthMask aw_glDepthMask
#define glCullFace aw_glCullFace
#define glPolygonOffset aw_glPolygonOffset
#define glDrawArrays aw_glDrawArrays
#define glDrawArraysInstanced aw_glDrawArraysInstanced
#define glDrawElementsInstanced aw_glDrawElementsInstanced
#define glReadPixels aw_glReadPixels
#define glPixelStorei aw_glPixelStorei
#define glGenTextures aw_glGenTextures
#define glDeleteTextures aw_glDeleteTextures
#define glBindTexture aw_glBindTexture
#define glTexImage2D aw_glTexImage2D
#define glTexParameteri aw_glTexParameteri
#define glActiveTexture aw_glActiveTexture
#define glGenFramebuffers aw_glGenFramebuffers
#define glDeleteFramebuffers aw_glDeleteFramebuffers
#define glBindFramebuffer aw_glBindFramebuffer
#define glFramebufferTexture2D aw_glFramebufferTexture2D
#define glCheckFramebufferStatus aw_glCheckFramebufferStatus
#define glDrawBuffers aw_glDrawBuffers
#define glBlitFramebuffer aw_glBlitFramebuffer
#define glGetIntegerv aw_glGetIntegerv
#define glGetStringi aw_glGetStringi
#define glColorMask aw_glColorMask
#define glReadBuffer aw_glReadBuffer
#define glGenBuffers aw_glGenBuffers
#define glDeleteBuffers aw_glDeleteBuffers
#define glBindBuffer aw_glBindBuffer
#define glBufferData aw_glBufferData
#define glBufferSubData aw_glBufferSubData
#define glGenVertexArrays aw_glGenVertexArrays
#define glDeleteVertexArrays aw_glDeleteVertexArrays
#define glBindVertexArray aw_glBindVertexArray
#define glEnableVertexAttribArray aw_glEnableVertexAttribArray
#define glVertexAttribPointer aw_glVertexAttribPointer
#define glVertexAttribDivisor aw_glVertexAttribDivisor
#define glCreateShader aw_glCreateShader
#define glDeleteShader aw_glDeleteShader
#define glShaderSource aw_glShaderSource
#define glCompileShader aw_glCompileShader
#define glGetShaderiv aw_glGetShaderiv
#define glGetShaderInfoLog aw_glGetShaderInfoLog
#define glCreateProgram aw_glCreateProgram
#define glDeleteProgram aw_glDeleteProgram
#define glAttachShader aw_glAttachShader
#define glLinkProgram aw_glLinkProgram
#define glGetProgramiv aw_glGetProgramiv
#define glGetProgramInfoLog aw_glGetProgramInfoLog
#define glUseProgram aw_glUseProgram
#define glGetUniformLocation aw_glGetUniformLocation
#define glUniform1i aw_glUniform1i
#define glUniform1f aw_glUniform1f
#define glUniform2f aw_glUniform2f
#define glUniform3f aw_glUniform3f
#define glUniform4f aw_glUniform4f
#define glUniform3fv aw_glUniform3fv
#define glUniform4fv aw_glUniform4fv
#define glUniformMatrix4fv aw_glUniformMatrix4fv
#define glTexSubImage2D aw_glTexSubImage2D
#define glGenerateMipmap aw_glGenerateMipmap
#define glTexParameterf aw_glTexParameterf
#define glDrawElements aw_glDrawElements
#define glBlendFuncSeparate aw_glBlendFuncSeparate
#define glUniform2fv aw_glUniform2fv
#define glUniform1fv aw_glUniform1fv
#define glScissor aw_glScissor
#define glBlendEquation aw_glBlendEquation

namespace ashwa::gl {

using ProcLoader = void* (*)(const char* name);

/// Resolves every function in AW_GL_FUNCTIONS. Returns false if any is missing.
bool load(ProcLoader loader);

}  // namespace ashwa::gl

#endif  // AW_GLES
