#pragma once

#include "render/gl/gl_objects.h"

namespace beamng::gl {

class Samplers {
public:
    Samplers();
    ~Samplers();
    Samplers(const Samplers&) = delete;
    Samplers& operator=(const Samplers&) = delete;

    void bind(GLuint unit, const Texture& texture, GLuint sampler) const;

    GLuint surface = 0;
    GLuint clamped = 0;
    GLuint shadow = 0;
    GLuint point = 0;
    GLuint smooth = 0;
    GLuint noise = 0;
};

}
