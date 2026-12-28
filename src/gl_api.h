#pragma once

#include <GL/glcorearb.h>
#include <string>

// X(type, name)
#define PS_GL_FUNCS(X)                                                          \
    X(PFNGLGETSTRINGPROC, glGetString)                                         \
    X(PFNGLGETERRORPROC, glGetError)                                           \
    X(PFNGLENABLEPROC, glEnable)                                               \
    X(PFNGLDISABLEPROC, glDisable)                                             \
    X(PFNGLBLENDFUNCPROC, glBlendFunc)                                         \
    X(PFNGLVIEWPORTPROC, glViewport)                                           \
    X(PFNGLSCISSORPROC, glScissor)                                             \
    X(PFNGLCLEARCOLORPROC, glClearColor)                                       \
    X(PFNGLCLEARPROC, glClear)                                                 \
    X(PFNGLFINISHPROC, glFinish)                                               \
    X(PFNGLREADPIXELSPROC, glReadPixels)                                       \
    X(PFNGLPIXELSTOREIPROC, glPixelStorei)                                     \
    X(PFNGLCREATESHADERPROC, glCreateShader)                                   \
    X(PFNGLSHADERSOURCEPROC, glShaderSource)                                   \
    X(PFNGLCOMPILESHADERPROC, glCompileShader)                                 \
    X(PFNGLGETSHADERIVPROC, glGetShaderiv)                                     \
    X(PFNGLGETSHADERINFOLOGPROC, glGetShaderInfoLog)                           \
    X(PFNGLCREATEPROGRAMPROC, glCreateProgram)                                 \
    X(PFNGLATTACHSHADERPROC, glAttachShader)                                   \
    X(PFNGLLINKPROGRAMPROC, glLinkProgram)                                     \
    X(PFNGLGETPROGRAMIVPROC, glGetProgramiv)                                   \
    X(PFNGLGETPROGRAMINFOLOGPROC, glGetProgramInfoLog)                         \
    X(PFNGLUSEPROGRAMPROC, glUseProgram)                                       \
    X(PFNGLDELETESHADERPROC, glDeleteShader)                                   \
    X(PFNGLDELETEPROGRAMPROC, glDeleteProgram)                                 \
    X(PFNGLGETUNIFORMLOCATIONPROC, glGetUniformLocation)                       \
    X(PFNGLUNIFORM1IPROC, glUniform1i)                                         \
    X(PFNGLUNIFORM1UIPROC, glUniform1ui)                                        \
    X(PFNGLUNIFORM1FPROC, glUniform1f)                                         \
    X(PFNGLUNIFORM2FPROC, glUniform2f)                                         \
    X(PFNGLUNIFORM2IVPROC, glUniform2iv)                                       \
    X(PFNGLUNIFORM3FPROC, glUniform3f)                                         \
    X(PFNGLUNIFORM4FPROC, glUniform4f)                                         \
    X(PFNGLUNIFORM4FVPROC, glUniform4fv)                                       \
    X(PFNGLUNIFORMMATRIX4FVPROC, glUniformMatrix4fv)                           \
    X(PFNGLGENBUFFERSPROC, glGenBuffers)                                       \
    X(PFNGLBINDBUFFERPROC, glBindBuffer)                                       \
    X(PFNGLBUFFERDATAPROC, glBufferData)                                       \
    X(PFNGLBUFFERSUBDATAPROC, glBufferSubData)                                 \
    X(PFNGLDELETEBUFFERSPROC, glDeleteBuffers)                                 \
    X(PFNGLBINDBUFFERBASEPROC, glBindBufferBase)                               \
    X(PFNGLCLEARBUFFERDATAPROC, glClearBufferData)                             \
    X(PFNGLGETBUFFERSUBDATAPROC, glGetBufferSubData)                           \
    X(PFNGLGENVERTEXARRAYSPROC, glGenVertexArrays)                             \
    X(PFNGLBINDVERTEXARRAYPROC, glBindVertexArray)                             \
    X(PFNGLDELETEVERTEXARRAYSPROC, glDeleteVertexArrays)                       \
    X(PFNGLVERTEXATTRIBPOINTERPROC, glVertexAttribPointer)                     \
    X(PFNGLENABLEVERTEXATTRIBARRAYPROC, glEnableVertexAttribArray)            \
    X(PFNGLDISABLEVERTEXATTRIBARRAYPROC, glDisableVertexAttribArray)          \
    X(PFNGLDRAWARRAYSPROC, glDrawArrays)                                       \
    X(PFNGLGENTEXTURESPROC, glGenTextures)                                     \
    X(PFNGLBINDTEXTUREPROC, glBindTexture)                                     \
    X(PFNGLTEXIMAGE2DPROC, glTexImage2D)                                       \
    X(PFNGLTEXPARAMETERIPROC, glTexParameteri)                                 \
    X(PFNGLDELETETEXTURESPROC, glDeleteTextures)                               \
    X(PFNGLACTIVETEXTUREPROC, glActiveTexture)                                 \
    X(PFNGLGENFRAMEBUFFERSPROC, glGenFramebuffers)                             \
    X(PFNGLBINDFRAMEBUFFERPROC, glBindFramebuffer)                             \
    X(PFNGLFRAMEBUFFERTEXTURE2DPROC, glFramebufferTexture2D)                   \
    X(PFNGLCHECKFRAMEBUFFERSTATUSPROC, glCheckFramebufferStatus)               \
    X(PFNGLDELETEFRAMEBUFFERSPROC, glDeleteFramebuffers)                       \
    X(PFNGLGENRENDERBUFFERSPROC, glGenRenderbuffers)                           \
    X(PFNGLBINDRENDERBUFFERPROC, glBindRenderbuffer)                           \
    X(PFNGLRENDERBUFFERSTORAGEPROC, glRenderbufferStorage)                     \
    X(PFNGLBLITFRAMEBUFFERPROC, glBlitFramebuffer)                             \
    X(PFNGLDISPATCHCOMPUTEPROC, glDispatchCompute)                             \
    X(PFNGLMEMORYBARRIERPROC, glMemoryBarrier)

#define PS_DECLARE(type, name) extern type name;
PS_GL_FUNCS(PS_DECLARE)
#undef PS_DECLARE

// Loads every entry point above through SDL_GL_GetProcAddress.
// Returns true on success; on failure `err` lists the missing symbols.
bool glApiLoad(std::string& err);