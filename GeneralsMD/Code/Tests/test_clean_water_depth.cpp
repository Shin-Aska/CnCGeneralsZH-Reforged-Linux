#include "test_harness.h"
#include "WaterMediumDepthTest.h"
#include "Platform/WaterCleanPrecompute.h"
#include "Platform/WaterLocalWaveField.h"
#include <limits>

TEST(clean_depth_and_shore_geometry) {WaterMediumDepthTest::Check();}

TEST(clean_depth_texture_matches_quantized_bilinear_depth_and_derivatives) {
    WaterMediumDepth::Field depth;depth.width=7;depth.height=5;
    for(int y=0;y<depth.height;++y)for(int x=0;x<depth.width;++x)
        depth.depth.push_back(WaterMediumDepth::Encode(float(x*x+3*y))*(WaterMediumDepth::Cap/255.f));
    WaterCleanPrecompute::Image image;
    CHECK(WaterCleanPrecompute::BuildDepth(depth,8,image));
    for(float gy:{.1f,1.2f,3.6f,4.5f,6.8f})for(float gx:{.2f,2.4f,5.7f,6.8f}) {
        const int x=int(gx),y=int(gy);const float fx=gx-x,fy=gy-y;
        const auto a=image.pixels[size_t(y)*image.width+x];
        const float value=a.r+a.g*fx+a.b*fy+a.a*fx*fy;
        CHECK_NEAR(value,WaterMediumDepth::Sample(depth,gx,gy),1e-5f);
        const float epsilon=.001f;
        CHECK_NEAR(a.g+a.a*fy,(WaterMediumDepth::Sample(depth,gx+epsilon,gy)-WaterMediumDepth::Sample(depth,gx-epsilon,gy))/(2*epsilon),.003f);
        CHECK_NEAR(a.b+a.a*fx,(WaterMediumDepth::Sample(depth,gx,gy+epsilon)-WaterMediumDepth::Sample(depth,gx,gy-epsilon))/(2*epsilon),.003f);
    }
}

TEST(clean_textures_accept_wet_inland_and_heading_off_is_identity) {
    constexpr int w=11,h=9;
    std::vector<uint8_t> wet(w*h,0), exposure(w*h,0), heights(w*h,0), shore(w*h,255), links(w*h,0);
    for (int y=2;y<h-2;++y) for (int x=2;x<w-2;++x) {
        const int cell=y*w+x;
        wet[cell]=255;
        if (x+1<w-2) links[cell]|=WaterBodyAnalysis::PositiveX;
        if (y+1<h-2) links[cell]|=WaterBodyAnalysis::PositiveY;
    }
    WaterMediumDepth::Field depth;
    CHECK(WaterMediumDepth::Build(heights.data(),wet.data(),shore.data(),w,h,10,.625f,20,depth));
    CHECK(WaterCleanShore::Build(depth,wet.data(),10));
    WaterLocalWaveField::Field heading;
    CHECK(WaterLocalWaveField::Build(wet.data(),exposure.data(),links.data(),w,h,0,10,heading));
    WaterCleanShore::Settings settings;
    settings.follow=settings.turn=0;
    const auto key=WaterCleanPrecompute::MakeKey(1,settings,0,false,false);
    WaterCleanPrecompute::Rotation rotation;
    CHECK(WaterCleanPrecompute::BuildRotation(depth,heading.texels,16,0,10,key,rotation));
    CHECK(rotation.keyed && rotation.key==key && rotation.image.revision!=0);
    for(const auto &pixel:rotation.image.pixels)
        CHECK(pixel.r==1 && pixel.g==0 && pixel.b==0 && pixel.a==1);

    WaterCleanPrecompute::Image first,second;
    CHECK(WaterCleanPrecompute::BuildDepth(depth,16,first));
    CHECK(WaterMediumDepth::Build(heights.data(),wet.data(),shore.data(),w,h,10,.625f,2,depth));
    CHECK(WaterCleanPrecompute::BuildDepth(depth,16,second));
    CHECK(first.revision!=0 && second.revision!=0 && first.revision!=second.revision);
    if (!first.pixels.empty() && !second.pixels.empty())
        CHECK(first.pixels[4*16+5].r!=second.pixels[4*16+5].r);
}

TEST(clean_textures_reject_empty_partial_and_dry_transport) {
    using namespace WaterCleanPrecompute;
    WaterMediumDepth::Field depth;
    Image image;
    CHECK(!BuildDepth(depth,8,image));
    depth.width=depth.height=2;
    depth.depth={1,2,3};
    CHECK(!BuildDepth(depth,8,image));
    CHECK(image.revision==0);
    depth.depth.push_back(4);
    std::vector<uint32_t> heading(4*WaterLocalWaveField::TexelsPerCell,0);
    heading[1]=0xff000000u;
    Rotation rotation;
    const auto key=MakeKey(1,WaterCleanShore::Settings{},0,false,false);
    CHECK(!BuildRotation(depth,heading,8,0,10,key,rotation));
    depth.shoreDistance.assign(4,0);depth.shoreX.assign(4,128);
    depth.shoreY.assign(4,128);depth.shoreConfidence.assign(4,0);
    CHECK(!BuildRotation(depth,heading,8,0,std::numeric_limits<float>::infinity(),key,rotation));
    heading[1]=0;
    CHECK(!BuildRotation(depth,heading,8,0,10,key,rotation));
    CHECK(rotation.image.revision==0);
}
