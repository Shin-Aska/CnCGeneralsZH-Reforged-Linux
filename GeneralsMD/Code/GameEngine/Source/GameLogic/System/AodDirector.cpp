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
#include "GameLogic/AodDirector.h"
#include "Common/Xfer.h"
#include "Common/RetiredModeXfer.h"

static AodDirector theAodDirector;
AodDirector *TheAodDirector = &theAodDirector;

Int Aod_clampLevel(Int level) { return level < AOD_LEVEL_EASY ? AOD_LEVEL_EASY : level >= AOD_LEVEL_COUNT ? AOD_LEVEL_COUNT - 1 : level; }

// Legacy snapshot compatibility only. These objects never run a directed match.
AodDirector::AodDirector( void )
{
	m_active = FALSE;
	reset();
}

void AodDirector::reset( void )
{
	m_active = FALSE;
	m_exit = NULL;
	m_enemyPlayer = -1;
	m_seats = 0;
	m_paths.clear();
	m_stops.clear();
	m_kinds.clear();
	m_boss = NULL;
	m_exitFX = NULL;
	for( Int k = 0; k < AOD_BUFF_COUNT; ++k )
		m_resist[k] = NULL;
	m_resistLogged = 0;
	m_shotsLogged = m_standingShotsLogged = 0;
	m_noBuildRadius = 0.0f;
	m_wave = 0;
	m_nextWaveFrame = 0;
	m_nextSpawnFrame = 0;
	m_pending.clear();
	m_nextWave = 0;
	m_next.clear();
	m_nextBuffs = m_nextBossBuffs = 0;
	m_units.clear();
	m_lives = AOD_LIVES;
	m_over = OVER_NOT;
	m_spawnTurn = 0;
	m_spawned = m_kills = m_leaks = 0;
	m_books.clear();
	m_survived = 0;
	for( Int n = 0; n < AOD_LANES_MOST; ++n )
		m_catchUp[n] = FALSE;
	m_cashSet = FALSE;
	m_level = AOD_LEVEL_EASY;
	m_refPercent = 0;
	m_refStarted = FALSE;
	m_refSpots.clear();
	for( Int n = 0; n < AOD_LANES_MOST; ++n )
	{
		m_refEarned[n] = m_refSpent[n] = m_refBought[n] = m_refNextSpot[n] = m_refPlants[n] = 0;
		m_refHeld[n].clear();
	}
}

Int AodDirector::getBuffs( Int wave, Bool boss ) const { return 0; }
Real AodDirector::resistDamage( const Object *obj, DamageType type, Bool missile, Real amount ) const { return amount; }
UnsignedInt AodDirector::resistEmpFrames( const Object *obj, UnsignedInt frames ) const { return frames; }
Int AodDirector::countLeft( Int lane, Int kind ) const { return 0; }
Bool AodDirector::isWaveUnit( const Object *obj ) const { return FALSE; }
Bool AodDirector::forbidsBuildingAt( const Coord3D &at, Real footprint ) const { return FALSE; }
const ThingTemplate *AodDirector::kindTemplate( Int kind ) const { return NULL; }
void AodDirector::loadPostProcess( void ) {  }

void AodDirector::crc(Xfer *xfer) { this->xfer(xfer); }
void AodDirector::xfer(Xfer *xfer) { xferAs(xfer, 8); }
void AodDirector::xferAs(Xfer *xfer, UnsignedByte currentVersion)
{
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	RetiredModeXfer read(xfer);
	read.integer(); read.number(); read.number();
	read.integer(AOD_LIVES); read.integer(); read.integer();
	read.number(); read.number(); read.number();
	read.empty(); // pending kinds
	read.empty(); // walking units
	if (version >= 2 && version < 6)
		for (Int w = 0; w < OLD_WAVE_SLOTS; ++w) read.integer();
	if (version >= 3)
	{
		read.integer(); read.boolean();
		for (Int n = 0; n < AOD_LANES_MOST; ++n)
			for (Int field = 0; field < 5; ++field) read.integer();
	}
	if (version >= 4)
	{
		if (version < 6)
			for (Int w = 0; w < OLD_WAVE_SLOTS; ++w)
				for (Int n = 0; n < AOD_LANES_MOST; ++n) { read.integer(); read.boolean(); }
		for (Int n = 0; n < AOD_LANES_MOST; ++n) read.boolean();
		read.boolean(); // migrated inactive snapshots may already have cashSet
		for (Int n = 0; n < AOD_LANES_MOST; ++n) read.empty();
		read.empty(); // reference lanes
	}
	if (version >= 5) { read.integer(); read.empty(); }
	if (version >= 6) { read.integer(); read.empty(); }
	if (version >= 7) read.integer(AOD_LEVEL_EASY);
	if (version >= 8) { read.integer(); read.integer(); }
}
