#pragma once
#include <cmath>

namespace LineupAim
{
    constexpr float kRadians = 3.14159265358979323846f / 180.f;
    constexpr float kMarkerDistance = 512.f;

    template<class Matrix>
    bool ProjectAnchored(float pitch, float yaw, float ox, float oy, float oz, float eyeHeight,
                         const Matrix& view, float width, float height, float& sx, float& sy)
    {
        if (!std::isfinite(pitch) || !std::isfinite(yaw) || !std::isfinite(eyeHeight) ||
            eyeHeight < 20.f || eyeHeight > 80.f || width <= 0 || height <= 0) return false;
        const float p = pitch * kRadians, y = yaw * kRadians;
        const float x = ox + kMarkerDistance * std::cos(p) * std::cos(y);
        const float wy = oy + kMarkerDistance * std::cos(p) * std::sin(y);
        const float z = oz + eyeHeight - kMarkerDistance * std::sin(p);
        const float w = view[3][0]*x + view[3][1]*wy + view[3][2]*z + view[3][3];
        if (!std::isfinite(w) || w < .001f) return false;
        sx = width*.5f * (1.f + (view[0][0]*x + view[0][1]*wy + view[0][2]*z + view[0][3])/w);
        sy = height*.5f * (1.f - (view[1][0]*x + view[1][1]*wy + view[1][2]*z + view[1][3])/w);
        return std::isfinite(sx) && std::isfinite(sy);
    }

    template<class Matrix>
    bool FromCamera(const Matrix& view, float& pitch, float& yaw)
    {
        for (int row = 0; row < 4; ++row)
            for (int col = 0; col < 4; ++col)
                if (!std::isfinite(view[row][col])) return false;
        float x = view[0][1] * view[1][2] - view[0][2] * view[1][1];
        float y = view[0][2] * view[1][0] - view[0][0] * view[1][2];
        float z = view[0][0] * view[1][1] - view[0][1] * view[1][0];
        const float facing = x * view[3][0] + y * view[3][1] + z * view[3][2];
        if (!std::isfinite(facing) || std::fabs(facing) < 1e-6f) return false;
        if (facing < 0.f) { x = -x; y = -y; z = -z; }
        pitch = std::atan2(-z, std::hypot(x, y)) / kRadians;
        yaw = std::atan2(y, x) / kRadians;
        return std::isfinite(pitch) && std::isfinite(yaw);
    }

    template<class Matrix>
    bool Project(float pitch, float yaw, const Matrix& view, float width, float height, float& sx, float& sy)
    {
        if (!std::isfinite(pitch) || !std::isfinite(yaw) || width <= 0 || height <= 0) return false;
        const float p = pitch * kRadians, y = yaw * kRadians;
        const float xDir = std::cos(p) * std::cos(y), yDir = std::cos(p) * std::sin(y), zDir = -std::sin(p);
        const float w = view[3][0] * xDir + view[3][1] * yDir + view[3][2] * zDir;
        if (!std::isfinite(w) || w < .001f) return false;
        sx = width * .5f * (1.f + (view[0][0] * xDir + view[0][1] * yDir + view[0][2] * zDir) / w);
        sy = height * .5f * (1.f - (view[1][0] * xDir + view[1][1] * yDir + view[1][2] * zDir) / w);
        return std::isfinite(sx) && std::isfinite(sy);
    }
}
