/* Original menu adaptation uses only the owner's installed layout; no artwork is embedded. */
#pragma once
#include <string>

namespace OriginalMainMenu
{
	inline void replaceAll(std::string &text, const std::string &from, const std::string &to)
	{
		for (size_t at = 0; (at = text.find(from, at)) != std::string::npos; at += to.size())
			text.replace(at, from.size(), to);
	}

	inline std::string assemble(std::string retail)
	{
		if (retail.find("MainMenu.wnd:MainMenuParent") == std::string::npos ||
			retail.find("MainMenu.wnd:ButtonTRAINING") == std::string::npos)
			return std::string();
		// Keep the original geometry and native button states. The expansion's Challenge
		// occupies Training's slot, so all existing Zero Hour modes remain reachable.
		replaceAll(retail, "MainMenu.wnd:ButtonTRAINING", "MainMenu.wnd:ButtonChallenge");
		replaceAll(retail, "GUI:TRAINING", "GUI:Generals_Challenge");
		return retail;
	}
}
