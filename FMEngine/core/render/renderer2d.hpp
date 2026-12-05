#pragma once
#include "drawing_api.hpp"
#include "../camera.hpp"
#include <span>

namespace fm {
struct Ink { float r, g, b; };
struct Vertex { Point position; Ink ink; };
class Renderer2D {
public:
    Renderer2D();
    ~Renderer2D();
    Renderer2D(const Renderer2D&) = delete;
    Renderer2D& operator=(const Renderer2D&) = delete;
    void draw(std::span<const Vertex> triangles, Camera2D camera, Ink background,
              int width, int height);
    void draw(std::span<const Vertex> triangles, Camera2D camera, Ink background,
              Viewport region,int framebufferHeight);
private:
    DrawingApi gl_;
    GLuint program_ = 0, vao_ = 0, buffer_ = 0;
};
}
