#pragma once

#include "Lib/BaseType.h"

// Client presentation only. A live shell map keeps its authored music scripts; a static
// menu starts its theme once, after the preceding game has finished clearing its audio.
namespace MenuMusic
{
	void show(Bool originalTheme, Bool liveShellMap);
	// stopTheme=FALSE lets a screen's existing music fade/replace the theme itself.
	void hide(Bool stopTheme = TRUE);
	// AudioManager::reset discarded pending/playing streams; the next static menu may start again.
	void audioReset();
}
