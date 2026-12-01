#pragma once
#include "Platform/RigidOrderedRanges.h"
#include "mapper.h"
#include "vertmaterial.h"
#include "shader.h"
#include <typeinfo>

namespace RigidOrderedEligibility {
// Exact type is checked before any custom virtual dispatch. This concrete mapper
// changes only a constant texture matrix and reflection-coordinate selection.
inline bool StaticMapper(TextureMapperClass *mapper, unsigned stage)
{
#if defined(__GXX_RTTI) || defined(_CPPRTTI)
    return stage < 2 && mapper && typeid(*mapper) == typeid(EnvironmentMapperClass)
        && mapper->Get_Stage() == int(stage);
#else
    (void)mapper;
    (void)stage;
    return false;
#endif
}

inline unsigned Classify(VertexMaterialClass *material, const ShaderClass &shader,
    bool sorting, bool multiply)
{
    using namespace RigidOrderedRanges;
    if (sorting || multiply || !material) {
        return InvalidCategory;
    }
    auto *first = material->Peek_Mapper(0);
    auto *second = material->Peek_Mapper(1);
    const bool mapped = first || second;
    const bool opaque = shader.Get_Src_Blend_Func() == ShaderClass::SRCBLEND_ONE
        && shader.Get_Dst_Blend_Func() == ShaderClass::DSTBLEND_ZERO
        && shader.Get_Depth_Mask() == ShaderClass::DEPTH_WRITE_ENABLE;
    if (opaque) {
        if (!mapped) {
            return Opaque;
        }
        if (StaticEnvironment() && (!first || StaticMapper(first, 0))
            && (!second || StaticMapper(second, 1))) {
            return Environment;
        }
        return InvalidCategory;
    }
    if (!mapped && StandardAlpha()
        && shader.Get_Src_Blend_Func() == ShaderClass::SRCBLEND_SRC_ALPHA
        && shader.Get_Dst_Blend_Func() == ShaderClass::DSTBLEND_ONE_MINUS_SRC_ALPHA
        && shader.Get_Depth_Mask() == ShaderClass::DEPTH_WRITE_DISABLE
        && shader.Get_Alpha_Test() == ShaderClass::ALPHATEST_DISABLE) {
        return Alpha;
    }
    return InvalidCategory;
}
}
