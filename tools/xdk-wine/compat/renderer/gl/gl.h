// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// The OpenGL the renderer uses, and nothing more: the types, the constants and
// the functions it calls, loaded through the context's own loader
// (SDL_GL_GetProcAddress). A generated loader (glad) would declare thousands
// of functions the renderer never calls; this list is the renderer's real
// dependency on GL, kept to OpenGL 4.1 core so the same code runs on macOS, and to what OpenGL ES
// 3.2 also has (Android), but for the few OPENRAC_GL_DESKTOP_FUNCTIONS below.
// Optional compute/storage entry points enable GPU probe selection on capable contexts.
//
// The functions live in namespace openrac::gl under their GL names, so a
// renderer source says `using namespace openrac::gl;` and calls glClear(...)
// as GL code always looks; nothing is declared in the global namespace, so the
// system's GL headers never collide with it.

#pragma once

#include <cstddef>
#include <string>

// The calling convention of GL entry points: __stdcall on 32-bit Windows, the default elsewhere.
#define OPENRAC_GLAPI

namespace openrac { namespace gl {

// The GL scalar types, with the widths the GL specification gives them (documented).
typedef unsigned int GLenum;
typedef unsigned char GLboolean;
typedef unsigned int GLbitfield;
typedef int GLint;
typedef int GLsizei;
typedef unsigned int GLuint;
typedef float GLfloat;
typedef double GLdouble;
typedef char GLchar;
typedef unsigned char GLubyte;
typedef std::ptrdiff_t GLsizeiptr;
typedef std::ptrdiff_t GLintptr;

// The GL constants the renderer passes, with the values the GL and extension registries give
// them (documented). Blank lines group them by use.
// clang-format off
static const GLboolean GL_FALSE = 0;
static const GLboolean GL_TRUE = 1;
static const GLenum GL_NO_ERROR = 0;
static const GLbitfield GL_DEPTH_BUFFER_BIT = 0x00000100;
static const GLbitfield GL_STENCIL_BUFFER_BIT = 0x00000400;
static const GLbitfield GL_COLOR_BUFFER_BIT = 0x00004000;

static const GLenum GL_POINTS = 0x0000;
static const GLenum GL_LINES = 0x0001;
static const GLenum GL_LINE_STRIP = 0x0003;
static const GLenum GL_TRIANGLES = 0x0004;
static const GLenum GL_TRIANGLE_STRIP = 0x0005;
static const GLenum GL_TRIANGLE_FAN = 0x0006;

static const GLenum GL_NEVER = 0x0200;
static const GLenum GL_LESS = 0x0201;
static const GLenum GL_EQUAL = 0x0202;
static const GLenum GL_LEQUAL = 0x0203;
static const GLenum GL_GREATER = 0x0204;
static const GLenum GL_NOTEQUAL = 0x0205;
static const GLenum GL_GEQUAL = 0x0206;
static const GLenum GL_ALWAYS = 0x0207;

static const GLenum GL_ZERO = 0;
static const GLenum GL_ONE = 1;
static const GLenum GL_SRC_COLOR = 0x0300;
static const GLenum GL_ONE_MINUS_SRC_COLOR = 0x0301;
static const GLenum GL_SRC_ALPHA = 0x0302;
static const GLenum GL_ONE_MINUS_SRC_ALPHA = 0x0303;
static const GLenum GL_DST_ALPHA = 0x0304;
static const GLenum GL_ONE_MINUS_DST_ALPHA = 0x0305;
static const GLenum GL_DST_COLOR = 0x0306;
static const GLenum GL_ONE_MINUS_DST_COLOR = 0x0307;
static const GLenum GL_CONSTANT_COLOR = 0x8001;
static const GLenum GL_ONE_MINUS_CONSTANT_COLOR = 0x8002;
static const GLenum GL_CONSTANT_ALPHA = 0x8003;
static const GLenum GL_ONE_MINUS_CONSTANT_ALPHA = 0x8004;
static const GLenum GL_FUNC_ADD = 0x8006;
static const GLenum GL_FUNC_SUBTRACT = 0x800A;
static const GLenum GL_FUNC_REVERSE_SUBTRACT = 0x800B;

static const GLenum GL_FRONT = 0x0404;
static const GLenum GL_BACK = 0x0405;
static const GLenum GL_FRONT_AND_BACK = 0x0408;
static const GLenum GL_CW = 0x0900;
static const GLenum GL_CCW = 0x0901;
static const GLenum GL_LINE = 0x1B01;
static const GLenum GL_FILL = 0x1B02;

static const GLenum GL_CULL_FACE = 0x0B44;
static const GLenum GL_DEPTH_TEST = 0x0B71;
// Core since 3.2 on the desktop; on ES, EXT_depth_clamp (depth_clamp_available()).
static const GLenum GL_DEPTH_CLAMP = 0x864F;
static const GLenum GL_STENCIL_TEST = 0x0B90;
static const GLenum GL_KEEP = 0x1E00;
static const GLenum GL_INCR_WRAP = 0x8507;
static const GLenum GL_DECR_WRAP = 0x8508;
static const GLenum GL_BLEND = 0x0BE2;
static const GLenum GL_SCISSOR_TEST = 0x0C11;
static const GLenum GL_CLIP_DISTANCE0 = 0x3000;
static const GLenum GL_CLIP_DISTANCE1 = 0x3001;
static const GLenum GL_MULTISAMPLE = 0x809D;
static const GLenum GL_PRIMITIVE_RESTART = 0x8F9D;

static const GLenum GL_RG = 0x8227;
static const GLenum GL_RG32F = 0x8230;
static const GLenum GL_RG8 = 0x822B;
// Native two-channel normalized 16-bit texture storage.
static const GLenum GL_RG16 = 0x822C;
static const GLenum GL_RGBA16F = 0x881A;
static const GLenum GL_R11F_G11F_B10F = 0x8C3A;
// HDR block formats used by prefiltered enhanced probe assets.
static const GLenum GL_COMPRESSED_RGB_BPTC_UNSIGNED_FLOAT = 0x8E8F;
// NOLINTNEXTLINE(readability-identifier-naming): GL's own name for the format
static const GLenum GL_COMPRESSED_RGBA_ASTC_8x8_KHR = 0x93B7;
// NOLINTNEXTLINE(readability-identifier-naming): GL's own name for the format
static const GLenum GL_COMPRESSED_RGBA_ASTC_4x4_KHR = 0x93B0;
// BC7, the block format a texture pack's KTX2 is transcoded to on desktop GPUs.
static const GLenum GL_COMPRESSED_RGBA_BPTC_UNORM = 0x8E8C;
// BC1 to BC3 (S3TC), the block formats a PCSX2 texture pack's DDS files are in.
static const GLenum GL_COMPRESSED_RGBA_S3TC_DXT1_EXT = 0x83F1;
static const GLenum GL_COMPRESSED_RGBA_S3TC_DXT3_EXT = 0x83F2;
static const GLenum GL_COMPRESSED_RGBA_S3TC_DXT5_EXT = 0x83F3;
static const GLenum GL_RGBA32F = 0x8814;
static const GLenum GL_HALF_FLOAT = 0x140B;
static const GLenum GL_UNSIGNED_INT_10F_11F_11F_REV = 0x8C3B;
static const GLenum GL_TEXTURE_FETCH_BARRIER_BIT = 0x00000008;
static const GLenum GL_MAX_TEXTURE_BUFFER_SIZE = 0x8C2B;
static const GLenum GL_MAX_SHADER_STORAGE_BUFFER_BINDINGS = 0x90DD;
static const GLenum GL_VIEWPORT = 0x0BA2;

static const GLenum GL_UNPACK_ALIGNMENT = 0x0CF5;
static const GLenum GL_PACK_ALIGNMENT = 0x0D05;
static const GLenum GL_MAX_TEXTURE_SIZE = 0x0D33;
static const GLenum GL_VENDOR = 0x1F00;
static const GLenum GL_RENDERER = 0x1F01;
static const GLenum GL_VERSION = 0x1F02;
static const GLenum GL_SHADING_LANGUAGE_VERSION = 0x8B8C;
static const GLenum GL_EXTENSIONS = 0x1F03;
static const GLenum GL_NUM_EXTENSIONS = 0x821D;
static const GLenum GL_MAJOR_VERSION = 0x821B;
static const GLenum GL_MINOR_VERSION = 0x821C;

static const GLenum GL_UNSIGNED_BYTE = 0x1401;
static const GLenum GL_SHORT = 0x1402;
static const GLenum GL_UNSIGNED_SHORT = 0x1403;
static const GLenum GL_INT = 0x1404;
static const GLenum GL_UNSIGNED_INT = 0x1405;
static const GLenum GL_FLOAT = 0x1406;

static const GLenum GL_RGB = 0x1907;
static const GLenum GL_RGBA = 0x1908;
static const GLenum GL_RGBA8 = 0x8058;
static const GLenum GL_DEPTH_STENCIL = 0x84F9;
static const GLenum GL_UNSIGNED_INT_24_8 = 0x84FA;
static const GLenum GL_DEPTH_COMPONENT = 0x1902;
static const GLenum GL_DEPTH_COMPONENT24 = 0x81A6;
static const GLenum GL_DEPTH24_STENCIL8 = 0x88F0;
static const GLenum GL_DEPTH_COMPONENT32F = 0x8CAC;
static const GLenum GL_DEPTH32F_STENCIL8 = 0x8CAD;
static const GLenum GL_FLOAT_32_UNSIGNED_INT_24_8_REV = 0x8DAD;
// glClipControl's (OpenGL 4.5, ARB_clip_control, EXT_clip_control).
static const GLenum GL_LOWER_LEFT = 0x8CA1;
static const GLenum GL_NEGATIVE_ONE_TO_ONE = 0x935E;
static const GLenum GL_ZERO_TO_ONE = 0x935F;

static const GLenum GL_TEXTURE_2D = 0x0DE1;
static const GLenum GL_TEXTURE0 = 0x84C0;
static const GLenum GL_TEXTURE_MAG_FILTER = 0x2800;
static const GLenum GL_TEXTURE_MIN_FILTER = 0x2801;
static const GLenum GL_TEXTURE_WRAP_S = 0x2802;
static const GLenum GL_TEXTURE_WRAP_T = 0x2803;
static const GLenum GL_TEXTURE_MAX_LEVEL = 0x813D;
static const GLenum GL_TEXTURE_MAX_ANISOTROPY = 0x84FE;
static const GLenum GL_MAX_TEXTURE_MAX_ANISOTROPY = 0x84FF;
static const GLenum GL_MAX_SAMPLES = 0x8D57;
// Sample count of the currently bound draw framebuffer.
static const GLenum GL_SAMPLES = 0x80A9;
static const GLenum GL_NEAREST = 0x2600;
static const GLenum GL_LINEAR = 0x2601;
static const GLenum GL_LINEAR_MIPMAP_LINEAR = 0x2703;
static const GLenum GL_REPEAT = 0x2901;
static const GLenum GL_CLAMP_TO_EDGE = 0x812F;

static const GLenum GL_ARRAY_BUFFER = 0x8892;
static const GLenum GL_ELEMENT_ARRAY_BUFFER = 0x8893;
static const GLenum GL_STREAM_DRAW = 0x88E0;
static const GLenum GL_STATIC_DRAW = 0x88E4;
static const GLenum GL_DYNAMIC_DRAW = 0x88E8;

static const GLenum GL_FRAGMENT_SHADER = 0x8B30;
static const GLenum GL_VERTEX_SHADER = 0x8B31;
static const GLenum GL_COMPUTE_SHADER = 0x91B9;
static const GLenum GL_SHADER_STORAGE_BUFFER = 0x90D2;
static const GLbitfield GL_SHADER_STORAGE_BARRIER_BIT = 0x2000;
static const GLbitfield GL_UNIFORM_BARRIER_BIT = 0x0004;
// Compute-written instance attributes and device-generated draw arguments.
static const GLbitfield GL_VERTEX_ATTRIB_ARRAY_BARRIER_BIT = 0x0001;
static const GLbitfield GL_COMMAND_BARRIER_BIT = 0x0040;
static const GLenum GL_COMPILE_STATUS = 0x8B81;
static const GLenum GL_LINK_STATUS = 0x8B82;
static const GLenum GL_PROGRAM_BINARY_LENGTH = 0x8741;
static const GLenum GL_NUM_PROGRAM_BINARY_FORMATS = 0x87FE;
static const GLenum GL_PROGRAM_BINARY_RETRIEVABLE_HINT = 0x8257;
static const GLenum GL_INFO_LOG_LENGTH = 0x8B84;

static const GLenum GL_FRAMEBUFFER = 0x8D40;
static const GLenum GL_RENDERBUFFER = 0x8D41;
static const GLenum GL_READ_FRAMEBUFFER = 0x8CA8;
static const GLenum GL_DRAW_FRAMEBUFFER = 0x8CA9;
static const GLenum GL_COLOR_ATTACHMENT0 = 0x8CE0;
static const GLenum GL_DEPTH_ATTACHMENT = 0x8D00;
static const GLenum GL_DEPTH_STENCIL_ATTACHMENT = 0x821A;
static const GLenum GL_STENCIL_ATTACHMENT = 0x8D20;
static const GLenum GL_FRAMEBUFFER_COMPLETE = 0x8CD5;
// clang-format on

// Optional GL 4.3/ES 3.1 functionality; older contexts keep the CPU selector.
#define OPENRAC_GL_COMPUTE_FUNCTIONS(X)                                                            \
    X(void, glDispatchCompute, (GLuint x, GLuint y, GLuint z))                                     \
    X(void, glMemoryBarrier, (GLbitfield barriers))

// Program binaries (OpenGL 4.1, OpenGL ES 3.0): renderer/gl/program_cache.h keeps the driver's
// compiled programs with them. Loaded on OpenGL and OpenGL ES, not on the Vulkan backend, which has
// caches of its own; a context without them keeps no binaries.
// clang-format off
#define OPENRAC_GL_PROGRAM_BINARY_FUNCTIONS(X)                                                     \
    X(void, glGetProgramBinary, (GLuint program, GLsizei size, GLsizei *length, GLenum *format,    \
                                 void *binary))                                                    \
    X(void, glProgramBinary, (GLuint program, GLenum format, const void *binary, GLsizei length))  \
    X(void, glProgramParameteri, (GLuint program, GLenum pname, GLint value))
// clang-format on

// The functions: return type, name, parameters.
// clang-format off
#define OPENRAC_GL_FUNCTIONS(X)                                                                    \
    X(void, glTexBuffer, (GLenum target, GLenum internal_format, GLuint buffer))                   \
    X(GLuint, glGetUniformBlockIndex, (GLuint program, const GLchar *name))                        \
    X(void, glUniformBlockBinding, (GLuint program, GLuint block, GLuint binding))                 \
    X(void, glBindBufferBase, (GLenum target, GLuint index, GLuint buffer))                        \
    X(const GLubyte *, glGetString, (GLenum name))                                                 \
    X(const GLubyte *, glGetStringi, (GLenum name, GLuint index))                                  \
    X(void, glGetIntegerv, (GLenum pname, GLint *data))                                            \
    X(void, glGetFloatv, (GLenum pname, GLfloat *data))                                            \
    X(GLenum, glGetError, (void))                                                                  \
    X(void, glEnable, (GLenum cap))                                                                \
    X(void, glDisable, (GLenum cap))                                                               \
    X(void, glClear, (GLbitfield mask))                                                            \
    X(void, glClearColor, (GLfloat r, GLfloat g, GLfloat b, GLfloat a))                            \
    X(void, glViewport, (GLint x, GLint y, GLsizei width, GLsizei height))                         \
    X(void, glScissor, (GLint x, GLint y, GLsizei width, GLsizei height))                          \
    X(void, glDepthFunc, (GLenum func))                                                            \
    X(void, glDepthMask, (GLboolean flag))                                                         \
    X(void, glStencilFunc, (GLenum func, GLint ref, GLuint mask))                                  \
    X(void, glStencilOpSeparate, (GLenum face, GLenum sfail, GLenum dpfail, GLenum dppass))        \
    X(void, glStencilMask, (GLuint mask))                                                          \
    X(void, glClearStencil, (GLint s))                                                             \
    X(void, glColorMask, (GLboolean r, GLboolean g, GLboolean b, GLboolean a))                     \
    X(void, glBlendFuncSeparate, (GLenum src_rgb, GLenum dst_rgb, GLenum src_a, GLenum dst_a))     \
    X(void, glBlendEquation, (GLenum mode))                                                        \
    X(void, glBlendColor, (GLfloat r, GLfloat g, GLfloat b, GLfloat a))                            \
    X(void, glCullFace, (GLenum mode))                                                             \
    X(void, glFrontFace, (GLenum mode))                                                            \
    X(void, glPixelStorei, (GLenum pname, GLint param))                                            \
    X(void, glReadPixels, (GLint x, GLint y, GLsizei w, GLsizei h, GLenum format, GLenum type,     \
                           void *pixels))                                                          \
    X(void, glCopyTexSubImage2D, (GLenum target, GLint level, GLint xoff, GLint yoff, GLint x,      \
                                  GLint y, GLsizei w, GLsizei h))                                  \
    X(void, glFinish, (void))                                                                      \
    X(void, glGenTextures, (GLsizei n, GLuint *textures))                                          \
    X(void, glDeleteTextures, (GLsizei n, const GLuint *textures))                                 \
    X(void, glBindTexture, (GLenum target, GLuint texture))                                        \
    X(void, glActiveTexture, (GLenum texture))                                                     \
    X(void, glTexImage2D, (GLenum target, GLint level, GLint internal_format, GLsizei w,           \
                           GLsizei h, GLint border, GLenum format, GLenum type,                    \
                           const void *pixels))                                                    \
    X(void, glCompressedTexImage2D, (GLenum target, GLint level, GLenum format, GLsizei w,       \
        GLsizei h, GLint border, GLsizei size, const void *pixels))                                \
    X(void, glCompressedTexSubImage2D, (GLenum target, GLint level, GLint x, GLint y, GLsizei w, \
        GLsizei h, GLenum format, GLsizei size, const void *pixels))                               \
    X(void, glTexSubImage2D, (GLenum target, GLint level, GLint xoff, GLint yoff, GLsizei w,       \
                              GLsizei h, GLenum format, GLenum type, const void *pixels))          \
    X(void, glTexParameteri, (GLenum target, GLenum pname, GLint param))                           \
    X(void, glTexParameterf, (GLenum target, GLenum pname, GLfloat param))                         \
    X(void, glGenerateMipmap, (GLenum target))                                                     \
    X(void, glGenSamplers, (GLsizei count, GLuint *samplers))                                      \
    X(void, glDeleteSamplers, (GLsizei count, const GLuint *samplers))                             \
    X(void, glBindSampler, (GLuint unit, GLuint sampler))                                          \
    X(void, glSamplerParameteri, (GLuint sampler, GLenum pname, GLint param))                      \
    X(void, glGenBuffers, (GLsizei n, GLuint *buffers))                                            \
    X(void, glDeleteBuffers, (GLsizei n, const GLuint *buffers))                                   \
    X(void, glBindBuffer, (GLenum target, GLuint buffer))                                          \
    X(void, glBufferData, (GLenum target, GLsizeiptr size, const void *data, GLenum usage))        \
    X(void, glBufferSubData, (GLenum target, GLintptr offset, GLsizeiptr size, const void *data))  \
    X(void, glGenVertexArrays, (GLsizei n, GLuint *arrays))                                        \
    X(void, glDeleteVertexArrays, (GLsizei n, const GLuint *arrays))                               \
    X(void, glBindVertexArray, (GLuint array))                                                     \
    X(void, glEnableVertexAttribArray, (GLuint index))                                             \
    X(void, glVertexAttribPointer, (GLuint index, GLint size, GLenum type, GLboolean normalized,   \
                                    GLsizei stride, const void *pointer))                          \
    X(void, glVertexAttribIPointer, (GLuint index, GLint size, GLenum type, GLsizei stride,        \
                                     const void *pointer))                                         \
    X(void, glVertexAttribDivisor, (GLuint index, GLuint divisor))                                 \
    X(void, glDrawArrays, (GLenum mode, GLint first, GLsizei count))                               \
    X(void, glDrawArraysInstanced, (GLenum mode, GLint first, GLsizei count, GLsizei instances))   \
    X(void, glDrawElements, (GLenum mode, GLsizei count, GLenum type, const void *indices))        \
    X(void, glDrawElementsInstanced, (GLenum mode, GLsizei count, GLenum type,                     \
                                      const void *indices, GLsizei instances))                     \
    X(GLuint, glCreateShader, (GLenum type))                                                       \
    X(void, glShaderSource, (GLuint shader, GLsizei count, const GLchar *const *strings,           \
                             const GLint *lengths))                                                \
    X(void, glCompileShader, (GLuint shader))                                                      \
    X(void, glGetShaderiv, (GLuint shader, GLenum pname, GLint *params))                           \
    X(void, glGetShaderInfoLog, (GLuint shader, GLsizei size, GLsizei *length, GLchar *log))       \
    X(void, glDeleteShader, (GLuint shader))                                                       \
    X(GLuint, glCreateProgram, (void))                                                             \
    X(void, glAttachShader, (GLuint program, GLuint shader))                                       \
    X(void, glBindAttribLocation, (GLuint program, GLuint index, const GLchar *name))              \
    X(void, glLinkProgram, (GLuint program))                                                       \
    X(void, glGetProgramiv, (GLuint program, GLenum pname, GLint *params))                         \
    X(void, glGetProgramInfoLog, (GLuint program, GLsizei size, GLsizei *length, GLchar *log))     \
    X(void, glDeleteProgram, (GLuint program))                                                     \
    X(void, glUseProgram, (GLuint program))                                                        \
    X(GLint, glGetUniformLocation, (GLuint program, const GLchar *name))                           \
    X(void, glUniform1i, (GLint location, GLint v0))                                               \
    X(void, glUniform1ui, (GLint location, GLuint v0))                                             \
    X(void, glUniform1f, (GLint location, GLfloat v0))                                             \
    X(void, glUniform2f, (GLint location, GLfloat v0, GLfloat v1))                                 \
    X(void, glUniform3f, (GLint location, GLfloat v0, GLfloat v1, GLfloat v2))                     \
    X(void, glUniform4f, (GLint location, GLfloat v0, GLfloat v1, GLfloat v2, GLfloat v3))         \
    X(void, glUniform4fv, (GLint location, GLsizei count, const GLfloat* value))                 \
    X(void, glUniformMatrix4fv, (GLint location, GLsizei count, GLboolean transpose,               \
                                 const GLfloat *value))                                            \
    X(void, glGenFramebuffers, (GLsizei n, GLuint *framebuffers))                                  \
    X(void, glDeleteFramebuffers, (GLsizei n, const GLuint *framebuffers))                         \
    X(void, glBindFramebuffer, (GLenum target, GLuint framebuffer))                                \
    X(void, glFramebufferTexture2D, (GLenum target, GLenum attachment, GLenum textarget,           \
                                     GLuint texture, GLint level))                                 \
    X(void, glFramebufferRenderbuffer, (GLenum target, GLenum attachment, GLenum rbtarget,         \
                                        GLuint renderbuffer))                                      \
    X(GLenum, glCheckFramebufferStatus, (GLenum target))                                           \
    X(void, glGenRenderbuffers, (GLsizei n, GLuint *renderbuffers))                                \
    X(void, glDeleteRenderbuffers, (GLsizei n, const GLuint *renderbuffers))                       \
    X(void, glBindRenderbuffer, (GLenum target, GLuint renderbuffer))                              \
    X(void, glRenderbufferStorage, (GLenum target, GLenum format, GLsizei w, GLsizei h))           \
    X(void, glRenderbufferStorageMultisample, (GLenum target, GLsizei samples, GLenum format,      \
                                               GLsizei w, GLsizei h))                              \
    X(void, glBlitFramebuffer, (GLint sx0, GLint sy0, GLint sx1, GLint sy1, GLint dx0, GLint dy0,  \
                                GLint dx1, GLint dy1, GLbitfield mask, GLenum filter))
// clang-format on

// Functions OpenGL ES 3.2 does not have. On a desktop context they are loaded as the others; on an
// ES context load() points them at stand-ins: glClearDepth at glClearDepthf, glPolygonMode at an
// extension's form (GL_NV_polygon_mode, GL_ANGLE_polygon_mode) or at nothing (the debug overlay's
// wireframe is then drawn filled).
// clang-format off
#define OPENRAC_GL_DESKTOP_FUNCTIONS(X)                                                            \
    X(void, glClearDepth, (GLdouble depth))                                                        \
    X(void, glPolygonMode, (GLenum face, GLenum mode))
// clang-format on

// Functions only some contexts have, for a tiled GPU's sake (a phone's): null where the context
// lacks them, and loaded on an ES context only (a desktop GPU gains nothing from them, and a
// desktop loader may hand out a pointer for a function its context does not have). Each caller
// tests its pointer, and the extension where it is one.
//   glInvalidateFramebuffer: OpenGL ES 3.0. The attachments a pass leaves are not written back.
//   glFramebufferTexture2DMultisampleEXT, glRenderbufferStorageMultisampleEXT:
//     GL_EXT_multisampled_render_to_texture. The samples stay in the GPU's tile memory and are
//     resolved into the texture as they are written out (FrameBuffer).
// clang-format off
#define OPENRAC_GL_ES_OPTIONAL_FUNCTIONS(X)                                                        \
    X(void, glInvalidateFramebuffer, (GLenum target, GLsizei count, const GLenum *attachments))    \
    X(void, glFramebufferTexture2DMultisampleEXT, (GLenum target, GLenum attachment,               \
                                                   GLenum textarget, GLuint texture, GLint level,  \
                                                   GLsizei samples))                               \
    X(void, glRenderbufferStorageMultisampleEXT, (GLenum target, GLsizei samples, GLenum format,   \
                                                  GLsizei w, GLsizei h))
// clang-format on

// Declares each listed function as a pointer `name` of type `PFN_name`; load() fills them in.
// NOLINTBEGIN(readability-identifier-naming,cppcoreguidelines-avoid-non-const-global-variables,bugprone-macro-parentheses): the GL function table under GL's own names, filled by load() from the context's loader; `params` is a parameter list, not an expression
#define OPENRAC_GL_DECLARE(ret, name, params)                                                      \
    typedef ret (OPENRAC_GLAPI *PFN_##name) params;                                               \
    extern PFN_##name name;
OPENRAC_GL_FUNCTIONS(OPENRAC_GL_DECLARE)
OPENRAC_GL_DESKTOP_FUNCTIONS(OPENRAC_GL_DECLARE)
OPENRAC_GL_ES_OPTIONAL_FUNCTIONS(OPENRAC_GL_DECLARE)
OPENRAC_GL_COMPUTE_FUNCTIONS(OPENRAC_GL_DECLARE)
OPENRAC_GL_PROGRAM_BINARY_FUNCTIONS(OPENRAC_GL_DECLARE)
#undef OPENRAC_GL_DECLARE
// NOLINTEND(readability-identifier-naming,cppcoreguidelines-avoid-non-const-global-variables,bugprone-macro-parentheses)

// The context's loader, in SDL_GL_GetProcAddress's shape.
typedef void (*Proc)();
typedef Proc (*GetProcAddress)(const char* name);

// Load every function above from the current context. Returns false, and
// lists what is missing in `missing`, if any of them is absent.
bool load(GetProcAddress get, std::string& missing);

// True once load() has succeeded.
bool loaded();

// The native Vulkan backend exposes this GL surface, but can opt into its own
// renderer optimisations without changing desktop GL or ES behaviour.
bool is_vulkan();

// Enhanced rendering (probe GI, modern shadows, GTAO: port/enhanced) is compiled into the desktop
// builds and chosen when the game starts: the `enhanced_rendering` setting (the launcher's Mods
// entry), or OPENRAC_ENHANCED=1 (or OPENRAC_PROBE_GI naming a bake) for scripts and tests. It is
// off by default, and then nothing of it is created: the game draws exactly as a build without it.
// Choose before the first shader or level is made; it does not change during a session.
bool enhanced_rendering_enabled();

// Sets the choice enhanced_rendering_enabled() returns.
void set_enhanced_rendering(bool on);

// Enhanced rendering is chosen at start and supported only by Vulkan.
// Keep this decision at resource/pass/UI boundaries, not in every draw.
inline bool enhanced_rendering_available() {
#if defined(OPENRAC_ENHANCED_RENDERING) && OPENRAC_ENHANCED_RENDERING
    return is_vulkan() && enhanced_rendering_enabled();
#else
    return false;
#endif
}

// Which OpenGL the context is, as load() read it from GL_VERSION: the desktop's 4.1 core, or
// OpenGL ES 3.2 (Android's, or a desktop driver's ES context: OPENRAC_GL_API=es,
// platform/window.h).
enum Api {
    Desktop,
    ES
};

// Returns the API load() found.
Api api();

// True when the context is OpenGL ES.
inline bool is_es() {
    return api() == Api::ES;
}

// True when the context lists the extension (GL_EXTENSIONS, read once by load()).
bool has_extension(const char* name);

// Clip control from the active backend, if available. The world uses GL_ZERO_TO_ONE
// to avoid losing far-depth precision in the usual (z + w) / 2 conversion.
// NOLINTBEGIN(readability-identifier-naming,cppcoreguidelines-avoid-non-const-global-variables): GL's own name for the function, filled by load()
typedef void (OPENRAC_GLAPI *PFN_glClipControl)(GLenum origin, GLenum depth);
extern PFN_glClipControl glClipControl;

// NOLINTEND(readability-identifier-naming,cppcoreguidelines-avoid-non-const-global-variables)

// Whether the active OpenGL or Vulkan device can clamp depth.
inline bool depth_clamp_available() {
    return (!is_es() && !is_vulkan()) || has_extension("GL_EXT_depth_clamp");
}

// Whether glEnable(GL_CLIP_DISTANCEi) applies: desktop GL, or ES with EXT_clip_cull_distance
// (Vulkan uses the distances a shader writes without it).
inline bool clip_distance_available() {
    return (!is_es() && !is_vulkan()) || has_extension("GL_EXT_clip_cull_distance");
}

// True when the context compiles shaders on threads of its own (KHR_ or
// ARB_parallel_shader_compile, told by load() to use as many as it likes): a shader's compile then
// runs while the next one is handed over, until its status is asked for.
bool parallel_shader_compile();

} } // namespace openrac::gl
