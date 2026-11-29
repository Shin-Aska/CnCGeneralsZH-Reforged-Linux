#pragma once

#include "Platform/WaterAircraftRippleShader.h"

// Keep the production path, reflection and travelling-wave helpers intact. Only
// their terrain/clearance inputs become an analytic finite sandbar (x=0..20,
// y=-50..50), with a stationary rotor at (-40,0).
static void check_gpu_water_rotor_return(SdlGpuFrame *frame)
{
    const unsigned width=768,height=14;
    const std::string production=WaterAircraftRipple::ShadingSource();
    const size_t first=production.find("float rotorWaterPath(");
    CHECK(first!=std::string::npos);if(first==std::string::npos)return;
    const std::string ps=R"ROTOR(
static const float4 TerrainParameters=float4(0,1,0,1);
static const float4 OpticalParameters=float4(0,0,1,0);
float terrainHeight(float2 p) {
    return p.x>=0 && p.x<=20 && abs(p.y)<=50 ? 4.0 : -20.0;
}
float rotorShoreClearance(float2 p) {
    return length(max(abs(p-float2(10,0))-float2(10,50),float2(0,0)));
}
)ROTOR"+production.substr(first)+R"ROTOR(
float4 main(float4 pixel:SV_Position):SV_Target0 {
    uint row=(uint)pixel.y;
    float time=((uint)pixel.x)*.001;
    if(row==11) {
        float slope=pixel.x*.4/768.0;
        float activity=rotorFftActivity(float2(slope,0),1.0);
        // FFT blending/shelter and zero wind activity must reach the same calm
        // endpoint, rather than selecting different behavior merely by mode.
        return float4(activity,rotorOuterGain(activity),
            rotorFftActivity(float2(slope,0),0.0),rotorFftActivity(float2(0,0),1.0));
    }
    if(row==12 || row==13) {
        float gain=rotorOuterGain(rotorFftActivity(float2(.3,0),1.0));
        float inner=row==13 ? 1.0 : 0.0,outer=row==13 ? 0.0 : 1.0;
        float3 calm=rotorHoverWave(float2(40,0),40,float2(1,0),
            float2(.1,0),float2(0,.1),time,.3,60,160,inner,outer,1.0);
        float3 rough=rotorHoverWave(float2(40,0),40,float2(1,0),
            float2(.1,0),float2(0,.1),time,.3,60,160,inner,outer,gain);
        // The full signed outer signal scales together; the rotor core does not.
        float expected=row==13 ? 1.0 : gain;
        return float4(rough.x,calm.x*expected,rough.y,calm.y*expected);
    }
    if(row>=9) {
        // Walk one full circle at two instants. The envelope is independent of
        // crest phase, so passing troughs cannot masquerade as gaps in an arc.
        float angle=pixel.x*6.283185/768.0;
        float2 heading=float2(cos(angle),sin(angle));
        float4 radii=float4(50,96,120,156),envelopes;
        [unroll] for(int i=0;i<4;++i) {
            envelopes[i]=rotorHoverWave(heading*radii[i],radii[i],heading,float2(.1,0),float2(0,.1),
                row==9 ? 2.0 : 3.0,.3,70,156,0,1,1.0).z;
        }
        return envelopes;
    }
    if(row==8) {
        float3 jet=aircraftTravellingWave(4.77-8.0*time,0.25);
        float3 impact=0.75*aircraftImpactWave(0.38,time);
        AircraftCrests crossing=(AircraftCrests)0;
        aircraftAddCrest(crossing,jet.y,jet.z);
        aircraftAddCrest(crossing,impact.y,impact.z);
        return float4(jet.y,impact.y,crossing.height,crossing.strongestSingleCrest);
    }
    if(row==7) {
        float3 crest=rotorHoverWave(float2(80,0),80,float2(1,0),
            float2(.1,0),float2(0,.1),time,.3,60,160,1,.25,1.0);
        // The envelope belongs to the strongest contributor; signed heights
        // add before the shared coverage helper resolves the combined crest.
        return float4(rotorCrestCoverage(crest.y,crest.z),
            rotorCrestCoverage(2*crest.y,crest.z),
            rotorCrestCoverage(crest.y-crest.y,crest.z),
            rotorCrestCoverage(.5*crest.y,crest.z));
    }
    float2 source=float2(-40,0);
    float2 receiver=row==0?float2(-24,0):row==1?float2(-21,0):
        row==2?float2(-20,130):row==3?float2(-20,-130):
        row==4?float2(20,110):row==5?float2(20,-110):float2(40,0);
    float2 delta=receiver-source,radial=normalize(delta);
    float direct=rotorWaterPath(receiver,source,length(delta),0,0,0);
    float2 mirrorDelta,heading;float returnDistance;
    float2 bankNormal=receiver.x>=20?float2(1,0):float2(-1,0);
    float bankDistance=receiver.x>=20?receiver.x-20:-receiver.x;
    float gain=rotorBankReturn(receiver,source,bankNormal,bankDistance,
        0,0,160,mirrorDelta,heading,returnDistance);
    float3 incident=rotorHoverWave(delta,length(delta),radial,float2(.1,0),float2(0,.1),time,.3,60,160,1,1,1.0);
    float3 echo=rotorHoverWave(mirrorDelta,returnDistance,heading,float2(.1,0),float2(0,.1),time,.3,60,160,1,1,1.0);
    return float4(direct*incident.x,gain*echo.x,gain,direct);
})ROTOR";
    const char *vs="float4 main(uint id:SV_VertexID):SV_Position{return float4(id==1?3.0:-1.0,id==2?3.0:-1.0,0,1);}";
    struct Resources {
        SDL_GPUDevice *device;SDL_GPUShader *vs=nullptr,*ps=nullptr;
        SDL_GPUGraphicsPipeline *pipeline=nullptr;SDL_GPUTexture *target=nullptr;
        ~Resources(){if(target)SDL_ReleaseGPUTexture(device,target);
            if(pipeline)SDL_ReleaseGPUGraphicsPipeline(device,pipeline);
            if(vs)SDL_ReleaseGPUShader(device,vs);if(ps)SDL_ReleaseGPUShader(device,ps);}
    }r;r.device=frame->Device();std::vector<unsigned char>spirv;std::string error;
    bool ok=SDL3_Compile_HLSL_To_SPIRV(vs,true,spirv,error);CHECK(ok);if(!ok)return;
    r.vs=SDL3_Create_Shader(r.device,spirv,true,error);CHECK(r.vs);if(!r.vs)return;
    ok=SDL3_Compile_HLSL_To_SPIRV(ps,false,spirv,error);CHECK(ok);
    if(!ok){printf("rotor return PS: %s\n",error.c_str());return;}
    r.ps=SDL3_Create_Shader(r.device,spirv,false,error);CHECK(r.ps);if(!r.ps)return;
    SDL_GPUColorTargetDescription colour={};colour.format=SDL_GPU_TEXTUREFORMAT_R32G32B32A32_FLOAT;
    SDL_GPUGraphicsPipelineCreateInfo pi={};pi.vertex_shader=r.vs;pi.fragment_shader=r.ps;
    pi.primitive_type=SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    pi.target_info.color_target_descriptions=&colour;pi.target_info.num_color_targets=1;
    r.pipeline=SDL_CreateGPUGraphicsPipeline(r.device,&pi);CHECK(r.pipeline);if(!r.pipeline)return;
    SDL_GPUTextureCreateInfo ti={};ti.type=SDL_GPU_TEXTURETYPE_2D;ti.format=colour.format;
    ti.usage=SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;ti.width=width;ti.height=height;
    ti.layer_count_or_depth=ti.num_levels=1;
    r.target=SDL_CreateGPUTexture(r.device,&ti);CHECK(r.target);if(!r.target)return;
    CHECK(frame->Flush());
    SDL_GPUCommandBuffer *commands=SDL_AcquireGPUCommandBuffer(r.device);CHECK(commands);if(!commands)return;
    SDL_GPUColorTargetInfo target={};target.texture=r.target;
    target.load_op=SDL_GPU_LOADOP_DONT_CARE;target.store_op=SDL_GPU_STOREOP_STORE;
    SDL_GPURenderPass *pass=SDL_BeginGPURenderPass(commands,&target,1,nullptr);CHECK(pass);
    if(!pass){SDL_CancelGPUCommandBuffer(commands);return;}
    SDL_BindGPUGraphicsPipeline(pass,r.pipeline);SDL_DrawGPUPrimitives(pass,3,1,0,0);
    SDL_EndGPURenderPass(pass);CHECK(SDL_SubmitGPUCommandBuffer(commands));
    const auto values=read_float_targets(frame,&r.target,1,width,height);
    CHECK(values.size()==width*height*4);if(values.size()!=width*height*4)return;
    auto value=[&](unsigned row,unsigned time,unsigned channel){return values[(row*width+time)*4+channel];};
    float tipWave[2]={};
    unsigned mixedReinforced=0,mixedFlattened=0;
    unsigned faintArcs=0,visibleArcs=0,changingArcs=0;
    unsigned constructive=0,destructive=0;
    for(unsigned t=0;t<width;++t) {
        for(unsigned row=0;row<height;++row)for(unsigned c=0;c<4;++c)CHECK(std::isfinite(value(row,t,c)));
        // A real shore returns part of the wave; extending its tangent past
        // either actual tip must not create a virtual reflecting bank.
        CHECK(value(0,t,2)>.4f && value(0,t,2)<.6f);
        CHECK(value(1,t,2)>.4f && value(1,t,2)<.6f);
        CHECK(value(2,t,2)==0 && value(3,t,2)==0);
        CHECK(value(4,t,3)>.99f && value(5,t,3)>.99f);
        for(unsigned tip=0;tip<2;++tip)tipWave[tip]=(std::max)(tipWave[tip],std::abs(value(4+tip,t,0)));
        CHECK(value(6,t,3)==0 && value(6,t,0)==0 && value(6,t,1)==0);
        const float single=value(7,t,0),aligned=value(7,t,1),opposite=value(7,t,2),partial=value(7,t,3);
        CHECK(aligned>=single && opposite==0 && partial<=single);
        constructive+=aligned>single+.005f;
        destructive+=single>partial+.005f;
        const float jet=value(8,t,0),impact=value(8,t,1),crossing=value(8,t,2);
        CHECK(std::abs(crossing-(jet+impact))<1.0e-5f);
        const float strongest=(std::max)(std::abs(jet),std::abs(impact));
        mixedReinforced+=std::abs(crossing)>strongest+.025f;
        mixedFlattened+=std::abs(crossing)<strongest-.025f;
        const float nearRing=value(9,t,0),middleRing=value(9,t,1),outerRing=value(9,t,2);
        CHECK(nearRing>.32f && nearRing<.72f);
        CHECK(middleRing<nearRing && outerRing<.55f*nearRing);
        CHECK(value(9,t,3)==0 && value(10,t,3)==0);
        faintArcs+=outerRing<.035f;
        visibleArcs+=outerRing>.10f;
        changingArcs+=std::abs(outerRing-value(10,t,2))>.025f;
        const float activity=value(11,t,0),outerGain=value(11,t,1);
        CHECK(activity>=0 && activity<=1 && outerGain>=.17999f && outerGain<=1);
        CHECK(value(11,t,2)==0 && value(11,t,3)==0);
        if(t<47) CHECK(activity==0 && outerGain==1);
        if(t>461) CHECK(activity==1 && std::abs(outerGain-.18f)<1.0e-5f);
        if(t>0) {
            CHECK(activity>=value(11,t-1,0));
            CHECK(std::abs(outerGain-value(11,t-1,1))<.004f);
        }
        for(unsigned row=12;row<=13;++row) {
            CHECK(std::abs(value(row,t,0)-value(row,t,1))<1.0e-5f);
            CHECK(std::abs(value(row,t,2)-value(row,t,3))<1.0e-5f);
        }
    }
    CHECK(tipWave[0]>.005f && tipWave[1]>.005f);
    CHECK(constructive>20 && destructive>20);
    CHECK(mixedReinforced>20 && mixedFlattened>20);
    CHECK(faintArcs>width/5 && visibleArcs>width/15 && changingArcs>width/6);
    // Correlate SIGNED slope histories, not absolute amplitude or foam. A
    // positive lag means the second point sees the same crest later. The two
    // points are three units apart, so a 42-unit/s train takes about 71 ms;
    // its deliberately irregular phase is allowed a modest travel-time range.
    auto travelLag=[&](unsigned channel) {
        double best=-2;int lagAtBest=0;double energy=0;
        for(int lag=-120;lag<=120;++lag) {
            double aa=0,bb=0,ab=0;
            for(unsigned t=120;t<width-120;++t) {
                const double a=value(0,t,channel),b=value(1,unsigned(int(t)+lag),channel);
                aa+=a*a;bb+=b*b;ab+=a*b;
            }
            const double correlation=ab/std::sqrt(aa*bb);
            if(correlation>best){best=correlation;lagAtBest=lag;energy=aa;}
        }
        CHECK(energy>.01 && best>.97);
        return lagAtBest;
    };
    const int incidentLag=travelLag(0),returnLag=travelLag(1);
    CHECK(incidentLag>=45 && incidentLag<=95);
    CHECK(returnLag<=-45 && returnLag>=-95);
    printf("sdl_gpu_frame_selfcheck: rotor finite-bank GPU regression: incident lag %d ms, return lag %d ms; partial return, both open tips, no virtual tip contact, dry shadow, signed crest clashes (%u constructive/%u destructive samples), bounded FFT coupling and unchanged calm/core profiles checked\n",incidentLag,returnLag,constructive,destructive);
}
