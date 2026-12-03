// Standalone tests for the original-menu bridge; optionally accepts an installed layout path.
#include "GameClient/OriginalMainMenu.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <fstream>
#include <iostream>
#include <sstream>

int main(int argc, char **argv)
{
	const std::string root = "WINDOW\nNAME = \"MainMenu.wnd:MainMenuParent\";\n"
		"CHILD\nWINDOW\nNAME = \"MainMenu.wnd:ButtonTRAINING\";\n"
		"SCREENRECT = UPPERLEFT: 540 116, BOTTOMRIGHT: 748 151;\n"
		"TEXT = \"GUI:TRAINING\";\nEND\nENDALLCHILDREN\nEND\n";
	std::string expected = root;
	OriginalMainMenu::replaceAll(expected, "ButtonTRAINING", "ButtonChallenge");
	OriginalMainMenu::replaceAll(expected, "GUI:TRAINING", "GUI:Generals_Challenge");
	assert(OriginalMainMenu::assemble(root) == expected);
	assert(OriginalMainMenu::assemble("WINDOW\nEND\n").empty());
	assert(OriginalMainMenu::assemble("MainMenu.wnd:MainMenuParent").empty());
	assert(OriginalMainMenu::assemble("MainMenu.wnd:ButtonTRAINING").empty());
	// Installed CRLF is preserved byte for byte except the two expansion compatibility tokens.
	std::string crlf = root;
	OriginalMainMenu::replaceAll(crlf, "\n", "\r\n");
	OriginalMainMenu::replaceAll(expected, "\n", "\r\n");
	assert(OriginalMainMenu::assemble(crlf) == expected);
	// Every native skin state may use the private original resources, including callbacks
	// that install a score background after the window script has already been loaded.
	for (const char *image : {"BlackSquare", "GeneralsLogo", "MainMenuRuler", "MainMenuBackdrop", "MutiPlayer_ScoreScreen",
		"America_ScoreScreen", "China_ScoreScreen", "GLA_ScoreScreen", "Buttons-Left", "Buttons-Middle", "Buttons-Right",
		"Buttons-Pushed-Left", "Buttons-Pushed-Middle", "Buttons-Pushed-Right", "Buttons-HiLite-Left",
		"Buttons-HiLite-Middle", "Buttons-HiLite-Right", "Buttons-Disabled-Left", "Buttons-Disabled-Middle",
		"Buttons-Disabled-Right", "ListBoxHiliteItemLeftEnd", "OriginalGeneralsMenu_GeneralsLogo"})
		assert(OriginalMainMenu::skinImage(image));
	for (const char *image : {"UnitCreated", "UnitLost", "SuppliesCollected", "BuildingDestroyed", "PlayerStart",
		"AmericaIcon", "ChinaIcon", "GLAIcon", "InGameUIChinaBase", "PortraitUSAFlag", "CustomScoreBackdrop", "WarSchoolWindow"})
		assert(!OriginalMainMenu::skinImage(image));
	// Only this score subpanel receives the original chat-panel equivalent. Expansion/mod
	// uses elsewhere keep their named art, and disabled/hilite BlackSquare stays idempotent.
	assert(OriginalMainMenu::skinImageSource("WarSchoolWindow", "ScoreScreen.wnd:ListboxWarschoolAdvice") == "BlackSquare");
	assert(OriginalMainMenu::skinImageSource("WarSchoolWindow", "OtherMenu.wnd:ListboxWarschoolAdvice") == "WarSchoolWindow");
	assert(OriginalMainMenu::skinImageSource("WarSchoolWindow") == "WarSchoolWindow");
	assert(OriginalMainMenu::skinImageSource("OriginalGeneralsMenu_BlackSquare", "ScoreScreen.wnd:ListboxWarschoolAdvice") == "BlackSquare");
	for (const char *layout : {"Window\\Menus\\QuitMenu.wnd", "Menus/QuitNoSave.wnd", "SaveLoad.wnd",
		"PopupSaveLoad.wnd", "MESSAGEBOX.WND", "QuitMessageBox.wnd", "OptionsMenuClassic.wnd", "HDAssetsMenu.wnd"})
		assert(OriginalMainMenu::matchMenuLayout(layout));
	for (const char *layout : {"ControlBar.wnd", "GeneralsExpPoints.wnd", "ReplayControl.wnd", "Diplomacy.wnd", "InGameChat.wnd"})
		assert(!OriginalMainMenu::matchMenuLayout(layout));
	if (argc == 2)
	{
		std::ifstream file(argv[1]);
		assert(file);
		std::ostringstream text;
		text << file.rdbuf();
		const std::string assembled = OriginalMainMenu::assemble(text.str());
		assert(!assembled.empty());
		std::cout << assembled;
	}
}
