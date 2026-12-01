// Client-only airborne cadence, independent of water-surface forcing.
#pragma once
namespace AircraftSurfacePolicy {
constexpr float RotorSurfaceHeight=140.0f,JetSurfaceHeight=140.0f,FastJetSurfaceHeight=220.0f;
inline float GroundEffectShare(float height) {
    if(height < -2.0f || height >=60.0f) return 0;
    if(height<=20.0f) return 1;
    return (60.0f-height)/40.0f;
}
// Roll is explicitly supplied by the client. Full/absent effects consume no
// random sample; only the 20–60 transition samples its existing particle stream.
template<class Roll> bool EmitGroundEffect(float height,Roll roll) {
    const float share=GroundEffectShare(height);
    return share>=1.0f || (share>0.0f && roll()<share);
}
}
