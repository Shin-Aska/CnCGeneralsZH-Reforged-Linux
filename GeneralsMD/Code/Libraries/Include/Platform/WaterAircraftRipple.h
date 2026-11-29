#pragma once
#include <cstring>
// SDL emulated pixel-register bridge. Header 0 holds the live count; header 1
// holds the union's XY minimum and maximum. Each event has three float4 rows:
// position/level/outer radius, heading/strength/age, and kind/core radius/hover strength.
// The last two values are zero for moving rotors, jets, impacts and older captures.
namespace WaterAircraftRipple {
constexpr unsigned MaxEvents = 16;
constexpr unsigned Register = 896;
constexpr unsigned HeaderRegisters = 2;
constexpr unsigned EventRegisters = 3;
constexpr unsigned Registers = HeaderRegisters + MaxEvents * EventRegisters;
constexpr unsigned EndRegister = Register + Registers;
inline bool IsDiagnostic(const char *name)
{
    return name && (std::strcmp(name,"aircraft-ripples")==0 || std::strcmp(name,"aircraft-reflection")==0
        || std::strcmp(name,"aircraft-interference")==0);
}
}
