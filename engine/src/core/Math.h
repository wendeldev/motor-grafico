// Math.h - tipos geométricos básicos.
#pragma once
#include <cstdio>
#include <string>
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace mg {

struct Vec2 {
    float x = 0, y = 0;
    Vec2() = default;
    Vec2(float x_, float y_) : x(x_), y(y_) {}
    Vec2 operator+(Vec2 o) const { return {x + o.x, y + o.y}; }
    Vec2 operator-(Vec2 o) const { return {x - o.x, y - o.y}; }
    Vec2 operator*(float s) const { return {x * s, y * s}; }
    float length() const { return std::sqrt(x * x + y * y); }
};

struct Rect {
    float x = 0, y = 0, w = 0, h = 0;
    Rect() = default;
    Rect(float x_, float y_, float w_, float h_) : x(x_), y(y_), w(w_), h(h_) {}
    float right() const { return x + w; }
    float bottom() const { return y + h; }
    float cx() const { return x + w * 0.5f; }
    float cy() const { return y + h * 0.5f; }
    bool contains(float px, float py) const { return px >= x && px < x + w && py >= y && py < y + h; }
    bool overlaps(const Rect& o) const {
        return x < o.x + o.w && x + w > o.x && y < o.y + o.h && y + h > o.y;
    }
};

struct Color {
    float r = 1, g = 1, b = 1, a = 1;
    Color() = default;
    Color(float r_, float g_, float b_, float a_ = 1) : r(r_), g(g_), b(b_), a(a_) {}
    std::string toHex() const {   // "#rrggbb"
        auto c = [](float v) { int i = (int)(v * 255.f + 0.5f); return i < 0 ? 0 : i > 255 ? 255 : i; };
        char buf[8];
        std::snprintf(buf, sizeof buf, "#%02x%02x%02x", c(r), c(g), c(b));
        return buf;
    }
    // Aceita "#rrggbb" ou "#rrggbbaa".
    static Color fromHex(const char* s, Color def = Color(0, 0, 0, 1)) {
        if (!s || s[0] != '#') return def;
        unsigned v = 0;
        int n = 0;
        for (const char* p = s + 1; *p; ++p, ++n) {
            char c = *p;
            int d = (c >= '0' && c <= '9') ? c - '0' : (c >= 'a' && c <= 'f') ? c - 'a' + 10
                  : (c >= 'A' && c <= 'F') ? c - 'A' + 10 : -1;
            if (d < 0) return def;
            v = (v << 4) | (unsigned)d;
        }
        if (n == 6) return Color(((v >> 16) & 255) / 255.f, ((v >> 8) & 255) / 255.f, (v & 255) / 255.f, 1);
        if (n == 8) return Color(((v >> 24) & 255) / 255.f, ((v >> 16) & 255) / 255.f, ((v >> 8) & 255) / 255.f, (v & 255) / 255.f);
        return def;
    }
};

inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float approach(float v, float target, float step) {
    if (v < target) return std::min(v + step, target);
    return std::max(v - step, target);
}

} // namespace mg
