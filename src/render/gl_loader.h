#pragma once

// Minimal self-contained OpenGL 3.3 Core loader via glfwGetProcAddress (Windows/Cross-platform)
#include <GLFW/glfw3.h>
#include <cstddef>
#include <cstdint>

#ifndef APIENTRY
#define APIENTRY
#endif
#ifndef APIENTRYP
#define APIENTRYP APIENTRY *
#endif

typedef char GLchar;
typedef ptrdiff_t GLsizeiptr;
typedef ptrdiff_t GLintptr;

// Core OpenGL 3.3 constants not in Windows opengl32 gl.h (1.1)
#ifndef GL_ARRAY_BUFFER
#define GL_ARRAY_BUFFER                   0x8892
#define GL_ELEMENT_ARRAY_BUFFER           0x8893
#define GL_STATIC_DRAW                    0x88E4
#define GL_DYNAMIC_DRAW                   0x88E8
#define GL_FRAGMENT_SHADER                0x8B30
#define GL_VERTEX_SHADER                  0x8B31
#define GL_COMPILE_STATUS                 0x8B81
#define GL_LINK_STATUS                    0x8B82
#define GL_INFO_LOG_LENGTH                0x8B84
#define GL_TEXTURE0                       0x84C0
#define GL_CLAMP_TO_EDGE                  0x812F
#define GL_R32F                           0x822E
#define GL_RED                            0x1903
#endif
#ifndef GL_FRAMEBUFFER
#define GL_FRAMEBUFFER                    0x8D40
#define GL_READ_FRAMEBUFFER               0x8CA8
#define GL_DRAW_FRAMEBUFFER               0x8CA9
#define GL_RENDERBUFFER                   0x8D41
#define GL_COLOR_ATTACHMENT0              0x8CE0
#define GL_DEPTH_ATTACHMENT               0x8D00
#define GL_FRAMEBUFFER_COMPLETE           0x8CD5
#define GL_RGBA16F                        0x881A
#define GL_DEPTH_COMPONENT24              0x81A6
#define GL_PROGRAM_POINT_SIZE             0x8642
#endif

namespace glx {

using PFNGLGENVERTEXARRAYSPROC = void (APIENTRYP)(GLsizei, GLuint*);
using PFNGLBINDVERTEXARRAYPROC = void (APIENTRYP)(GLuint);
using PFNGLDELETEVERTEXARRAYSPROC = void (APIENTRYP)(GLsizei, const GLuint*);
using PFNGLGENBUFFERSPROC = void (APIENTRYP)(GLsizei, GLuint*);
using PFNGLBINDBUFFERPROC = void (APIENTRYP)(GLenum, GLuint);
using PFNGLBUFFERDATAPROC = void (APIENTRYP)(GLenum, GLsizeiptr, const void*, GLenum);
using PFNGLBUFFERSUBDATAPROC = void (APIENTRYP)(GLenum, GLintptr, GLsizeiptr, const void*);
using PFNGLDELETEBUFFERSPROC = void (APIENTRYP)(GLsizei, const GLuint*);
using PFNGLENABLEVERTEXATTRIBARRAYPROC = void (APIENTRYP)(GLuint);
using PFNGLVERTEXATTRIBPOINTERPROC = void (APIENTRYP)(GLuint, GLint, GLenum, GLboolean, GLsizei, const void*);
using PFNGLCREATESHADERPROC = GLuint (APIENTRYP)(GLenum);
using PFNGLSHADERSOURCEPROC = void (APIENTRYP)(GLuint, GLsizei, const GLchar* const*, const GLint*);
using PFNGLCOMPILESHADERPROC = void (APIENTRYP)(GLuint);
using PFNGLGETSHADERIVPROC = void (APIENTRYP)(GLuint, GLenum, GLint*);
using PFNGLGETSHADERINFOLOGPROC = void (APIENTRYP)(GLuint, GLsizei, GLsizei*, GLchar*);
using PFNGLDELETESHADERPROC = void (APIENTRYP)(GLuint);
using PFNGLCREATEPROGRAMPROC = GLuint (APIENTRYP)(void);
using PFNGLATTACHSHADERPROC = void (APIENTRYP)(GLuint, GLuint);
using PFNGLLINKPROGRAMPROC = void (APIENTRYP)(GLuint);
using PFNGLGETPROGRAMIVPROC = void (APIENTRYP)(GLuint, GLenum, GLint*);
using PFNGLGETPROGRAMINFOLOGPROC = void (APIENTRYP)(GLuint, GLsizei, GLsizei*, GLchar*);
using PFNGLUSEPROGRAMPROC = void (APIENTRYP)(GLuint);
using PFNGLDELETEPROGRAMPROC = void (APIENTRYP)(GLuint);
using PFNGLGETUNIFORMLOCATIONPROC = GLint (APIENTRYP)(GLuint, const GLchar*);
using PFNGLUNIFORM1IPROC = void (APIENTRYP)(GLint, GLint);
using PFNGLUNIFORM1FPROC = void (APIENTRYP)(GLint, GLfloat);
using PFNGLUNIFORM3FPROC = void (APIENTRYP)(GLint, GLfloat, GLfloat, GLfloat);
using PFNGLUNIFORM4FPROC = void (APIENTRYP)(GLint, GLfloat, GLfloat, GLfloat, GLfloat);
using PFNGLUNIFORMMATRIX4FVPROC = void (APIENTRYP)(GLint, GLsizei, GLboolean, const GLfloat*);
using PFNGLACTIVETEXTUREPROC = void (APIENTRYP)(GLenum);

using PFNGLGENFRAMEBUFFERSPROC = void (APIENTRYP)(GLsizei, GLuint*);
using PFNGLBINDFRAMEBUFFERPROC = void (APIENTRYP)(GLenum, GLuint);
using PFNGLDELETEFRAMEBUFFERSPROC = void (APIENTRYP)(GLsizei, const GLuint*);
using PFNGLFRAMEBUFFERTEXTURE2DPROC = void (APIENTRYP)(GLenum, GLenum, GLenum, GLuint, GLint);
using PFNGLCHECKFRAMEBUFFERSTATUSPROC = GLenum (APIENTRYP)(GLenum);
using PFNGLGENRENDERBUFFERSPROC = void (APIENTRYP)(GLsizei, GLuint*);
using PFNGLBINDRENDERBUFFERPROC = void (APIENTRYP)(GLenum, GLuint);
using PFNGLDELETERENDERBUFFERSPROC = void (APIENTRYP)(GLsizei, const GLuint*);
using PFNGLRENDERBUFFERSTORAGEMULTISAMPLEPROC = void (APIENTRYP)(GLenum, GLsizei, GLenum, GLsizei, GLsizei);
using PFNGLFRAMEBUFFERRENDERBUFFERPROC = void (APIENTRYP)(GLenum, GLenum, GLenum, GLuint);
using PFNGLBLITFRAMEBUFFERPROC = void (APIENTRYP)(GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum);
using PFNGLUNIFORM2FPROC = void (APIENTRYP)(GLint, GLfloat, GLfloat);
using PFNGLUNIFORM3FVPROC = void (APIENTRYP)(GLint, GLsizei, const GLfloat*);
using PFNGLUNIFORM4FVPROC = void (APIENTRYP)(GLint, GLsizei, const GLfloat*);

inline PFNGLGENVERTEXARRAYSPROC glGenVertexArrays = nullptr;
inline PFNGLBINDVERTEXARRAYPROC glBindVertexArray = nullptr;
inline PFNGLDELETEVERTEXARRAYSPROC glDeleteVertexArrays = nullptr;
inline PFNGLGENBUFFERSPROC glGenBuffers = nullptr;
inline PFNGLBINDBUFFERPROC glBindBuffer = nullptr;
inline PFNGLBUFFERDATAPROC glBufferData = nullptr;
inline PFNGLBUFFERSUBDATAPROC glBufferSubData = nullptr;
inline PFNGLDELETEBUFFERSPROC glDeleteBuffers = nullptr;
inline PFNGLENABLEVERTEXATTRIBARRAYPROC glEnableVertexAttribArray = nullptr;
inline PFNGLVERTEXATTRIBPOINTERPROC glVertexAttribPointer = nullptr;
inline PFNGLCREATESHADERPROC glCreateShader = nullptr;
inline PFNGLSHADERSOURCEPROC glShaderSource = nullptr;
inline PFNGLCOMPILESHADERPROC glCompileShader = nullptr;
inline PFNGLGETSHADERIVPROC glGetShaderiv = nullptr;
inline PFNGLGETSHADERINFOLOGPROC glGetShaderInfoLog = nullptr;
inline PFNGLDELETESHADERPROC glDeleteShader = nullptr;
inline PFNGLCREATEPROGRAMPROC glCreateProgram = nullptr;
inline PFNGLATTACHSHADERPROC glAttachShader = nullptr;
inline PFNGLLINKPROGRAMPROC glLinkProgram = nullptr;
inline PFNGLGETPROGRAMIVPROC glGetProgramiv = nullptr;
inline PFNGLGETPROGRAMINFOLOGPROC glGetProgramInfoLog = nullptr;
inline PFNGLUSEPROGRAMPROC glUseProgram = nullptr;
inline PFNGLDELETEPROGRAMPROC glDeleteProgram = nullptr;
inline PFNGLGETUNIFORMLOCATIONPROC glGetUniformLocation = nullptr;
inline PFNGLUNIFORM1IPROC glUniform1i = nullptr;
inline PFNGLUNIFORM1FPROC glUniform1f = nullptr;
inline PFNGLUNIFORM3FPROC glUniform3f = nullptr;
inline PFNGLUNIFORM4FPROC glUniform4f = nullptr;
inline PFNGLUNIFORMMATRIX4FVPROC glUniformMatrix4fv = nullptr;
inline PFNGLACTIVETEXTUREPROC glActiveTexture = nullptr;

inline PFNGLGENFRAMEBUFFERSPROC glGenFramebuffers = nullptr;
inline PFNGLBINDFRAMEBUFFERPROC glBindFramebuffer = nullptr;
inline PFNGLDELETEFRAMEBUFFERSPROC glDeleteFramebuffers = nullptr;
inline PFNGLFRAMEBUFFERTEXTURE2DPROC glFramebufferTexture2D = nullptr;
inline PFNGLCHECKFRAMEBUFFERSTATUSPROC glCheckFramebufferStatus = nullptr;
inline PFNGLGENRENDERBUFFERSPROC glGenRenderbuffers = nullptr;
inline PFNGLBINDRENDERBUFFERPROC glBindRenderbuffer = nullptr;
inline PFNGLDELETERENDERBUFFERSPROC glDeleteRenderbuffers = nullptr;
inline PFNGLRENDERBUFFERSTORAGEMULTISAMPLEPROC glRenderbufferStorageMultisample = nullptr;
inline PFNGLFRAMEBUFFERRENDERBUFFERPROC glFramebufferRenderbuffer = nullptr;
inline PFNGLBLITFRAMEBUFFERPROC glBlitFramebuffer = nullptr;
inline PFNGLUNIFORM2FPROC glUniform2f = nullptr;
inline PFNGLUNIFORM3FVPROC glUniform3fv = nullptr;
inline PFNGLUNIFORM4FVPROC glUniform4fv = nullptr;

inline bool loadGL33() {
    auto load = [](const char* name) { return reinterpret_cast<void*>(glfwGetProcAddress(name)); };
    glGenVertexArrays = reinterpret_cast<PFNGLGENVERTEXARRAYSPROC>(load("glGenVertexArrays"));
    glBindVertexArray = reinterpret_cast<PFNGLBINDVERTEXARRAYPROC>(load("glBindVertexArray"));
    glDeleteVertexArrays = reinterpret_cast<PFNGLDELETEVERTEXARRAYSPROC>(load("glDeleteVertexArrays"));
    glGenBuffers = reinterpret_cast<PFNGLGENBUFFERSPROC>(load("glGenBuffers"));
    glBindBuffer = reinterpret_cast<PFNGLBINDBUFFERPROC>(load("glBindBuffer"));
    glBufferData = reinterpret_cast<PFNGLBUFFERDATAPROC>(load("glBufferData"));
    glBufferSubData = reinterpret_cast<PFNGLBUFFERSUBDATAPROC>(load("glBufferSubData"));
    glDeleteBuffers = reinterpret_cast<PFNGLDELETEBUFFERSPROC>(load("glDeleteBuffers"));
    glEnableVertexAttribArray = reinterpret_cast<PFNGLENABLEVERTEXATTRIBARRAYPROC>(load("glEnableVertexAttribArray"));
    glVertexAttribPointer = reinterpret_cast<PFNGLVERTEXATTRIBPOINTERPROC>(load("glVertexAttribPointer"));
    glCreateShader = reinterpret_cast<PFNGLCREATESHADERPROC>(load("glCreateShader"));
    glShaderSource = reinterpret_cast<PFNGLSHADERSOURCEPROC>(load("glShaderSource"));
    glCompileShader = reinterpret_cast<PFNGLCOMPILESHADERPROC>(load("glCompileShader"));
    glGetShaderiv = reinterpret_cast<PFNGLGETSHADERIVPROC>(load("glGetShaderiv"));
    glGetShaderInfoLog = reinterpret_cast<PFNGLGETSHADERINFOLOGPROC>(load("glGetShaderInfoLog"));
    glDeleteShader = reinterpret_cast<PFNGLDELETESHADERPROC>(load("glDeleteShader"));
    glCreateProgram = reinterpret_cast<PFNGLCREATEPROGRAMPROC>(load("glCreateProgram"));
    glAttachShader = reinterpret_cast<PFNGLATTACHSHADERPROC>(load("glAttachShader"));
    glLinkProgram = reinterpret_cast<PFNGLLINKPROGRAMPROC>(load("glLinkProgram"));
    glGetProgramiv = reinterpret_cast<PFNGLGETPROGRAMIVPROC>(load("glGetProgramiv"));
    glGetProgramInfoLog = reinterpret_cast<PFNGLGETPROGRAMINFOLOGPROC>(load("glGetProgramInfoLog"));
    glUseProgram = reinterpret_cast<PFNGLUSEPROGRAMPROC>(load("glUseProgram"));
    glDeleteProgram = reinterpret_cast<PFNGLDELETEPROGRAMPROC>(load("glDeleteProgram"));
    glGetUniformLocation = reinterpret_cast<PFNGLGETUNIFORMLOCATIONPROC>(load("glGetUniformLocation"));
    glUniform1i = reinterpret_cast<PFNGLUNIFORM1IPROC>(load("glUniform1i"));
    glUniform1f = reinterpret_cast<PFNGLUNIFORM1FPROC>(load("glUniform1f"));
    glUniform3f = reinterpret_cast<PFNGLUNIFORM3FPROC>(load("glUniform3f"));
    glUniform4f = reinterpret_cast<PFNGLUNIFORM4FPROC>(load("glUniform4f"));
    glUniformMatrix4fv = reinterpret_cast<PFNGLUNIFORMMATRIX4FVPROC>(load("glUniformMatrix4fv"));
    glActiveTexture = reinterpret_cast<PFNGLACTIVETEXTUREPROC>(load("glActiveTexture"));
    glGenFramebuffers = reinterpret_cast<PFNGLGENFRAMEBUFFERSPROC>(load("glGenFramebuffers"));
    glBindFramebuffer = reinterpret_cast<PFNGLBINDFRAMEBUFFERPROC>(load("glBindFramebuffer"));
    glDeleteFramebuffers = reinterpret_cast<PFNGLDELETEFRAMEBUFFERSPROC>(load("glDeleteFramebuffers"));
    glFramebufferTexture2D = reinterpret_cast<PFNGLFRAMEBUFFERTEXTURE2DPROC>(load("glFramebufferTexture2D"));
    glCheckFramebufferStatus = reinterpret_cast<PFNGLCHECKFRAMEBUFFERSTATUSPROC>(load("glCheckFramebufferStatus"));
    glGenRenderbuffers = reinterpret_cast<PFNGLGENRENDERBUFFERSPROC>(load("glGenRenderbuffers"));
    glBindRenderbuffer = reinterpret_cast<PFNGLBINDRENDERBUFFERPROC>(load("glBindRenderbuffer"));
    glDeleteRenderbuffers = reinterpret_cast<PFNGLDELETERENDERBUFFERSPROC>(load("glDeleteRenderbuffers"));
    glRenderbufferStorageMultisample = reinterpret_cast<PFNGLRENDERBUFFERSTORAGEMULTISAMPLEPROC>(load("glRenderbufferStorageMultisample"));
    glFramebufferRenderbuffer = reinterpret_cast<PFNGLFRAMEBUFFERRENDERBUFFERPROC>(load("glFramebufferRenderbuffer"));
    glBlitFramebuffer = reinterpret_cast<PFNGLBLITFRAMEBUFFERPROC>(load("glBlitFramebuffer"));
    glUniform2f = reinterpret_cast<PFNGLUNIFORM2FPROC>(load("glUniform2f"));
    glUniform3fv = reinterpret_cast<PFNGLUNIFORM3FVPROC>(load("glUniform3fv"));
    glUniform4fv = reinterpret_cast<PFNGLUNIFORM4FVPROC>(load("glUniform4fv"));

    return glGenVertexArrays && glBindVertexArray && glGenBuffers && glCreateShader &&
           glCreateProgram && glUseProgram && glActiveTexture && glGenFramebuffers && glBlitFramebuffer;
}

} // namespace glx
