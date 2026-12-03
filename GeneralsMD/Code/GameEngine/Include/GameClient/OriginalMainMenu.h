/* Original menu adaptation uses only the owner's installed layout; no artwork is embedded. */
#pragma once
#include <string>
#include <algorithm>
#include <cctype>

// Capability is independent of the saved preference and the currently displayed layout.
bool OriginalMainMenuAvailable();
// Explicit user WND overlays retain their authored skin, including callback-set artwork.
bool OriginalMenuLayoutOverride(const std::string &layout);

namespace OriginalMainMenu
{
	inline std::string lowerPath(std::string path)
	{
		std::transform(path.begin(), path.end(), path.begin(), [](unsigned char c) { return c == '\\' ? '/' : (char)std::tolower(c); });
		return path;
	}

	// Only shell chrome belongs to the skin. Faction crests, player colours, score icons and
	// the ordinary battlefield/command-bar atlas remain under their normal resource names.
	inline bool skinImage(std::string name)
	{
		name = lowerPath(name);
		const std::string original("originalgeneralsmenu_");
		if (name.compare(0, original.size(), original) == 0) name.erase(0, original.size());
		const char *prefixes[] = { "buttons-", "radiobutton", "active-", "disabled-", "textentry",
			"listbox", "scrollbar", "vslider", "hslider", "returnbutton", "mainmenu" };
		for (const char *prefix : prefixes)
			if (name.compare(0, std::string(prefix).size(), prefix) == 0) return true;
		return name == "blacksquare" || name == "generalslogo" || name == "america_scorescreen" || name == "china_scorescreen" ||
			name == "gla_scorescreen" || name == "mutiplayer_scorescreen" ||
			name == "arrow" || name == "linebox" || name == "hilightedbox" || name == "dehilightedbox";
	}

	inline std::string skinImageSource(std::string name, const std::string &window = std::string())
	{
		const std::string prefix("originalgeneralsmenu_");
		if (lowerPath(name).compare(0, prefix.size(), prefix) == 0) name.erase(0, prefix.size());
		// Tactical Analysis is expansion-only. Generals' score chat panel at the same
		// retail position uses BlackSquare with the ordinary brown listbox border.
		if (lowerPath(name) == "warschoolwindow" && lowerPath(window) == "scorescreen.wnd:listboxwarschooladvice")
			return "BlackSquare";
		return name;
	}

	inline bool matchMenuLayout(const std::string &path)
	{
		const std::string normalized = lowerPath(path);
		const size_t slash = normalized.rfind('/');
		const std::string name = normalized.substr(slash == std::string::npos ? 0 : slash + 1);
		return name == "quitmenu.wnd" || name == "quitnosave.wnd" || name == "saveload.wnd" ||
			name == "popupsaveload.wnd" || name == "messagebox.wnd" || name == "quitmessagebox.wnd" ||
			name == "optionsmenu.wnd" || name == "optionsmenuclassic.wnd" || name == "hdassetsmenu.wnd";
	}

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
