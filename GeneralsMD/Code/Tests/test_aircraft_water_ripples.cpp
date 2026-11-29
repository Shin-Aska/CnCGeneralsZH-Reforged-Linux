#include "GameClient/AircraftWaterRipples.h"
#include "GameClient/AircraftWaterImpact.h"
#include <cmath>
#include <cstdio>

static int failures = 0;
static void expect( bool condition, const char *message )
{
	if( !condition ) { std::fprintf(stderr, "FAIL: %s\n", message); ++failures; }
}

static AircraftWaterRipple event( unsigned owner, unsigned kind )
{
	return AircraftWaterRipple{float(owner), 20, 10, 0, 1, 0, 1, 80, kind, {}};
}

static bool contains( const AircraftWaterRipple *ripples, unsigned count, unsigned owner )
{
	for( unsigned i = 0; i < count; ++i ) if( ripples[i].x == float(owner) ) return true;
	return false;
}

int main()
{
	// Crash spray follows the measured path, including lateral flight, with no eastward bias
	// for a vertical impact. The velocity passed to the runtime is units per game second.
	const float headings[][2] = {{175, 0}, {0, 175}, {-175, 0}, {0, -175}, {120, -160}};
	for (const auto &heading : headings)
	{
		const AircraftWaterTravel travel = aircraftWaterTravel(heading[0], heading[1]);
		expect(std::fabs(travel.x*travel.x + travel.y*travel.y - 1.0f) < 0.00001f, "travel heading is normalized");
		expect(travel.x*heading[0] + travel.y*heading[1] > 0, "spray fans along actual travel in every heading");
		const AircraftWaterFlight returned = aircraftWaterFlight(0.75f, travel.x*travel.inheritedSpeed/30,
			travel.y*travel.inheritedSpeed/30, 3.7f, -0.12f, 0.99f, 72);
		expect(returned.frames > 30 && returned.frames < 72, "authored spray visibly rises and returns before expiry");
		expect(returned.x*heading[0] + returned.y*heading[1] > 0, "return foam follows the directional plume");
	}
	const AircraftWaterTravel vertical = aircraftWaterTravel(0, 0);
	expect(vertical.inheritedSpeed == 0, "vertical entry adds no arbitrary directional carry");
	expect(aircraftWaterTravel(10000, -10000).inheritedSpeed == 90, "fast crashes cannot throw an unbounded plume");
	const AircraftWaterFlight exact = aircraftWaterFlight(0, 1, -2, 4, -1, 1, 20);
	expect(exact.frames == 7 && exact.x == 7 && exact.y == -14, "return uses gravity then damping then movement, matching Particle::update");
	const AircraftWaterFlight retail = aircraftWaterFlight(0.75f, 2, 1, 3.7f, -0.12f, 0.99f, 72);
	const AircraftWaterFlight doubled = aircraftWaterFlight(0.75f, 1, 0.5f, 1.85f, -0.03f, std::sqrt(0.99f), 144);
	expect(std::fabs(float(retail.frames)/30 - float(doubled.frames)/60) < 0.05f,
		"return delay tracks game time at either logic rate");
	expect(std::fabs(retail.x-doubled.x) < 2 && std::fabs(retail.y-doubled.y) < 1,
		"converted gravity and damping preserve the contact footprint at either logic rate");
	expect(aircraftWaterFlight(1, 1, 0, 2, 0, 1, 72).frames == 0,
		"a malformed nonfalling template cannot schedule false return foam");
	auto sea = [](float x, float y) { return x > 0 && y > -50 && y < 50; };
	expect(aircraftWaterFoamFootprint(20, 0, 8, sea), "a compact patch entirely in water is admitted");
	expect(!aircraftWaterFoamFootprint(5, 0, 8, sea), "return foam overlapping a bank is rejected");
	expect(!aircraftWaterFoamFootprint(-20, 0, 8, sea), "return foam on dry land is rejected");
	expect(!aircraftWaterFoamFootprint(5, 5, 8, [](float x, float y) { return x+y > 0; }),
		"diagonal banks cannot fall between the foam rim checks");
	expect(!aircraftWaterFoamFootprint(20, 0, aircraftWaterFoamRadius(0.49f, 1), sea),
		"small return sprites retain their unscaled emission footprint at a bank");
	expect(!aircraftWaterFoamFootprint(40, 0, aircraftWaterFoamRadius(1, 2), sea),
		"enlarged global particle sprites require a wider wet footprint");
	expect(aircraftWaterFoamFootprint(35, 0, aircraftWaterFoamRadius(0.49f, 1), sea),
		"small return patches retain their open-water admission");

	AircraftWaterFlight contacts[AircraftWaterReturnCount] = {};
	unsigned earliest = 72, latest = 0;
	float smallest = 1, largest = 0;
	for (unsigned i = 0; i < AircraftWaterReturnCount; ++i)
	{
		const AircraftWaterReturnSample sample = aircraftWaterReturnSample(i);
		expect(sample.along != sample.lateral && sample.along != sample.vertical && sample.lateral != sample.vertical,
			"return velocities use independent local component samples");
		// ReforgedAircraftWaterPlume's retail launch range for a moving Raptor.
		contacts[i] = aircraftWaterFlight(0.75f, -1.10f + 2.20f * sample.along + 70.0f / 30,
			-1.50f + 3.00f * sample.lateral, 1.55f + 2.65f * sample.vertical, -0.12f, 0.99f, 72);
		expect(contacts[i].frames && contacts[i].x > 50 && contacts[i].x < 130 && std::fabs(contacts[i].y) < 35,
			"four return patches stay in a compact forward footprint");
		if (contacts[i].frames < earliest) earliest = contacts[i].frames;
		if (contacts[i].frames > latest) latest = contacts[i].frames;
		if (sample.size < smallest) smallest = sample.size;
		if (sample.size > largest) largest = sample.size;
	}
	const float area = (contacts[1].x-contacts[0].x)*(contacts[2].y-contacts[0].y)
		- (contacts[1].y-contacts[0].y)*(contacts[2].x-contacts[0].x);
	expect(std::fabs(area) > 100, "return foam does not form ruler-straight stamps");
	expect(latest > earliest + 3 && latest-earliest < 20, "return foam arrives in staggered bursts");
	expect(largest-smallest > 0.1f && smallest >= 0.75f && largest <= 0.95f,
		"return foam size varies modestly without unbounded coverage");

	// EXRainDrop is vertical in texture space. Verify the screen-Y sign against the actual
	// PointGroup/GPU +Y quad axis, rather than treating its angle as a world-space heading.
	AircraftWaterStreak east = {}, west = {}, straight = {};
	expect(aircraftWaterStreak(2, -3, 1, 2, 60, 0, &east)
		&& aircraftWaterStreak(-2, -3, -1, 2, 60, 0, &west), "opposite projected travel has a valid rain-streak tangent");
	const float firstAngle = east.angle + east.rate;
	const float lastAngle = east.angle + east.rate * 59;
	expect(std::fabs((-std::sin(firstAngle)*2 - std::cos(firstAngle)*-3)/std::sqrt(13.0f) - 1) < 0.00001f,
		"first CPU/GPU update aligns texture +Y with the projected rising velocity");
	expect(std::fabs((-std::sin(lastAngle)*1 - std::cos(lastAngle)*2)/std::sqrt(5.0f) - 1) < 0.00001f,
		"last visible update aligns the streak with its projected falling velocity");
	expect(east.rate < 0 && west.rate > 0 && std::fabs(east.rate+west.rate) < 0.00001f,
		"opposite travel turns rain streaks in opposite screen directions");
	expect(aircraftWaterStreak(0, -2, 0, 3, 60, 0.05f, &straight) && straight.rate == 0
		&& std::fabs(straight.angle-0.05f) < 0.00001f, "vertical return keeps a vertical streak with small INI jitter");
	expect(!aircraftWaterStreak(0, 0, 0, 0, 60, 0, &straight), "zero projected motion preserves the authored fallback");
	expect(aircraftWaterStreak(0, 0, 1, 2, 60, 0, &straight) && straight.rate == 0,
		"an initially degenerate projection uses its valid descending tangent without spinning");
	float terminalX = 2, terminalY = -1, terminalZ = 3.7f;
	aircraftWaterTerminalVelocity(&terminalX, &terminalY, &terminalZ, -0.12f, 0.99f, 56);
	float referenceX = 2, referenceY = -1, referenceZ = 3.7f;
	for (unsigned frame = 0; frame < 56; ++frame)
	{ referenceX *= 0.99f; referenceY *= 0.99f; referenceZ = (referenceZ-0.12f)*0.99f; }
	expect(std::fabs(terminalX-referenceX) < 0.00001f && std::fabs(terminalY-referenceY) < 0.00001f
		&& std::fabs(terminalZ-referenceZ) < 0.0001f, "birth-only terminal tangent matches bounded ballistic integration");

	const float rotorRadius = 70.0f, washHeight = 140.0f;
	float settled = 0.0f;
	for( unsigned frame = 0; frame < 30; ++frame )
		settled = aircraftWaterHoverAmount(settled, 0.0f, rotorRadius, 1.0f / 30.0f);
	expect(std::fabs(settled - 0.65f) < 0.00001f, "stationary rotors build a surface wave in game seconds");
	expect(std::fabs(settled - aircraftWaterHoverAmount(0, 0, rotorRadius, 1.0f)) < 0.00001f,
		"catch-up ticks build waves at the same rate");
	settled = aircraftWaterHoverAmount(settled, 0, rotorRadius, 2.0f);
	expect(settled == 1.0f && aircraftWaterHoverAmount(settled, 3.0f, rotorRadius, 0.1f) == 1.0f,
		"a sustained hover or slight drift keeps driving the same patch");
	const float slow = aircraftWaterHoverAmount(settled, 0.25f * rotorRadius, rotorRadius, 0.1f);
	expect(slow > 0 && slow < settled, "the outer waves blend out as a helicopter accelerates");
	const float moving = aircraftWaterHoverAmount(settled, 100.0f, rotorRadius, 0.1f);
	const AircraftWaterHover flight = aircraftWaterHover(moving, rotorRadius, 100.0f, washHeight);
	expect(flight.extraRadius == 0 && flight.strength == 0, "forward flight keeps its original footprint and strength");
	const AircraftWaterHover low = aircraftWaterHover(settled, rotorRadius, 20, washHeight);
	const AircraftWaterHover cruise = aircraftWaterHover(settled, rotorRadius, 100, washHeight);
	const AircraftWaterHover high = aircraftWaterHover(settled, rotorRadius, 139, washHeight);
	const AircraftWaterHover cutoff = aircraftWaterHover(settled, rotorRadius, washHeight, washHeight);
	expect(low.strength > cruise.strength && cruise.strength > high.strength && high.strength > 0,
		"stationary downwash weakens with height");
	expect(low.extraRadius > 0 && cruise.extraRadius > low.extraRadius && high.extraRadius < cruise.extraRadius
		&& cutoff.extraRadius == 0 && cutoff.strength == 0, "the footprint spreads with height and tapers at the wash limit");

	AircraftWaterRippleBuffer buffer;
	AircraftWaterRipple out[AircraftWaterRippleBuffer::Capacity + 1] = {};
	expect(buffer.copy(out, AircraftWaterRippleBuffer::Capacity) == 0, "new buffer is empty");
	expect(buffer.add(1, event(1, AircraftWaterRotor), 30, 30), "rotor source is accepted");
	expect(buffer.copy(out, 16) == 0, "producer writes stay unpublished until client sync");
	buffer.publish(30, 30);
	expect(buffer.copy(out, 16) == 1 && out[0].age == 0, "sync publishes the new source");
	buffer.add(1, event(2, AircraftWaterRotor), 31, 30);
	expect(buffer.copy(out, 16) == 1 && out[0].x == 1, "refresh cannot modify the render snapshot");
	buffer.publish(31, 30);
	expect(buffer.copy(out, 16) == 1 && out[0].x == 2, "a source refresh replaces its previous position");
	buffer.clearSource(1);
	expect(buffer.copy(out, 16) == 1, "removal also waits for publication");
	buffer.publish(31, 30);
	expect(buffer.copy(out, 16) == 0, "hidden or departed sources disappear at sync");

	buffer.reset();
	AircraftWaterRipple hover = event(1, AircraftWaterRotor);
	hover.hover = cruise;
	buffer.add(1, hover, 30, 30);
	buffer.add(2, event(2, AircraftWaterImpact), 30, 30);
	buffer.publish(35, 30);
	expect(buffer.copy(out, 16) == 2 && std::fabs(out[0].age - 1.0f/6.0f) < 0.00001f,
		"age uses logic seconds");
	expect(out[0].strength > 0 && out[0].strength < 1 && out[1].strength == 1,
		"repeating sources fade while impacts keep shader-controlled strength");
	expect(std::fabs(out[0].hover.strength - cruise.strength * out[0].strength) < 0.00001f
		&& out[0].hover.extraRadius == cruise.extraRadius && out[1].hover.strength == 0,
		"an unrefreshed rotor's outer waves fade on the existing source without affecting an impact");
	buffer.clearSource(2);
	buffer.publish(41, 30);
	expect(buffer.copy(out, 16) == 1 && out[0].kind == AircraftWaterImpact, "source expiry and removal preserve independent impact rings");
	buffer.publish(149, 30);
	expect(buffer.copy(out, 16) == 1, "impact lasts until four logic seconds");
	buffer.publish(150, 30);
	expect(buffer.copy(out, 16) == 0, "impact expires at four logic seconds");

	buffer.reset();
	// An older jet must go before a newer rotor under pressure.
	buffer.add(1, event(1, AircraftWaterJet), 30, 30);
	for( unsigned i = 2; i <= 16; ++i ) buffer.add(i, event(i, AircraftWaterRotor), 31, 30);
	buffer.add(17, event(17, AircraftWaterRotor), 32, 30);
	buffer.publish(32, 30);
	unsigned count = buffer.copy(out, 16);
	expect(count == 16 && !contains(out, count, 1) && contains(out, count, 2) && contains(out, count, 17),
		"overload evicts the oldest repeating source regardless of aircraft kind");
	// A new crash chooses a repeating source even when an existing crash is older.
	buffer.reset();
	buffer.add(1, event(1, AircraftWaterImpact), 30, 30);
	for( unsigned i = 2; i <= 16; ++i ) buffer.add(i, event(i, AircraftWaterJet), 31, 30);
	buffer.add(17, event(17, AircraftWaterImpact), 32, 30);
	buffer.publish(32, 30);
	count = buffer.copy(out, 16);
	expect(count == 16 && contains(out, count, 1) && contains(out, count, 17) && !contains(out, count, 2),
		"crashes displace the oldest repeating source before another crash");
	buffer.reset();
	for( unsigned i = 1; i <= 16; ++i ) buffer.add(i, event(i, AircraftWaterImpact), 30 + i, 30);
	expect(!buffer.add(17, event(17, AircraftWaterRotor), 47, 30), "live impacts cannot be displaced by repeating sources");
	buffer.add(18, event(18, AircraftWaterImpact), 47, 30);
	buffer.publish(47, 30);
	count = buffer.copy(out, 16);
	expect(count == 16 && !contains(out, count, 1) && contains(out, count, 18), "impact overload replaces its oldest impact");
	out[3].x = -123;
	expect(buffer.copy(out, 3) == 3 && out[3].x == -123 && buffer.copy(nullptr, 16) == 0 && buffer.copy(out, 0) == 0,
		"copy honors null, zero and smaller destination capacities");
	buffer.publish(0, 30);
	expect(buffer.copy(out, 16) == 0, "frame rewind clears the previous match snapshot and sources");
	buffer.add(20, event(20, AircraftWaterImpact), 1, 30);
	buffer.publish(1, 30);
	buffer.add(21, event(21, AircraftWaterImpact), 0, 30);
	expect(buffer.copy(out, 16) == 0, "a deferred producer arriving after rewind clears stale publication");
	buffer.publish(0, 30);
	expect(buffer.copy(out, 16) == 1 && out[0].x == 21, "the first new-match impact survives publication");
	buffer.reset();
	expect(buffer.copy(out, 16) == 0, "reset immediately removes the render snapshot");
	buffer.publish(1, 30);
	expect(buffer.copy(out, 16) == 0, "reset also removes producer slots");

	if( !failures ) std::puts("aircraft water ripples: all checks passed");
	return failures ? 1 : 0;
}
