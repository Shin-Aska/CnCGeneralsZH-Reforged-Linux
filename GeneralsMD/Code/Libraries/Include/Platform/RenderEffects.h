// Shared per-model cosmetic dispatch. Support is independent of options and current drawing.
#pragma once
namespace RenderEffects {
void AllowDrawEffects(bool allowed);
bool DrawEffectsAvailable();
bool TakesDrawEffect(unsigned effect);
void SetDrawEffect(unsigned effect, const float parameters[4]);
unsigned RequestedDrawEffect(float parameters[4]);
// Battle marks, Classic water splashes and the building collapse: plain draws, so the Direct3D 11
// picture on Windows and any live SDL GPU device elsewhere. Not under -d3d9 or headless.
bool WorldEffectsAvailable();
// The burn-away at the end of a death (DRAW_EFFECT_DISSOLVE): the Direct3D 11 frame outside Classic.
// Not under -d3d9, headless or the SDL GPU device, where the dead keep sinking into the ground.
bool DissolveAvailable();
}
