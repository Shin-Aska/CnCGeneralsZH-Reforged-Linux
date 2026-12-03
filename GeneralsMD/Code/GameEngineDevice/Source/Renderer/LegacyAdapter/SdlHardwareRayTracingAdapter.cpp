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
#include "LegacyRenderDispatch.h"
#include "PosixDevice9.h"
#include "SdlHardwareRayTracing.h"
#include "Platform/HardwareRaySun.h"
namespace HardwareRayTracing {
bool Probe(IDirect3DDevice9 *device,std::string &error) { auto *adapter=dynamic_cast<PosixDevice9 *>(device); return Probe(adapter ? adapter->Get_Gpu() : nullptr,error); }
bool Available(IDirect3DDevice9 *device) {std::string error; return Probe(device,error);}
}
