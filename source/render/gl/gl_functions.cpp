#include "render/gl/gl_functions.h"

#include "platform/log.h"

#include <string>

namespace beamng::gl {

#define BEAMNG_GL_DEFINE(name, type) type name = nullptr;
BEAMNG_GL_FUNCTIONS(BEAMNG_GL_DEFINE)
#undef BEAMNG_GL_DEFINE

bool loadFunctions(FunctionSource source)
{
    bool complete = true;
    const auto load = [&](auto& function, const char* name, auto cast) {
        function = cast(source(name));
        if (!function) {
            log::error(std::string("the graphics driver has no ") + name);
            complete = false;
        }
    };
#define BEAMNG_GL_LOAD(name, type) load(name, #name, [](auto pointer) { return reinterpret_cast<type>(pointer); });
    BEAMNG_GL_FUNCTIONS(BEAMNG_GL_LOAD)
#undef BEAMNG_GL_LOAD
    return complete;
}

}
