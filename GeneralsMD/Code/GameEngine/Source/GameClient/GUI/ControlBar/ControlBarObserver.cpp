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
// Modified 2025-2026 by Olcay Seygan for Zero Hour Reforged; see the git history.
// Modified 2026 by İlyas Akın for the macOS/Linux port; see NOTICE.md and the git history.

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: ControlBarObserver.cpp /////////////////////////////////////////////////
//-----------------------------------------------------------------------------
//                                                                          
//                       Electronic Arts Pacific.                          
//                                                                          
//                       Confidential Information                           
//                Copyright (C) 2002 - All Rights Reserved                  
//                                                                          
//-----------------------------------------------------------------------------
//
//	created:	Aug 2002
//
//	Filename: 	ControlBarObserver.cpp
//
//	author:		Chris Huybregts
//	
//	purpose:	All things related to the Observer Control bar, are in here.
//
//-----------------------------------------------------------------------------
///////////////////////////////////////////////////////////////////////////////

//-----------------------------------------------------------------------------
// SYSTEM INCLUDES ////////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------

//-----------------------------------------------------------------------------
// USER INCLUDES //////////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------
#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "Common/NameKeyGenerator.h"
#include "Common/ClassicContent.h"
#include "Common/PlayerList.h"
#include "Common/Player.h"
#include "Common/PlayerTemplate.h"
#include "Common/KindOf.h"
#include "Common/Recorder.h"
#include "Common/OptionsCatalog.h"
#include "GameClient/ControlBar.h"
#include "GameClient/PlayerColorScheme.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/GadgetStaticText.h"
#include "GameClient/GameText.h"
#include "GameClient/InGameUI.h"
#include "GameClient/ObserverCamera.h"
#include "GameClient/Display.h"
#include "GameClient/Image.h"
#include "GameNetwork/NetworkDefs.h"
#include "GameNetwork/GameInfo.h"
//-----------------------------------------------------------------------------
// DEFINES ////////////////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------
// EA's column of eight player buttons beside the radar is gone: the watcher picks a player on the
// standings, their follow tabs or the queue's badges (InGameUI), which list every seat MAX_SLOTS allows,
// and the column's window stays down with EA's readouts window
static GameWindow *ObserverPlayerInfoWindow = NULL;
static GameWindow *ObserverPlayerListWindow = NULL;

enum { STOCK_OBSERVER_BUTTONS = 8 };
static GameWindow *buttonPlayer[STOCK_OBSERVER_BUTTONS];
static GameWindow *staticTextPlayer[STOCK_OBSERVER_BUTTONS];
static NameKeyType buttonPlayerID[STOCK_OBSERVER_BUTTONS];
static NameKeyType buttonCancelID = NAMEKEY_INVALID;

static GameWindow *winFlag = NULL;
static GameWindow *winGeneralPortrait = NULL;
static GameWindow *staticTextNumberOfUnits = NULL;
static GameWindow *staticTextNumberOfBuildings = NULL;
static GameWindow *staticTextNumberOfUnitsKilled = NULL;
static GameWindow *staticTextNumberOfUnitsLost = NULL;
static GameWindow *staticTextPlayerName = NULL;

//-----------------------------------------------------------------------------
// PUBLIC FUNCTIONS ///////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------


void ControlBar::initObserverControls( void )
{
	ObserverPlayerInfoWindow = TheWindowManager->winGetWindowFromId(NULL, TheNameKeyGenerator->nameToKey("ControlBar.wnd:ObserverPlayerInfoWindow"));
	ObserverPlayerListWindow = TheWindowManager->winGetWindowFromId(NULL, TheNameKeyGenerator->nameToKey("ControlBar.wnd:ObserverPlayerListWindow"));

	for( Int i = 0; i < STOCK_OBSERVER_BUTTONS; ++i )
	{
		AsciiString name;
		name.format( "ControlBar.wnd:ButtonPlayer%d", i );
		buttonPlayerID[i] = NAMEKEY( name );
		buttonPlayer[i] = TheWindowManager->winGetWindowFromId( ObserverPlayerListWindow, buttonPlayerID[i] );
		name.format( "ControlBar.wnd:StaticTextPlayer%d", i );
		staticTextPlayer[i] = TheWindowManager->winGetWindowFromId( ObserverPlayerListWindow, NAMEKEY( name ) );
	}

	staticTextNumberOfUnits = TheWindowManager->winGetWindowFromId(NULL, TheNameKeyGenerator->nameToKey("ControlBar.wnd:StaticTextNumberOfUnits"));
	staticTextNumberOfBuildings = TheWindowManager->winGetWindowFromId(NULL, TheNameKeyGenerator->nameToKey("ControlBar.wnd:StaticTextNumberOfBuildings"));
	staticTextNumberOfUnitsKilled = TheWindowManager->winGetWindowFromId(NULL, TheNameKeyGenerator->nameToKey("ControlBar.wnd:StaticTextNumberOfUnitsKilled"));
	staticTextNumberOfUnitsLost = TheWindowManager->winGetWindowFromId(NULL, TheNameKeyGenerator->nameToKey("ControlBar.wnd:StaticTextNumberOfUnitsLost"));
	staticTextPlayerName = TheWindowManager->winGetWindowFromId(NULL, TheNameKeyGenerator->nameToKey("ControlBar.wnd:StaticTextPlayerName"));
	winFlag = TheWindowManager->winGetWindowFromId(NULL, TheNameKeyGenerator->nameToKey("ControlBar.wnd:WinFlag"));
	winGeneralPortrait = TheWindowManager->winGetWindowFromId(NULL, TheNameKeyGenerator->nameToKey("ControlBar.wnd:WinGeneralPortrait"));
	if( winGeneralPortrait )
		winGeneralPortrait->winSetStatus( WIN_STATUS_FIT_IMAGE );
	
	buttonCancelID = TheNameKeyGenerator->nameToKey("ControlBar.wnd:ButtonCancel");
}

//-------------------------------------------------------------------------------------------------
/** System callback for the ControlBarObserverSystem */
//-------------------------------------------------------------------------------------------------
WindowMsgHandledType ControlBarObserverSystem( GameWindow *window, UnsignedInt msg, 
																			 WindowMsgData mData1, WindowMsgData mData2 )
{
	static NameKeyType buttonCommunicator = NAMEKEY_INVALID;
	
	switch( msg ) 
	{
		// --------------------------------------------------------------------------------------------
		case GWM_CREATE:
		{
				break;

		}  // end create

		//---------------------------------------------------------------------------------------------
		case GBM_MOUSE_ENTERING:
		case GBM_MOUSE_LEAVING:
		{
			break;
		}

		//---------------------------------------------------------------------------------------------
		case GBM_SELECTED:
		case GBM_SELECTED_RIGHT:
		{
			GameWindow *control = (GameWindow *)mData1;

			Int controlID = control->winGetWindowId();
			if( TheGlobalData->m_hudLayout == HUD_LAYOUT_RETAIL )
				for( Int i = 0; i < STOCK_OBSERVER_BUTTONS; ++i )
					if( controlID == buttonPlayerID[i] && buttonPlayer[i] )
					{
						TheControlBar->watchPlayer( (Player *)GadgetButtonGetData( buttonPlayer[i] ) );
						return MSG_HANDLED;
					}

			// the cancel button lets go of the player picked, his look and his follow, as Esc does
			if( controlID == buttonCancelID)
			{
				TheObserverCamera.stopLooking();
				TheObserverCamera.followPlayer( ObserverCamera::NO_PLAYER );
				TheControlBar->watchPlayer( NULL );
			}

		//	if( controlID == buttonCommunicator && TheGameLogic->getGameMode() == GAME_INTERNET )
	/*
		{
				popupCommunicatorLayout = TheWindowManager->winCreateLayout( AsciiString( "Menus/PopupCommunicator.wnd" ) );
				popupCommunicatorLayout->runInit();
				popupCommunicatorLayout->hide( FALSE );
				popupCommunicatorLayout->bringForward();
			}
*/

			break;

		}  // end button selected

		//---------------------------------------------------------------------------------------------
		default:
			return MSG_IGNORED;

	}  // end switch( msg )

	return MSG_HANDLED;

}  // end ControlBarSystem

//-----------------------------------------------------------------------------
// PRIVATE FUNCTIONS //////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------

//-------------------------------------------------------------------------------------------------
/** Populate the original eight observer buttons from actual mapped players, in seat order. */
//-------------------------------------------------------------------------------------------------
void ControlBar::populateObserverList( void )
{
	if( TheGlobalData->m_hudLayout == HUD_LAYOUT_RETAIL )
	{
    Int button = 0;
    const GameInfo *game = TheRecorder->getMode() == RECORDERMODETYPE_PLAYBACK ? TheRecorder->getGameInfo() : TheGameInfo;
    const auto addPlayer = [&](Player *player, const GameSlot *slot) {
      // The neutral/map players have PLAYER_COMPUTER type but deliberately no PlayerTemplate.
      // They are not observer rows, and must never enter the faction image lookup.
      if (!player || !player->getPlayerTemplate() || player->isPlayerObserver() || button >= STOCK_OBSERVER_BUTTONS)
        return;
      const PlayerTemplate *faction = player->getPlayerTemplate();
      GameWindow *win = buttonPlayer[button], *label = staticTextPlayer[button];
      if (win)
      {
        GadgetButtonSetData(win, player);
        GadgetButtonSetEnabledImage(win, faction->getEnabledImage());
        win->winSetTooltip(player->getPlayerDisplayName());
        win->winHide(FALSE);
        win->winSetStatus(WIN_STATUS_USE_OVERLAY_STATES);
      }
      if (label)
      {
        UnicodeString text = player->getPlayerDisplayName();
        if (slot)
        {
          AsciiString team;
          team.format("Team:%d", slot->getTeamNumber() + 1);
          if (slot->isAI() && slot->getTeamNumber() == -1) team = "Team:AI";
          text.format(TheGameText->fetch("CONTROLBAR:ObsPlayerLabel"), player->getPlayerDisplayName().str(), TheGameText->fetch(team).str());
        }
        GadgetStaticTextSetText(label, text);
        label->winSetEnabledTextColors(clientPlayerColor(player), GameMakeColor(0, 0, 0, 255));
        label->winHide(FALSE);
      }
      ++button;
    };
    // The player-to-seat map is authoritative, as in the reference's getPlayerFromSlotIndex.
    // Autoskirmish and playback may not have an occupied live lobby GameInfo for every seat.
    for (Int seat = 0; seat < CLASSIC_MAX_PLAYERS; ++seat)
    {
      const GameSlot *slot = game ? game->getConstSlot(seat) : NULL;
      for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
      {
        Player *player = ThePlayerList->getNthPlayer(i);
        if (player && ThePlayerList->getSlotIndex(player->getPlayerIndex()) == seat)
        {
          addPlayer(player, slot && slot->isOccupied() ? slot : NULL);
          break;
        }
      }
    }
    if (button == 0)
    {
      // Campaign games have no mapped seats; show their original human player.
      for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
      {
        Player *player = ThePlayerList->getNthPlayer(i);
        if (player && player->getPlayerType() == PLAYER_HUMAN && player->getPlayerTemplate())
        {
          addPlayer(player, NULL);
          break;
        }
      }
    }
		for( ; button < STOCK_OBSERVER_BUTTONS; ++button )
		{
			if( buttonPlayer[button] ) buttonPlayer[button]->winHide( TRUE );
			if( staticTextPlayer[button] ) staticTextPlayer[button]->winHide( TRUE );
		}
		return;
	}

	if( ObserverPlayerInfoWindow != NULL )
		ObserverPlayerInfoWindow->winHide( TRUE );
	if( ObserverPlayerListWindow != NULL )
		ObserverPlayerListWindow->winHide( TRUE );
}

void ControlBar::showObserverPlayerInfo( void )
{
	if( TheGlobalData->m_hudLayout == HUD_LAYOUT_RETAIL )
	{
		if( ObserverPlayerInfoWindow ) ObserverPlayerInfoWindow->winHide( FALSE );
		if( ObserverPlayerListWindow ) ObserverPlayerListWindow->winHide( TRUE );
		populateObserverInfoWindow();
		return;
	}
	populateObserverList();
}

void ControlBar::showObserverPlayerList( void )
{
	if( TheGlobalData->m_hudLayout == HUD_LAYOUT_RETAIL )
	{
		if( ObserverPlayerInfoWindow ) ObserverPlayerInfoWindow->winHide( TRUE );
		if( ObserverPlayerListWindow ) ObserverPlayerListWindow->winHide( FALSE );
	}
	populateObserverList();
}

void ControlBar::populateObserverInfoWindow ( void )
{
	if(!ObserverPlayerInfoWindow || ObserverPlayerInfoWindow->winIsHidden())
		return;

	if( !m_observerLookAtPlayer )
	{
		ObserverPlayerInfoWindow->winHide(TRUE);
		ObserverPlayerListWindow->winHide(FALSE);
		populateObserverList();
		return;
	}
							
	UnicodeString uString;
	KindOfMaskType mask,clearmask;
	mask.set(KINDOF_SCORE);
	clearmask.set(KINDOF_STRUCTURE);
	
	uString.format(u"%d",m_observerLookAtPlayer->countObjects(mask,clearmask));
	GadgetStaticTextSetText(staticTextNumberOfUnits, uString);

	Int numBuildings = 0;
	mask.clear();
	mask.set(KINDOF_SCORE);
	mask.set(KINDOF_STRUCTURE);
	clearmask.clear();
	numBuildings = m_observerLookAtPlayer->countObjects(mask,clearmask);
	mask.clear();
	mask.set(KINDOF_SCORE_CREATE);
	mask.set(KINDOF_STRUCTURE);
	numBuildings += m_observerLookAtPlayer->countObjects(mask,clearmask);
	mask.clear();
	mask.set(KINDOF_SCORE_DESTROY);
	mask.set(KINDOF_STRUCTURE);
	numBuildings += m_observerLookAtPlayer->countObjects(mask,clearmask);
	uString.format(u"%d",numBuildings);
	GadgetStaticTextSetText(staticTextNumberOfBuildings, uString);
	uString.format(u"%d",m_observerLookAtPlayer->getScoreKeeper()->getTotalUnitsDestroyed());
	GadgetStaticTextSetText(staticTextNumberOfUnitsKilled, uString);
	uString.format(u"%d",m_observerLookAtPlayer->getScoreKeeper()->getTotalUnitsLost());
	GadgetStaticTextSetText(staticTextNumberOfUnitsLost, uString);
	GadgetStaticTextSetText(staticTextPlayerName, m_observerLookAtPlayer->getPlayerDisplayName());
	Color color = clientPlayerColor( m_observerLookAtPlayer );
	staticTextPlayerName->winSetEnabledTextColors(color, GameMakeColor(0,0,0,255));
	winFlag->winSetEnabledImage(0, m_observerLookAtPlayer->getPlayerTemplate()->getFlagWaterMarkImage());
	winGeneralPortrait->winHide(FALSE);
}
