#include "gl_util.h"

#include "gl_api.h"

#include <sstream>
#include <vector>

namespace {

std::string shaderLog(GLuint shader) {
    GLint len = 0;
    glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &len);
    std::vector<char> buf(static_cast<size_t>(len > 1 ? len : 1));
    glGetShaderInfoLog(shader, static_cast<GLsizei>(buf.size()), nullptr, buf.data());
    return std::string(buf.data());
}

}  // namespace

GLuint compileShaderSource(GLenum type, const char* src, std::string& err) {
    GLuint sh = glCreateShader(type);
    glShaderSource(sh, 1, &src, nullptr);
    glCompileShader(sh);

    GLint ok = GL_FALSE;
    glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    if (ok == GL_TRUE) return sh;

    std::ostringstream ss;
    ss << (type == GL_VERTEX_SHADER ? "vertex" :
           type == GL_FRAGMENT_SHADER ? "fragment" : "compute")
       << " shader failed:\n" << shaderLog(sh);
    err = ss.str();
    glDeleteShader(sh);
    return 0;
}

GLuint glMakeProgram(const char* vs, const char* fs, std::string& err) {
    GLuint v = compileShaderSource(GL_VERTEX_SHADER, vs, err);
    if (!v) return 0;
    GLuint f = compileShaderSource(GL_FRAGMENT_SHADER, fs, err);
    if (!f) {
        glDeleteShader(v);
        return 0;
    }
    GLuint p = glCreateProgram();
    glAttachShader(p, v);
    glAttachShader(p, f);
    glLinkProgram(p);
    glDeleteShader(v);
    glDeleteShader(f);

    GLint ok = GL_FALSE;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (ok == GL_TRUE) return p;

    GLint len = 0;
    glGetProgramiv(p, GL_INFO_LOG_LENGTH, &len);
    std::vector<char> buf(static_cast<size_t>(len > 1 ? len : 1));
    glGetProgramInfoLog(p, static_cast<GLsizei>(buf.size()), nullptr, buf.data());
    err = std::string("program link failed: ") + buf.data();
    glDeleteProgram(p);
    return 0;
}

GLuint glMakeCompute(const char* cs, std::string& err) {
    GLuint c = compileShaderSource(GL_COMPUTE_SHADER, cs, err);
    if (!c) return 0;

    GLuint p = glCreateProgram();
    glAttachShader(p, c);
    glLinkProgram(p);
    glDeleteShader(c);

    GLint ok = GL_FALSE;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (ok == GL_TRUE) return p;

    GLint len = 0;
    glGetProgramiv(p, GL_INFO_LOG_LENGTH, &len);
    std::vector<char> buf(static_cast<size_t>(len > 1 ? len : 1));
    glGetProgramInfoLog(p, static_cast<GLsizei>(buf.size()), nullptr, buf.data());
    err = std::string("compute link failed: ") + buf.data();
    glDeleteProgram(p);
    return 0;
}

void glU1i(GLuint p, const char* name, int v) {
    GLint l = glGetUniformLocation(p, name);
    if (l >= 0) glUniform1i(l, v);
}

void glU1ui(GLuint p, const char* name, unsigned v) {
    GLint l = glGetUniformLocation(p, name);
    if (l >= 0) glUniform1ui(l, v);
}

void glU2i(GLuint p, const char* name, int a, int b) {
    GLint l = glGetUniformLocation(p, name);
    if (l >= 0) {
        const GLint v[2] = {a, b};
        glUniform2iv(l, 1, v);
    }
}

void glU1f(GLuint p, const char* name, float v) {
    GLint l = glGetUniformLocation(p, name);
    if (l >= 0) glUniform1f(l, v);
}

void glU2f(GLuint p, const char* name, float a, float b) {
    GLint l = glGetUniformLocation(p, name);
    if (l >= 0) glUniform2f(l, a, b);
}

void glU3f(GLuint p, const char* name, float a, float b, float c) {
    GLint l = glGetUniformLocation(p, name);
    if (l >= 0) glUniform3f(l, a, b, c);
}

void glU4fv(GLuint p, const char* name, int count, const float* v) {
    GLint l = glGetUniformLocation(p, name);
    if (l >= 0) glUniform4fv(l, count, v);
}