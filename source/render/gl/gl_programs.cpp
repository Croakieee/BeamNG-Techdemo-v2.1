#include "render/gl/gl_programs.h"

#include "platform/file_system.h"
#include "platform/log.h"

#include <cstdlib>
#include <sstream>

namespace beamng::gl {

namespace {

constexpr const char* kHeader = R"(#version 450 core
#define simd_float2 vec2
#define simd_float4 vec4
#define simd_float4x4 mat4
#define output output_
)";

void replaceAll(std::string& text, const std::string& from, const std::string& to)
{
    for (std::size_t at = text.find(from); at != std::string::npos; at = text.find(from, at + to.size()))
        text.replace(at, from.size(), to);
}

std::string sharedTypes(std::string text)
{
    const std::string include = "#include <simd/simd.h>";
    const std::size_t at = text.find(include);
    if (at == std::string::npos)
        return {};
    text.erase(0, at + include.size());
    replaceAll(text, "    struct ", "    ");
    replaceAll(text, "unsigned int", "uint");
    return text;
}

[[noreturn]] void fail(const std::string& name, const std::string& reason)
{
    log::error(name + ": " + reason);
    std::exit(EXIT_FAILURE);
}

}

Programs::Programs(std::string directory) : directory_(std::move(directory))
{
    types_ = sharedTypes(files::readFile(directory_ + "/shader_types.h").value_or(""));
    if (types_.empty())
        fail(directory_, "shaders are missing");
}

Programs::~Programs()
{
    for (const auto& [name, program] : programs_)
        glDeleteProgram(program);
}

std::string Programs::expand(const std::string& file) const
{
    const std::optional<std::string> source = files::readFile(directory_ + "/" + file);
    if (!source)
        fail(file, "shader is missing");
    std::istringstream lines(*source);
    std::string result;
    for (std::string line; std::getline(lines, line);) {
        const std::string include = "#include \"";
        if (line.compare(0, include.size(), include) == 0)
            result += expand(line.substr(include.size(), line.rfind('"') - include.size()));
        else
            result += line + "\n";
    }
    return result;
}

GLuint Programs::compile(GLenum stage, const std::string& file) const
{
    const std::string text = kHeader + types_ + expand(file);
    const char* source = text.c_str();
    const GLuint shader = glCreateShader(stage);
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);
    GLint compiled = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
    if (compiled == GL_FALSE) {
        std::string message(4096, '\0');
        glGetShaderInfoLog(shader, static_cast<GLsizei>(message.size()), nullptr, message.data());
        fail(file, message.c_str());
    }
    return shader;
}

GLuint Programs::link(const std::string& vertex, const std::string& fragment) const
{
    const GLuint program = glCreateProgram();
    for (const GLuint shader : {compile(GL_VERTEX_SHADER, vertex + ".vert"), compile(GL_FRAGMENT_SHADER, fragment + ".frag")}) {
        glAttachShader(program, shader);
        glDeleteShader(shader);
    }
    glLinkProgram(program);
    GLint linked = GL_FALSE;
    glGetProgramiv(program, GL_LINK_STATUS, &linked);
    if (linked == GL_FALSE) {
        std::string message(4096, '\0');
        glGetProgramInfoLog(program, static_cast<GLsizei>(message.size()), nullptr, message.data());
        fail(vertex + " + " + fragment, message.c_str());
    }
    return program;
}

void Programs::use(const std::string& vertex, const std::string& fragment)
{
    GLuint& program = programs_[{vertex, fragment}];
    if (program == 0)
        program = link(vertex, fragment);
    glUseProgram(program);
}

}
