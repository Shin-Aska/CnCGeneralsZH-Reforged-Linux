// Private detached native proof. Runner compiles this with the private frame and
// SDL overlays; it exercises real instance-rate fetch, never SV_InstanceID.
#include "SdlGpuFrame.h"
#include "../GameEngine/Include/Common/Errors.h"
#include <new>
#include "sdl3shadercompile.h"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

// The standalone SDL test injects the actual engine enum from its allocator.
// Other render/constructor ErrorCodes are required to escape unchanged.
static thread_local unsigned allocationError = 0;
static unsigned allocationErrorHits = 0;
void *operator new(size_t bytes) {
    const unsigned error=allocationError;allocationError=0;
    if(error){++allocationErrorHits;if(error==1)throw ERROR_OUT_OF_MEMORY;throw ERROR_BUG;}
    if(void *p=std::calloc(1,bytes?bytes:1))return p;
    throw ERROR_OUT_OF_MEMORY;
}
void operator delete(void *p) noexcept {std::free(p);}
void operator delete(void *p,size_t) noexcept {std::free(p);}
static bool harmless_owner_hook(SdlGpuFrame *) {return true;}
static int failures = 0;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"FAIL %d: %s (%s)\n",__LINE__,#x,SDL_GetError()); ++failures; } } while (0)
static void SetIndirectEnvironmentForTest(const char *value)
{
    // The recorder reads SDL_getenv's cached SDL environment, which is independent
    // of libc setenv once SDL has populated it. Exercise the actual runtime gate.
    auto *environment=SDL_GetEnvironment();
    CHECK(environment);
    CHECK(SDL_SetEnvironmentVariable(environment,"ZH_RIGID_ORDERED_INDIRECT",value,true));
    const char *actual=SDL_getenv("ZH_RIGID_ORDERED_INDIRECT");
    CHECK(actual && std::strcmp(actual,value)==0);
}

static constexpr unsigned Width=64, Height=48;
struct Matrix { float Values[48]; };
static_assert(sizeof(Matrix)==192,"actual instance-rate matrix stride");

static void check_encoding()
{
    SdlOrderedIndexedSubrun entries[]={{4,6,-3,2,3},{0,3,5,1,0}};
    SDL_GPUIndexedIndirectDrawCommand out[2] = {};
    uint32_t slots=0; uint64_t instances=0;
    CHECK(Sdl_Encode_Ordered_Indirect(entries,2,2,8,16,16+5*192,out,slots,instances));
    CHECK(slots==5 && instances==3 && out[0].first_index==4 && out[0].num_indices==6
        && out[0].vertex_offset==-3 && out[0].first_instance==3 && out[0].num_instances==2);
    const auto saved=out[0];
    entries[1].FirstMatrixSlot=UINT32_MAX;
    CHECK(!Sdl_Encode_Ordered_Indirect(entries,2,2,8,16,UINT32_MAX,out,slots,instances));
    CHECK(!std::memcmp(&saved,&out[0],sizeof(saved)));
    entries[1].FirstMatrixSlot=0; entries[1].IndexCount=UINT32_MAX;
    CHECK(!Sdl_Encode_Ordered_Indirect(entries,2,4,8,16,4096,out,slots,instances));
    entries[1].IndexCount=3;
    CHECK(!Sdl_Encode_Ordered_Indirect(entries,2,2,8,16,16+5*192-1,out,slots,instances));
    CHECK(!Sdl_Encode_Ordered_Indirect(entries,1,2,8,16,4096,out,slots,instances));
    CHECK(!Sdl_Encode_Ordered_Indirect(entries,2,2,7,16,4096,out,slots,instances));
}

struct Fixture {
    SdlGpuFrame *Frame;
    SDL_GPUShader *VS=nullptr,*PS=nullptr;
    SDL_GPUGraphicsPipeline *Pipelines[3]={};
    SDL_GPUBuffer *VB=nullptr,*IB[2]={};
    SDL_GPUTexture *Colour=nullptr,*Depth=nullptr,*Texture=nullptr;
    SDL_GPUSampler *Sampler=nullptr;
    SDL_GPUTextureFormat DepthFormat=SDL_GPU_TEXTUREFORMAT_INVALID;
    SdlTarget Target={};
    explicit Fixture(SdlGpuFrame *frame):Frame(frame) {}
    ~Fixture() {
        Frame->Flush();
        auto *device=Frame->Device();
        for(auto *pipeline:Pipelines) if(pipeline) SDL_ReleaseGPUGraphicsPipeline(device,pipeline);
        if(VS)SDL_ReleaseGPUShader(device,VS); if(PS)SDL_ReleaseGPUShader(device,PS);
        if(VB)SDL_ReleaseGPUBuffer(device,VB); for(auto *buffer:IB)if(buffer)SDL_ReleaseGPUBuffer(device,buffer);
        if(Colour)SDL_ReleaseGPUTexture(device,Colour); if(Depth)SDL_ReleaseGPUTexture(device,Depth);
        if(Texture)SDL_ReleaseGPUTexture(device,Texture); if(Sampler)SDL_ReleaseGPUSampler(device,Sampler);
    }
    SDL_GPUBuffer *buffer(const void *bytes,uint32_t size,SDL_GPUBufferUsageFlags usage) {
        SDL_GPUBufferCreateInfo info={};info.usage=usage;info.size=size;
        auto *result=SDL_CreateGPUBuffer(Frame->Device(),&info); CHECK(result);
        if(result) {uint32_t offset=0;std::memcpy(Frame->Upload_Space(size,offset),bytes,size);
            Frame->Queue_Buffer_Upload(result,offset,size);}
        return result;
    }
    bool init() {
        std::string error;std::vector<unsigned char> spirv;
        const char *vs=R"(
cbuffer Common : register(b0,space1) { float4 Shift; };
struct In { [[vk::location(0)]] float2 P:POSITION;
 [[vk::location(1)]] float2 UV:TEXCOORD0;
 [[vk::location(8)]] float4 Transform:TEXCOORD8;
 [[vk::location(9)]] float4 Colour:TEXCOORD9; };
struct Out { float4 P:SV_Position; [[vk::location(0)]] float2 UV:TEXCOORD0;
 [[vk::location(1)]] float4 C:COLOR0; };
Out main(In v) { Out o; o.P=float4(v.P*v.Transform.w+v.Transform.xy+Shift.xy,v.Transform.z,1);
 o.UV=v.UV; o.C=v.Colour; return o; }
)";
        const char *ps=R"(
Texture2D<float4> T:register(t0,space2); SamplerState S:register(s0,space2);
cbuffer Common : register(b0,space3) { float4 Tint; };
float4 main([[vk::location(0)]] float2 uv:TEXCOORD0,
 [[vk::location(1)]] float4 c:COLOR0):SV_Target0 { return T.Sample(S,uv)*c*Tint; }
)";
        CHECK(SDL3_Compile_HLSL_To_SPIRV(vs,true,spirv,error));
        VS=SDL3_Create_Shader(Frame->Device(),spirv,true,error);CHECK(VS);
        CHECK(SDL3_Compile_HLSL_To_SPIRV(ps,false,spirv,error));
        PS=SDL3_Create_Shader(Frame->Device(),spirv,false,error);CHECK(PS);
        SDL_GPUTextureCreateInfo info={};info.type=SDL_GPU_TEXTURETYPE_2D;
        info.format=SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM;info.usage=SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
        info.width=Width;info.height=Height;info.layer_count_or_depth=1;info.num_levels=1;
        info.sample_count=SDL_GPU_SAMPLECOUNT_1;
        Colour=SDL_CreateGPUTexture(Frame->Device(),&info);CHECK(Colour);
        for(auto format:{SDL_GPU_TEXTUREFORMAT_D24_UNORM_S8_UINT,SDL_GPU_TEXTUREFORMAT_D32_FLOAT_S8_UINT})
            if(SDL_GPUTextureSupportsFormat(Frame->Device(),format,SDL_GPU_TEXTURETYPE_2D,SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET)) {DepthFormat=format;break;}
        CHECK(DepthFormat!=SDL_GPU_TEXTUREFORMAT_INVALID);
        info.format=DepthFormat;info.usage=SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET;
        Depth=SDL_CreateGPUTexture(Frame->Device(),&info);CHECK(Depth);
        Target={Colour,Depth,Width,Height,unsigned(DepthFormat),unsigned(SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM)};
        info.format=SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM;info.usage=SDL_GPU_TEXTUREUSAGE_SAMPLER;
        info.width=info.height=2;Texture=SDL_CreateGPUTexture(Frame->Device(),&info);CHECK(Texture);
        const uint32_t pixels[]={0xffffffff,0xff80ffff,0xffff80ff,0xffffff80};uint32_t upload=0;
        std::memcpy(Frame->Upload_Space(sizeof(pixels),upload),pixels,sizeof(pixels));
        Frame->Queue_Texture_Upload(Texture,0,2,2,upload);
        SDL_GPUSamplerCreateInfo sampler={};sampler.min_filter=sampler.mag_filter=SDL_GPU_FILTER_NEAREST;
        sampler.mipmap_mode=SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;sampler.address_mode_u=sampler.address_mode_v=sampler.address_mode_w=SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        Sampler=SDL_CreateGPUSampler(Frame->Device(),&sampler);CHECK(Sampler);
        struct Vertex{float P[2],UV[2];};
        struct {uint32_t Prefix[4];Vertex V[6];} vertices={};
        const Vertex data[]={{{-.8f,-.75f},{0,0}},{{.8f,-.75f},{1,0}},{{0,.8f},{.5f,1}},
            {{-.7f,-.65f},{0,0}},{{.72f,-.5f},{1,0}},{{-.15f,.85f},{.5f,1}}};
        std::memcpy(vertices.V,data,sizeof(data));VB=buffer(&vertices,sizeof(vertices),SDL_GPU_BUFFERUSAGE_VERTEX);
        const uint16_t indices16[]={0,0,0,0,0,1,2,3,4,5};
        const uint32_t indices32[]={0,0,0,1,2,3,4,5};
        IB[0]=buffer(indices16,sizeof(indices16),SDL_GPU_BUFFERUSAGE_INDEX);
        IB[1]=buffer(indices32,sizeof(indices32),SDL_GPU_BUFFERUSAGE_INDEX);
        SDL_GPUVertexBufferDescription buffers[]={{0,sizeof(Vertex),SDL_GPU_VERTEXINPUTRATE_VERTEX,0},
            {1,sizeof(Matrix),SDL_GPU_VERTEXINPUTRATE_INSTANCE,0}};
        SDL_GPUVertexAttribute attributes[]={{0,0,SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2,0},
            {1,0,SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2,8},{8,1,SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4,0},
            {9,1,SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4,16}};
        SDL_GPUColorTargetDescription colour={};colour.format=SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM;
        colour.blend_state.enable_blend=true;
        colour.blend_state.src_color_blendfactor=SDL_GPU_BLENDFACTOR_SRC_ALPHA;
        colour.blend_state.dst_color_blendfactor=SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
        colour.blend_state.color_blend_op=colour.blend_state.alpha_blend_op=SDL_GPU_BLENDOP_ADD;
        colour.blend_state.src_alpha_blendfactor=SDL_GPU_BLENDFACTOR_ONE;
        colour.blend_state.dst_alpha_blendfactor=SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
        for(unsigned mode=0;mode<3;++mode) {
            SDL_GPUGraphicsPipelineCreateInfo pipeline={};pipeline.vertex_shader=VS;pipeline.fragment_shader=PS;
            pipeline.vertex_input_state={buffers,2,attributes,4};pipeline.primitive_type=SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
            pipeline.rasterizer_state.fill_mode=SDL_GPU_FILLMODE_FILL;pipeline.rasterizer_state.cull_mode=SDL_GPU_CULLMODE_NONE;
            pipeline.rasterizer_state.enable_depth_clip=true;
            pipeline.depth_stencil_state.enable_depth_test=true;pipeline.depth_stencil_state.enable_depth_write=mode==1;
            pipeline.depth_stencil_state.compare_op=SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
            if(mode==2) {
                auto &state=pipeline.depth_stencil_state;state.enable_stencil_test=true;
                state.compare_mask=state.write_mask=255;
                state.front_stencil_state.fail_op=SDL_GPU_STENCILOP_KEEP;
                state.front_stencil_state.pass_op=SDL_GPU_STENCILOP_INCREMENT_AND_WRAP;
                state.front_stencil_state.depth_fail_op=SDL_GPU_STENCILOP_KEEP;
                state.front_stencil_state.compare_op=SDL_GPU_COMPAREOP_EQUAL;
                state.back_stencil_state=state.front_stencil_state;
            }
            pipeline.target_info.color_target_descriptions=&colour;pipeline.target_info.num_color_targets=1;
            pipeline.target_info.has_depth_stencil_target=true;pipeline.target_info.depth_stencil_format=DepthFormat;
            Pipelines[mode]=SDL_CreateGPUGraphicsPipeline(Frame->Device(),&pipeline);CHECK(Pipelines[mode]);
        }
        return failures==0 && Frame->Flush();
    }

    // mode: alpha order, depth order, stencil order. refusal: injected native
    // reservation refusal, disabled capability, stale batch or device generation.
    std::vector<uint8_t> render(unsigned mode,bool indirect,unsigned indexSize,unsigned refusal=0,bool reverse=false) {
        Frame->Set_Target(Target);Frame->Clear_Back_Buffer(true,true,true,0xff192b3d,1,3);
        Matrix matrices[6]={};
        const float colours[6][4]={{1,.1f,.1f,.4f},{.9f,.4f,.3f,.5f},{.1f,1,.2f,.55f},
            {.7f,.2f,.8f,.6f},{.2f,.3f,1,.65f},{.9f,.8f,.1f,.45f}};
        for(unsigned i=0;i<6;++i) {
            matrices[i].Values[0]=.025f*float(i);matrices[i].Values[1]=-.02f*float(i);
            matrices[i].Values[2]=(i==4)?.85f:(i==0?.6f:.3f);matrices[i].Values[3]=.9f;
            std::memcpy(matrices[i].Values+4,colours[i],16);
        }
        uint32_t ignored=0;Frame->Stage(19,ignored); // MatrixStageBase is genuinely nonzero.
        uint32_t base=0;std::memcpy(Frame->Stage(sizeof(matrices),base),matrices,sizeof(matrices));
        const uint64_t batch=Frame->Batch(),generation=Frame->Device_Generation();
        SdlRecordedDraw common={};common.Pipeline=Pipelines[mode];common.VertexBuffer=VB;common.VertexOffset=16;
        common.IndexBuffer=IB[indexSize==4];common.IndexOffset=8;common.IndexSize=indexSize;
        common.InstanceStride=sizeof(Matrix);common.Count=3;common.Viewport[0]=2;common.Viewport[1]=1;
        common.Viewport[2]=60;common.Viewport[3]=46;common.Viewport[5]=1;
        common.Scissor[0]=5;common.Scissor[1]=3;common.Scissor[2]=54;common.Scissor[3]=41;
        common.StencilReference=3;common.SamplerCount=1;common.Textures[0]=Texture;common.Samplers[0]=Sampler;
        const float shift[]={.035f,-.015f,0,0},tint[]={.9f,.8f,1,.95f};
        const SdlNativeUniformBlock blocks[]={{0,0,shift,sizeof(shift)},{1,0,tint,sizeof(tint)}};
        const bool prepared=indexSize==2;
        if(prepared) {
            common.VertexConstants=Frame->Constants(0,shift,sizeof(shift));common.VertexConstantsSize=sizeof(shift);
            common.PixelConstants=Frame->Constants(1,tint,sizeof(tint));common.PixelConstantsSize=sizeof(tint);
        }
        static bool checkedPreparedRefusal=false;
        if(prepared && !checkedPreparedRefusal) {
            checkedPreparedRefusal=true;
            auto good=common;good.InstanceOffset=base;good.InstanceCount=1;
            auto bad=good;
            uint32_t *offsets[]={&bad.VertexConstants,&bad.VertexWaterConstants,&bad.PixelConstants,
                &bad.PixelWaterConstants[0],&bad.PixelWaterConstants[1],&bad.PixelWaterConstants[2]};
            uint32_t *sizes[]={&bad.VertexConstantsSize,&bad.VertexWaterConstantsSize,&bad.PixelConstantsSize,
                &bad.PixelWaterConstantsSize[0],&bad.PixelWaterConstantsSize[1],&bad.PixelWaterConstantsSize[2]};
            for(unsigned slot=0;slot<6;++slot) {
                bad=good;*offsets[slot]=UINT32_MAX;*sizes[slot]=16;
                const SdlNativeDrawPacket packets[]={{Target,good,nullptr,0},{Target,bad,nullptr,0}};
                CHECK(!Frame->Record_Prepared_Native_Draw_Batch(packets,2,batch,generation));
            }
            const SdlNativeDrawPacket goodPacket={Target,good,nullptr,0};
            CHECK(!Frame->Record_Prepared_Native_Draw_Batch(&goodPacket,1,batch+1,generation));
            CHECK(!Frame->Record_Prepared_Native_Draw_Batch(&goodPacket,1,batch,generation+1));
            const SdlNativeDrawPacket borrowed={Target,good,blocks,2};
            CHECK(!Frame->Record_Prepared_Native_Draw_Batch(&borrowed,1,batch,generation));
        }
        const auto *uniforms=prepared?nullptr:blocks;
        const unsigned uniformCount=prepared?0:2;
        SdlOrderedIndexedSubrun entries[]={{0,3,3,1,2},{3,3,-3,1,0},{0,3,0,2,4}};
        if(reverse)std::reverse(std::begin(entries),std::end(entries));
        if(refusal==6)Frame->Ordered_Indirect_Arena_Limit_For_Test(80);
        auto record=[&](const SdlOrderedIndexedSubrun *list,unsigned count) {
            bool accepted=false;
            const auto limits=Frame->Ordered_Indirect_Limits();
            const auto props=SDL_GetGPUDeviceProperties(Frame->Device());
            if(indirect) {
                if(refusal==1)Frame->Fail_Next_Native_Record_For_Test();
                if(refusal==2)SDL_SetBooleanProperty(props,SdlOrderedFirstInstanceProperty,false);
                if(refusal==5)SetIndirectEnvironmentForTest("0");
                const unsigned allocationHitsBefore=allocationErrorHits;
                if(refusal==7)allocationError=1;
                accepted=Frame->Record_Native_Indexed_Indirect(Target,common,uniforms,uniformCount,list,count,base,
                    batch+(refusal==3),generation+(refusal==4));
                allocationError=0;
                if(refusal==7)CHECK(allocationErrorHits==allocationHitsBefore+1);
                if(refusal==2)SDL_SetBooleanProperty(props,SdlOrderedFirstInstanceProperty,limits.FirstInstance);
                if(refusal==5)SetIndirectEnvironmentForTest("1");
                CHECK(accepted==(refusal==0 || (refusal==6 && count==3)));
            }
            if(!accepted) {
                std::vector<SdlNativeDrawPacket> packets;
                for(unsigned i=0;i<count;++i) {
                    auto draw=common;draw.First=list[i].FirstIndex;draw.Count=list[i].IndexCount;
                    draw.BaseVertex=list[i].BaseVertex;draw.InstanceOffset=base+list[i].FirstMatrixSlot*sizeof(Matrix);
                    draw.InstanceCount=list[i].InstanceCount;
                    packets.push_back({Target,draw,uniforms,uniformCount});
                }
                if(prepared)CHECK(Frame->Record_Prepared_Native_Draw_Batch(packets.data(),unsigned(packets.size()),batch,generation));
                else CHECK(Frame->Record_Native_Draw_Batch(packets.data(),unsigned(packets.size())));
            }
        };
        // The native packets target our private texture but must restore this
        // different current target before the following ordinary clear.
        const SdlTarget guard=Frame->Back_Buffer_Target();Frame->Set_Target(guard);
        record(entries,3);record(entries,2); // Distinct indirect arena offsets in one copy/cycle.
        if(refusal==6)Frame->Ordered_Indirect_Arena_Limit_For_Test(0);
        Frame->Clear_Back_Buffer(true,false,false,0xff542618,1,0);
        std::vector<uint8_t> result;CHECK(Frame->Read_Back(Colour,Width,Height,result));
        std::vector<uint8_t> parent;CHECK(Frame->Read_Back(guard.Colour,Width,Height,parent));
        CHECK(!parent.empty());
        for(size_t i=0;i+3<parent.size();i+=4)
            CHECK(parent[i]==0x18 && parent[i+1]==0x26 && parent[i+2]==0x54 && parent[i+3]==255);
        bool occupied=false;for(size_t i=0;i+3<result.size();i+=4)
            occupied|=result[i]!=0x3d || result[i+1]!=0x2b || result[i+2]!=0x19;
        CHECK(occupied);
        if(mode==2) {
            // Observe stencil writes through real subsequent rendering, since
            // the ordinary colour snapshot alone cannot expose a lost increment.
            uint32_t probeBase=0;
            std::memcpy(Frame->Stage(sizeof(matrices),probeBase),matrices,sizeof(matrices));
            auto probe=common;probe.StencilReference=4;probe.InstanceCount=1;
            probe.InstanceOffset=probeBase+sizeof(Matrix);probe.First=0;probe.Count=3;probe.BaseVertex=0;
            CHECK(Frame->Record_Native_Draw(Target,probe,blocks,2));
            std::vector<uint8_t> observed;
            CHECK(Frame->Read_Back(Colour,Width,Height,observed));CHECK(observed!=result);
            result.insert(result.end(),observed.begin(),observed.end());
        }
        return result;
    }
};

int main()
{
    check_encoding();if(failures)return 1;
    setenv("ZH_RIGID_ORDERED_INDIRECT","1",1);setenv("ZH_GPU_DEBUG","1",1);
    if(!SDL_Init(SDL_INIT_VIDEO))return 77;
    SetIndirectEnvironmentForTest("1");
    // The publisher must report an explicitly disabled logical-device feature,
    // even on a physical GPU that supports it. No indirect call is issued here.
    const auto creation=SDL_CreateProperties();
    SDL_SetStringProperty(creation,SDL_PROP_GPU_DEVICE_CREATE_NAME_STRING,"vulkan");
    SDL_SetBooleanProperty(creation,SDL_PROP_GPU_DEVICE_CREATE_SHADERS_SPIRV_BOOLEAN,true);
    SDL_SetBooleanProperty(creation,SDL_PROP_GPU_DEVICE_CREATE_FEATURE_INDIRECT_DRAW_FIRST_INSTANCE_BOOLEAN,false);
    auto *disabledDevice=SDL_CreateGPUDeviceWithProperties(creation);SDL_DestroyProperties(creation);
    if(disabledDevice) {
        CHECK(!SDL_GetBooleanProperty(SDL_GetGPUDeviceProperties(disabledDevice),SdlOrderedFirstInstanceProperty,true));
        SDL_DestroyGPUDevice(disabledDevice);
    }
    std::string error;auto *frame=SdlGpuFrame::Create(nullptr,Width,Height,error);
    if(!frame) {std::printf("SKIP no GPU: %s\n",error.c_str());SDL_Quit();return 77;}
    CHECK(disabledDevice!=nullptr);
    const auto limits=frame->Ordered_Indirect_Limits();
    std::printf("ordered-indirect device=%s multi=%u firstInstance=%u limit=%u\n",
        SDL_GetGPUDeviceDriver(frame->Device()),limits.MultiDraw,limits.FirstInstance,limits.MaxDrawCount);
    if(!limits.MultiDraw || !limits.FirstInstance || !limits.MaxDrawCount) {
        delete frame;SDL_Quit();return 77;
    }
    // Both hook-map registration and MDI-owner insertion must refuse the real
    // enum OOM, clean up registration and propagate an unrelated engine error.
    allocationError=1;CHECK(!frame->Register_Owner_Release_Hook(harmless_owner_hook));CHECK(allocationError==0);
    bool otherError=false;allocationError=2;
    try {frame->Register_Owner_Release_Hook(harmless_owner_hook);}
    catch(ErrorCode error){otherError=error==ERROR_BUG;}
    CHECK(otherError && allocationError==0);
    CHECK(frame->Register_Owner_Release_Hook(harmless_owner_hook));
    allocationError=1;frame->Ordered_Indirect_Draw_Limit_For_Test(2);CHECK(allocationError==0);
    CHECK(frame->Ordered_Indirect_Stats().Groups==0);
    frame->Unregister_Owner_Release_Hook(harmless_owner_hook);
    {
        Fixture fixture(frame);
        if(fixture.init()) {
            frame->Ordered_Indirect_Draw_Limit_For_Test(2); // Real native calls, bounded ordered chunks.
            const auto memoryReference=fixture.render(0,false,2);
            const auto memoryReplay=fixture.render(0,true,2,7);
            CHECK(memoryReference==memoryReplay); // no MDI commit, exact ordinary replay
            for(unsigned mode=0;mode<3;++mode)for(unsigned indexSize:{2u,4u}) {
                const auto reference=fixture.render(mode,false,indexSize);
                const auto actual=fixture.render(mode,true,indexSize);
                CHECK(reference==actual);
                if(mode==0)CHECK(reference!=fixture.render(mode,false,indexSize,0,true));
                for(unsigned refusal=1;refusal<=5;++refusal)
                    CHECK(reference==fixture.render(mode,true,indexSize,refusal));
            }
            // Exercise upload cycling after submissions and ordinary/native alternation.
            for(unsigned repeat=0;repeat<4;++repeat) {
                const auto reference=fixture.render(repeat%3,false,2);
                CHECK(reference==fixture.render(repeat%3,true,2));
            }
            // One accepted indirect group followed by bounded-arena refusal:
            // the latter takes ordinary fallback without dropping/replaying the first.
            CHECK(fixture.render(0,false,2)==fixture.render(0,true,2,6));
        }
    }
    const auto stats=frame->Ordered_Indirect_Stats();
    std::printf("ordered-indirect groups=%llu subruns=%llu instances=%llu bytes=%llu refused=%llu encodedCalls=%llu encodedSubruns=%llu failures=%d\n",
        (unsigned long long)stats.Groups,(unsigned long long)stats.Subruns,(unsigned long long)stats.Instances,
        (unsigned long long)stats.Bytes,(unsigned long long)stats.Refused,(unsigned long long)stats.EncodedCalls,
        (unsigned long long)stats.EncodedSubruns,failures);
    CHECK(stats.Groups==21 && stats.Subruns==53 && stats.Instances==64 && stats.Bytes==1060
        && stats.Refused==63 && stats.EncodedSubruns==53 && stats.EncodedCalls==32);
    delete frame;SDL_Quit();return failures?1:0;
}
