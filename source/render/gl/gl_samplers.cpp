#include "render/gl/gl_samplers.h"

namespace beamng::gl {

namespace {

constexpr float kAnisotropy = 8.0f;
constexpr GLenum kMaxAnisotropy = 0x84FE;

GLuint create(GLint shrinking, GLint growing, GLint wrapping)
{
    GLuint sampler = 0;
    glCreateSamplers(1, &sampler);
    glSamplerParameteri(sampler, GL_TEXTURE_MIN_FILTER, shrinking);
    glSamplerParameteri(sampler, GL_TEXTURE_MAG_FILTER, growing);
    for (const GLenum axis : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T, GL_TEXTURE_WRAP_R})
        glSamplerParameteri(sampler, axis, wrapping);
    return sampler;
}

}

Samplers::Samplers()
    : surface(create(GL_LINEAR_MIPMAP_LINEAR, GL_LINEAR, GL_REPEAT)), clamped(create(GL_LINEAR_MIPMAP_LINEAR, GL_LINEAR, GL_CLAMP_TO_EDGE)),
      shadow(create(GL_LINEAR, GL_LINEAR, GL_CLAMP_TO_EDGE)), point(create(GL_NEAREST, GL_NEAREST, GL_CLAMP_TO_EDGE)),
      smooth(create(GL_LINEAR, GL_LINEAR, GL_CLAMP_TO_EDGE)), noise(create(GL_LINEAR, GL_LINEAR, GL_REPEAT))
{
    glSamplerParameterf(surface, kMaxAnisotropy, kAnisotropy);
    glSamplerParameteri(shadow, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glSamplerParameteri(shadow, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS);
}

Samplers::~Samplers()
{
    for (const GLuint sampler : {surface, clamped, shadow, point, smooth, noise})
        glDeleteSamplers(1, &sampler);
}

void Samplers::bind(GLuint unit, const Texture& texture, GLuint sampler) const
{
    glBindTextureUnit(unit, texture.id);
    glBindSampler(unit, sampler);
}

}
