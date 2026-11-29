#pragma once
#include <cmath>
#include <cstring>
// SDL emulated pixel-register bridge. Header 0 holds the live count; header 1
// holds the union's XY minimum and maximum. Each event has three float4 rows:
// position/level/outer radius, heading/strength/age, and
// kind/core radius/hover strength/physical rotor admission. Core radius and hover
// strength are zero for moving rotors, jets, impacts and older captures. Admission
// (c.w) is one for a rotor driving the physical field; it suppresses that rotor's
// analytic overlay only on version-2/3 projected surfaces. Older captures use zero.
namespace WaterAircraftRipple {
constexpr unsigned MaxEvents = 16;
constexpr unsigned Register = 896;
constexpr unsigned HeaderRegisters = 2;
constexpr unsigned EventRegisters = 3;
constexpr unsigned Registers = HeaderRegisters + MaxEvents * EventRegisters;
constexpr unsigned EndRegister = Register + Registers;
// Physical-only projected draws already carry this signal in their vertices.
// Select the ordinary material before compiling or uploading the analytic packet;
// keep malformed/old data on its previous path rather than hiding its events.
inline bool HasAnalyticEvents(const float (*packet)[4],float projectedMode,float river)
{
    if(!packet || !(packet[0][0]>0.0f)) return false;
    if((projectedMode!=2.0f && projectedMode!=3.0f) || river!=0.0f) return true;
    const float count=packet[0][0];
    if(!std::isfinite(count) || count>MaxEvents || count!=float(unsigned(count))) return true;
    for(unsigned i=0;i<unsigned(count);++i) {
        const unsigned first=HeaderRegisters+i*EventRegisters;
        for(unsigned row=0;row<EventRegisters;++row)
            for(unsigned lane=0;lane<4;++lane)
                if(!std::isfinite(packet[first+row][lane])) return true;
        const float *kind=packet[first+2];
        if(kind[0]!=0.0f || kind[3]!=1.0f) return true;
    }
    return false;
}

// Version 3 reserves the diffuse green byte for local physical white-water coverage.
// Preserve obstacle attenuation (red), authored blue and shroud opacity (alpha).
inline unsigned EncodeSurfaceFoam(unsigned diffuse,float coverage)
{
    coverage=std::isfinite(coverage) && coverage>0.0f ? (coverage<1.0f?coverage:1.0f) : 0.0f;
    return (diffuse&~0x0000ff00u) | (unsigned(coverage*255.0f+0.5f)<<8);
}

// River strips and animated grids use both original UVs. Blue carries a
// signed height in [-2,2]; quantize toward zero to preserve floor clearance.
inline unsigned EncodeMeshHeight(unsigned diffuse,float &height)
{
    const int code=int(height*63.0f);
    height=float(code)/63.0f;
    return (diffuse&~0xffu)|unsigned(128+code);
}

inline bool IsDiagnostic(const char *name)
{
    return name && (std::strcmp(name,"aircraft-ripples")==0 || std::strcmp(name,"aircraft-reflection")==0
        || std::strcmp(name,"aircraft-interference")==0);
}
}
