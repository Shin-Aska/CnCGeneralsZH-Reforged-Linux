#ifndef __AIRCRAFTWATERRIPPLES_H_
#define __AIRCRAFTWATERRIPPLES_H_

#include "GameClient/AircraftEffects.h"
#include <algorithm>

// A rotor dwelling over one patch has time to send waves beyond the airborne spray.
// Measure drift in footprint radii per game second so vertical bobbing never breaks a hover.
inline float aircraftWaterHoverAmount( float previous, float horizontalSpeed, float radius, float elapsed )
{
	const float drift = std::clamp((horizontalSpeed / radius - 0.08f) / 0.34f, 0.0f, 1.0f);
	const float target = 1.0f - drift * drift * (3.0f - 2.0f * drift);
	return (std::min)(target, previous + elapsed * 0.65f);
}

inline AircraftWaterHover aircraftWaterHover( float amount, float radius, float height, float heightLimit )
{
	// The downwash spreads with height. Distribute its strength over the wider area
	// and taper its contribution near the game's upper wash limit.
	const float spread = 1.0f + 0.32f * height / radius;
	const float top = std::clamp((heightLimit - height) / (0.20f * heightLimit), 0.0f, 1.0f);
	const float drive = amount * top * top * (3.0f - 2.0f * top);
	return {0.85f * radius * spread * drive, drive / (spread * spread)};
}

// Main-thread producer and published render snapshot. The copy operation reads only the
// snapshot, so the renderer never queries objects or the logic frame during overlap.
class AircraftWaterRippleBuffer
{
public:
	enum { Capacity = AircraftWaterRippleCapacity };

	AircraftWaterRippleBuffer() { reset(); }

	void reset()
	{
		for( unsigned i = 0; i < Capacity; ++i ) m_slots[i] = Slot{};
		m_count = m_next = m_frame = 0;
		m_hasFrame = false;
	}

	void clearSource( unsigned owner )
	{
		for( unsigned i = 0; i < Capacity; ++i )
			if( m_slots[i].owner == owner && m_slots[i].ripple.kind != AircraftWaterImpact )
				m_slots[i].active = false;
	}

	bool add( unsigned owner, const AircraftWaterRipple &ripple, unsigned frame, float framesPerSecond )
	{
		beginFrame(frame);
		unsigned slot = Capacity;
		for( unsigned i = 0; i < Capacity; ++i )
		{
			Slot &w = m_slots[i];
			if( w.active && age(w, frame, framesPerSecond) >= lifetime(w.ripple.kind) ) w.active = false;
			if( ripple.kind != AircraftWaterImpact && w.active && w.owner == owner && w.ripple.kind == ripple.kind ) slot = i;
		}
		if( slot == Capacity )
			for( unsigned step = 0; step < Capacity; ++step )
			{
				const unsigned i = (m_next + step) % Capacity;
				if( !m_slots[i].active ) { slot = i; break; }
			}
		// Impacts displace repeating sources first. Within each class use the oldest
		// frame; cycle ties so equally old rotors and jets get the same treatment.
		if( slot == Capacity )
			for( unsigned step = 0; step < Capacity; ++step )
			{
				const unsigned i = (m_next + step) % Capacity;
				const Slot &w = m_slots[i];
				if( ripple.kind != AircraftWaterImpact && w.ripple.kind == AircraftWaterImpact ) continue;
				if( slot == Capacity || replaceBefore(w, m_slots[slot]) ) slot = i;
			}
		if( slot == Capacity ) return false;
		m_slots[slot] = Slot{ripple, owner, frame, true};
		m_next = (slot + 1) % Capacity;
		return true;
	}

	void publish( unsigned frame, float framesPerSecond )
	{
		beginFrame(frame);
		m_count = 0;
		for( unsigned i = 0; i < Capacity; ++i )
		{
			const Slot &w = m_slots[i];
			if( !w.active ) continue;
			const float seconds = age(w, frame, framesPerSecond);
			if( seconds >= lifetime(w.ripple.kind) ) continue;
			AircraftWaterRipple &out = m_published[m_count++];
			out = w.ripple;
			out.age = seconds;
			if( out.kind != AircraftWaterImpact )
			{
				const float fade = 1.0f - seconds / lifetime(out.kind);
				out.strength *= fade;
				out.hover.strength *= fade;
			}
		}
	}

	unsigned copy( AircraftWaterRipple *out, unsigned capacity ) const
	{
		if( !out ) return 0;
		const unsigned count = capacity < m_count ? capacity : m_count;
		for( unsigned i = 0; i < count; ++i ) out[i] = m_published[i];
		return count;
	}

private:
	struct Slot
	{
		AircraftWaterRipple ripple;
		unsigned owner, frame;
		bool active;
	};
	Slot m_slots[Capacity];
	AircraftWaterRipple m_published[Capacity];
	unsigned m_count, m_next, m_frame;
	bool m_hasFrame;

	static bool replaceBefore( const Slot &candidate, const Slot &selected )
	{
		const bool candidateImpact = candidate.ripple.kind == AircraftWaterImpact;
		const bool selectedImpact = selected.ripple.kind == AircraftWaterImpact;
		if( candidateImpact != selectedImpact ) return !candidateImpact;
		return candidate.frame < selected.frame;
	}

	static float lifetime( unsigned kind ) { return kind == AircraftWaterImpact ? 4.0f : 0.35f; }
	static float age( const Slot &w, unsigned frame, float framesPerSecond ) { return float(frame - w.frame) / framesPerSecond; }
	void beginFrame( unsigned frame )
	{
		if( m_hasFrame && frame < m_frame ) reset();
		m_frame = frame;
		m_hasFrame = true;
	}
};

#endif
