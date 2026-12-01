// Client-only aeration beyond the physical water solver's budget.
#pragma once
#include "GameClient/AircraftJetWake.h"
#include "GameClient/AircraftSurfacePolicy.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace AircraftWaterSurface {
constexpr unsigned MaxFoamSources=128;
// Independent capacity: even 100 maximally sized, separated footprints (at most
// nine tiles each) fit without borrowing any of the 64 displacement tiles.
class FoamField {
public:
    static constexpr unsigned Cells=16,Samples=Cells*Cells,MaxTiles=1024;
    static constexpr float Spacing=8,Width=Cells*Spacing;
    static constexpr unsigned MaxJetWakes=MaxFoamSources*66;
    struct Tile {
        int x=0,y=0;
        float level=0;
        bool nonzero=false;
        double checked=0,driven=0;
        float depth[Samples]={},foam[Samples]={},drive[Samples]={};
    };
    static constexpr unsigned JetCells=4,JetSamples=JetCells*JetCells,MaxJetTiles=16384;
    static constexpr float JetWidth=JetCells*Spacing;
    static constexpr unsigned MaxJetTerrainQueries=MaxFoamSources*(JetSamples+1);
    struct JetTile {
        int x=0,y=0;float level=0;
        bool nonzero=false,allWet=false;
        unsigned protectedFrame=~0u;
        double driven=0,checked=0;
        float depth[JetSamples]={},foam[JetSamples]={};
    };
    unsigned jetTerrainQueries=0,jetAdmissionAttempts=0;
    static constexpr unsigned MaxJetAdmissionAttempts=MaxFoamSources+MaxJetTerrainQueries/JetSamples;
    unsigned JetTileCount() const {return unsigned(jetTiles.size());}
    unsigned depositCount=0,depositOwners[MaxFoamSources]={};
    // Active measured passes with real positive wet-cell writes this sync.
    // Released/older visible pieces are separately reported by jetFoamPieceCount.
    unsigned jetDepositCount=0,jetDepositOwners[MaxFoamSources]={},jetFoamPieceCount=0;
    unsigned JetWakeCount() const {return jetWakeCount;}
    bool HasJetFoam() const {return hadJetFoam;}
    template<class Visitor> void ForEachJetWave(Visitor visitor) const {
        for(unsigned n=0;n<jetWakeCount;++n) visitor(jetWakes[(firstJetWake+n)%MaxJetWakes]);
    }
    const std::vector<Tile> &Tiles() const {return tiles;}
    bool HasFoam() const {return hasFoam;}
    bool HasFoam(float level,bool jetsOnly=false,bool rotorsOnly=false) const {
        if(!jetsOnly) for(const auto &tile:tiles) if(tile.nonzero && tile.level==level) return true;
        if(!rotorsOnly) for(const auto &tile:jetTiles) if(tile.nonzero && tile.level==level) return true;
        return false;
    }
    void Reset() {
        tiles.clear();lookup.clear();jetWakes.clear();firstJetWake=jetWakeCount=0;
        jetTiles.clear();jetLookup.clear();nextJetRefresh=jetTerrainQueries=jetAdmissionAttempts=nextJetEviction=0;
        for(auto &s:sources) s=Source{};
        depositCount=jetDepositCount=jetFoamPieceCount=0;hasFoam=false;hasTime=false;time=0;nextRefresh=0;needsAdmission=true;hadJetFoam=false;rotorFrame=~0u;
    }
    void StopSource(unsigned owner) {
        for(auto &s:sources) if(s.active && s.owner==owner) s.active=false;
    }
    void BeginRotorFrame(unsigned frame,const AircraftSurfacePolicy::RotorSpray *sprays=nullptr,unsigned count=0,const bool *valid=nullptr) {
        if(rotorFrame==frame) return;
        rotorFrame=frame;
        for(auto &source:sources) {
            source.reserved=false;
            if(source.active && source.jet.speed==0 && source.frame!=frame) source.active=false;
            if(source.known && source.jet.speed==0) for(unsigned i=0;i<count;++i)
                source.reserved|=(!valid || valid[i]) && sprays[i].owner==source.owner && sprays[i].frame<frame && AircraftSurfacePolicy::ValidRotorSpray(sprays[i]);
        }
    }
    template<class Visitor> void ForEachRotorSpray(unsigned frame,Visitor visitor) const {
        for(const auto &source:sources) if(source.active && source.frame==frame && source.receipt) visitor(source.spray);
    }
    bool RotorPhase(unsigned owner,float &phase,float &speed,float &radius,double &at,double &birth) const {
        for(const auto &source:sources) if(source.known && source.owner==owner && source.jet.speed==0 && source.phaseKnown) {
            phase=source.phase;speed=source.phaseSpeed;radius=source.phaseRadius;at=source.phaseTime;birth=source.birth;return true;
        }
        return false;
    }
    void RememberRotorPhase(unsigned owner,float phase,float speed,float radius,double at) {
        for(auto &source:sources) if(source.known && source.owner==owner && source.jet.speed==0) {
            source.phaseKnown=true;source.phase=phase;source.phaseSpeed=speed;source.phaseRadius=radius;source.phaseTime=at;return;
        }
    }
    void AddSource(unsigned owner,float x,float y,float level,float radius,float strength,unsigned frame,JetPass jet={}) {
        if(jet.speed>0) SubmitSource(owner,x,y,level,radius,strength,frame,jet);
    }
private:
    void SubmitSource(unsigned owner,float x,float y,float level,float radius,float strength,unsigned frame,JetPass jet={}) {
        if(!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(level)||!std::isfinite(radius)||!std::isfinite(strength)
            || std::fabs(x)>1000000 || std::fabs(y)>1000000 || radius<=0 || strength<=0) return;
        if(jet.speed!=0 && (!(jet.speed>0) || !std::isfinite(jet.speed) || !std::isfinite(jet.boom)
            || jet.boom<0 || jet.boom>1 || !std::isfinite(jet.forwardX) || !std::isfinite(jet.forwardY)
            || !(jet.length>0 && jet.length<=Width) || jet.length/jet.speed>.20f
            || jet.forwardX*jet.forwardX+jet.forwardY*jet.forwardY<.99f
            || jet.forwardX*jet.forwardX+jet.forwardY*jet.forwardY>1.01f)) return;
        Source *slot=nullptr;
        for(auto &s:sources) if(s.owner==owner && (s.active || (jet.speed==0 && s.known && s.jet.speed==0))) {slot=&s;break;}
        // Unspraying owners may keep their existing ramp/identity, but cannot
        // claim a new aeration slot or evict a genuinely spraying owner.
        if(!slot) for(auto &s:sources) if(!s.known) {slot=&s;break;}
        if(!slot) for(auto &s:sources) if(!s.active && !s.reserved) {slot=&s;break;}
        if(!slot) for(auto &s:sources) if(s.jet.speed==0 && !s.receipt && !s.reserved) {slot=&s;slot->active=false;break;}
        if(!slot) return;
        if(!slot->known || slot->owner!=owner) {*slot=Source{};slot->birth=hasTime?time:0;}
        slot->known=true;
        slot->active=true;slot->owner=owner;slot->frame=frame;
        slot->x=x;slot->y=y;slot->level=level;slot->radius=jet.speed>0?std::clamp(radius,9.0f,25.0f):std::clamp(radius,32.0f,112.0f);
        slot->strength=std::clamp(strength,0.0f,1.0f);slot->jet=jet;
        slot->receipt=false;
    }
public:
    void AddRotorSpray(const AircraftSurfacePolicy::RotorSpray &spray,unsigned frame,bool confirmedWet=false) {
        if(spray.frame>=frame || !AircraftSurfacePolicy::ValidRotorSpray(spray)) return;
        BeginRotorFrame(frame);
        SubmitSource(spray.owner,spray.x,spray.y,spray.level,spray.radius,spray.strength,frame);
        for(auto &source:sources) if(source.active && source.owner==spray.owner) {
            if(source.spray.firstFrame!=spray.firstFrame) source.phaseKnown=false;
            source.receipt=true;source.spray=spray;
            source.checkedFrame=confirmedWet?frame:~0u;
            break;
        }
    }
    void RejectRotorSpray(unsigned owner,unsigned born) {
        for(auto &source:sources) if(source.active && source.owner==owner && source.receipt && source.spray.frame==born)
            source.receipt=false;
    }
    template<class Depth> void PrepareRotorSprays(unsigned frame,Depth depth) {
        for(auto &source:sources) if(source.active && source.frame==frame && source.receipt && source.checkedFrame!=frame) {
            source.checkedFrame=frame;
            const float wet=depth(source.x,source.y,source.level);
            if(!(wet>0) || !std::isfinite(wet)) source.receipt=false;
        }
    }
    // Skip the original admitted physical drivers: their exact existing foam
    // samples and time integration remain untouched.
    template<class Depth,class Physical> void Advance(unsigned frame,float fps,Depth depth,Physical physical) {
        if(!(fps>0) || !std::isfinite(fps)) return;
        const double now=double(frame)/fps;
        if(hasTime && now<=time) return;
        PrepareRotorSprays(frame,depth);
        depositCount=jetDepositCount=jetFoamPieceCount=jetTerrainQueries=jetAdmissionAttempts=0;
        currentFrame=frame;
        for(const auto &source:sources) if(source.active && source.frame==frame && source.jet.speed>0) {
            const int tile=JetFind(int(std::floor(source.x/JetWidth)),int(std::floor(source.y/JetWidth)),source.level);
            if(tile>=0) jetTiles[tile].protectedFrame=frame;
        }
        while(jetWakeCount && now-jetWakes[firstJetWake].end>=JetWave::Lifetime) {
            firstJetWake=(firstJetWake+1)%MaxJetWakes;--jetWakeCount;
        }
        const double elapsed=hasTime?now-time:1.0/fps;
        const float dt=float(std::min(elapsed,.2));
        if(!hasTime) for(auto &s:sources) if(s.active) s.birth=now-1.0/fps;
        hasTime=true;
        unsigned terrain=0;
        // Recheck a bounded number of old cells per client sync. The sparse
        // independent pool never changes the physics terrain/solver budgets.
        const unsigned refreshStart=nextRefresh,refreshLimit=needsAdmission?4:8;
        for(unsigned n=0;n<tiles.size() && terrain<refreshLimit;++n) {
            const unsigned i=(refreshStart+n)%unsigned(tiles.size());
            if(now-tiles[i].checked<2) continue;
            Refresh(tiles[i],now,depth);++terrain;
            nextRefresh=(i+1)%unsigned(tiles.size());
        }
        needsAdmission=false;
        for(auto &tile:tiles) std::fill(tile.drive,tile.drive+Samples,0.0f);
        // Round-robin admission gives a moving/new owner a turn even when
        // every other rotor is also entering uncached water in this frame.
        for(unsigned n=0;n<MaxFoamSources;++n) {
            Source &s=sources[(frame+n)%MaxFoamSources];
            if(!s.active) continue;
            if(s.frame!=frame) {s.active=false;continue;}
            if(physical(s.owner)) continue;
            if(s.jet.speed>0) {
                // The producer's measured piece is retained as soon as its
                // actual current point is confirmed wet, even on a cache miss.
                ++jetTerrainQueries;
                const float actualDepth=depth(s.x,s.y,s.level);
                if(!(actualDepth>.15f) || !std::isfinite(actualDepth)) continue;
                const int existingHead=JetFind(int(std::floor(s.x/JetWidth)),int(std::floor(s.y/JetWidth)),s.level);
                if(existingHead>=0) jetTiles[existingHead].driven=now;
                if(elapsed<=.20+1e-9) {RecordJetPass(s,now);s.recordedFrame=frame;}
                const int tx=int(std::floor(s.x/JetWidth)),ty=int(std::floor(s.y/JetWidth));
                if(JetFind(tx,ty,s.level)<0 && jetTerrainQueries+JetSamples<=MaxJetTerrainQueries)
                    AdmitJet(tx,ty,s.level,now,depth,true);
                continue;
            }
            if(!s.receipt) continue;
            const float share=AircraftSurfacePolicy::RotorSprayShare(s.spray,now-dt,now,fps);
            if(!(share>0)) continue;
            const float reach=.9f*s.radius;
            const int minX=int(std::floor((s.x-reach)/Width)),maxX=int(std::floor((s.x+reach)/Width));
            const int minY=int(std::floor((s.y-reach)/Width)),maxY=int(std::floor((s.y+reach)/Width));
            bool deposited=false;
            const double birth=s.spray.firstFrame?double(s.spray.firstFrame-1)/fps:s.birth;
            const float ramp=Smooth01(float((now-birth)/.35));
            for(int y=minY;y<=maxY;++y) for(int x=minX;x<=maxX;++x) {
                int index=Find(x,y,s.level);
                if(index<0 && terrain<8) {
                    ++terrain;index=Admit(x,y,s.level,now,depth);
                }
                if(index<0) {needsAdmission=true;continue;}
                Tile &tile=tiles[index];tile.driven=now;
                const int x0=std::max(0,int(std::ceil((s.x-reach-x*Width)/Spacing-.5f)));
                const int x1=std::min(int(Cells)-1,int(std::floor((s.x+reach-x*Width)/Spacing-.5f)));
                const int y0=std::max(0,int(std::ceil((s.y-reach-y*Width)/Spacing-.5f)));
                const int y1=std::min(int(Cells)-1,int(std::floor((s.y+reach-y*Width)/Spacing-.5f)));
                const float phase=float(s.owner%997)*.371f;
                for(int j=y0;j<=y1;++j) for(int i=x0;i<=x1;++i) {
                    const unsigned cell=j*Cells+i;
                    if(tile.depth[cell]<=.5f) continue;
                    const float dx=x*Width+(i+.5f)*Spacing-s.x,dy=y*Width+(j+.5f)*Spacing-s.y;
                    const float coverage=AircraftSurfacePolicy::RotorFoamCoverage(dx,dy,s.radius,s.strength,phase,
                        ramp,float(now),tile.depth[cell])*share;
                    tile.drive[cell]+=(1-tile.drive[cell])*coverage;
                    // Count a real, representable wet-cell deposit, never a
                    // submitted owner, dry admission, or evicted source slot.
                    deposited|=coverage>1.0f/255;
                }
            }
            if(deposited) depositOwners[depositCount++]=s.owner;
        }
        hasFoam=false;
        const float gapDecay=elapsed>.2?std::exp(float(-elapsed/.65)):1;
        for(auto &tile:tiles) {
            tile.nonzero=false;
            for(unsigned i=0;i<Samples;++i) {
                tile.foam[i]*=gapDecay;
                const float denominator=(tile.drive[i]>tile.foam[i]?.25f:.65f)+dt;
                tile.foam[i]+=(tile.drive[i]-tile.foam[i])*dt/denominator;
                if(tile.foam[i]<.0001f) tile.foam[i]=0;
                tile.nonzero|=tile.foam[i]>0;
            }
            hasFoam|=tile.nonzero;
        }
        // Jet foam uses the recorded travelling response at its true age.
        // Small independent cells guarantee affordable fresh-head admission
        // without changing any rotor depth tile or its accumulation arithmetic.
        if(jetWakeCount || hadJetFoam) {
            for(auto &tile:jetTiles) {std::fill(tile.foam,tile.foam+JetSamples,0.0f);tile.nonzero=false;}
            // Current heads have first claim on depth work; bounded rotating
            // refresh and outgoing shoulders use only the remaining allowance.
            const unsigned refreshStart=nextJetRefresh;
            for(unsigned n=0;n<jetTiles.size() && jetTerrainQueries+JetSamples<=MaxJetTerrainQueries;++n) {
                const unsigned i=(refreshStart+n)%unsigned(jetTiles.size());
                if(now-jetTiles[i].checked<2) continue;
                RefreshJet(jetTiles[i],now,depth);nextJetRefresh=(i+1)%unsigned(jetTiles.size());
            }
            RasterizeJets(frame,now,depth);
            hadJetFoam=false;
            for(auto &tile:jetTiles) {
                for(float value:tile.foam) tile.nonzero|=value>0;
                hadJetFoam|=tile.nonzero;
            }
            hasFoam|=hadJetFoam;
        }
        for(unsigned i=0;i<jetTiles.size();) {
            if(now-jetTiles[i].driven<JetWave::Lifetime+.25f) {++i;continue;}
            jetLookup.erase(KeyFor(jetTiles[i].x,jetTiles[i].y,jetTiles[i].level));
            if(i+1<jetTiles.size()) {jetTiles[i]=jetTiles.back();jetLookup[KeyFor(jetTiles[i].x,jetTiles[i].y,jetTiles[i].level)]=i;}
            jetTiles.pop_back();
        }
        // Compact expired tails only; memory stays bounded while moving rotors
        // leave their actual short-lived world-space deposits behind.
        for(unsigned i=0;i<tiles.size();) {
            if(now-tiles[i].driven<6) {++i;continue;}
            lookup.erase(KeyFor(tiles[i].x,tiles[i].y,tiles[i].level));
            if(i+1<tiles.size()) {tiles[i]=tiles.back();lookup[KeyFor(tiles[i].x,tiles[i].y,tiles[i].level)]=i;}
            tiles.pop_back();
        }
        time=now;
    }
    float RotorSample(float x,float y,float level) const {
        if(!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(level) || std::fabs(x)>1000128 || std::fabs(y)>1000128) return 0;
        const float gx=x/Spacing-.5f,gy=y/Spacing-.5f;
        const int ix=int(std::floor(gx)),iy=int(std::floor(gy));
        const float fx=gx-ix,fy=gy-iy;
        const int tx=int(std::floor(float(ix)/Cells)),ty=int(std::floor(float(iy)/Cells));
        const unsigned localX=unsigned(ix-tx*int(Cells)),localY=unsigned(iy-ty*int(Cells));
        float a,b,c,d;
        if(localX+1<Cells && localY+1<Cells) {
            const int index=Find(tx,ty,level);
            if(index<0) return 0;
            const Tile &tile=tiles[index];const unsigned cell=localY*Cells+localX;
            a=tile.foam[cell];b=tile.foam[cell+1];c=tile.foam[cell+Cells];d=tile.foam[cell+Cells+1];
        } else {a=Node(ix,iy,level);b=Node(ix+1,iy,level);c=Node(ix,iy+1,level);d=Node(ix+1,iy+1,level);}
        return (a+(b-a)*fx)*(1-fy)+(c+(d-c)*fx)*fy;
    }
    float Sample(float x,float y,float level,bool jetsOnly=false,bool rotorsOnly=false) const {
        const float rotor=jetsOnly?0:RotorSample(x,y,level);
        return hadJetFoam && !rotorsOnly?std::min(1.0f,rotor+JetSample(x,y,level)):rotor;
    }
    // Rasterize only covered tile rectangles, using the existing atlas upload.
    // No mesh vertex or full-screen pixel loops over aircraft owners.
    template<class Mapping> unsigned MergeAtlas(const Mapping &map,float level,std::vector<std::uint32_t> &direction,bool jetsOnly=false,bool rotorsOnly=false) const {
        return MergeAtlas(map,level,direction,[](float,float) {return 0.0f;},jetsOnly,rotorsOnly);
    }
    template<class Mapping,class Physical> unsigned MergeAtlas(const Mapping &map,float level,std::vector<std::uint32_t> &direction,
        Physical physical,bool jetsOnly,bool rotorsOnly) const {
        if(!map.widthPixels || !map.heightPixels || !(map.widthWorld>0) || !(map.heightWorld>0)
            || direction.size()!=size_t(map.widthPixels)*map.heightPixels) return 0;
        for(auto &pixel:direction) pixel&=0x00ffffffu;
        if(!HasFoam(level,jetsOnly,rotorsOnly)) return 0;
        unsigned covered=0;
        const double dx=map.widthWorld/map.widthPixels,dy=map.heightWorld/map.heightPixels;
        auto rasterize=[&](const auto &t,float width) {
            if(t.level!=level || !t.nonzero) return;
            // Include interpolation into the half-cell halo of empty adjacent
            // tiles. Shared halo pixels read the same field, never add twice.
            const int x0=std::max(0,int(std::ceil((t.x*width-Spacing*.5-map.originX)/dx-.5)));
            const int x1=std::min(int(map.widthPixels)-1,int(std::floor(((t.x+1)*width+Spacing*.5-map.originX)/dx-.5)));
            const int y0=std::max(0,int(std::ceil((t.y*width-Spacing*.5-map.originY)/dy-.5)));
            const int y1=std::min(int(map.heightPixels)-1,int(std::floor(((t.y+1)*width+Spacing*.5-map.originY)/dy-.5)));
            for(int y=y0;y<=y1;++y) for(int x=x0;x<=x1;++x) {
                const float px=float(map.originX+(x+.5)*dx),py=float(map.originY+(y+.5)*dy);
                const float rotor=jetsOnly?0:RotorSample(px,py,level),jet=rotorsOnly || !hadJetFoam?0:JetSample(px,py,level);
                // Only overflow jet texels need physical coverage. Summing the
                // two measured half-kernels preserves a physical/overflow
                // handoff; the shader's existing max then avoids double use.
                const float coverage=jet>0?std::min(1.0f,std::max(rotor,physical(px,py))+jet):rotor;
                const unsigned value=unsigned(std::clamp(coverage,0.0f,1.0f)*255+.5f);
                auto &pixel=direction[size_t(y)*map.widthPixels+x];
                covered+=value>0 && (pixel>>24)==0;
                pixel=(pixel&0x00ffffffu)|(value<<24);
            }
        };
        if(!jetsOnly) for(const auto &tile:tiles) rasterize(tile,Width);
        if(!rotorsOnly) for(const auto &tile:jetTiles) rasterize(tile,JetWidth);
        return covered;
    }
    struct JetReceiver {
        std::vector<float> levels;
        bool Resolve(float height,float &level) const {
            if(!std::isfinite(height) || levels.empty()) return false;
            const auto next=std::lower_bound(levels.begin(),levels.end(),height);
            float nearest=next==levels.end()?levels.back():*next;
            if(next!=levels.begin() && std::fabs(*(next-1)-height)<std::fabs(nearest-height)) nearest=*(next-1);
            if(std::fabs(nearest-height)>=.25f) return false;
            level=nearest;return true;
        }
    };
    // One spatial pass per grid; vertices resolve their actual transformed
    // altitude by binary search over unique nearby planes, never over aircraft.
    JetReceiver MakeJetReceiver(float minX,float minY,float maxX,float maxY) const {
        JetReceiver receiver;
        for(const auto &tile:jetTiles) {
            if(!tile.nonzero || minX>(tile.x+1)*JetWidth+Spacing*.5f || maxX<tile.x*JetWidth-Spacing*.5f
                || minY>(tile.y+1)*JetWidth+Spacing*.5f || maxY<tile.y*JetWidth-Spacing*.5f) continue;
            const auto next=std::lower_bound(receiver.levels.begin(),receiver.levels.end(),tile.level);
            if(next==receiver.levels.end() || *next!=tile.level) receiver.levels.insert(next,tile.level);
        }
        return receiver;
    }
    float SampleJetReceiver(const JetReceiver &receiver,float x,float y,float actualHeight) const {
        float level=0;return receiver.Resolve(actualHeight,level)?JetSample(x,y,level):0;
    }
private:
    struct Source {
        bool active=false;
        bool known=false,phaseKnown=false,reserved=false;
        float phase=0,phaseSpeed=28,phaseRadius=58;
        double phaseTime=0;
        bool receipt=false;
        AircraftSurfacePolicy::RotorSpray spray;
        unsigned checkedFrame=~0u;
        unsigned owner=0,frame=0;
        float x=0,y=0,level=0,radius=0,strength=0;
        double birth=0;
        JetPass jet;
        unsigned lastWake=MaxJetWakes,recordedFrame=~0u;
    } sources[MaxFoamSources];
    struct Key {
        int x,y;
        float level;
        bool operator==(const Key &b) const {return x==b.x && y==b.y && level==b.level;}
    };
    struct Hash {
        size_t operator()(Key k) const {return uint32_t(k.x)*73856093u^uint32_t(k.y)*19349663u^std::hash<float>{}(k.level)*83492791u;}
    };
    std::vector<Tile> tiles;
    std::vector<JetWave> jetWakes;
    std::vector<JetTile> jetTiles;
    std::unordered_map<Key,unsigned,Hash> jetLookup;
    unsigned nextJetRefresh=0,nextJetEviction=0,currentFrame=0,rotorFrame=~0u;
    unsigned firstJetWake=0,jetWakeCount=0;
    std::unordered_map<Key,unsigned,Hash> lookup;
    bool hasFoam=false,hasTime=false,needsAdmission=true,hadJetFoam=false;
    unsigned nextRefresh=0;
    double time=0;
    static float Smooth01(float x) {x=std::clamp(x,0.0f,1.0f);return x*x*(3-2*x);}
    static Key KeyFor(int x,int y,float level) {return {x,y,level};}
    int Find(int x,int y,float level) const {
        const auto at=lookup.find(KeyFor(x,y,level));
        return at==lookup.end()?-1:int(at->second);
    }
    float Node(int x,int y,float level) const {
        const int tx=int(std::floor(float(x)/Cells)),ty=int(std::floor(float(y)/Cells));
        const int i=Find(tx,ty,level);
        return i<0?0:tiles[i].foam[(y-ty*int(Cells))*Cells+x-tx*int(Cells)];
    }
    void RecordJetPass(Source &s,double now) {
        const JetPass &p=s.jet;
        if(s.lastWake<jetWakes.size()) {
            JetWave &last=jetWakes[s.lastWake];
            const JetWave next={s.x,s.y,s.level,s.radius,s.strength,p,now,s.owner};
            if(last.CanExtend(next)) {
                last.x=s.x;last.y=s.y;last.end=now;last.pass.length+=p.length;return;
            }
        }
        if(jetWakes.capacity()<MaxJetWakes) jetWakes.reserve(MaxJetWakes);
        if(jetWakeCount==MaxJetWakes) {firstJetWake=(firstJetWake+1)%MaxJetWakes;--jetWakeCount;}
        s.lastWake=(firstJetWake+jetWakeCount++)%MaxJetWakes;
        const JetWave wave={s.x,s.y,s.level,s.radius,s.strength,p,now,s.owner};
        if(s.lastWake==jetWakes.size()) jetWakes.push_back(wave);else jetWakes[s.lastWake]=wave;
    }
    int JetFind(int x,int y,float level) const {
        const auto at=jetLookup.find(KeyFor(x,y,level));return at==jetLookup.end()?-1:int(at->second);
    }
    float JetNode(int x,int y,float level) const {
        const int tx=int(std::floor(float(x)/JetCells)),ty=int(std::floor(float(y)/JetCells));
        const int i=JetFind(tx,ty,level);
        return i<0?0:jetTiles[i].foam[(y-ty*int(JetCells))*JetCells+x-tx*int(JetCells)];
    }
    float JetSample(float x,float y,float level) const {
        if(!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(level) || std::fabs(x)>1001000 || std::fabs(y)>1001000) return 0;
        const float gx=x/Spacing-.5f,gy=y/Spacing-.5f;
        const int ix=int(std::floor(gx)),iy=int(std::floor(gy));const float fx=gx-ix,fy=gy-iy;
        const int tx=int(std::floor(float(ix)/JetCells)),ty=int(std::floor(float(iy)/JetCells));
        const unsigned lx=unsigned(ix-tx*int(JetCells)),ly=unsigned(iy-ty*int(JetCells));
        float a,b,c,d;
        if(lx+1<JetCells && ly+1<JetCells) {
            const int index=JetFind(tx,ty,level);if(index<0) return 0;
            const auto &tile=jetTiles[index];const unsigned cell=ly*JetCells+lx;
            a=tile.foam[cell];b=tile.foam[cell+1];c=tile.foam[cell+JetCells];d=tile.foam[cell+JetCells+1];
        } else {a=JetNode(ix,iy,level);b=JetNode(ix+1,iy,level);c=JetNode(ix,iy+1,level);d=JetNode(ix+1,iy+1,level);}
        return (a+(b-a)*fx)*(1-fy)+(c+(d-c)*fx)*fy;
    }
    template<class Depth> void RefreshJet(JetTile &tile,double now,Depth depth) {
        tile.allWet=true;
        for(unsigned i=0;i<JetSamples;++i) {
            const float d=depth(tile.x*JetWidth+(i%JetCells+.5f)*Spacing,tile.y*JetWidth+(i/JetCells+.5f)*Spacing,tile.level);
            tile.depth[i]=std::isfinite(d)&&d>.15f?d:0;tile.allWet&=tile.depth[i]>0;
            if(!tile.depth[i]) tile.foam[i]=0;
        }
        jetTerrainQueries+=JetSamples;tile.checked=now;
    }
    template<class Depth> int AdmitJet(int x,int y,float level,double now,Depth depth,bool centre=false) {
        if(jetAdmissionAttempts>=MaxJetAdmissionAttempts) return -1;
        ++jetAdmissionAttempts;
        unsigned slot=unsigned(jetTiles.size());
        if(slot==MaxJetTiles) {
            double oldest=centre?now+1:now-.25;
            // A failed admission consumes its own bounded work allowance too;
            // a full pool cannot rescan16k entries for every missing wake tile.
            for(unsigned n=0;n<64;++n) {
                const unsigned i=nextJetEviction++%MaxJetTiles;
                if(jetTiles[i].driven<oldest && jetTiles[i].protectedFrame!=currentFrame) {
                    oldest=jetTiles[i].driven;slot=i;
                }
            }
            if(slot==MaxJetTiles) return -1;
            jetLookup.erase(KeyFor(jetTiles[slot].x,jetTiles[slot].y,jetTiles[slot].level));jetTiles[slot]=JetTile{};
        } else jetTiles.emplace_back();
        auto &tile=jetTiles[slot];tile.x=x;tile.y=y;tile.level=level;tile.driven=now;
        if(centre) tile.protectedFrame=currentFrame;
        RefreshJet(tile,now,depth);jetLookup[KeyFor(x,y,level)]=slot;return int(slot);
    }
    bool OpenJetPath(const JetTile &tile,const JetWave &w) const {
        if(!tile.allWet) return false;
        const int hx=int(std::floor(w.x/JetWidth)),hy=int(std::floor(w.y/JetWidth));
        const int tx=int(std::floor((w.x-w.pass.forwardX*w.pass.length)/JetWidth));
        const int ty=int(std::floor((w.y-w.pass.forwardY*w.pass.length)/JetWidth));
        for(int y=std::min({hy,ty,tile.y});y<=std::max({hy,ty,tile.y});++y)
            for(int x=std::min({hx,tx,tile.x});x<=std::max({hx,tx,tile.x});++x) {
                if(x==tile.x && y==tile.y) continue;
                const int i=JetFind(x,y,tile.level);if(i<0 || !jetTiles[i].allWet) return false;
            }
        return true;
    }
    bool WetJetPath(const JetTile &tile,float x,float y,float sourceX,float sourceY) const {
        if(tile.allWet && int(std::floor(sourceX/JetWidth))==tile.x && int(std::floor(sourceY/JetWidth))==tile.y) return true;
        const float dx=sourceX-x,dy=sourceY-y;
        const int steps=int(std::ceil(std::max(std::fabs(dx),std::fabs(dy))/(.75f*Spacing)));
        const JetTile *at=&tile;
        for(int i=1;i<=steps;++i) {
            const float ratio=float(i)/steps;
            const int gx=int(std::floor((x+dx*ratio)/Spacing)),gy=int(std::floor((y+dy*ratio)/Spacing));
            const int tx=int(std::floor(float(gx)/JetCells)),ty=int(std::floor(float(gy)/JetCells));
            if(at->x!=tx || at->y!=ty) {const int found=JetFind(tx,ty,tile.level);if(found<0) return false;at=&jetTiles[found];}
            if(at->depth[(gy-ty*int(JetCells))*JetCells+gx-tx*int(JetCells)]<=0) return false;
        }
        return true;
    }
    template<class Depth> void RasterizeJets(unsigned frame,double now,Depth depth) {
        bool active[MaxFoamSources]={};
        // Reverse/rotating source registration already protected current heads.
        // Replay only each wave's narrow spatial rectangle, never every tile or
        // every aircraft for each vertex/pixel. Storage/forcing are foam-only.
        for(unsigned n=0;n<jetWakeCount;++n) {
            const JetWave &w=jetWakes[(firstJetWake+n)%MaxJetWakes];
            const float age=float(now-w.end);if(age>=JetWave::Lifetime) continue;
            const auto bounds=w.Extent(age);
            const int minX=int(std::floor(bounds.minX/JetWidth)),maxX=int(std::floor(bounds.maxX/JetWidth));
            const int minY=int(std::floor(bounds.minY/JetWidth)),maxY=int(std::floor(bounds.maxY/JetWidth));
            bool deposited=false;
            for(int y=minY;y<=maxY;++y) for(int x=minX;x<=maxX;++x) {
                int index=JetFind(x,y,w.level);
                if(index<0 && jetTerrainQueries+JetSamples<=MaxJetTerrainQueries) index=AdmitJet(x,y,w.level,now,depth);
                if(index<0) continue;
                JetTile &tile=jetTiles[index];tile.driven=now;
                const float x0=x*JetWidth+.5f*Spacing,y0=y*JetWidth+.5f*Spacing;
                const int firstX=std::max(0,int(std::ceil((bounds.minX-x0)/Spacing)));
                const int firstY=std::max(0,int(std::ceil((bounds.minY-y0)/Spacing)));
                const int lastX=std::min(int(JetCells)-1,int(std::floor((bounds.maxX-x0)/Spacing)));
                const int lastY=std::min(int(JetCells)-1,int(std::floor((bounds.maxY-y0)/Spacing)));
                const bool open=OpenJetPath(tile,w);
                for(int j=firstY;j<=lastY;++j) for(int i=firstX;i<=lastX;++i) {
                    const unsigned cell=j*JetCells+i;if(tile.depth[cell]<=0) continue;
                    const float px=x0+i*Spacing,py=y0+j*Spacing,dx=px-w.x,dy=py-w.y;
                    const float coverage=w.At(dx,dy,age).foam*Smooth01(tile.depth[cell]/4);
                    if(coverage<=0) continue;
                    const float along=std::clamp(dx*w.pass.forwardX+dy*w.pass.forwardY,-w.pass.length,0.0f);
                    if(!open && !WetJetPath(tile,px,py,w.x+along*w.pass.forwardX,w.y+along*w.pass.forwardY)) continue;
                    tile.foam[cell]=std::min(1.0f,tile.foam[cell]+coverage);
                    deposited|=coverage>1.0f/255;
                }
            }
            if(!deposited) continue;
            ++jetFoamPieceCount;
            for(unsigned i=0;i<MaxFoamSources;++i) {
                const Source &s=sources[i];
                if(s.active && s.frame==frame && s.owner==w.owner && s.jet.speed>0 && s.recordedFrame==frame) {active[i]=true;break;}
            }
        }
        for(unsigned i=0;i<MaxFoamSources;++i) if(active[i]) {
            jetDepositOwners[jetDepositCount++]=sources[i].owner;depositOwners[depositCount++]=sources[i].owner;
        }
    }
    template<class Depth> void Refresh(Tile &tile,double now,Depth depth) {
        for(unsigned i=0;i<Samples;++i) {
            const float d=depth(tile.x*Width+(i%Cells+.5f)*Spacing,tile.y*Width+(i/Cells+.5f)*Spacing,tile.level);
            tile.depth[i]=std::isfinite(d)&&d>.15f?d:0;
            if(!tile.depth[i]) tile.foam[i]=0;
        }
        tile.checked=now;
    }
    template<class Depth> int Admit(int x,int y,float level,double now,Depth depth) {
        // Under saturation reclaim only old tails, protecting every currently
        // driven footprint. The stated 100-owner static coverage fits in full.
        unsigned slot=unsigned(tiles.size());
        if(slot==MaxTiles) {
            double oldest=now-.5;
            for(unsigned i=0;i<tiles.size();++i) if(tiles[i].driven<oldest) {oldest=tiles[i].driven;slot=i;}
            if(slot==MaxTiles) return -1;
            lookup.erase(KeyFor(tiles[slot].x,tiles[slot].y,tiles[slot].level));
            tiles[slot]=Tile{};
        } else tiles.emplace_back();
        Tile &tile=tiles[slot];tile.x=x;tile.y=y;tile.level=level;tile.driven=now;
        Refresh(tile,now,depth);
        lookup[KeyFor(x,y,level)]=slot;
        return int(slot);
    }
};
}
