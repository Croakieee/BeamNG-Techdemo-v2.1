#pragma once

#include "render/gl/gl_functions.h"

#include <map>
#include <string>
#include <utility>

namespace beamng::gl {

class Programs {
public:
    explicit Programs(std::string directory);
    ~Programs();
    Programs(const Programs&) = delete;
    Programs& operator=(const Programs&) = delete;

    void use(const std::string& vertex, const std::string& fragment);

private:
    std::string expand(const std::string& file) const;
    GLuint compile(GLenum stage, const std::string& file) const;
    GLuint link(const std::string& vertex, const std::string& fragment) const;

    std::string directory_;
    std::string types_;
    std::map<std::pair<std::string, std::string>, GLuint> programs_;
};

}
