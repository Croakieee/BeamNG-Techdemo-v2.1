#pragma once

#include <SDL3/SDL_opengl.h>

#define BEAMNG_GL_FUNCTIONS(USE)                                                   \
    USE(glAttachShader, PFNGLATTACHSHADERPROC)                                     \
    USE(glBeginQuery, PFNGLBEGINQUERYPROC)                                         \
    USE(glBindBufferBase, PFNGLBINDBUFFERBASEPROC)                                 \
    USE(glBindBufferRange, PFNGLBINDBUFFERRANGEPROC)                               \
    USE(glBindFramebuffer, PFNGLBINDFRAMEBUFFERPROC)                               \
    USE(glBindSampler, PFNGLBINDSAMPLERPROC)                                       \
    USE(glBindTextureUnit, PFNGLBINDTEXTUREUNITPROC)                               \
    USE(glBindVertexArray, PFNGLBINDVERTEXARRAYPROC)                               \
    USE(glBlendFuncSeparate, PFNGLBLENDFUNCSEPARATEPROC)                           \
    USE(glBlitNamedFramebuffer, PFNGLBLITNAMEDFRAMEBUFFERPROC)                     \
    USE(glClearNamedFramebufferfv, PFNGLCLEARNAMEDFRAMEBUFFERFVPROC)               \
    USE(glClientWaitSync, PFNGLCLIENTWAITSYNCPROC)                                 \
    USE(glClipControl, PFNGLCLIPCONTROLPROC)                                       \
    USE(glCompileShader, PFNGLCOMPILESHADERPROC)                                   \
    USE(glCompressedTextureSubImage2D, PFNGLCOMPRESSEDTEXTURESUBIMAGE2DPROC)       \
    USE(glCompressedTextureSubImage3D, PFNGLCOMPRESSEDTEXTURESUBIMAGE3DPROC)       \
    USE(glCreateBuffers, PFNGLCREATEBUFFERSPROC)                                   \
    USE(glCreateFramebuffers, PFNGLCREATEFRAMEBUFFERSPROC)                         \
    USE(glCreateProgram, PFNGLCREATEPROGRAMPROC)                                   \
    USE(glCreateQueries, PFNGLCREATEQUERIESPROC)                                   \
    USE(glCreateSamplers, PFNGLCREATESAMPLERSPROC)                                 \
    USE(glCreateShader, PFNGLCREATESHADERPROC)                                     \
    USE(glCreateTextures, PFNGLCREATETEXTURESPROC)                                 \
    USE(glCreateVertexArrays, PFNGLCREATEVERTEXARRAYSPROC)                         \
    USE(glDeleteBuffers, PFNGLDELETEBUFFERSPROC)                                   \
    USE(glDeleteFramebuffers, PFNGLDELETEFRAMEBUFFERSPROC)                         \
    USE(glDeleteProgram, PFNGLDELETEPROGRAMPROC)                                   \
    USE(glDeleteQueries, PFNGLDELETEQUERIESPROC)                                   \
    USE(glDeleteSamplers, PFNGLDELETESAMPLERSPROC)                                 \
    USE(glDeleteShader, PFNGLDELETESHADERPROC)                                     \
    USE(glDeleteSync, PFNGLDELETESYNCPROC)                                         \
    USE(glDeleteVertexArrays, PFNGLDELETEVERTEXARRAYSPROC)                         \
    USE(glDrawArraysInstanced, PFNGLDRAWARRAYSINSTANCEDPROC)                       \
    USE(glDrawElementsInstanced, PFNGLDRAWELEMENTSINSTANCEDPROC)                   \
    USE(glEnableVertexArrayAttrib, PFNGLENABLEVERTEXARRAYATTRIBPROC)               \
    USE(glEndQuery, PFNGLENDQUERYPROC)                                             \
    USE(glFenceSync, PFNGLFENCESYNCPROC)                                           \
    USE(glGenerateTextureMipmap, PFNGLGENERATETEXTUREMIPMAPPROC)                   \
    USE(glGetProgramInfoLog, PFNGLGETPROGRAMINFOLOGPROC)                           \
    USE(glGetProgramiv, PFNGLGETPROGRAMIVPROC)                                     \
    USE(glGetQueryObjectiv, PFNGLGETQUERYOBJECTIVPROC)                             \
    USE(glGetQueryObjectui64v, PFNGLGETQUERYOBJECTUI64VPROC)                       \
    USE(glGetShaderInfoLog, PFNGLGETSHADERINFOLOGPROC)                             \
    USE(glGetShaderiv, PFNGLGETSHADERIVPROC)                                       \
    USE(glLinkProgram, PFNGLLINKPROGRAMPROC)                                       \
    USE(glMapNamedBufferRange, PFNGLMAPNAMEDBUFFERRANGEPROC)                       \
    USE(glNamedBufferStorage, PFNGLNAMEDBUFFERSTORAGEPROC)                         \
    USE(glNamedFramebufferDrawBuffer, PFNGLNAMEDFRAMEBUFFERDRAWBUFFERPROC)         \
    USE(glNamedFramebufferTexture, PFNGLNAMEDFRAMEBUFFERTEXTUREPROC)               \
    USE(glNamedFramebufferTextureLayer, PFNGLNAMEDFRAMEBUFFERTEXTURELAYERPROC)     \
    USE(glSamplerParameterf, PFNGLSAMPLERPARAMETERFPROC)                           \
    USE(glSamplerParameteri, PFNGLSAMPLERPARAMETERIPROC)                           \
    USE(glShaderSource, PFNGLSHADERSOURCEPROC)                                     \
    USE(glTextureParameteri, PFNGLTEXTUREPARAMETERIPROC)                           \
    USE(glTextureStorage2D, PFNGLTEXTURESTORAGE2DPROC)                             \
    USE(glTextureStorage2DMultisample, PFNGLTEXTURESTORAGE2DMULTISAMPLEPROC)       \
    USE(glTextureStorage3D, PFNGLTEXTURESTORAGE3DPROC)                             \
    USE(glTextureSubImage2D, PFNGLTEXTURESUBIMAGE2DPROC)                           \
    USE(glTextureSubImage3D, PFNGLTEXTURESUBIMAGE3DPROC)                           \
    USE(glUseProgram, PFNGLUSEPROGRAMPROC)                                         \
    USE(glVertexArrayAttribBinding, PFNGLVERTEXARRAYATTRIBBINDINGPROC)             \
    USE(glVertexArrayAttribFormat, PFNGLVERTEXARRAYATTRIBFORMATPROC)               \
    USE(glVertexArrayAttribIFormat, PFNGLVERTEXARRAYATTRIBIFORMATPROC)             \
    USE(glVertexArrayElementBuffer, PFNGLVERTEXARRAYELEMENTBUFFERPROC)             \
    USE(glVertexArrayVertexBuffer, PFNGLVERTEXARRAYVERTEXBUFFERPROC)

namespace beamng::gl {

#define BEAMNG_GL_DECLARE(name, type) extern type name;
BEAMNG_GL_FUNCTIONS(BEAMNG_GL_DECLARE)
#undef BEAMNG_GL_DECLARE

using FunctionSource = void (*(*)(const char* name))();

bool loadFunctions(FunctionSource source);

}
