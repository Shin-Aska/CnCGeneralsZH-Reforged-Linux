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

// Associates legacy engine shaders with their generated/native shader implementation.
// Registration is required on both renderers even when no native Direct3D backend is linked.

#pragma once

#ifndef ENGINESHADERNAME_H
#define ENGINESHADERNAME_H

void Register_Engine_Shader(const void *shader, const char *name);

#if defined(ZH_RENDERER_SDL_GPU)
#include "Platform/RenderTypes.h"
void PosixDevice_Name_Shader(const void *shader, const char *name);
/// The engine's own D3D8 declaration a vertex declaration of the device's was decoded from
/// (d3d8shadertranslate), through its D3DVSD_END: kept on the declaration for capture version 3, so
/// the tests' shader interpreter can read the vN mapping from the tokens themselves.
void PosixDevice_Keep_D3D8_Declaration(void *declaration, const RenderUInt32 *d3d8_tokens);
#endif

#endif // ENGINESHADERNAME_H
