#pragma once

#include <algorithm>
#include <cmath>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <stdexcept>

namespace birch {

// Right-handed, Y-up. Gameplay distances are meters and durations are seconds.
struct Vec3 {
    float x{}, y{}, z{};
    constexpr Vec3 operator+() const noexcept {
        return *this;
    }
    constexpr Vec3 operator-() const noexcept {
        return {-x, -y, -z};
    }
    constexpr Vec3 &operator+=(Vec3 b) noexcept {
        x += b.x;
        y += b.y;
        z += b.z;
        return *this;
    }
    constexpr Vec3 &operator-=(Vec3 b) noexcept {
        x -= b.x;
        y -= b.y;
        z -= b.z;
        return *this;
    }
    constexpr Vec3 &operator*=(float s) noexcept {
        x *= s;
        y *= s;
        z *= s;
        return *this;
    }
    constexpr Vec3 &operator/=(float s) noexcept {
        x /= s;
        y /= s;
        z /= s;
        return *this;
    }
    friend constexpr bool operator==(Vec3, Vec3) = default;
};
constexpr Vec3 operator+(Vec3 a, Vec3 b) noexcept {
    return a += b;
}
constexpr Vec3 operator-(Vec3 a, Vec3 b) noexcept {
    return a -= b;
}
constexpr Vec3 operator*(Vec3 a, float s) noexcept {
    return a *= s;
}
constexpr Vec3 operator*(float s, Vec3 a) noexcept {
    return a *= s;
}
constexpr Vec3 operator/(Vec3 a, float s) noexcept {
    return a /= s;
}
constexpr float dot(Vec3 a, Vec3 b) noexcept {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
constexpr Vec3 cross(Vec3 a, Vec3 b) noexcept {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
constexpr float lengthSquared(Vec3 v) noexcept {
    return dot(v, v);
}
inline float length(Vec3 v) noexcept {
    return std::hypot(v.x, v.y, v.z);
}
inline bool finite(Vec3 v) noexcept {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}
inline Vec3 normalized(Vec3 v) noexcept {
    const float m = length(v);
    return std::isfinite(m) && m > 1.0e-8F ? v / m : Vec3{};
}
inline Vec3 normalize(Vec3 v) noexcept {
    return normalized(v);
}
constexpr Vec3 lerp(Vec3 a, Vec3 b, float t) noexcept {
    return a + (b - a) * t;
}

struct Color {
    float r{1}, g{1}, b{1}, a{1};
    friend constexpr bool operator==(Color, Color) = default;
};

struct Aabb {
    Vec3 min{}, max{};
    bool valid() const noexcept {
        return finite(min) && finite(max) && min.x <= max.x && min.y <= max.y && min.z <= max.z;
    }
    // Closed boundary inclusion for entity and trigger queries.
    constexpr bool contains(Vec3 p) const noexcept {
        return p.x >= min.x && p.y >= min.y && p.z >= min.z && p.x <= max.x && p.y <= max.y &&
               p.z <= max.z;
    }
};

struct CellCoord {
    std::int64_t x{}, y{}, z{};
    friend constexpr bool operator==(CellCoord, CellCoord) = default;
    friend constexpr auto operator<=>(CellCoord, CellCoord) = default;
};
using ChunkCoord = CellCoord;
using SectionCoord = CellCoord;

// Positive divisors only. Safe for INT64_MIN: no negation of the dividend.
constexpr std::int64_t floorDiv(std::int64_t value, std::int64_t divisor) {
    if (divisor <= 0)
        throw std::invalid_argument("floorDiv requires a positive divisor");
    const auto q = value / divisor;
    return q - (value % divisor < 0 ? 1 : 0);
}
constexpr std::int64_t floorMod(std::int64_t value, std::int64_t divisor) {
    if (divisor <= 0)
        throw std::invalid_argument("floorMod requires a positive divisor");
    const auto r = value % divisor;
    return r < 0 ? r + divisor : r;
}

struct CellHash {
    static constexpr std::uint64_t mix(std::uint64_t v) noexcept {
        v ^= v >> 30;
        v *= 0xbf58476d1ce4e5b9ULL;
        v ^= v >> 27;
        v *= 0x94d049bb133111ebULL;
        return v ^ (v >> 31);
    }
    std::size_t operator()(CellCoord c) const noexcept {
        return static_cast<std::size_t>(
            mix(static_cast<std::uint64_t>(c.x)) ^
            mix(static_cast<std::uint64_t>(c.y) + 0x9e3779b97f4a7c15ULL) ^
            mix(static_cast<std::uint64_t>(c.z) + 0x3c6ef372fe94f82aULL));
    }
};

} // namespace birch
