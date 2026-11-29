#include "GameClient/AircraftWaterRipples.h"
#include <cmath>
#include <cstdio>

static int failures = 0;
static void expect( bool condition, const char *message )
{
	if( !condition ) { std::fprintf(stderr, "FAIL: %s\n", message); ++failures; }
}

static AircraftWaterRipple event( unsigned owner, unsigned kind )
{
	return AircraftWaterRipple{float(owner), 20, 10, 0, 1, 0, 1, 80, kind};
}

static bool contains( const AircraftWaterRipple *ripples, unsigned count, unsigned owner )
{
	for( unsigned i = 0; i < count; ++i ) if( ripples[i].x == float(owner) ) return true;
	return false;
}

int main()
{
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
	buffer.add(1, event(1, AircraftWaterRotor), 30, 30);
	buffer.add(2, event(2, AircraftWaterImpact), 30, 30);
	buffer.publish(35, 30);
	expect(buffer.copy(out, 16) == 2 && std::fabs(out[0].age - 1.0f/6.0f) < 0.00001f,
		"age uses logic seconds");
	expect(out[0].strength > 0 && out[0].strength < 1 && out[1].strength == 1,
		"repeating sources fade while impacts keep shader-controlled strength");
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
