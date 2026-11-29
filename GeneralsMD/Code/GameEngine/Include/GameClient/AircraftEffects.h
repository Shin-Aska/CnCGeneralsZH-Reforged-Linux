// Aircraft effects the data cannot key (AircraftEffects.cpp): wingtip vortices in a hard turn, vapour
// on a pull-out and at the supersonic crossing, the sonic boom's dust and a low pass's spray, runway
// smoke and dust, the grey smoke of a hurt jet, the fall of a shot-down one, rotor wash by the ground
// under it, the light under a decoy flare, a hot gun barrel's shimmer, a falling bomb's trail and the
// Aurora's contrail.  Client only, drawn under the Reforged look.
// Distributed under the repository's GPL-3.0 terms; see LICENSE.md.

#pragma once

#ifndef __AIRCRAFTEFFECTS_H_
#define __AIRCRAFTEFFECTS_H_

enum { AircraftWaterRippleCapacity = 16 };

// These values are part of the Modern water shader packet ABI.
enum AircraftWaterRippleKind
{
	AircraftWaterRotor = 0,
	AircraftWaterJet = 1,
	AircraftWaterImpact = 2
};

/// Bounded client-only surface disturbances. Age is in game seconds; kind uses the wire values above.
struct AircraftWaterRipple
{
	float x, y, level, age;
	float directionX, directionY, strength, radius;
	unsigned kind;
};

/// Copies at most 16 entries without advancing or otherwise changing the simulation.
extern unsigned AircraftEffects_copyWaterRipples( AircraftWaterRipple *out, unsigned capacity );

class Drawable;
/// A waterline crossing, captured before physics can delete the wreck; deferred to the client.
extern void AircraftEffects_waterImpact( Drawable *draw, float x, float y, float level,
	float radius, float directionX, float directionY, float impactSpeed );

/// once a client pass, after the drawables' own update; does its work once a logic frame
extern void AircraftEffects_update( void );

/// forget every aircraft without touching a particle system, from GameClient::reset: a load or a new
/// map restores the system and drawable ids, so the ids held here would name someone else's
extern void AircraftEffects_reset( void );

#endif
