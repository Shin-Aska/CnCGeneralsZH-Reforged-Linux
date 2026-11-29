#pragma once
#include "Platform/WaterAircraftRipple.h"
#include "Platform/WaterSurfaceModel.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>

// Conservative screen footprint of all live events. Failure means use the full viewport.
namespace WaterAircraftScissor {
struct Rect { int32_t x, y, w, h; };
inline bool Project(const float packet[][4], const float m[16], const float viewport[4], Rect clip, Rect &out) {
    // SDL scissors use signed 32-bit positions and extents. Reject unsupported
    // endpoints before either addition or conversion can overflow that range.
    const int64_t clipRight = int64_t(clip.x) + clip.w;
    const int64_t clipBottom = int64_t(clip.y) + clip.h;
    if (clip.w <= 0 || clip.h <= 0 || clipRight > (std::numeric_limits<int32_t>::max)()
        || clipBottom > (std::numeric_limits<int32_t>::max)()) return false;
    for (unsigned i = 0; i < 4; ++i)
        if (!std::isfinite(viewport[i])) return false;
    if (viewport[2] <= 0 || viewport[3] <= 0) return false;
    if (!std::isfinite(packet[0][0]) || packet[0][0] < 1
        || packet[0][0] > float(WaterAircraftRipple::MaxEvents)) return false;

    const int count = int(packet[0][0]);
    double minX = 1e30, minY = 1e30, maxX = -1e30, maxY = -1e30;
    for (int i = 0; i < count; ++i) {
        const float *event = packet[WaterAircraftRipple::HeaderRegisters + i * WaterAircraftRipple::EventRegisters];
        for (unsigned component = 0; component < 4; ++component)
            if (!std::isfinite(event[component])) return false;
        if (event[3] <= 0) return false;
        // The shader accepts mean levels within two units of the event level.
        const double zpad = double(WaterSurfaceModel::MaxDisplacement) + 2.0;
        for (int corner = 0; corner < 8; ++corner) {
            const double x = double(event[0]) + ((corner & 1) ? event[3] : -event[3]);
            const double y = double(event[1]) + ((corner & 2) ? event[3] : -event[3]);
            const double z = double(event[2]) + ((corner & 4) ? zpad : -zpad);
            const double cx = x*m[0] + y*m[4] + z*m[8] + m[12];
            const double cy = x*m[1] + y*m[5] + z*m[9] + m[13];
            const double w = x*m[3] + y*m[7] + z*m[11] + m[15];
            // A box crossing the eye plane has no bounded projected rectangle.
            if (!std::isfinite(cx) || !std::isfinite(cy) || !std::isfinite(w) || w <= 1e-4) return false;
            const double sx = viewport[0] + (cx/w + 1)*0.5*viewport[2];
            const double sy = viewport[1] + (1 - cy/w)*0.5*viewport[3];
            if (!std::isfinite(sx) || !std::isfinite(sy)) return false;
            minX = (std::min)(minX, sx);
            maxX = (std::max)(maxX, sx);
            minY = (std::min)(minY, sy);
            maxY = (std::max)(maxY, sy);
        }
    }
    // Clamp before converting to int, including a margin for raster rounding and derivatives.
    const auto clampX = [&](double x) { return (std::max)(double(clip.x), (std::min)(double(clipRight), x)); };
    const auto clampY = [&](double y) { return (std::max)(double(clip.y), (std::min)(double(clipBottom), y)); };
    const double left = clampX(std::floor(minX) - 3), right = clampX(std::ceil(maxX) + 3);
    const double top = clampY(std::floor(minY) - 3), bottom = clampY(std::ceil(maxY) + 3);
    out = {int32_t(left), int32_t(top), int32_t(right - left), int32_t(bottom - top)};
    return true;
}
}
