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
#include "Platform/WaterLegacyHooks.h"
#include "LegacyRenderDispatch.h"
#include "SdlGpuFrame.h"
#include "PosixDevice9.h"
#include "Platform/WaterPathTracing.h"
#include "Platform/HardwareRaySun.h"
#include <cstdlib>
#include <cstring>

namespace WaterPathTracing {
bool Prepare(IDirect3DDevice9 *device, const std::vector<Triangle> &triangles, const View &view, uint64_t revision, const PrimaryMaterialPacket *materials)
{
    auto *posix = dynamic_cast<PosixDevice9 *>(device);
    return posix && posix->Get_Gpu() && posix->Get_Gpu()->Prepare_Water_Path(triangles,view,revision,materials);
}
bool HardwareRequested()
{
#if defined(ZH_SDL_GPU_VULKAN_SIDECAR)
    const char *value = std::getenv("ZH_HARDWARE_WATER_REFLECTIONS");
    return (value && std::strcmp(value, "1") == 0) || HardwarePathRequested();
#else
    return false;
#endif
}
bool HardwarePathRequested()
{
#if defined(ZH_SDL_GPU_VULKAN_SIDECAR)
    const char *value = std::getenv("ZH_HARDWARE_WATER_PATH_TRACING");
    return value && std::strcmp(value, "1") == 0;
#else
    return false;
#endif
}
bool HardwareAvailable(IDirect3DDevice9 *device, bool pathTracing)
{
    auto *posix = dynamic_cast<PosixDevice9 *>(device);
    return posix && posix->Get_Gpu() && posix->Get_Gpu()->Water_Hardware_Available(pathTracing);
}
bool HasCapture(IDirect3DDevice9 *device)
{
    auto *posix = dynamic_cast<PosixDevice9 *>(device);
    return posix && posix->Get_Gpu() && posix->Get_Gpu()->Water_Path_Texture();
}
bool PrepareHardware(IDirect3DDevice9 *device, const std::vector<Triangle> &triangles, const View &view,
    uint64_t revision, const PrimaryMaterialPacket *materials)
{
    auto *posix = dynamic_cast<PosixDevice9 *>(device);
    return posix && posix->Get_Gpu() && posix->Get_Gpu()->Prepare_Water_Path(triangles,view,revision,materials,true);
}
bool PrepareHardwarePath(IDirect3DDevice9 *device, const std::vector<Triangle> &triangles, const View &view,
    uint64_t revision, const PrimaryMaterialPacket *materials, size_t staticTriangleCount)
{
    auto *posix = dynamic_cast<PosixDevice9 *>(device);
    return posix && posix->Get_Gpu() && posix->Get_Gpu()->Prepare_Water_Path(triangles,view,revision,materials,true,true,staticTriangleCount);
}
void Clear(IDirect3DDevice9 *device)
{
    auto *posix = dynamic_cast<PosixDevice9 *>(device);
    if (posix && posix->Get_Gpu()) posix->Get_Gpu()->Clear_Water_Path();
}
std::string Report(IDirect3DDevice9 *device)
{
    auto *posix = dynamic_cast<PosixDevice9 *>(device);
    return posix && posix->Get_Gpu() ? posix->Get_Gpu()->Water_Path_Report() : "water path tracing has no GPU device";
}
}
