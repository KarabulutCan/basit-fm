#pragma once
#include "native_gl.hpp"

namespace fm {
// Entry points belong to the driver behind the current WGL context.
struct DrawingApi {
#define FM_GL(name) decltype(&gl##name) name = glProc<decltype(&gl##name)>("gl" #name)
    FM_GL(CreateShader);
    FM_GL(ShaderSource);
    FM_GL(CompileShader);
    FM_GL(GetShaderiv);
    FM_GL(GetShaderInfoLog);
    FM_GL(DeleteShader);
    FM_GL(CreateProgram);
    FM_GL(AttachShader);
    FM_GL(LinkProgram);
    FM_GL(GetProgramiv);
    FM_GL(GetProgramInfoLog);
    FM_GL(DeleteProgram);
    FM_GL(UseProgram);
    FM_GL(ProgramUniform4f);
    FM_GL(CreateVertexArrays);
    FM_GL(CreateBuffers);
    FM_GL(VertexArrayVertexBuffer);
    FM_GL(EnableVertexArrayAttrib);
    FM_GL(VertexArrayAttribFormat);
    FM_GL(VertexArrayAttribBinding);
    FM_GL(NamedBufferData);
    FM_GL(BindVertexArray);
    FM_GL(DeleteBuffers);
    FM_GL(DeleteVertexArrays);
#undef FM_GL
};
}
