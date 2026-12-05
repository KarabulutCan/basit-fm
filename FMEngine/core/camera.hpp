#pragma once
#include "point.hpp"
#include <algorithm>
#include <stdexcept>

namespace fm {
struct Viewport { int x,y,width,height; };
struct Camera2D {
    Point centre;
    float width,height;
    Viewport fit(int screenWidth,int screenHeight) const {
        if(!(width>0 && height>0) || screenWidth<=0 || screenHeight<=0)
            throw std::invalid_argument("Invalid 2D viewport");
        const float scale=std::min(screenWidth/width,screenHeight/height);
        const int w=std::max(1,static_cast<int>(width*scale));
        const int h=std::max(1,static_cast<int>(height*scale));
        return {(screenWidth-w)/2,(screenHeight-h)/2,w,h};
    }
    Point toScreen(Point world,int w,int h) const {
        const auto v=fit(w,h);
        return {v.x+((world.x-centre.x)/width+.5f)*v.width,
                v.y+((world.y-centre.y)/height+.5f)*v.height};
    }
    Point toWorld(Point pixels,int w,int h) const {
        const auto v=fit(w,h);
        return {centre.x+((pixels.x-v.x)/v.width-.5f)*width,
                centre.y+((pixels.y-v.y)/v.height-.5f)*height};
    }
};
}
