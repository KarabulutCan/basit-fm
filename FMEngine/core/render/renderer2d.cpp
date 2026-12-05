#include "renderer2d.hpp"
#include <algorithm>
#include <cstddef>
#include <limits>

namespace fm {
namespace {
constexpr const char* vertexSource = R"(#version 460 core
layout(location=0) in vec2 position;
layout(location=1) in vec3 ink;
layout(location=0) uniform vec4 projection;
out vec3 colour;
void main() {
    gl_Position = vec4(position * projection.xy + projection.zw, 0, 1);
    colour = ink;
})";
constexpr const char* fragmentSource = R"(#version 460 core
in vec3 colour;
layout(location=0) out vec4 pixel;
void main() { pixel = vec4(colour, 1); })";

GLuint compile(const DrawingApi& gl, GLenum type, const char* text) {
    const GLuint id = gl.CreateShader(type);
    gl.ShaderSource(id,1,&text,nullptr);
    gl.CompileShader(id);
    GLint success{};
    gl.GetShaderiv(id,GL_COMPILE_STATUS,&success);
    if (!success) {
        char log[2048]{};
        gl.GetShaderInfoLog(id,sizeof(log),nullptr,log);
        gl.DeleteShader(id);
        throw std::runtime_error(std::string("GLSL compile: ") + log);
    }
    return id;
}
}

Renderer2D::Renderer2D() {
    const GLuint vertex = compile(gl_,GL_VERTEX_SHADER,vertexSource);
    GLuint fragment = 0;
    try { fragment = compile(gl_,GL_FRAGMENT_SHADER,fragmentSource); }
    catch (...) { gl_.DeleteShader(vertex); throw; }
    program_ = gl_.CreateProgram();
    gl_.AttachShader(program_,vertex);
    gl_.AttachShader(program_,fragment);
    gl_.LinkProgram(program_);
    gl_.DeleteShader(vertex);
    gl_.DeleteShader(fragment);
    GLint success{};
    gl_.GetProgramiv(program_,GL_LINK_STATUS,&success);
    if (!success) {
        char log[2048]{};
        gl_.GetProgramInfoLog(program_,sizeof(log),nullptr,log);
        gl_.DeleteProgram(program_);
        throw std::runtime_error(std::string("GLSL link: ") + log);
    }
    gl_.CreateVertexArrays(1,&vao_);
    gl_.CreateBuffers(1,&buffer_);
    gl_.VertexArrayVertexBuffer(vao_,0,buffer_,0,sizeof(Vertex));
    gl_.EnableVertexArrayAttrib(vao_,0);
    gl_.EnableVertexArrayAttrib(vao_,1);
    gl_.VertexArrayAttribFormat(vao_,0,2,GL_FLOAT,GL_FALSE,offsetof(Vertex,position));
    gl_.VertexArrayAttribFormat(vao_,1,3,GL_FLOAT,GL_FALSE,offsetof(Vertex,ink));
    gl_.VertexArrayAttribBinding(vao_,0,0);
    gl_.VertexArrayAttribBinding(vao_,1,0);
}
Renderer2D::~Renderer2D() {
    gl_.DeleteBuffers(1,&buffer_);
    gl_.DeleteVertexArrays(1,&vao_);
    gl_.DeleteProgram(program_);
}
void Renderer2D::draw(std::span<const Vertex> triangles, Camera2D camera, Ink background,
                      int width, int height) {
    draw(triangles,camera,background,{0,0,width,height},height);
}
void Renderer2D::draw(std::span<const Vertex> triangles, Camera2D camera, Ink background,
                      Viewport region,int framebufferHeight) {
    if (region.width <= 0 || region.height <= 0) return;
    if (!(camera.width > 0 && camera.height > 0) || triangles.size()%3 ||
        triangles.size() > static_cast<std::size_t>(std::numeric_limits<GLsizei>::max()))
        throw std::invalid_argument("Invalid 2D batch or camera");
    gl_.ProgramUniform4f(program_,0,2/camera.width,-2/camera.height,
                        -2*camera.centre.x/camera.width,2*camera.centre.y/camera.height);
    const auto viewport=camera.fit(region.width,region.height);
    glViewport(region.x+viewport.x,framebufferHeight-region.y-viewport.y-viewport.height,viewport.width,viewport.height);
    glClearColor(background.r,background.g,background.b,1);
    glClear(GL_COLOR_BUFFER_BIT);
    gl_.UseProgram(program_);
    gl_.BindVertexArray(vao_);
    gl_.NamedBufferData(buffer_,static_cast<GLsizeiptr>(triangles.size()*sizeof(Vertex)),
                        triangles.data(),GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES,0,static_cast<GLsizei>(triangles.size()));
}
}
