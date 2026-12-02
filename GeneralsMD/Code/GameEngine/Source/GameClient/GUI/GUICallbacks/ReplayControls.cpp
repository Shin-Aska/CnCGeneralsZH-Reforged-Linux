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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: ReplayControls.cpp ///////////////////////////////////////////////////////////////////////
// Author: Bryan Cleveland - December 2001
// Desc: GUI Control box for the playback controls
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"
#include "Common/GameEngine.h"
#include "Common/GlobalData.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Recorder.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/GadgetTextEntry.h"
#include "GameClient/GameText.h"
#include "GameClient/InGameUI.h"
#include "GameClient/GUICallbacks.h"
#include "GameLogic/GameLogic.h"

// The archive owns the original draggable four-button control and its device draw. No command-bar
// anchor or fork strip is needed, including when observing a replay before any player is followed.
static GameWinDrawFunc theReplayArchiveDraw = NULL;
static const Int REPLAY_SPEEDS[] = { 50, 100, 200, 400, 800 };

static Int replayNormalFramesPerSecond(void)
{
  const Int recorded = TheRecorder->getPlaybackFramesPerSecond();
  return recorded > 0 ? recorded : LOGICFRAMES_PER_SECOND;
}

static Int replaySpeedIndex(void)
{
  const Int percent = TheGameEngine->getFramesPerSecondLimit() * 100 / replayNormalFramesPerSecond();
  for (Int i = 0; i < (Int)ARRAY_SIZE(REPLAY_SPEEDS); ++i)
    if (percent == REPLAY_SPEEDS[i]) return i;
  return 1;
}

void ReplayControlStepSpeed(Int step)
{
  if (!TheGameLogic || !TheGameLogic->isInReplayGame()) return;
  const Int next = max(0, min((Int)ARRAY_SIZE(REPLAY_SPEEDS) - 1, replaySpeedIndex() + step));
  TheInGameUI->runSpectatorAction("replay:speed:" + std::to_string(REPLAY_SPEEDS[next]));
}

static GameWindow *replayControl(GameWindow *parent, const char *suffix)
{
  AsciiString name("ReplayControl.wnd:");
  name.concat(suffix);
  return TheWindowManager->winGetWindowFromId(parent, NAMEKEY(name));
}

void ReplayControlInit(GameWindow *window)
{
  if (!window) return;
  theReplayArchiveDraw = window->winGetDrawFunc();
  // EA's unfinished replay file marks every gadget SEE_THRU. Keep its art, border, drag flag and
  // geography, but make the original buttons and speed readout visible and usable.
  window->winClearStatus(WIN_STATUS_SEE_THRU);
  for (GameWindow *child = window->winGetChild(); child; child = child->winGetNext())
    child->winClearStatus(WIN_STATUS_SEE_THRU);
  window->winSetDrawFunc(ReplayControlDraw);
}

void ReplayControlDraw(GameWindow *window, WinInstanceData *instData)
{
  if (TheGameLogic && TheGameLogic->isInReplayGame())
  {
    const Bool paused = TheGameLogic->isGamePaused();
    if (GameWindow *pause = replayControl(window, "ButtonPause"))
      GadgetButtonSetText(pause, TheGameText->fetch(paused ? "GUI:ReplayResume" : "GUI:Pause"));
    if (GameWindow *next = replayControl(window, "ButtonNextFrame"))
      next->winEnable(paused);
    const Int speed = replaySpeedIndex();
    if (GameWindow *slower = replayControl(window, "ButtonSlower")) slower->winEnable(speed > 0);
    if (GameWindow *faster = replayControl(window, "ButtonFaster")) faster->winEnable(speed + 1 < (Int)ARRAY_SIZE(REPLAY_SPEEDS));
    if (GameWindow *text = replayControl(window, "TextReplaySpeed"))
    {
      const Int percent = TheGameEngine->getFramesPerSecondLimit() * 100 / replayNormalFramesPerSecond();
      UnicodeString label;
      if (percent % 100 == 0) label.format(u"%dx", percent / 100);
      else label.format(u"%d.%dx", percent / 100, (percent % 100) / 10);
      GadgetTextEntrySetText(text, label);
    }
  }
  if (theReplayArchiveDraw && theReplayArchiveDraw != ReplayControlDraw)
    theReplayArchiveDraw(window, instData);
}

WindowMsgHandledType ReplayControlInput(GameWindow *, UnsignedInt msg, WindowMsgData, WindowMsgData)
{
  // The manager starts a drag only when the window under the pointer accepts the press.
  return msg == GWM_LEFT_DOWN ? MSG_HANDLED : MSG_IGNORED;
}

WindowMsgHandledType ReplayControlSystem(GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData)
{
  if (msg == GWM_DESTROY)
  {
    theReplayArchiveDraw = NULL;
    return MSG_HANDLED;
  }
  if (msg != GBM_SELECTED || !TheGameLogic || !TheGameLogic->isInReplayGame()) return MSG_IGNORED;
  GameWindow *control = (GameWindow *)mData1;
  if (!control || !control->winGetEnabled()) return MSG_IGNORED;
  if (control == replayControl(window, "ButtonSlower")) ReplayControlStepSpeed(-1);
  else if (control == replayControl(window, "ButtonFaster")) ReplayControlStepSpeed(1);
  else if (control == replayControl(window, "ButtonPause")) TheInGameUI->runSpectatorAction("replay:pause");
  else if (control == replayControl(window, "ButtonNextFrame")) TheInGameUI->runSpectatorAction("replay:step");
  else return MSG_IGNORED;
  return MSG_HANDLED;
}
