#ifndef __AIRCRAFTWATERRIPPLES_H_
#define __AIRCRAFTWATERRIPPLES_H_

#include "GameClient/AircraftEffects.h"

// The client queues one ring per water impact. Rendering only reads the last
// published snapshot, even if a wreck is removed before the next client sync.
class AircraftWaterRippleBuffer
{
public:
	enum { Capacity = AircraftWaterRippleCapacity };

	void reset()
	{
		m_first = m_size = m_publishedCount = m_frame = 0;
	}

	bool add( const AircraftWaterRipple &ripple, unsigned frame )
	{
		beginFrame(frame);
		if( ripple.kind != AircraftWaterImpact ) return false;
		if( m_size == Capacity ) popOldest();
		m_slots[(m_first + m_size) % Capacity] = Slot{ripple, frame};
		++m_size;
		return true;
	}

	void publish( unsigned frame, float framesPerSecond )
	{
		beginFrame(frame);
		while( m_size && float(frame - m_slots[m_first].frame) / framesPerSecond >= 4.0f )
			popOldest();
		m_publishedCount = m_size;
		for( unsigned i = 0; i < m_size; ++i )
		{
			const Slot &slot = m_slots[(m_first + i) % Capacity];
			m_published[i] = slot.ripple;
			m_published[i].age = float(frame - slot.frame) / framesPerSecond;
		}
	}

	unsigned copy( AircraftWaterRipple *out, unsigned capacity ) const
	{
		if( !out ) return 0;
		const unsigned count = capacity < m_publishedCount ? capacity : m_publishedCount;
		for( unsigned i = 0; i < count; ++i ) out[i] = m_published[i];
		return count;
	}

private:
	struct Slot
	{
		AircraftWaterRipple ripple;
		unsigned frame;
	};
	Slot m_slots[Capacity];
	AircraftWaterRipple m_published[Capacity];
	unsigned m_first = 0, m_size = 0, m_publishedCount = 0, m_frame = 0;

	void popOldest()
	{
		m_first = (m_first + 1) % Capacity;
		--m_size;
	}

	void beginFrame( unsigned frame )
	{
		if( frame < m_frame ) reset();
		m_frame = frame;
	}
};

#endif
