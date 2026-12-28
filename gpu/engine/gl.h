/* The few OpenGL ES 2.0 names the timing test uses, written out here so that nothing has to be installed on the
 * cabinet or the PC to compile it. Values and signatures are from the Khronos OpenGL ES 2.0 header
 * (https://registry.khronos.org/OpenGL/api/GLES2/gl2.h). Every function is reached through a pointer that the
 * frontend hands over (libretro's get_proc_address), so the core links against no graphics library at all. */
#ifndef SPIKE_GL_H
#define SPIKE_GL_H
#include <stddef.h>
typedef unsigned int GLenum, GLuint, GLbitfield; typedef int GLint, GLsizei; typedef unsigned char GLboolean, GLubyte;
typedef float GLfloat; typedef char GLchar; typedef ptrdiff_t GLsizeiptr, GLintptr; typedef void GLvoid;

#define GL_DEPTH_BUFFER_BIT 0x0100
#define GL_COLOR_BUFFER_BIT 0x4000
#define GL_POINTS 0x0000
#define GL_TRIANGLES 0x0004
#define GL_TRIANGLE_STRIP 0x0005
#define GL_ZERO 0
#define GL_ONE 1
#define GL_SRC_ALPHA 0x0302
#define GL_ONE_MINUS_SRC_ALPHA 0x0303
#define GL_BLEND 0x0BE2
#define GL_DEPTH_TEST 0x0B71
#define GL_CULL_FACE 0x0B44
#define GL_SCISSOR_TEST 0x0C11
#define GL_STENCIL_TEST 0x0B90
#define GL_DITHER 0x0BD0
#define GL_NO_ERROR 0
#define GL_UNPACK_ALIGNMENT 0x0CF5
#define GL_MAX_TEXTURE_SIZE 0x0D33
#define GL_TEXTURE_2D 0x0DE1
#define GL_UNSIGNED_BYTE 0x1401
#define GL_UNSIGNED_SHORT 0x1403
#define GL_FLOAT 0x1406
#define GL_RGB 0x1907
#define GL_RGBA 0x1908
#define GL_LUMINANCE 0x1909
#define GL_UNSIGNED_SHORT_5_6_5 0x8363
#define GL_VENDOR 0x1F00
#define GL_RENDERER 0x1F01
#define GL_VERSION 0x1F02
#define GL_EXTENSIONS 0x1F03
#define GL_NEAREST 0x2600
#define GL_LINEAR 0x2601
#define GL_TEXTURE_MAG_FILTER 0x2800
#define GL_TEXTURE_MIN_FILTER 0x2801
#define GL_TEXTURE_WRAP_S 0x2802
#define GL_TEXTURE_WRAP_T 0x2803
#define GL_CLAMP_TO_EDGE 0x812F
#define GL_TEXTURE0 0x84C0
#define GL_TEXTURE1 0x84C1
#define GL_ALIASED_POINT_SIZE_RANGE 0x846D
#define GL_ARRAY_BUFFER 0x8892
#define GL_ELEMENT_ARRAY_BUFFER 0x8893
#define GL_STREAM_DRAW 0x88E0
#define GL_STATIC_DRAW 0x88E4
#define GL_DYNAMIC_DRAW 0x88E8
#define GL_FRAGMENT_SHADER 0x8B30
#define GL_VERTEX_SHADER 0x8B31
#define GL_MAX_VARYING_VECTORS 0x8DFC
#define GL_MAX_TEXTURE_IMAGE_UNITS 0x8872
#define GL_MAX_FRAGMENT_UNIFORM_VECTORS 0x8DFD
#define GL_COMPILE_STATUS 0x8B81
#define GL_LINK_STATUS 0x8B82
#define GL_SHADING_LANGUAGE_VERSION 0x8B8C
#define GL_LOW_FLOAT 0x8DF0
#define GL_MEDIUM_FLOAT 0x8DF1
#define GL_HIGH_FLOAT 0x8DF2
#define GL_FRAMEBUFFER 0x8D40
#define GL_COLOR_ATTACHMENT0 0x8CE0
#define GL_FRAMEBUFFER_COMPLETE 0x8CD5
#define GL_MAX_RENDERBUFFER_SIZE 0x84E8
#define GL_FRAMEBUFFER_BINDING 0x8CA6
#define GL_LEQUAL 0x0203
#define GL_RENDERBUFFER 0x8D41
#define GL_DEPTH_COMPONENT16 0x81A5
#define GL_DEPTH_ATTACHMENT 0x8D00
#define GL_FUNC_ADD 0x8006
#define GL_MAX 0x8008              /* GL_EXT_blend_minmax, which the cabinet's chip lists */

/* One line a function: return type, name, arguments. The list is expanded three ways (pointer, loader, check). */
#define GL_LIST(F) \
  F(const GLubyte *, GetString, (GLenum)) \
  F(void, GetIntegerv, (GLenum, GLint *)) \
  F(void, GetFloatv, (GLenum, GLfloat *)) \
  F(void, GetShaderPrecisionFormat, (GLenum, GLenum, GLint *, GLint *)) \
  F(GLenum, GetError, (void)) \
  F(GLuint, CreateShader, (GLenum)) \
  F(void, ShaderSource, (GLuint, GLsizei, const GLchar *const *, const GLint *)) \
  F(void, CompileShader, (GLuint)) \
  F(void, GetShaderiv, (GLuint, GLenum, GLint *)) \
  F(void, GetShaderInfoLog, (GLuint, GLsizei, GLsizei *, GLchar *)) \
  F(GLuint, CreateProgram, (void)) \
  F(void, AttachShader, (GLuint, GLuint)) \
  F(void, BindAttribLocation, (GLuint, GLuint, const GLchar *)) \
  F(void, LinkProgram, (GLuint)) \
  F(void, GetProgramiv, (GLuint, GLenum, GLint *)) \
  F(void, GetProgramInfoLog, (GLuint, GLsizei, GLsizei *, GLchar *)) \
  F(void, UseProgram, (GLuint)) \
  F(GLint, GetUniformLocation, (GLuint, const GLchar *)) \
  F(void, Uniform1i, (GLint, GLint)) \
  F(void, Uniform1f, (GLint, GLfloat)) \
  F(void, Uniform2f, (GLint, GLfloat, GLfloat)) \
  F(void, Uniform4f, (GLint, GLfloat, GLfloat, GLfloat, GLfloat)) \
  F(void, GenTextures, (GLsizei, GLuint *)) \
  F(void, BindTexture, (GLenum, GLuint)) \
  F(void, TexImage2D, (GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const GLvoid *)) \
  F(void, TexParameteri, (GLenum, GLenum, GLint)) \
  F(void, TexSubImage2D, (GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const GLvoid *)) \
  F(void, ActiveTexture, (GLenum)) \
  F(void, PixelStorei, (GLenum, GLint)) \
  F(void, GenFramebuffers, (GLsizei, GLuint *)) \
  F(void, BindFramebuffer, (GLenum, GLuint)) \
  F(void, FramebufferTexture2D, (GLenum, GLenum, GLenum, GLuint, GLint)) \
  F(GLenum, CheckFramebufferStatus, (GLenum)) \
  F(void, Viewport, (GLint, GLint, GLsizei, GLsizei)) \
  F(void, ClearColor, (GLfloat, GLfloat, GLfloat, GLfloat)) \
  F(void, Clear, (GLbitfield)) \
  F(void, Enable, (GLenum)) \
  F(void, Disable, (GLenum)) \
  F(void, BlendFunc, (GLenum, GLenum)) \
  F(void, BlendEquation, (GLenum)) \
  F(void, DepthFunc, (GLenum)) \
  F(void, DepthMask, (GLboolean)) \
  F(void, ClearDepthf, (GLfloat)) \
  F(void, ColorMask, (GLboolean, GLboolean, GLboolean, GLboolean)) \
  F(void, GenRenderbuffers, (GLsizei, GLuint *)) \
  F(void, BindRenderbuffer, (GLenum, GLuint)) \
  F(void, RenderbufferStorage, (GLenum, GLenum, GLsizei, GLsizei)) \
  F(void, FramebufferRenderbuffer, (GLenum, GLenum, GLenum, GLuint)) \
  F(void, GenBuffers, (GLsizei, GLuint *)) \
  F(void, BindBuffer, (GLenum, GLuint)) \
  F(void, BufferData, (GLenum, GLsizeiptr, const GLvoid *, GLenum)) \
  F(void, EnableVertexAttribArray, (GLuint)) \
  F(void, DisableVertexAttribArray, (GLuint)) \
  F(void, VertexAttribPointer, (GLuint, GLint, GLenum, GLboolean, GLsizei, const GLvoid *)) \
  F(void, DrawArrays, (GLenum, GLint, GLsizei)) \
  F(void, DrawElements, (GLenum, GLsizei, GLenum, const GLvoid *)) \
  F(void, ReadPixels, (GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, GLvoid *)) \
  F(void, Finish, (void))

/* Hidden on purpose: RetroArch's own process already holds real functions called glClear and so on, and a visible
 * variable of the same name in this core would be bound by the loader to that function's code, so the first store
 * into it crashes (seen on the cabinet, 25 Dec 2026). Hidden symbols are never bound outside the core.
 * https://gcc.gnu.org/onlinedocs/gcc/Common-Function-Attributes.html (visibility) */
#define GL_DECL(ret, name, args) extern ret (*gl##name) args __attribute__((visibility("hidden")));
GL_LIST(GL_DECL)
#endif
