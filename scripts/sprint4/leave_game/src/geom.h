#pragma once

#include <compare>

namespace geom {

struct Point2D {
    Point2D() = default;
    Point2D(double x, double y) noexcept
        : x(x)
        , y(y) {
    }

    auto operator<=>(const Point2D&) const = default;

    double x = 0;
    double y = 0;
};

struct Vec2D {
    Vec2D() = default;
    Vec2D(double x, double y) noexcept
        : x(x)
        , y(y) {
    }

    Vec2D& operator*=(double scale) noexcept {
        x *= scale;
        y *= scale;
        return *this;
    }

    auto operator<=>(const Vec2D&) const = default;

    double x = 0;
    double y = 0;
};

inline Vec2D operator*(Vec2D lhs, double rhs) noexcept {
    return lhs *= rhs;
}

inline Vec2D operator*(double lhs, Vec2D rhs) noexcept {
    return rhs *= lhs;
}

inline Point2D operator+(Point2D lhs, Vec2D rhs) noexcept {
    return {lhs.x + rhs.x, lhs.y + rhs.y};
}

inline Point2D operator+(Vec2D lhs, Point2D rhs) noexcept {
    return rhs + lhs;
}

}  // namespace geom
