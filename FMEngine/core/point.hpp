#pragma once
namespace fm {
struct Point {
    float x, y;
    bool operator==(const Point&) const = default;
};
}
