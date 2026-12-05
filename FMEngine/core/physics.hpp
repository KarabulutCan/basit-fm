#pragma once
#include "point.hpp"
#include <entt/entity/fwd.hpp>

namespace fm::physics {
struct Circle { Point centre; float radius; };
struct Body2D {
    Circle shape;
    Point velocity{};
    float inverseMass=1.f; // Zero denotes an immovable body.
};
bool moveTowards(Point& position, Point target, float maxDistance);
float segmentDistanceSquared(Point a, Point b, Point p);
bool overlaps(Circle a, Circle b);
void integrate(Body2D& body, float seconds);
bool resolve(Body2D& a, Body2D& b, float restitution=0.f);
void step(entt::registry& world, float seconds, float restitution=0.f);
}
