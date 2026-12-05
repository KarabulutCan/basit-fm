#pragma once
#include "match_state.hpp"
#include <algorithm>
#include <cmath>

namespace fm::footwork {
// Physical contact geometry in pitch metres.
inline constexpr float bodyRadius=.77f, ballRadius=.295f, toeForward=.865f, footSide=.325f;
inline constexpr float controlDistance=1.13f, footReach=.64f, toeRadius=.195f;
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
