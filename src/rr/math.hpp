#pragma once
#include <cmath>
#include <algorithm>
#include <cstdint>
#include <limits>

struct Vec3 {
    float x = 0.0f, y = 0.0f, z = 0.0f;
    Vec3() = default;
    Vec3(float X, float Y, float Z) : x(X), y(Y), z(Z) {}

    Vec3 operator+(const Vec3& o) const { return { x + o.x, y + o.y, z + o.z }; }
    Vec3 operator-(const Vec3& o) const { return { x - o.x, y - o.y, z - o.z }; }
    Vec3 operator*(float s) const { return { x * s, y * s, z * s }; }
    Vec3 operator-() const { return { -x, -y, -z }; }
    Vec3& operator+=(const Vec3& o) { x += o.x; y += o.y; z += o.z; return *this; }
    float length() const { return std::sqrt(x * x + y * y + z * z); }
    float dot(const Vec3& o) const { return x * o.x + y * o.y + z * o.z; }
    Vec3 cross(const Vec3& o) const { return { y * o.z - z * o.y, z * o.x - x * o.z, x * o.y - y * o.x }; }
    Vec3 normalized() const {
        const float n = length();
        if (n < 1e-6f) return { 0, 0, 0 };
        return { x / n, y / n, z / n };
    }
    bool finite() const { return std::isfinite(x) && std::isfinite(y) && std::isfinite(z); }
};

inline Vec3 operator*(float s, const Vec3& v) { return v * s; }

inline float finite_clamp(float value, float low, float high, float fallback) {
    return std::isfinite(value) ? std::clamp(value, low, high) : fallback;
}


struct Camera {
    Vec3 pos{};
    Vec3 fwd{ 0, 0, 1 };
    Vec3 right{ 1, 0, 0 };
    Vec3 up{ 0, 1, 0 };
    float fov = 60.0f;
    bool valid = false;
};

inline bool camera_basis_valid(const Camera& c) {
    if (!c.pos.finite() || !c.fwd.finite() || !c.right.finite() || !c.up.finite()) return false;
    const float lf = c.fwd.dot(c.fwd), lr = c.right.dot(c.right), lu = c.up.dot(c.up);
    if (!(lf > .9604f && lf < 1.0404f && lr > .9604f && lr < 1.0404f && lu > .9604f && lu < 1.0404f)) return false;
    if (std::fabs(c.fwd.dot(c.right))>.02f || std::fabs(c.fwd.dot(c.up))>.02f ||
        std::fabs(c.right.dot(c.up))>.02f) return false;
    if (!std::isfinite(c.fov) || c.fov < 2.0f || c.fov > 170.0f) return false;
    return true;
}

inline bool normalize_camera_basis(Camera& camera,float* measuredSkew=nullptr) {
    if (measuredSkew) *measuredSkew=-1.f;
    if (!camera.pos.finite() || !camera.fwd.finite() || !camera.right.finite() || !camera.up.finite()) return false;
    const float forwardLength=camera.fwd.length(),rightLength=camera.right.length(),upLength=camera.up.length();
    if (!(forwardLength>.8f && forwardLength<1.25f && rightLength>.8f && rightLength<1.25f && upLength>.8f && upLength<1.25f)) return false;
    const Vec3 forward=camera.fwd*(1.f/forwardLength);
    const Vec3 rawRight=camera.right*(1.f/rightLength),rawUp=camera.up*(1.f/upLength);
    if (measuredSkew) *measuredSkew=std::max({std::fabs(forward.dot(rawRight)),std::fabs(forward.dot(rawUp)),std::fabs(rawRight.dot(rawUp))});
    
    
    Vec3 right=rawRight-forward*rawRight.dot(forward);
    const float perpendicularLength=right.length();
    if (perpendicularLength<.05f) return false;
    right=right*(1.f/perpendicularLength);
    const Vec3 up=forward.cross(right);
    if (up.dot(rawUp)<-.01f) return false;
    Camera corrected=camera;
    corrected.fwd=forward; corrected.right=right; corrected.up=up;
    if (!camera_basis_valid(corrected)) return false;
    camera=corrected;
    return true;
}

inline bool world_to_screen(const Vec3& world, const Camera& cam, int width, int height, float& sx, float& sy) {
    if (!cam.valid || width <= 0 || height <= 0 || !world.finite() || !camera_basis_valid(cam)) return false;
    const Vec3 rel = world - cam.pos;
    const float z = rel.dot(cam.fwd);
    if (z <= 0.05f) return false;
    const float x = rel.dot(cam.right);
    const float y = rel.dot(cam.up);
    const float focal = (height * 0.5f) / std::tan(cam.fov * 3.14159265358979323846f / 360.0f);
    sx = width * 0.5f + x * focal / z;
    sy = height * 0.5f - y * focal / z;
    return std::isfinite(sx) && std::isfinite(sy);
}

struct ScreenBounds { float left = 0, top = 0, right = 0, bottom = 0; };

class FrameProjection {
public:
    FrameProjection(const Camera& camera,int width,int height)
        : camera_(camera),width_(width),height_(height) {
        valid_=camera.valid && width>0 && height>0 && camera_basis_valid(camera);
        if (valid_) focal_=(height*.5f)/std::tan(camera.fov*3.14159265358979323846f/360.f);
    }
    bool project(const Vec3& point,float& x,float& y,float nearPlane=.05f) const {
        if (!valid_ || !point.finite()) return false;
        const Vec3 delta=point-camera_.pos;
        const float depth=delta.dot(camera_.fwd);
        if (depth<nearPlane || depth<=.05f) return false;
        const float scale=focal_/depth;
        x=width_*.5f+delta.dot(camera_.right)*scale;
        y=height_*.5f-delta.dot(camera_.up)*scale;
        return std::isfinite(x) && std::isfinite(y);
    }
    template<class Point>
    bool pose(const Vec3* joints,int count,Point* screen,ScreenBounds& bounds) const {
        if (!joints || !screen || count<2 || !valid_) return false;
        bounds={std::numeric_limits<float>::max(),std::numeric_limits<float>::max(),
                -std::numeric_limits<float>::max(),-std::numeric_limits<float>::max()};
        const float limit=std::max(width_,height_)*8.f;
        for (int i=0;i<count;++i) {
            if (!project(joints[i],screen[i].x,screen[i].y,.25f)) return false;
            const float x=screen[i].x,y=screen[i].y;
            if (std::fabs(x)>limit || std::fabs(y)>limit) return false;
            bounds.left=std::min(bounds.left,x); bounds.right=std::max(bounds.right,x);
            bounds.top=std::min(bounds.top,y); bounds.bottom=std::max(bounds.bottom,y);
        }
        if (bounds.right<0 || bounds.left>width_ || bounds.bottom<0 || bounds.top>height_) return false;
        bounds.left=std::max(0.f,bounds.left-3.f); bounds.right=std::min(float(width_),bounds.right+3.f);
        bounds.top=std::max(0.f,bounds.top-3.f); bounds.bottom=std::min(float(height_),bounds.bottom+3.f);
        return bounds.right>bounds.left && bounds.bottom>bounds.top;
    }
private:
    Camera camera_{};
    int width_=0,height_=0;
    float focal_=0;
    bool valid_=false;
};



inline bool project_pose_bounds(const Vec3* points,int count,const Camera& camera,
                                int width,int height,ScreenBounds& bounds) {
    if (!points || count<2 || !camera.valid || width<=0 || height<=0) return false;
    bounds={std::numeric_limits<float>::max(),std::numeric_limits<float>::max(),
            -std::numeric_limits<float>::max(),-std::numeric_limits<float>::max()};
    for (int i=0;i<count;++i) {
        float x=0,y=0;
        if ((points[i]-camera.pos).dot(camera.fwd)<.25f ||
            !world_to_screen(points[i],camera,width,height,x,y)) return false;
        const float limit=std::max(width,height)*8.f;
        if (std::fabs(x)>limit || std::fabs(y)>limit) return false;
        bounds.left=std::min(bounds.left,x); bounds.right=std::max(bounds.right,x);
        bounds.top=std::min(bounds.top,y); bounds.bottom=std::max(bounds.bottom,y);
    }
    if (bounds.right<0 || bounds.left>width || bounds.bottom<0 || bounds.top>height) return false;
    bounds.left=std::max(0.f,bounds.left-3.f); bounds.right=std::min(float(width),bounds.right+3.f);
    bounds.top=std::max(0.f,bounds.top-3.f); bounds.bottom=std::min(float(height),bounds.bottom+3.f);
    return bounds.right>bounds.left && bounds.bottom>bounds.top;
}


inline bool project_body_bounds(const Vec3& feet, const Vec3& head, float radius, const Camera& camera, int width, int height, ScreenBounds& bounds) {
    if (!camera.valid || !feet.finite() || !head.finite() || !camera_basis_valid(camera)) return false;
    if (width <= 0 || height <= 0 || radius <= 0.0f) return false;
    const float minX = std::min(feet.x, head.x) - radius, maxX = std::max(feet.x, head.x) + radius;
    const float minY = std::min(feet.y, head.y), maxY = std::max(feet.y, head.y);
    const float minZ = std::min(feet.z, head.z) - radius, maxZ = std::max(feet.z, head.z) + radius;
    if (maxY - minY < 0.1f) return false;
    Vec3 vertices[8];
    for (int i = 0; i < 8; ++i) {
        const Vec3 w{ (i & 1) ? maxX : minX, (i & 2) ? maxY : minY, (i & 4) ? maxZ : minZ };
        const Vec3 rel = w - camera.pos;
        vertices[i] = { rel.dot(camera.right), rel.dot(camera.up), rel.dot(camera.fwd) };
    }
    constexpr float nearPlane = 0.25f;
    const float focal = (height * 0.5f) / std::tan(camera.fov * 3.14159265358979323846f / 360.0f);
    bounds = { std::numeric_limits<float>::max(), std::numeric_limits<float>::max(),
               -std::numeric_limits<float>::max(), -std::numeric_limits<float>::max() };
    
    
    
    for (const auto& v : vertices) {
        if (v.z < nearPlane) return false;
    }
    for (const auto& v : vertices) {
        const float x = width * 0.5f + v.x * focal / v.z;
        const float y = height * 0.5f - v.y * focal / v.z;
        if (!std::isfinite(x) || !std::isfinite(y)) return false;
        const float lim = std::max(width, height) * 8.0f;
        if (std::fabs(x) > lim || std::fabs(y) > lim) return false;
        bounds.left = std::min(bounds.left, x); bounds.right = std::max(bounds.right, x);
        bounds.top = std::min(bounds.top, y); bounds.bottom = std::max(bounds.bottom, y);
    }
    if (bounds.right < 0 || bounds.left > width || bounds.bottom < 0 || bounds.top > height) return false;
    
    
    bounds.left = std::clamp(bounds.left, 0.0f, static_cast<float>(width));
    bounds.right = std::clamp(bounds.right, 0.0f, static_cast<float>(width));
    bounds.top = std::clamp(bounds.top, 0.0f, static_cast<float>(height));
    bounds.bottom = std::clamp(bounds.bottom, 0.0f, static_cast<float>(height));
    if (bounds.right - bounds.left > width * 0.55f && bounds.bottom - bounds.top > height * 0.75f) return false;
    return bounds.right - bounds.left > 0.1f && bounds.bottom - bounds.top > 0.1f;
}

namespace aim_outline {
struct OutlinePoint { float x = 0, y = 0; };
struct Outline { OutlinePoint vertices[6]{}; int count = 0; };

inline Outline polygon(int shape) {
    Outline result;
    result.count = shape == 2 ? 5 : 6;
    for (int i = 0; i < result.count; ++i) {
        const int index = shape == 2 ? (i * 2) % 5 : i;
        const float angle = -1.57079632679f + index * 6.28318530718f / result.count;
        result.vertices[i] = { std::cos(angle), std::sin(angle) };
    }
    return result;
}

inline bool inside(int shape, float x, float y) {
    if (!std::isfinite(x) || !std::isfinite(y)) return false;
    if (shape != 1 && shape != 2) return x * x + y * y <= 1.0f;
    const Outline outline = polygon(shape);
    int winding = 0;
    for (int i = 0; i < outline.count; ++i) {
        const OutlinePoint a = outline.vertices[i], b = outline.vertices[(i + 1) % outline.count];
        const float cross = (b.x - a.x) * (y - a.y) - (b.y - a.y) * (x - a.x);
        if (std::fabs(cross) < 1e-5f && x >= std::min(a.x, b.x) - 1e-5f && x <= std::max(a.x, b.x) + 1e-5f &&
            y >= std::min(a.y, b.y) - 1e-5f && y <= std::max(a.y, b.y) + 1e-5f) return true;
        if (a.y <= y) { if (b.y > y && cross > 0) ++winding; }
        else if (b.y <= y && cross < 0) --winding;
    }
    return winding != 0;
}
}
