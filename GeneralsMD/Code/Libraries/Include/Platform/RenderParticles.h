// Native sorted-billboard policy. Backend identity and user options remain separate.
#pragma once
namespace RenderParticles {
void AllowEnhancements(bool allowed); // Classic keeps the original hard/plain picture
void SetSoftParticles(bool enabled);
void SetFireLook(bool enabled);
void TakeSceneDepth(); // only a real billboard batch requests the independent main depth
}
