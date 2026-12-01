#pragma once
#include "mapper.h"
#include "meshmatdesc.h"
#include "vertmaterial.h"
#include "Platform/SunRepeatGeometry.h"
#include <typeinfo>
namespace SunRepeatMapper {
// Mapper_ID and Is_Time_Variant are virtual, so neither proves behavior.
// Exact RTTI identity excludes subclasses overriding Apply or Calculate_Texture_Matrix.
// Audited mapper.cpp EnvironmentMapperClass::Apply/Calculate_Texture_Matrix only
// writes a constant TEXTUREn matrix and two texture-coordinate stage states.
inline bool CoordinateOnly(const TextureMapperClass *mapper, unsigned stage) {
    if (!mapper) return true;
#if defined(__GXX_RTTI) || defined(_CPPRTTI)
    return stage < MeshMatDescClass::MAX_TEX_STAGES && mapper->Get_Stage() == int(stage)
        && typeid(*mapper) == typeid(EnvironmentMapperClass);
#else
    return false; // Never weaken the proof when RTTI is disabled.
#endif
}
inline bool MaterialCoordinatesOnly(VertexMaterialClass *material) {
    if (!material) return true;
    for (unsigned stage = 0; stage < MeshMatDescClass::MAX_TEX_STAGES; ++stage)
        if (!CoordinateOnly(material->Peek_Mapper(stage), stage)) return false;
    return true;
}
inline bool Interval(unsigned effectiveDepth, VertexMaterialClass *material, bool procedural) {
    return !procedural && SunRepeatGeometry::MonotoneDepth(effectiveDepth) && MaterialCoordinatesOnly(material);
}
}
