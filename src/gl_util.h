#pragma once

#include "gl_api.h"

#include <string>

// Small shader helpers shared by the simulation and the renderer.
GLuint compileShaderSource(GLenum type, const char* src, std::string& err);
GLuint glMakeProgram(const char* vs, const char* fs, std::string& err);
GLuint glMakeCompute(const char* cs, std::string& err);

// Uniform helpers that silently ignore inactive locations.
void glU1i(GLuint p, const char* name, int v);
void glU1ui(GLuint p, const char* name, unsigned v);
void glU1f(GLuint p, const char* name, float v);
void glU2i(GLuint p, const char* name, int a, int b);
void glU2f(GLuint p, const char* name, float a, float b);
void glU3f(GLuint p, const char* name, float a, float b, float c);
void glU4fv(GLuint p, const char* name, int count, const float* v);