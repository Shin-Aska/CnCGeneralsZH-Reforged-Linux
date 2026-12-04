// Negative knowledge about D3D9 bytecode only; SDL shaders are independent.
#pragma once

#if defined(__linux__) || defined(ZH_RENDERER_SDL_VULKAN)
// Unknown, unbound, or custom compilers must keep their original preparation.
bool D3DX9_Bytecode_Compiler_Known_Unavailable();
#else
// Preserve Windows compiler/DLL backends and other platforms conservatively.
inline bool D3DX9_Bytecode_Compiler_Known_Unavailable() { return false; }
#endif
