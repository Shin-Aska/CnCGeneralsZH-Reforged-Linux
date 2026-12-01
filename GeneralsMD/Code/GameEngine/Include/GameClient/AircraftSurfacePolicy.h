// Client-only airborne cadence and wet-rotor events. Jet forcing is separate.
#pragma once
#include <cmath>
namespace AircraftSurfacePolicy {
// Fixed-world receipt for one wet rotor burst. The particle system fills frame
// only after a CPU/GPU particle is admitted; generation rejects reset/reused IDs.
struct RotorSpray {
    unsigned owner=0,frame=0,firstFrame=0,generation=0;
    float x=0,y=0,level=0,radius=0,strength=0;
};
inline bool ValidRotorSpray(const RotorSpray &s) {
    return s.firstFrame<=s.frame && std::isfinite(s.x) && std::isfinite(s.y) && std::isfinite(s.level)
        && std::fabs(s.x)<=1000000 && std::fabs(s.y)<=1000000 && std::fabs(s.level)<=1000000
        && std::isfinite(s.radius) && s.radius>=32 && s.radius<=112
        && std::isfinite(s.strength) && s.strength>0 && s.strength<=1;
}
inline bool ViableRotorSprayParticle(unsigned lifetime,float size,float growth) {
    return lifetime>1 && std::isfinite(size) && std::isfinite(growth) && (size>0 || growth>0);
}
// One actual burst authorizes one logic interval, never the whole catch-up gap.
// The next sync consumes it; fixed solver subticks can share that interval.
inline float RotorSprayShare(const RotorSpray &s,double begin,double end,float fps) {
    const double first=double(s.frame)/fps,last=(double(s.frame)+1)/fps;
    const double lo=begin>first?begin:first,hi=end<last?end:last;
    const float share=hi>lo && end>begin?float((hi-lo)/(end-begin)):0;
    return share<1?share:1;
}
inline float FoamSmooth(float x) { x=x<0?0:x>1?1:x;return x*x*(3-2*x); }
// Original uneven downwash footprint, shared by physical and overflow aeration.
inline float RotorFoamCoverage(float dx,float dy,float radius,float strength,float phase,float ramp,float time,float depth) {
    if(depth<=.5f) return 0;
    const float r2=(dx*dx+dy*dy)/(radius*radius);
    if(r2>=.81f) return 0;
    const float uneven=1+.30f*std::sin(.055f*dx+.039f*dy+.37f*time+phase);
    const float inner=.25f+.75f*FoamSmooth((r2-.01f)/.15f),outer=1-FoamSmooth((r2-.25f)/.56f);
    const float patch=.10f+.90f*FoamSmooth((uneven-.85f)/.35f),foamDepth=FoamSmooth((depth-.5f)/2.5f);
    const float gain=1.35f*strength;
    return (gain<1?gain:1)*ramp*inner*outer*patch*foamDepth;
}
constexpr float RotorStrengthHeight=140.0f,JetSurfaceHeight=140.0f,FastJetSurfaceHeight=220.0f;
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
