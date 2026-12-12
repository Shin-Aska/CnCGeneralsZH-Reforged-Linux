// Landing gear for the two carrier Raptor models shipped without wheels.
#pragma once

#include <cmath>
#include <cstring>

namespace CarrierRaptorGear
{
// ModelConditionInfo stores lowercase names. Exclude the falling wreck and models with their own gear.
inline bool needsGear(const char *model, bool hasGear)
{
	return !hasGear && (!std::strcmp(model, "pscarrapt") || !std::strcmp(model, "pscarrapt_d"));
}

// JetAI lifts the picture to its minimum height even during the launch and landing rolls.
// Once the jet clears that height the lift goes away, regardless of the height of the water.
inline bool deployed(float drawZ, float objectZ)
{
	return drawZ > objectZ;
}

constexpr int segments = 12;
// Per wheel: tread, two sidewalls and strut (four strips), plus two hub fans.
constexpr int triangles = 3 * 10 * segments;
constexpr int vertices = 3 * (10 * segments + 12);

template<class Mesh>
void build(Mesh &mesh)
{
	// Local +X points forward. At the jet's drawn height of 50 the bare deck is at
	// 47.285. The markings sit up to 0.066 higher and cover the bottom of the tread.
	const float deckZ = -2.715f;
	struct Wheel { float x, y, radius, halfWidth, mountX, mountY, mountZ; };
	const Wheel wheels[] = {
		{ 7.6f,  0.0f, 0.42f, 0.15f,  7.9f,  0.0f, -1.0f },
		{-2.7f, -2.4f, 0.53f, 0.20f, -2.3f, -1.7f, -0.25f },
		{-2.7f,  2.4f, 0.53f, 0.20f, -2.3f,  1.7f, -0.25f }
	};
	auto vertex = [&](float x, float y, float z, float nx, float ny, float nz, float shade) {
		mesh.Location(x, y, z);
		mesh.Normal(nx, ny, nz);
		mesh.Color(shade, shade, shade, 1.0f);
		mesh.End_Vertex();
	};
	float c[segments + 1], s[segments + 1];
	for (int i = 0; i <= segments; ++i)
	{
		const float angle = 6.2831853f * i / segments;
		c[i] = std::cos(angle);
		s[i] = std::sin(angle);
	}
	for (const Wheel &w : wheels)
	{
		const float z = deckZ + w.radius;
		mesh.Begin_Tri_Strip();
		for (int i = 0; i <= segments; ++i)
		{
			const float shade = 0.075f + 0.03f * s[i];
			for (int side = -1; side <= 1; side += 2)
				vertex(w.x + w.radius * c[i], w.y + side * w.halfWidth, z + w.radius * s[i], c[i], 0, s[i], shade);
		}
		mesh.End_Tri_Strip();
		for (int side = -1; side <= 1; side += 2)
		{
			const float y = w.y + side * w.halfWidth;
			const float hub = w.radius * 0.48f;
			mesh.Begin_Tri_Strip();
			for (int i = 0; i <= segments; ++i)
			{
				vertex(w.x + w.radius * c[i], y, z + w.radius * s[i], 0, side, 0, 0.07f);
				vertex(w.x + hub * c[i], y, z + hub * s[i], 0, side, 0, 0.12f);
			}
			mesh.End_Tri_Strip();
			mesh.Begin_Tri_Fan();
			vertex(w.x, y, z, 0, side, 0, 0.16f);
			for (int i = 0; i <= segments; ++i)
				vertex(w.x + hub * c[i], y, z + hub * s[i], 0, side, 0, 0.43f + 0.08f * s[i]);
			mesh.End_Tri_Fan();
		}
		mesh.Begin_Tri_Strip();
		for (int i = 0; i <= segments; ++i)
		{
			const float dx = 0.12f * c[i], dy = 0.12f * s[i];
			const float shade = 0.40f + 0.15f * c[i];
			vertex(w.x + dx, w.y + dy, z, c[i], s[i], 0, shade);
			vertex(w.mountX + dx, w.mountY + dy, w.mountZ, c[i], s[i], 0, shade);
		}
		mesh.End_Tri_Strip();
	}
}
}
