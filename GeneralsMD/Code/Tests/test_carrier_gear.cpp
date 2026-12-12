#include "test_harness.h"
#include "W3DDevice/GameClient/CarrierRaptorGear.h"

using namespace CarrierRaptorGear;

TEST(only_the_two_carrier_raptors_without_landing_gear_need_wheels)
{
	CHECK(needsGear("pscarrapt", false));
	CHECK(needsGear("pscarrapt_d", false));
	CHECK(!needsGear("pscarrapt_d1b", false));
	CHECK(!needsGear("avf22", false));
	CHECK(!needsGear("pscarrapt", true));
}

TEST(carrier_gear_follows_the_deck_lift_through_the_takeoff_roll)
{
	CHECK(deployed(50.625f, 45.625f));
	CHECK(deployed(50.625f, 49.625f));
	CHECK(!deployed(50.625f, 50.625f));
	CHECK(!deployed(130.0f, 130.0f));
}

namespace {
// Record the actual vertices submitted to W3D, grouped by nose, left and right main wheel.
struct GearMesh
{
	float bottom[3] = {}, top[3] = {-10, -10, -10};
	int count = 0, polys = 0, start = 0;

	void Begin_Tri_Strip() { start = count; }
	void End_Tri_Strip() { polys += count - start - 2; }
	void Begin_Tri_Fan() { start = count; }
	void End_Tri_Fan() { polys += count - start - 2; }
	void Normal(float, float, float) {}
	void Color(float, float, float, float) {}
	void End_Vertex() { ++count; }
	void Location(float x, float y, float z)
	{
		const int index = x > 0 ? 0 : (y < 0 ? 1 : 2);
		if (z < bottom[index]) bottom[index] = z;
		if (z > top[index]) top[index] = z;
	}
};
}

TEST(all_three_wheels_bridge_the_gap_between_the_usa2_deck_and_the_fuselage)
{
	GearMesh mesh;
	build(mesh);
	for (int i = 0; i < 3; ++i)
	{
		CHECK_NEAR(50.625f + mesh.bottom[i], 47.910f, 0.001f);
		CHECK(mesh.top[i] > (i == 0 ? -1.24f : -0.75f));
	}
	CHECK_EQ(mesh.count, vertices);
	CHECK_EQ(mesh.polys, triangles);
}
