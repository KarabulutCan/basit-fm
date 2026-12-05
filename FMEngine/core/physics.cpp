#include "physics.hpp"
#include <entt/entity/registry.hpp>
#include <algorithm>
#include <cmath>
#include <iterator>

namespace fm::physics {
bool moveTowards(Point& position, Point target, float maxDistance) {
    const float dx=target.x-position.x, dy=target.y-position.y;
    const float remaining=std::hypot(dx,dy);
    if(remaining<=maxDistance) { position=target; return true; }
    if(maxDistance>0) {
        position.x+=dx*maxDistance/remaining;
        position.y+=dy*maxDistance/remaining;
    }
    return false;
}
float segmentDistanceSquared(Point a,Point b,Point p) {
    const float dx=b.x-a.x,dy=b.y-a.y, len=dx*dx+dy*dy;
    const float t=len>0 ? std::clamp(((p.x-a.x)*dx+(p.y-a.y)*dy)/len,0.f,1.f) : 0.f;
    const float x=a.x+t*dx-p.x,y=a.y+t*dy-p.y;
    return x*x+y*y;
}
bool overlaps(Circle a,Circle b) {
    const float dx=b.centre.x-a.centre.x,dy=b.centre.y-a.centre.y,r=a.radius+b.radius;
    return dx*dx+dy*dy<=r*r;
}
void integrate(Body2D& body,float seconds) {
    if(body.inverseMass<=0 || seconds<=0) return;
    body.shape.centre.x+=seconds*body.velocity.x;
    body.shape.centre.y+=seconds*body.velocity.y;
}
bool resolve(Body2D& a,Body2D& b,float restitution) {
    if(!overlaps(a.shape,b.shape)) return false;
    const float mass=a.inverseMass+b.inverseMass;
    if(mass<=0) return true;
    auto& p=a.shape.centre; auto& q=b.shape.centre;
    const float dx=q.x-p.x,dy=q.y-p.y,d=std::hypot(dx,dy);
    const Point n=d>0 ? Point{dx/d,dy/d} : Point{1,0};
    const float separation=(a.shape.radius+b.shape.radius-d)/mass;
    p.x-=n.x*separation*a.inverseMass; p.y-=n.y*separation*a.inverseMass;
    q.x+=n.x*separation*b.inverseMass; q.y+=n.y*separation*b.inverseMass;
    const float speed=(b.velocity.x-a.velocity.x)*n.x+(b.velocity.y-a.velocity.y)*n.y;
    if(speed<0) {
        const float impulse=-(1.f+std::clamp(restitution,0.f,1.f))*speed/mass;
        a.velocity.x-=impulse*n.x*a.inverseMass; a.velocity.y-=impulse*n.y*a.inverseMass;
        b.velocity.x+=impulse*n.x*b.inverseMass; b.velocity.y+=impulse*n.y*b.inverseMass;
    }
    return true;
}
void step(entt::registry& world,float seconds,float restitution) {
    auto bodies=world.view<Body2D>();
    bodies.each([seconds](Body2D& body){ integrate(body,seconds); });
    for(auto first=bodies.begin(); first!=bodies.end(); ++first)
        for(auto second=std::next(first); second!=bodies.end(); ++second)
            resolve(world.get<Body2D>(*first),world.get<Body2D>(*second),restitution);
}
}
