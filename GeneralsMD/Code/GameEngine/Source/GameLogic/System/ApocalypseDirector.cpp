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
#include "GameLogic/ApocalypseDirector.h"
#include "Common/Xfer.h"
#include "Common/RetiredModeXfer.h"

static ApocalypseDirector theApocalypseDirector;
ApocalypseDirector *TheApocalypseDirector = &theApocalypseDirector;

// Legacy snapshot compatibility only. These objects never run a directed match.
ApocalypseDirector::ApocalypseDirector( void )
{
	m_active = FALSE;
	reset();
}

void ApocalypseDirector::reset( void )
{
	m_active = FALSE;
	m_centre.zero();
	m_reachRadius = 0.0f;
	m_spawns.clear();
	m_zombiePlayer = -1;
	m_seats = 0;
	m_kinds.clear();
	m_phase = APOCALYPSE_DAY;
	m_phaseStartFrame = 0;
	m_cycle = 0;
	m_wave = 0;
	m_nextWaveFrame = 0;
	m_nextSpawnFrame = 0;
	m_pending = 0;
	m_spawned = 0;
	m_kills = 0;
	m_reached = 0;
	m_zombies.clear();
	m_hasRing = FALSE;
	m_clearLo.x = m_clearLo.y = m_clearHi.x = m_clearHi.y = 0.0f;
	m_playLo = m_clearLo;
	m_playHi = m_clearLo;
	m_fogStays.clear();
	m_fogKills = 0;
	m_fieldRepairs = 0;
	m_fieldWanted = FALSE;
	m_fieldSteps = 0;
	m_fieldLoaded = FALSE;
	m_fieldLoadedRepair = FALSE;
	m_fieldLoadedBuild = FALSE;
	m_groundChanges.clear();
	m_fieldAnswered = m_fieldRefused = m_fieldCells = 0;
	m_eliteRoom = 0;
	m_flyerRoom = 0;
	m_bossNight = 0;
	m_waveSeed = 0;
	m_waveTheme = APOCALYPSE_THEME_MIXED;
	m_kindThemes.clear();
	m_scatterLog.clear();
	m_scatterFallbacks = 0;
	m_waveShapeLogged = 100;
	m_colossusKind = -1;
	m_kingKind = -1;
	m_broodKind = -1;
	m_straysLogged = 0;
	m_kingRaisesLogged = 0;
	m_waveSectors = 0;
	m_warnSectors = 0;
	m_adapt = APOCALYPSE_ADAPT_START;
	m_frontTurn = 0;
	m_reachedAtWave = 0;
	m_rises.clear();
	m_infected = 0;
	m_fogLevel = -1;
	m_lightLevel = -1;
	m_lightsOn = FALSE;
	m_fallLogged = FALSE;
}

Bool ApocalypseDirector::isZombie( const Object *obj ) const { return FALSE; }
Int ApocalypseDirector::skillPointsOf( const Object *zombie ) const { return 0; }
Bool ApocalypseDirector::isWarnedCell( Int cellX, Int cellY ) const { return FALSE; }
void ApocalypseDirector::noteGroundChange( const IRegion2D &cells ) {  }
Path *ApocalypseDirector::fieldPath( const Object *obj, const Coord3D *from, const Coord3D *to ) { return NULL; }
void ApocalypseDirector::loadPostProcess( void ) {  }

void ApocalypseDirector::crc(Xfer *xfer) { this->xfer(xfer); }
void ApocalypseDirector::xfer(Xfer *xfer)
{
	XferVersion version = 8;
	xfer->xferVersion(&version, 8);
	RetiredModeXfer read(xfer);
	read.integer(APOCALYPSE_DAY);
	for (Int field = 0; field < 5; ++field) read.number();
	read.integer();
	read.number(); read.number(); read.number();
	read.empty(); // zombies
	if (version >= 2) { read.number(); read.empty(); }
	if (version >= 3)
	{
		read.number(); read.number(); read.integer(APOCALYPSE_ADAPT_START);
		read.number(); read.number(); read.empty();
	}
	if (version >= 4) read.number();
	if (version >= 5)
	{
		read.number(); read.boolean(); read.number();
		read.boolean(FALSE, TRUE); // a flow field belongs to a removed directed match
		read.boolean(FALSE, TRUE); read.boolean(FALSE, TRUE);
		read.empty(); // changed ground areas
	}
	if (version >= 6) { read.integer(); read.integer(); }
	if (version >= 7) read.number();
	if (version >= 8) { read.number(); read.integer(APOCALYPSE_THEME_MIXED); }
}
