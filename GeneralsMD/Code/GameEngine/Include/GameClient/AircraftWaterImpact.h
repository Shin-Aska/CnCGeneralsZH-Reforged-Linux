// Client-only crash spray kinematics, in the particle engine's logic-frame units.
#pragma once
#include <cmath>

struct AircraftWaterFlight
{
	unsigned frames;
	float x, y;
};

// Matches Particle::update: gravity, damping, then translation. No random draws or terrain reads.
// The crossing is interpolated horizontally; a bounded search also handles malformed templates.
inline AircraftWaterFlight aircraftWaterFlight(float height, float vx, float vy, float vz,
	float gravity, float damping, unsigned limit, float driftX = 0, float driftY = 0, float driftZ = 0)
{
	AircraftWaterFlight out = {};
	if (!std::isfinite(height + vx + vy + vz + gravity + damping) || gravity >= 0 || damping <= 0 || damping > 1)
		return out;
	float x = 0, y = 0, z = height > 0 ? height : 0;
	for (unsigned frame = 1; frame <= limit; ++frame)
	{
		vx *= damping; vy *= damping; vz = (vz + gravity) * damping;
		const float nextZ = z + vz + driftZ;
		if (nextZ <= 0 && vz + driftZ < 0)
		{
			const float fraction = z > 0 ? z / (z - nextZ) : 0;
			out.frames = frame;
			out.x = x + (vx + driftX) * fraction;
			out.y = y + (vy + driftY) * fraction;
			return out;
		}
		x += vx + driftX; y += vy + driftY; z = nextZ;
	}
	return out;
}

struct AircraftWaterTravel
{
	float x, y, inheritedSpeed;
};

// Input travel is world units per game second. A vertical entry has no arbitrary forward bias.
inline AircraftWaterTravel aircraftWaterTravel(float vx, float vy)
{
	const float speed = std::sqrt(vx * vx + vy * vy);
	if (!std::isfinite(speed) || speed < 1.0f) return AircraftWaterTravel{1, 0, 0};
	return AircraftWaterTravel{vx / speed, vy / speed, speed * 0.4f < 90.0f ? speed * 0.4f : 90.0f};
}

struct AircraftWaterReturnSample
{
	float along, lateral, vertical, size;
};
enum { AircraftWaterReturnCount = 4 };

// Independently sampled, compact returns avoid a line of identical foam stamps. Vertical launch
// varies independently too, so native delayed emission staggers these patches as the spray falls.
inline AircraftWaterReturnSample aircraftWaterReturnSample(unsigned index)
{
	static const AircraftWaterReturnSample samples[AircraftWaterReturnCount] = {
		{0.42f, 0.31f, 0.36f, 0.82f}, {0.62f, 0.57f, 0.63f, 0.93f},
		{0.31f, 0.68f, 0.48f, 0.76f}, {0.55f, 0.42f, 0.73f, 0.88f}
	};
	return samples[index % AircraftWaterReturnCount];
}

// SizeMultiplier scales sprites, not the emitter's 13-unit cylinder. Small return patches still
// need the native wet envelope; larger sprites and ParticleScale can only widen that envelope.
inline float aircraftWaterFoamRadius(float sizeScale, float particleScale)
{
	return 28.0f * (sizeScale > 1 ? sizeScale : 1) * (particleScale > 1 ? particleScale : 1);
}

// Center and eight rim samples keep a delayed foam patch off banks, including diagonal shores.
template <class WaterSample>
inline bool aircraftWaterFoamFootprint(float x, float y, float radius, WaterSample wet)
{
	const float diagonal = radius * 0.70710678f;
	return wet(x, y) && wet(x-radius, y) && wet(x+radius, y) && wet(x, y-radius) && wet(x, y+radius)
		&& wet(x-diagonal, y-diagonal) && wet(x+diagonal, y-diagonal)
		&& wet(x-diagonal, y+diagonal) && wet(x+diagonal, y+diagonal);
}

struct AircraftWaterStreak
{
	float angle, rate;
};

// EXRainDrop's long axis is texture +Y. PointGroup and the GPU rotate it in eye XY,
// whose +Y is screen-up: its projected long axis is (-sin(angle), -cos(angle)).
inline bool aircraftWaterStreak(float initialX, float initialY, float terminalX, float terminalY,
	unsigned lifetime, float jitter, AircraftWaterStreak *out)
{
	const float firstLength = initialX*initialX + initialY*initialY;
	const float lastLength = terminalX*terminalX + terminalY*terminalY;
	if (!std::isfinite(firstLength + lastLength) || (firstLength < 1e-8f && lastLength < 1e-8f)) return false;
	if (firstLength < 1e-8f) { initialX = terminalX; initialY = terminalY; }
	if (lastLength < 1e-8f) { terminalX = initialX; terminalY = initialY; }
	const float angle = std::atan2(-initialX, -initialY);
	float delta = std::atan2(-terminalX, -terminalY) - angle;
	const float pi = 3.14159265358979323846f;
	while (delta > pi) delta -= 2*pi;
	while (delta < -pi) delta += 2*pi;
	// A straight vertical ascent/descent has the same unoriented streak axis; never spin it.
	const float cross = initialX*terminalY - initialY*terminalX;
	if (cross*cross < 1e-8f * firstLength * lastLength && initialX*terminalX + initialY*terminalY < 0) delta = 0;
	if (jitter > 0.12f) jitter = 0.12f;
	if (jitter < -0.12f) jitter = -0.12f;
	out->rate = lifetime > 2 ? delta / float(lifetime-2) : 0;
	// Both CPU and GPU advance orientation once before drawing the first update.
	out->angle = angle + jitter - out->rate;
	return true;
}

inline void aircraftWaterTerminalVelocity(float *vx, float *vy, float *vz,
	float gravity, float damping, unsigned frames)
{
	const float power = std::pow(damping, float(frames));
	const float gravitySum = std::fabs(1-damping) < 1e-6f ? float(frames) : damping * (1-power)/(1-damping);
	*vx *= power; *vy *= power; *vz = *vz * power + gravity * gravitySum;
}
