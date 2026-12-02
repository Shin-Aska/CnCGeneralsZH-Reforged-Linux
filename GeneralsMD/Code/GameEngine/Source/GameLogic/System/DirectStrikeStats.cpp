/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

// FILE: DirectStrikeStats.cpp /////////////////////////////////////////////////////////////////////////
//
// Passive Direct Strike record decoder. No counting, transfers, verdicts or world hooks.
#include "PreRTS.h"
#include "Common/RetiredModeXfer.h"
#include "GameLogic/DirectStrikeStats.h"

static DirectStrikeStats theDirectStrikeStats;
DirectStrikeStats *TheDirectStrikeStats = &theDirectStrikeStats;

Int DirectStrikeSeatStats::totalEarned( void ) const
{
	Int sum = 0;
	for( Int k = 0; k < DIRECTSTRIKE_EARN_KINDS; ++k )
		sum += earned[ k ];
	return sum;
}

Int DirectStrikeSeatStats::totalSpent( void ) const
{
	Int sum = 0;
	for( Int k = 0; k < DIRECTSTRIKE_SPEND_KINDS; ++k )
		sum += spent[ k ];
	return sum;
}

const ThingTemplate *DirectStrikeSeatStats::mvp( Int *count ) const
{
	const DirectStrikeTemplateCount *best = NULL;
	for( size_t i = 0; i < killsBy.size(); ++i )
		if( best == NULL || killsBy[ i ].count > best->count )
			best = &killsBy[ i ];
	if( count )
		*count = best ? best->count : 0;
	return best ? best->thing : NULL;
}

DirectStrikeStats::DirectStrikeStats( void )
{
	reset();
}

void DirectStrikeStats::reset( void )
{
	for( Int t = 0; t < DIRECTSTRIKE_TEAMS; ++t )
	{
		for( Int s = 0; s < DIRECTSTRIKE_SEATS; ++s )
		{
			DirectStrikeSeatStats &st = m_seats[ t ][ s ];
			st.waves = st.unitsSent = st.placed = st.kills = 0;
			st.placedBy.clear();
			st.killsBy.clear();
			for( Int k = 0; k < DIRECTSTRIKE_EARN_KINDS; ++k )
				st.earned[ k ] = 0;
			for( Int k = 0; k < DIRECTSTRIKE_SPEND_KINDS; ++k )
				st.spent[ k ] = 0;
			st.towerDamage = st.fortressDamage = 0.0f;
			st.middleFrames = 0;
		}
		m_teamMiddleFrames[ t ] = 0;
		m_downFrame[ t ] = 0;
		m_towerDownFrame[ t ][ 0 ] = m_towerDownFrame[ t ][ 1 ] = 0;
		for( Int s = 0; s < DIRECTSTRIKE_SEATS; ++s )
			m_seatLeftFrame[ t ][ s ] = 0;
		m_teamLeftFrame[ t ] = 0;
	}
	m_samples.clear();
	m_logged = FALSE;
}

Int DirectStrikeStats::getEndPhase( void ) const { return DIRECTSTRIKE_END_PLAYING; }
UnsignedInt DirectStrikeStats::getEndFrame( void ) const { return 0; }
Int DirectStrikeStats::getWinner( void ) const { return -1; }
Bool DirectStrikeStats::hasLost( const Player *player ) const { return FALSE; }
Bool DirectStrikeStats::isOut( Int team, UnsignedInt end ) const { return FALSE; }
void DirectStrikeStats::log( void ) const {  }

void DirectStrikeStats::crc(Xfer *xfer) { this->xfer(xfer); }
void DirectStrikeStats::xfer(Xfer *xfer)
{
	XferVersion version = 2;
	xfer->xferVersion(&version, 2);
	RetiredModeXfer read(xfer);
	for (Int team = 0; team < DIRECTSTRIKE_TEAMS; ++team)
	{
		for (Int seat = 0; seat < DIRECTSTRIKE_SEATS; ++seat)
		{
			read.integer(); read.integer(); read.integer(); read.empty();
			for (Int k = 0; k < DIRECTSTRIKE_EARN_KINDS; ++k) read.integer();
			for (Int k = 0; k < DIRECTSTRIKE_SPEND_KINDS; ++k) read.integer();
			read.integer(); read.empty(); read.real(); read.real(); read.number();
		}
		read.number(); read.number(); read.number(); read.number();
	}
	read.empty(); // timeline samples
	read.boolean();
	if (version >= 2)
		for (Int team = 0; team < DIRECTSTRIKE_TEAMS; ++team)
		{
			for (Int seat = 0; seat < DIRECTSTRIKE_SEATS; ++seat) read.number();
			read.number();
		}
}
