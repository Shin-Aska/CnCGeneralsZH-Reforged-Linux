#pragma once
#include <string>
#include <cstdint>
#include <cctype>
namespace RigidOrderedShader {
static constexpr const char *VertexAttributesProperty="zhr.vulkan.limits.max_vertex_input_attributes";
constexpr unsigned MatrixBytes=192,Rows=12,FirstLocation=8,PipelineFlag=0x80000000u;
inline bool SupportsInput(unsigned ordinaryAttributes,uint64_t deviceLocations){return ordinaryAttributes<=16-Rows && deviceLocations>=FirstLocation+Rows;}
inline void ReplaceToken(std::string &text,const std::string &from,const std::string &to) {
    size_t at=0;
    while ((at=text.find(from,at))!=std::string::npos) {
        const auto word=[](char c){return std::isalnum(static_cast<unsigned char>(c)) || c=='_';};
        if ((at && word(text[at-1])) || (at+from.size()<text.size() && word(text[at+from.size()]))) {at+=from.size();continue;}
        text.replace(at,from.size(),to);at+=to.size();
    }
}
// Rewrite only the generated main body and add explicitly located instance inputs.
// Uniform declaration/layout, varying interfaces, BGRA conversion, lighting,
// fog, texgen and arithmetic stay in the existing generator's control.
inline bool MakeShader(std::string &hlsl) {
    const size_t input=hlsl.find("struct Input"), entry=hlsl.find("Output main(Input input)");
    if (input==std::string::npos || entry==std::string::npos) return false;
    const size_t close=hlsl.find("};",input), brace=hlsl.find('{',entry);
    if (close==std::string::npos || close>=entry || brace==std::string::npos) return false;
    std::string body=hlsl.substr(brace+1);
    ReplaceToken(body,"WorldViewProjection","instanceWvp");
    ReplaceToken(body,"WorldView","instanceWv");
    ReplaceToken(body,"NormalTransform","instanceNormal");
    std::string local;
    const char *names[]={"instanceWvp","instanceWv","instanceNormal"};
    for (unsigned matrix=0;matrix<3;++matrix) {
        local+="\n    float4x4 "+std::string(names[matrix])+" = float4x4(";
        for (unsigned row=0;row<4;++row) local+=(row?", ":"")+std::string("input.RigidRow")+std::to_string(matrix*4+row);
        local+=");\n";
    }
    hlsl.resize(brace+1);hlsl+=local;hlsl+=body;
    std::string attributes;
    for (unsigned row=0;row<Rows;++row) attributes+="    [[vk::location("+std::to_string(FirstLocation+row)+")]] float4 RigidRow"+
        std::to_string(row)+" : TEXCOORD"+std::to_string(4+row)+";\n";
    hlsl.insert(close,attributes);
    return true;
}
}
