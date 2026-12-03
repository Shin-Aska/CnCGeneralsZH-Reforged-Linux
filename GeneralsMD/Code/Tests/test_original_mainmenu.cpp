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
	// Installed CRLF is preserved byte for byte except the two expansion compatibility tokens.
	std::string crlf = root;
	OriginalMainMenu::replaceAll(crlf, "\n", "\r\n");
	OriginalMainMenu::replaceAll(expected, "\n", "\r\n");
	assert(OriginalMainMenu::assemble(crlf) == expected);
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
