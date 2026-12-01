#pragma once

#include <algorithm>
#include <cmath>

namespace AircraftWaterSurface {

inline float Smooth(float x) {
    x=std::clamp(x,0.0f,1.0f);
    return x*x*(3.0f-2.0f*x);
}

struct JetPass {
    float forwardX=0,forwardY=0,speed=0,boom=0,length=0;
};

// One measured piece of flight path. Its endpoints and passage time stay fixed
// even if the aircraft turns, disappears, or begins another pass.
struct JetWave {
    float x,y,level,radius,strength;
    JetPass pass;
    double end;
    unsigned owner;
    static constexpr float Lifetime=2.15f;
    // Shared by physical and foam-only flight history. Never bridge a gap,
    // turn, owner/level transition or a different passage speed/pressure.
    bool CanExtend(const JetWave &next) const {
        const JetPass &p=next.pass;
        const float startX=next.x-p.forwardX*p.length,startY=next.y-p.forwardY*p.length;
        const float side=p.forwardY*pass.forwardX-p.forwardX*pass.forwardY;
        return owner==next.owner && std::fabs(next.end-end-p.length/p.speed)<.001 && level==next.level
            && std::fabs(startX-x)<.05f && std::fabs(startY-y)<.05f
            && p.forwardX*pass.forwardX+p.forwardY*pass.forwardY>.99999f
            && std::fabs(side)*pass.length<.05f && pass.length+p.length<=128.0f
            && std::fabs(p.speed-pass.speed)<.25f && std::fabs(strength-next.strength)<.002f
            && std::fabs(pass.boom-p.boom)<.002f && radius==next.radius;
    }
    float Spread(float age) const {
        age=std::max(age,0.0f);
        // The shoulders run out quickly at first and slow as the front disperses.
        return .42f*radius+(23+112*pass.boom)*age/(1+.83f*age);
    }
    float Width(float age) const { return 9+3*pass.boom+2*std::max(age,0.0f); }
    struct Bounds { float minX,minY,maxX,maxY; };
    Bounds Extent(float age) const {
        const float startX=x-pass.forwardX*pass.length,startY=y-pass.forwardY*pass.length;
        const float oldest=age+pass.length/pass.speed;
        const float lateral=Spread(oldest)+Width(oldest)*1.5f+3;
        const float padX=std::fabs(pass.forwardY)*lateral+12,padY=std::fabs(pass.forwardX)*lateral+12;
        return {std::min(x,startX)-padX,std::min(y,startY)-padY,
                std::max(x,startX)+padX,std::max(y,startY)+padY};
    }
    struct Response { float height,foam; };
    Response At(float dx,float dy,float endAge) const {
        const float along=dx*pass.forwardX+dy*pass.forwardY;
        // Integral of a short longitudinal kernel over the segment. Contiguous
        // straight segments sum to one even at different logic tick rates.
        constexpr float filter=10;
        if(along>=filter || along<=-pass.length-filter) return {};
        const float coverage=Smooth((along+pass.length+filter)/(2*filter))-Smooth((along+filter)/(2*filter));
        const float age=std::max(0.0f,endAge-along/pass.speed);
        if(age>=Lifetime) return {};
        const float across=std::fabs(dy*pass.forwardX-dx*pass.forwardY);
        const float width=Width(age);
        const float distance=across-Spread(age);
        // Signed crest and its following trough. A narrower broken strip of
        // aerated water lingers along the original flight path.
        const float crest=1-Smooth(std::fabs(distance)/width);
        const float trough=1-Smooth(std::fabs(distance+1.25f*width)/width);
        const float centre=1-Smooth(across/(.60f*radius+4+age*3));
        const float gain=strength*coverage*Smooth((age+.035f)/.14f)*(1-Smooth((age-.25f)/(Lifetime-.25f)));
        return {gain*((1.30f+.65f*pass.boom)*crest-(.77f+.48f*pass.boom)*trough-.40f*centre),
                gain*((.82f+.26f*pass.boom)*crest+(.60f+.20f*pass.boom)*centre)};
    }
};
}
