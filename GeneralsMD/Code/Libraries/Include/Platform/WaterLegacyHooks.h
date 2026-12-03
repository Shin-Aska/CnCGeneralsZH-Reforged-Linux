/*
**	Copyright 2026 İlyas Akın
**	Additional terms under GNU GPL section 7 apply: see LICENSE.md.
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/
// Legacy WW3D water device hooks. Native SDL and shader code consume the neutral water headers.
#pragma once
#include <cstdint>
#include <string>
#include "Platform/WaterShoreOverlay.h"
#include "Platform/WaterPathTracing.h"

struct IDirect3DDevice9;

#if defined(ZH_RENDERER_SDL_VULKAN)
// The W3D water renderer reaches the SDL device through these, beside PosixWaterShore*.
bool PosixWaterGpuAvailable(IDirect3DDevice9 *);
// Nonzero when the patch may omit analytic heights the FFT replaces; see Begin_Prepared_Water_Fft.
uint64_t PosixWaterFftBegin(IDirect3DDevice9 *);
void PosixWaterFftEnd(IDirect3DDevice9 *,uint64_t token);
#endif

#if defined(ZH_RENDERER_SDL_GPU)
// Scope is one actual WaterRender call. Null tags clear pending metadata immediately.
void PosixWaterShoreBegin(IDirect3DDevice9 *,bool enabled);
void PosixWaterShoreEnd(IDirect3DDevice9 *);
void PosixWaterShorePatch(IDirect3DDevice9 *,const WaterShoreOverlay::Quad *);
void PosixWaterOpenSea(IDirect3DDevice9 *, bool enabled);
void PosixWaterMarkTimingMirror(IDirect3DDevice9 *);
void PosixWaterShoreTrack(IDirect3DDevice9 *,const WaterShoreOverlay::Quad *);
namespace WaterShoreOverlay {
struct Scope {
    IDirect3DDevice9 *device;
    Scope(IDirect3DDevice9 *d,bool enabled):device(d){PosixWaterShoreBegin(d,enabled);}
    ~Scope(){PosixWaterShoreEnd(device);}
    Scope(const Scope &)=delete;
    Scope &operator=(const Scope &)=delete;
};
}
#else
// The Direct3D 11 backend draws the Modern water without the shore overlay's second pass yet: the
// coast keeps the foam the surface shader draws itself.
inline void PosixWaterShorePatch(IDirect3DDevice9 *,const WaterShoreOverlay::Quad *) {}
// The open-sea split only selects programs on the SDL device (port rule 2).
inline void PosixWaterOpenSea(IDirect3DDevice9 *, bool) {}
inline void PosixWaterShoreTrack(IDirect3DDevice9 *,const WaterShoreOverlay::Quad *) {}
namespace WaterShoreOverlay {
struct Scope {
    Scope(IDirect3DDevice9 *,bool) {}
    Scope(const Scope &)=delete;
    Scope &operator=(const Scope &)=delete;
};
}
#endif

namespace WaterPathTracing {

// Called only for the selected experimental mode. Geometry is copied/built only
// when its fingerprint changes. An unchanged view accumulates up to 64 samples.
// False means no usable capture: the caller should draw its planar fallback.
// A nonzero revision must change whenever triangle data or the optional material
// packet changes. Zero asks the backend to hash both; cached exporters can avoid that.
bool Prepare(IDirect3DDevice9 *device, const std::vector<Triangle> &triangles, const View &view,
    uint64_t revision = 0,const PrimaryMaterialPacket *materials = nullptr);
// Explicit one-bounce hardware variant. Failure leaves selection/fallback to the caller.
bool HardwareRequested();
bool HardwarePathRequested();
bool HardwareAvailable(IDirect3DDevice9 *device, bool pathTracing = false);
bool HasCapture(IDirect3DDevice9 *device);
bool PrepareHardware(IDirect3DDevice9 *device, const std::vector<Triangle> &triangles, const View &view,
    uint64_t revision = 0, const PrimaryMaterialPacket *materials = nullptr);
// Optional source-order static prefix; renderer derives its packed size after degenerate filtering.
bool PrepareHardwarePath(IDirect3DDevice9 *device, const std::vector<Triangle> &triangles, const View &view,
    uint64_t revision = 0, const PrimaryMaterialPacket *materials = nullptr, size_t staticTriangleCount = 0);
void Clear(IDirect3DDevice9 *device);
std::string Report(IDirect3DDevice9 *device);
}
