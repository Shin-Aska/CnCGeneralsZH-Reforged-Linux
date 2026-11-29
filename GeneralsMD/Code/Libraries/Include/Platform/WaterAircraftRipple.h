#pragma once
// SDL emulated pixel-register bridge. Header 0 holds the live count; header 1
// holds the union's XY minimum and maximum. Each event has three float4 rows:
// position/level/radius, heading/strength/age, and kind (rotor=0, jet=1, impact=2).
namespace WaterAircraftRipple {
constexpr unsigned MaxEvents = 16;
constexpr unsigned Register = 896;
constexpr unsigned HeaderRegisters = 2;
constexpr unsigned EventRegisters = 3;
constexpr unsigned Registers = HeaderRegisters + MaxEvents * EventRegisters;
constexpr unsigned EndRegister = Register + Registers;
}
