#pragma once
#include "match_state.hpp"
#include <algorithm>
#include <cmath>

namespace fm::footwork {
// Player and ball geometry share a scale. Pitch coordinates and speeds are in metres.
constexpr float scaled(float modelLength) { return modelLength*.5f; }
inline constexpr float bodyRadius=scaled(1.54f),ballRadius=scaled(.59f),toeForward=scaled(1.73f),footSide=scaled(.65f);
inline constexpr float controlDistance=scaled(2.26f),footReach=scaled(1.28f),toeRadius=scaled(.39f);
inline constexpr float apron=3.f,rollingDrag=5.8f;
inline Point local(Point p,Point facing,float forward,float side) {
    return {p.x+forward*facing.x-side*facing.y,p.y+forward*facing.y+side*facing.x};
}
inline Point towards(Point from,Point to,Point fallback) {
    const float dx=to.x-from.x,dy=to.y-from.y,len=std::hypot(dx,dy);
    return len>.0001f?Point{dx/len,dy/len}:fallback;
}
inline float distance(Point a,Point b) {return std::hypot(a.x-b.x,a.y-b.y);}
inline Point turn(Point facing,Point desired,float step) {
    const float angle=std::atan2(facing.x*desired.y-facing.y*desired.x,facing.x*desired.x+facing.y*desired.y);
    if(std::abs(angle)<=step) return desired;
    const float delta=std::copysign(step,angle),c=std::cos(delta),s=std::sin(delta);
    return {facing.x*c-facing.y*s,facing.x*s+facing.y*c};
}
inline float bootDistance(Point player,Point facing,Point ball) {
    return std::min(distance(local(player,facing,toeForward,-footSide),ball),
                    distance(local(player,facing,toeForward, footSide),ball));
}
}
