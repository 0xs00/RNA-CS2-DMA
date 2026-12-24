#pragma once
#include <d3d11.h>
#include <cmath>
#include "imgui/imgui.h"

namespace ModelPreview
{
    struct Vec
    {
        float x, y, z;
        Vec() : x(0.f), y(0.f), z(0.f) {}
        Vec(float x, float y, float z) : x(x), y(y), z(z) {}
        Vec operator+(const Vec& o) const { return { x + o.x, y + o.y, z + o.z }; }
        Vec operator-(const Vec& o) const { return { x - o.x, y - o.y, z - o.z }; }
        Vec operator*(float f) const { return { x * f, y * f, z * f }; }
        Vec& operator+=(const Vec& o) { x += o.x; y += o.y; z += o.z; return *this; }
        float Length() const { return std::sqrt(x * x + y * y + z * z); }
        bool IsZero() const { return x == 0.f && y == 0.f && z == 0.f; }
    };

    bool Init(ID3D11Device* device, ID3D11DeviceContext* context);
    void Shutdown();
    const char* Error();

    constexpr int kModelCT = 0;
    constexpr int kModelT = 1;
    void SetModel(int which);

    void SetCamera(float yaw, float pitch, const ImVec2& viewport_size);
    ImTextureID Render();
    bool Project(const Vec& world, const ImVec2& origin, ImVec2& out);
    Vec Bone(int id);
    void SetIdle(float time, float strength);

    void PremultipliedBlend(const ImDrawList*, const ImDrawCmd*);
    void SilhouetteBlend(const ImDrawList*, const ImDrawCmd*);
    bool HasSilhouette();
}
