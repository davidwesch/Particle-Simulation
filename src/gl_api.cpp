#include "gl_api.h"

#include <SDL2/SDL_video.h>

#include <sstream>
#include <vector>

#define PS_DEFINE(type, name) type name = nullptr;
PS_GL_FUNCS(PS_DEFINE)
#undef PS_DEFINE

bool glApiLoad(std::string& err) {
    std::vector<std::string> missing;
    std::string current;

#define PS_LOAD(type, name)                                                    \
    name = reinterpret_cast<type>(SDL_GL_GetProcAddress(#name));               \
    if (name == nullptr) {                                                     \
        if (current != #name) {                                                \
            missing.push_back(#name);                                          \
            current = #name;                                                   \
        }                                                                      \
    } else {                                                                   \
        current.clear();                                                       \
    }
    PS_GL_FUNCS(PS_LOAD)
#undef PS_LOAD

    if (missing.empty()) return true;

    std::ostringstream ss;
    ss << "OpenGL entry points not found:";
    for (const auto& m : missing) ss << " " << m;
    ss << " (driver may not support OpenGL 4.3 compute shaders)";
    err = ss.str();
    return false;
}