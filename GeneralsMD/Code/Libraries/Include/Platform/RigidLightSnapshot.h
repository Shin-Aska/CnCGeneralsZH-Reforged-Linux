// Strict by-value inputs consumed by DX8Wrapper's full/static environment conversion.
#pragma once
#include <cstring>
namespace RigidLightSnapshot {
struct Inputs {unsigned Count=0;float Ambient[3]={};float Fields[4][18]={};};
struct Key {unsigned HasStatic=0;Inputs Full,Static;};
static_assert(sizeof(Key)==612,"strict light key contains no padding");
template<class Environment> bool Read(const Environment &source,Inputs &out) {
    out={};const int count=source.Get_Light_Count();if(count<0 || count>4)return false;
    out.Count=unsigned(count);const auto &a=source.Get_Equivalent_Ambient();out.Ambient[0]=a.X;out.Ambient[1]=a.Y;out.Ambient[2]=a.Z;
    for(int i=0;i<count;++i) {
        auto &v=out.Fields[i];const auto &d=source.Get_Light_Direction(i),&c=source.Get_Light_Diffuse(i);
        v[0]=d.X;v[1]=d.Y;v[2]=d.Z;v[3]=c.X;v[4]=c.Y;v[5]=c.Z;v[6]=source.isPointLight(i)?1.0f:0.0f;
        if(source.isPointLight(i)) {
            const auto &p=source.getPointCenter(i),&a=source.getPointAmbient(i),&c=source.getPointDiffuse(i);
            v[7]=p.X;v[8]=p.Y;v[9]=p.Z;v[10]=source.getPointIrad(i);v[11]=source.getPointOrad(i);
            v[12]=a.X;v[13]=a.Y;v[14]=a.Z;v[15]=c.X;v[16]=c.Y;v[17]=c.Z;
        }
    }
    return true;
}
template<class Environment> bool Capture(Environment *environment,Key &out) {
    out={};if(!environment || !Read(*environment,out.Full))return false;
    Environment alternative;out.HasStatic=environment->Get_Static_Lighting(alternative);
    return !out.HasStatic || Read(alternative,out.Static);
}
inline bool Same(const Key &a,const Key &b) {return std::memcmp(&a,&b,sizeof(a))==0;}
}
