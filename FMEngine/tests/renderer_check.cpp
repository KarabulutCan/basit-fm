#include <render/renderer2d.hpp>
#include <array>
#include <iostream>
int main() {
    try {
        fm::Surface surface(DefWindowProcW,96,64);
        fm::Renderer2D renderer;
        constexpr fm::Ink red{1,0,0};
        const std::array<fm::Vertex,3> vertices{{{{-1,-1},red},{{1,-1},red},{{0,1},red}}};
        renderer.draw(vertices,{{0,0},2,2},{0,0,1},96,64);
        std::array<GLubyte,4> centre{},margin{};
        glReadBuffer(GL_BACK);
        glReadPixels(48,32,1,1,GL_RGBA,GL_UNSIGNED_BYTE,centre.data());
        glReadPixels(2,32,1,1,GL_RGBA,GL_UNSIGNED_BYTE,margin.data());
        if(centre[0]<250 || centre[2]>5 || margin[2]<250 || glGetError()!=GL_NO_ERROR) return 1;
        std::cout<<"Standalone GPU triangle and camera verified on "<<glGetString(GL_RENDERER)<<'\n';
    } catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
