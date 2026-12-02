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

// Inactive historical snapshot decoder. New directed matches are refused at admission.
#include "PreRTS.h"
#include "GameLogic/DirectStrikeDirector.h"
#include "Common/Xfer.h"
#include "Common/RetiredModeXfer.h"

static DirectStrikeDirector theDirectStrikeDirector;
DirectStrikeDirector *TheDirectStrikeDirector = &theDirectStrikeDirector;

// Legacy snapshot compatibility only. These objects never run a directed match.
DirectStrikeDirector::DirectStrikeDirector( void )
{
	reset();
}

void DirectStrikeDirector::reset( void )
{
	m_active = FALSE;
	m_mixed = FALSE;
	for( Int t = 0; t < DIRECTSTRIKE_TEAMS; ++t )
	{
		for( Int s = 0; s < DIRECTSTRIKE_SEATS; ++s )
		{
			for( Int g = 0; g < DIRECTSTRIKE_GRIDS; ++g )
			{
				m_gridLo[ t ][ s ][ g ].x = m_gridLo[ t ][ s ][ g ].y = 0.0f;
				m_gridHi[ t ][ s ][ g ] = m_gridLo[ t ][ s ][ g ];
				m_gridCols[ t ][ s ][ g ] = m_gridRows[ t ][ s ][ g ] = 0;
			}
			m_plotAnchor[ t ][ s ].zero();
			m_seatPlayer[ t ][ s ] = -1;
			m_incomeLevel[ t ][ s ] = 0;
			m_techLevel[ t ][ s ] = 1;
			m_techReady[ t ][ s ] = 0;
			for( Int i = 0; i < DIRECTSTRIKE_MIXED_MAX; ++i )
				m_mixedRoll[ t ][ s ][ i ] = NULL;
			m_heroBought[ t ][ s ] = FALSE;
			m_revealReady[ t ][ s ] = 0;
		}
		m_spawn[ t ].zero();
		m_fortress[ t ] = INVALID_ID;
		m_tower[ t ][ 0 ] = m_tower[ t ][ 1 ] = INVALID_ID;
		m_towerPaid[ t ][ 0 ] = m_towerPaid[ t ][ 1 ] = FALSE;
		m_fortressDown[ t ] = FALSE;
	}
	m_middle.zero();
	m_strayWatch = INVALID_ID;
	m_nextTickFrame = 0;
	m_tickCount = 0;
	m_copies.clear();
	m_plotUnits.clear();
	m_middleHolder = -1;
	m_abilityToggles.clear();
	m_jets.clear();
}

Bool DirectStrikeDirector::seatOf( const Player *player, Int *team, Int *seat ) const { return FALSE; }
Int DirectStrikeDirector::getMixedRoster( Int team, Int seat, DirectStrikeRosterItem *out, Int maxItems ) const { return 0; }
void DirectStrikeDirector::openTechNow( Player *player ) {  }
Real DirectStrikeDirector::towardEnemy( Int team ) const { return 0; }
Coord3D DirectStrikeDirector::slotCentre( Int team, Int seat, Int grid, Int col, Int row, Int size ) const { Coord3D where; where.zero(); return where; }
Bool DirectStrikeDirector::getGridBounds( Int team, Int seat, Int grid, Coord2D *lo, Coord2D *hi ) const { return FALSE; }
Bool DirectStrikeDirector::getPlotBounds( Int team, Int seat, Coord2D *lo, Coord2D *hi ) const { return FALSE; }
Int DirectStrikeDirector::plotUnitAt( const Player *player, Int grid, Int col, Int row ) const { return -1; }
Bool DirectStrikeDirector::hasLostFortress( const Player *player ) const { return FALSE; }
void DirectStrikeDirector::onOrder( Player *player, Int kind, const Int *args, Int argCount ) { throw ERROR_UNSUPPORTED_CONTENT; }
const char *DirectStrikeDirector::whyNotPlace( const Player *player, const ThingTemplate *tmpl, Int col, Int row, ObjectID skip ) const { return "Direct Strike is no longer supported."; }
Bool DirectStrikeDirector::placeUnit( Player *player, const ThingTemplate *tmpl, Int col, Int row ) { return FALSE; }
Int DirectStrikeDirector::getNextPassengerVeterancyPrice( Int plotIndex, Int passenger ) const { return 0; }
Int DirectStrikeDirector::getUnitUpgrades( Int plotIndex, UnitUpgrade *out, Int maxItems ) const { return 0; }
Int DirectStrikeDirector::getSellValue( Int plotIndex ) const { return 0; }
void DirectStrikeDirector::getPassengerRoom( Int plotIndex, Int *used, Int *most ) const { if (used) *used = 0; if (most) *most = 0; }
Int DirectStrikeDirector::getAirborneJets( Coord3D *where, Int *playerIndex, Int most ) const { return 0; }
Bool DirectStrikeDirector::isAbilityOn( Int player, const ThingTemplate *tmpl, Int slot ) const { return FALSE; }

void DirectStrikeDirector::crc(Xfer *xfer) { this->xfer(xfer); }
void DirectStrikeDirector::xfer(Xfer *xfer)
{
	XferVersion version = 12;
	xfer->xferVersion(&version, 12);
	RetiredModeXfer read(xfer);
	for (Int team = 0; team < DIRECTSTRIKE_TEAMS; ++team)
	{
		for (Int seat = 0; seat < DIRECTSTRIKE_SEATS; ++seat) read.integer(-1);
		read.object(); read.object(); read.object(); read.boolean(FALSE, TRUE);
	}
	read.number(); read.number();
	read.empty(); // wave copies
	read.empty(); // plot units
	if (version >= 2)
	{
		for (Int team = 0; team < DIRECTSTRIKE_TEAMS; ++team)
			for (Int seat = 0; seat < DIRECTSTRIKE_SEATS; ++seat)
			{ read.integer(); read.integer(1); read.boolean(); }
		read.integer(-1);
	}
	if (version >= 3) read.empty(); // ability toggles
	if (version >= 4) read.empty(); // jets
	if (version >= 8) read.object();
	if (version >= 9)
		for (Int n = 0; n < DIRECTSTRIKE_TEAMS * 2; ++n) read.boolean();
	if (version >= 11)
		for (Int n = 0; n < DIRECTSTRIKE_TEAMS * DIRECTSTRIKE_SEATS; ++n) read.number();
	if (version >= 12)
	{
		for (Int n = 0; n < DIRECTSTRIKE_TEAMS * DIRECTSTRIKE_SEATS; ++n) read.number();
		read.boolean(FALSE, TRUE); // Mixed rosters require retired providers
	}
}
