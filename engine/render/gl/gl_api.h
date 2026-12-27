#pragma once
// Minimal OpenGL 4.1 Core function table and constants used by the shared backend. Deliberately
// independent of system GL headers so the engine does not depend on a system GL header.
#include <cstddef>
#include <cstdint>

// NOLINTBEGIN(readability-identifier-naming): the types, constants and functions keep their official OpenGL names, so
// that the code reads like the OpenGL reference.
#ifdef _WIN32
#define NFSU_GL_CALL __stdcall  // opengl32.dll and the driver
#else
#define NFSU_GL_CALL
#endif

namespace nfsu::render::gl {

using GLenum = uint32_t;
using GLboolean = uint8_t;
using GLbitfield = uint32_t;
using GLint = int32_t;
using GLsizei = int32_t;
using GLuint = uint32_t;
using GLfloat = float;
using GLchar = char;
using GLubyte = uint8_t;
using GLintptr = std::ptrdiff_t;
using GLsizeiptr = std::ptrdiff_t;

constexpr GLenum GL_FALSE = 0;
constexpr GLenum GL_TRUE = 1;
constexpr GLenum GL_NO_ERROR = 0;

constexpr GLenum GL_LINES = 0x0001;
constexpr GLenum GL_TRIANGLES = 0x0004;
constexpr GLenum GL_TRIANGLE_STRIP = 0x0005;
constexpr GLenum GL_TRIANGLE_FAN = 0x0006;

constexpr GLenum GL_BYTE = 0x1400;
constexpr GLenum GL_UNSIGNED_BYTE = 0x1401;
constexpr GLenum GL_SHORT = 0x1402;
constexpr GLenum GL_UNSIGNED_SHORT = 0x1403;
constexpr GLenum GL_INT = 0x1404;
constexpr GLenum GL_UNSIGNED_INT = 0x1405;
constexpr GLenum GL_FLOAT = 0x1406;

constexpr GLenum GL_RGB = 0x1907;
constexpr GLenum GL_RGBA = 0x1908;
constexpr GLenum GL_BGRA = 0x80E1;
constexpr GLenum GL_RGBA8 = 0x8058;
constexpr GLenum GL_RGBA16F = 0x881A;
constexpr GLenum GL_HALF_FLOAT = 0x140B;
constexpr GLenum GL_UNSIGNED_INT_8_8_8_8_REV = 0x8367;

constexpr GLenum GL_DEPTH_COMPONENT = 0x1902;
constexpr GLenum GL_DEPTH_COMPONENT16 = 0x81A5;
constexpr GLenum GL_DEPTH_COMPONENT24 = 0x81A6;
constexpr GLenum GL_DEPTH24_STENCIL8 = 0x88F0;
constexpr GLenum GL_DEPTH_STENCIL = 0x84F9;
constexpr GLenum GL_UNSIGNED_INT_24_8 = 0x84FA;

// S3TC / DXT formats (isolated here).
constexpr GLenum GL_COMPRESSED_RGBA_S3TC_DXT1_EXT = 0x83F1;
constexpr GLenum GL_COMPRESSED_RGBA_S3TC_DXT3_EXT = 0x83F2;
constexpr GLenum GL_COMPRESSED_RGBA_S3TC_DXT5_EXT = 0x83F3;

constexpr GLenum GL_TEXTURE_2D = 0x0DE1;
constexpr GLenum GL_TEXTURE_2D_MULTISAMPLE = 0x9100;
constexpr GLenum GL_SAMPLE_ALPHA_TO_COVERAGE = 0x809E;
constexpr GLenum GL_TEXTURE_MAX_ANISOTROPY = 0x84FE;
constexpr GLenum GL_MAX_TEXTURE_MAX_ANISOTROPY = 0x84FF;
constexpr GLenum GL_TEXTURE_CUBE_MAP = 0x8513;
constexpr GLenum GL_TEXTURE_CUBE_MAP_POSITIVE_X = 0x8515;
constexpr GLenum GL_TEXTURE0 = 0x84C0;
constexpr GLenum GL_TEXTURE_BINDING_2D = 0x8069;
constexpr GLenum GL_TEXTURE_BINDING_CUBE_MAP = 0x8514;
constexpr GLenum GL_ACTIVE_TEXTURE = 0x84E0;
constexpr GLenum GL_UNPACK_ALIGNMENT = 0x0CF5;
constexpr GLenum GL_PACK_ALIGNMENT = 0x0D05;

constexpr GLenum GL_TEXTURE_MAG_FILTER = 0x2800;
constexpr GLenum GL_TEXTURE_MIN_FILTER = 0x2801;
constexpr GLenum GL_TEXTURE_WRAP_S = 0x2802;
constexpr GLenum GL_TEXTURE_WRAP_T = 0x2803;
constexpr GLenum GL_TEXTURE_WRAP_R = 0x8072;
constexpr GLenum GL_TEXTURE_BASE_LEVEL = 0x813C;
constexpr GLenum GL_TEXTURE_MAX_LEVEL = 0x813D;
constexpr GLenum GL_TEXTURE_SWIZZLE_A = 0x8E45;
constexpr GLenum GL_NEAREST = 0x2600;
constexpr GLenum GL_LINEAR = 0x2601;
constexpr GLenum GL_NEAREST_MIPMAP_NEAREST = 0x2700;
constexpr GLenum GL_LINEAR_MIPMAP_NEAREST = 0x2701;
constexpr GLenum GL_NEAREST_MIPMAP_LINEAR = 0x2702;
constexpr GLenum GL_LINEAR_MIPMAP_LINEAR = 0x2703;
constexpr GLenum GL_REPEAT = 0x2901;
constexpr GLenum GL_CLAMP_TO_EDGE = 0x812F;
constexpr GLenum GL_MIRRORED_REPEAT = 0x8370;

constexpr GLenum GL_ARRAY_BUFFER = 0x8892;
constexpr GLenum GL_ELEMENT_ARRAY_BUFFER = 0x8893;
constexpr GLenum GL_UNIFORM_BUFFER = 0x8A11;
constexpr GLenum GL_STATIC_DRAW = 0x88E4;
constexpr GLenum GL_DYNAMIC_DRAW = 0x88E8;
constexpr GLenum GL_STREAM_DRAW = 0x88E0;
constexpr GLbitfield GL_MAP_WRITE_BIT = 0x0002;
constexpr GLbitfield GL_MAP_INVALIDATE_RANGE_BIT = 0x0004;
constexpr GLbitfield GL_MAP_INVALIDATE_BUFFER_BIT = 0x0008;
constexpr GLbitfield GL_MAP_UNSYNCHRONIZED_BIT = 0x0020;
constexpr GLenum GL_ARRAY_BUFFER_BINDING = 0x8894;
constexpr GLenum GL_ELEMENT_ARRAY_BUFFER_BINDING = 0x8895;
constexpr GLenum GL_UNIFORM_BUFFER_BINDING = 0x8A28;
constexpr GLenum GL_UNIFORM_BUFFER_OFFSET_ALIGNMENT = 0x8A34;

constexpr GLenum GL_FRAMEBUFFER = 0x8D40;
constexpr GLenum GL_READ_FRAMEBUFFER = 0x8CA8;
constexpr GLenum GL_DRAW_FRAMEBUFFER = 0x8CA9;
constexpr GLenum GL_RENDERBUFFER = 0x8D41;
constexpr GLenum GL_FRAMEBUFFER_BINDING = 0x8CA6;
constexpr GLenum GL_READ_FRAMEBUFFER_BINDING = 0x8CAA;
constexpr GLenum GL_DRAW_FRAMEBUFFER_BINDING = 0x8CA6;
constexpr GLenum GL_RENDERBUFFER_BINDING = 0x8CA7;
constexpr GLenum GL_COLOR_ATTACHMENT0 = 0x8CE0;
constexpr GLenum GL_DEPTH_ATTACHMENT = 0x8D00;
constexpr GLenum GL_STENCIL_ATTACHMENT = 0x8D20;
constexpr GLenum GL_DEPTH_STENCIL_ATTACHMENT = 0x821A;
constexpr GLenum GL_FRAMEBUFFER_COMPLETE = 0x8CD5;

constexpr GLenum GL_VERTEX_SHADER = 0x8B31;
constexpr GLenum GL_FRAGMENT_SHADER = 0x8B30;
constexpr GLenum GL_COMPILE_STATUS = 0x8B81;
constexpr GLenum GL_LINK_STATUS = 0x8B82;
constexpr GLenum GL_INFO_LOG_LENGTH = 0x8B84;
constexpr GLenum GL_CURRENT_PROGRAM = 0x8B8D;
constexpr GLenum GL_VERTEX_ARRAY_BINDING = 0x85B5;

constexpr GLenum GL_DEPTH_TEST = 0x0B71;
constexpr GLenum GL_BLEND = 0x0BE2;
constexpr GLenum GL_CULL_FACE = 0x0B44;
constexpr GLenum GL_SCISSOR_TEST = 0x0C11;
constexpr GLenum GL_STENCIL_TEST = 0x0B90;

constexpr GLenum GL_NEVER = 0x0200;
constexpr GLenum GL_LESS = 0x0201;
constexpr GLenum GL_EQUAL = 0x0202;
constexpr GLenum GL_LEQUAL = 0x0203;
constexpr GLenum GL_GREATER = 0x0204;
constexpr GLenum GL_NOTEQUAL = 0x0205;
constexpr GLenum GL_GEQUAL = 0x0206;
constexpr GLenum GL_ALWAYS = 0x0207;

constexpr GLenum GL_ZERO = 0;
constexpr GLenum GL_ONE = 1;
constexpr GLenum GL_SRC_ALPHA = 0x0302;
constexpr GLenum GL_ONE_MINUS_SRC_ALPHA = 0x0303;
constexpr GLenum GL_CONSTANT_COLOR = 0x8001;
constexpr GLenum GL_ONE_MINUS_CONSTANT_COLOR = 0x8002;
constexpr GLenum GL_CONSTANT_ALPHA = 0x8003;
constexpr GLenum GL_ONE_MINUS_CONSTANT_ALPHA = 0x8004;

constexpr GLenum GL_FRONT = 0x0404;
constexpr GLenum GL_BACK = 0x0405;
constexpr GLenum GL_CW = 0x0900;
constexpr GLenum GL_CCW = 0x0901;

constexpr GLenum GL_COLOR_BUFFER_BIT = 0x4000;
constexpr GLenum GL_DEPTH_BUFFER_BIT = 0x0100;
constexpr GLenum GL_STENCIL_BUFFER_BIT = 0x0400;

constexpr GLenum GL_SYNC_GPU_COMMANDS_COMPLETE = 0x9117;
constexpr GLbitfield GL_SYNC_FLUSH_COMMANDS_BIT = 0x0001;
constexpr GLenum GL_ALREADY_SIGNALED = 0x911A;
constexpr GLenum GL_TIMEOUT_EXPIRED = 0x911B;
constexpr GLenum GL_CONDITION_SATISFIED = 0x911C;
constexpr GLenum GL_WAIT_FAILED = 0x911D;

constexpr GLenum GL_QUERY_RESULT = 0x8866;
constexpr GLenum GL_QUERY_RESULT_AVAILABLE = 0x8867;
constexpr GLenum GL_SAMPLES_PASSED = 0x8914;
constexpr GLenum GL_ANY_SAMPLES_PASSED = 0x8C2F;

constexpr GLenum GL_MAX_TEXTURE_SIZE = 0x0D33;
constexpr GLenum GL_MAX_CUBE_MAP_TEXTURE_SIZE = 0x851C;
constexpr GLenum GL_MAX_TEXTURE_IMAGE_UNITS = 0x8872;
constexpr GLenum GL_MAX_VERTEX_ATTRIBS = 0x8869;
constexpr GLenum GL_MAX_UNIFORM_BUFFER_BINDINGS = 0x8A2F;
constexpr GLenum GL_MAX_UNIFORM_BLOCK_SIZE = 0x8A30;
constexpr GLenum GL_MAX_VERTEX_UNIFORM_COMPONENTS = 0x8B4A;
constexpr GLenum GL_MAX_FRAGMENT_UNIFORM_COMPONENTS = 0x8B49;
constexpr GLenum GL_MAX_SAMPLES = 0x8D57;
constexpr GLenum GL_MAX_RENDERBUFFER_SIZE = 0x84E8;
constexpr GLenum GL_MAX_VIEWPORT_DIMS = 0x0D3A;
constexpr GLenum GL_NUM_EXTENSIONS = 0x821D;
constexpr GLenum GL_EXTENSIONS = 0x1F03;
constexpr GLenum GL_VENDOR = 0x1F00;
constexpr GLenum GL_RENDERER = 0x1F01;
constexpr GLenum GL_VERSION = 0x1F02;
constexpr GLenum GL_SHADING_LANGUAGE_VERSION = 0x8B8C;

constexpr GLenum GL_INVALID_ENUM = 0x0500;
constexpr GLenum GL_INVALID_VALUE = 0x0501;
constexpr GLenum GL_INVALID_OPERATION = 0x0502;
constexpr GLenum GL_OUT_OF_MEMORY = 0x0505;

// One list for the members and for loading them, so a macro.
// NOLINTNEXTLINE(cppcoreguidelines-macro-usage)
#define NFSU_GL_FUNCTIONS(X)                                                                                           \
    X(const GLubyte*, glGetString, (GLenum name))                                                                      \
    X(const GLubyte*, glGetStringi, (GLenum name, GLuint index))                                                       \
    X(GLenum, glGetError, (void))                                                                                      \
    X(void, glGetIntegerv, (GLenum pname, GLint * data))                                                               \
    X(void, glEnable, (GLenum cap))                                                                                    \
    X(void, glDisable, (GLenum cap))                                                                                   \
    X(void, glViewport, (GLint x, GLint y, GLsizei w, GLsizei h))                                                      \
    X(void, glScissor, (GLint x, GLint y, GLsizei w, GLsizei h))                                                       \
    X(void, glDepthFunc, (GLenum func))                                                                                \
    X(void, glDepthMask, (GLboolean flag))                                                                             \
    X(void, glColorMask, (GLboolean r, GLboolean g, GLboolean b, GLboolean a))                                         \
    X(void, glCullFace, (GLenum mode))                                                                                 \
    X(void, glFrontFace, (GLenum mode))                                                                                \
    X(void, glBlendFunc, (GLenum src, GLenum dst))                                                                     \
    X(void, glBlendColor, (GLfloat r, GLfloat g, GLfloat b, GLfloat a))                                                \
    X(void, glClearColor, (GLfloat r, GLfloat g, GLfloat b, GLfloat a))                                                \
    X(void, glClearDepth, (double depth))                                                                              \
    X(void, glClearStencil, (GLint s))                                                                                 \
    X(void, glClear, (GLbitfield mask))                                                                                \
    X(void, glFlush, (void))                                                                                           \
    X(void, glFinish, (void))                                                                                          \
    X(void, glDrawArrays, (GLenum mode, GLint first, GLsizei count))                                                   \
    X(void, glDrawElements, (GLenum mode, GLsizei count, GLenum type, const void* indices))                            \
    X(void, glDrawArraysInstanced, (GLenum mode, GLint first, GLsizei count, GLsizei instances))                       \
    X(void, glDrawElementsInstanced,                                                                                   \
      (GLenum mode, GLsizei count, GLenum type, const void* indices, GLsizei instances))                               \
    X(void, glDrawElementsBaseVertex, (GLenum mode, GLsizei count, GLenum type, const void* indices, GLint base))      \
    X(void, glDrawElementsInstancedBaseVertex,                                                                         \
      (GLenum mode, GLsizei count, GLenum type, const void* indices, GLsizei instances, GLint base))                   \
    X(void, glGenBuffers, (GLsizei n, GLuint * buffers))                                                               \
    X(void, glDeleteBuffers, (GLsizei n, const GLuint* buffers))                                                       \
    X(void, glBindBuffer, (GLenum target, GLuint buffer))                                                              \
    X(void, glBufferData, (GLenum target, GLsizeiptr size, const void* data, GLenum usage))                            \
    X(void, glBufferSubData, (GLenum target, GLintptr offset, GLsizeiptr size, const void* data))                      \
    X(void*, glMapBufferRange, (GLenum target, GLintptr offset, GLsizeiptr length, GLbitfield access))                 \
    X(GLboolean, glUnmapBuffer, (GLenum target))                                                                       \
    X(void, glBindBufferBase, (GLenum target, GLuint index, GLuint buffer))                                            \
    X(void, glBindBufferRange, (GLenum target, GLuint index, GLuint buffer, GLintptr offset, GLsizeiptr size))         \
    X(void, glGenVertexArrays, (GLsizei n, GLuint * arrays))                                                           \
    X(void, glDeleteVertexArrays, (GLsizei n, const GLuint* arrays))                                                   \
    X(void, glBindVertexArray, (GLuint array))                                                                         \
    X(void, glEnableVertexAttribArray, (GLuint index))                                                                 \
    X(void, glDisableVertexAttribArray, (GLuint index))                                                                \
    X(void, glVertexAttribPointer,                                                                                     \
      (GLuint index, GLint size, GLenum type, GLboolean normalized, GLsizei stride, const void* pointer))              \
    X(void, glVertexAttribDivisor, (GLuint index, GLuint divisor))                                                     \
    X(void, glGenTextures, (GLsizei n, GLuint * textures))                                                             \
    X(void, glDeleteTextures, (GLsizei n, const GLuint* textures))                                                     \
    X(void, glBindTexture, (GLenum target, GLuint texture))                                                            \
    X(void, glActiveTexture, (GLenum texture))                                                                         \
    X(void, glTexImage2D,                                                                                              \
      (GLenum target, GLint level, GLint internal_format, GLsizei width, GLsizei height, GLint border, GLenum format,  \
       GLenum type, const void* pixels))                                                                               \
    X(void, glTexImage2DMultisample,                                                                                   \
      (GLenum target, GLsizei samples, GLenum internal_format, GLsizei width, GLsizei height,                          \
       GLboolean fixed_sample_locations))                                                                              \
    X(void, glTexSubImage2D,                                                                                           \
      (GLenum target, GLint level, GLint xoffset, GLint yoffset, GLsizei width, GLsizei height, GLenum format,         \
       GLenum type, const void* pixels))                                                                               \
    X(void, glCompressedTexImage2D,                                                                                    \
      (GLenum target, GLint level, GLenum internal_format, GLsizei width, GLsizei height, GLint border,                \
       GLsizei image_size, const void* data))                                                                          \
    X(void, glCompressedTexSubImage2D,                                                                                 \
      (GLenum target, GLint level, GLint xoffset, GLint yoffset, GLsizei width, GLsizei height, GLenum format,         \
       GLsizei image_size, const void* data))                                                                          \
    X(void, glTexParameteri, (GLenum target, GLenum pname, GLint param))                                               \
    X(void, glGenerateMipmap, (GLenum target))                                                                         \
    X(void, glPixelStorei, (GLenum pname, GLint param))                                                                \
    X(void, glReadPixels, (GLint x, GLint y, GLsizei width, GLsizei height, GLenum format, GLenum type, void* pixels)) \
    X(void, glGenFramebuffers, (GLsizei n, GLuint * ids))                                                              \
    X(void, glDeleteFramebuffers, (GLsizei n, const GLuint* ids))                                                      \
    X(void, glBindFramebuffer, (GLenum target, GLuint framebuffer))                                                    \
    X(void, glFramebufferTexture2D, (GLenum target, GLenum attachment, GLenum textarget, GLuint texture, GLint level)) \
    X(void, glFramebufferRenderbuffer,                                                                                 \
      (GLenum target, GLenum attachment, GLenum renderbuffertarget, GLuint renderbuffer))                              \
    X(GLenum, glCheckFramebufferStatus, (GLenum target))                                                               \
    X(void, glDrawBuffers, (GLsizei n, const GLenum* bufs))                                                            \
    X(void, glBlitFramebuffer,                                                                                         \
      (GLint src_x0, GLint src_y0, GLint src_x1, GLint src_y1, GLint dst_x0, GLint dst_y0, GLint dst_x1, GLint dst_y1, \
       GLbitfield mask, GLenum filter))                                                                                \
    X(void, glGenRenderbuffers, (GLsizei n, GLuint * ids))                                                             \
    X(void, glDeleteRenderbuffers, (GLsizei n, const GLuint* ids))                                                     \
    X(void, glBindRenderbuffer, (GLenum target, GLuint renderbuffer))                                                  \
    X(void, glRenderbufferStorage, (GLenum target, GLenum internal_format, GLsizei width, GLsizei height))             \
    X(GLuint, glCreateShader, (GLenum type))                                                                           \
    X(void, glDeleteShader, (GLuint shader))                                                                           \
    X(void, glShaderSource, (GLuint shader, GLsizei count, const GLchar* const* string, const GLint* length))          \
    X(void, glCompileShader, (GLuint shader))                                                                          \
    X(void, glGetShaderiv, (GLuint shader, GLenum pname, GLint * params))                                              \
    X(void, glGetShaderInfoLog, (GLuint shader, GLsizei max_length, GLsizei * length, GLchar * log))                   \
    X(GLuint, glCreateProgram, (void))                                                                                 \
    X(void, glDeleteProgram, (GLuint program))                                                                         \
    X(void, glAttachShader, (GLuint program, GLuint shader))                                                           \
    X(void, glDetachShader, (GLuint program, GLuint shader))                                                           \
    X(void, glBindAttribLocation, (GLuint program, GLuint index, const GLchar* name))                                  \
    X(void, glLinkProgram, (GLuint program))                                                                           \
    X(void, glGetProgramiv, (GLuint program, GLenum pname, GLint * params))                                            \
    X(void, glGetProgramInfoLog, (GLuint program, GLsizei max_length, GLsizei * length, GLchar * log))                 \
    X(void, glUseProgram, (GLuint program))                                                                            \
    X(GLint, glGetUniformLocation, (GLuint program, const GLchar* name))                                               \
    X(void, glUniform1i, (GLint location, GLint v))                                                                    \
    X(void, glUniform1f, (GLint location, GLfloat v))                                                                  \
    X(void, glUniform2f, (GLint location, GLfloat v0, GLfloat v1))                                                     \
    X(void, glUniform4fv, (GLint location, GLsizei count, const GLfloat* value))                                       \
    X(GLuint, glGetUniformBlockIndex, (GLuint program, const GLchar* block_name))                                      \
    X(void, glUniformBlockBinding, (GLuint program, GLuint block_index, GLuint binding))                               \
    X(void, glGenSamplers, (GLsizei n, GLuint * samplers))                                                             \
    X(void, glDeleteSamplers, (GLsizei n, const GLuint* samplers))                                                     \
    X(void, glBindSampler, (GLuint unit, GLuint sampler))                                                              \
    X(void, glSamplerParameteri, (GLuint sampler, GLenum pname, GLint param))                                          \
    X(void, glGenQueries, (GLsizei n, GLuint * ids))                                                                   \
    X(void, glDeleteQueries, (GLsizei n, const GLuint* ids))                                                           \
    X(void, glBeginQuery, (GLenum target, GLuint id))                                                                  \
    X(void, glEndQuery, (GLenum target))                                                                               \
    X(void, glGetQueryObjectuiv, (GLuint id, GLenum pname, GLuint * params))                                           \
    X(void, glGetQueryObjectiv, (GLuint id, GLenum pname, GLint * params))

struct GlApi {
    // args is the parameter list of a function, it cannot stand in parentheses.
    // NOLINTNEXTLINE(bugprone-macro-parentheses,cppcoreguidelines-macro-usage)
#define NFSU_GL_FIELD(ret, name, args) ret(NFSU_GL_CALL* name) args = nullptr;
    NFSU_GL_FUNCTIONS(NFSU_GL_FIELD)
#undef NFSU_GL_FIELD

    bool load(void* (*loader)(const char*));
    bool gl_check(const char* where) const;
};

}  // namespace nfsu::render::gl
// NOLINTEND(readability-identifier-naming)
