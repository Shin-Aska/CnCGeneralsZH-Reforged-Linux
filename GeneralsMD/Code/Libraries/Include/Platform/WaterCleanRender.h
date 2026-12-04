/* Copyright 2026. SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "Platform/WaterCleanPrecompute.h"
#if !defined(_WIN32) || defined(ZH_RENDERER_SDL_GPU)
class IDirect3DDevice9;
bool PosixWaterCleanBind(IDirect3DDevice9 *,const WaterCleanPrecompute::Image *,const WaterCleanPrecompute::Image *,bool mainLevel=false);
void PosixWaterCleanClear(IDirect3DDevice9 *);
#endif
