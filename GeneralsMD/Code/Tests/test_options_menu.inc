#include "GameClient/OriginalMainMenu.h"
#include "GameClient/Image.h"

// Native options preferences. The generator selfcheck owns tab, widget, and geometry checks;
// these cases exercise persistent choices independently of their presentation.

TEST( player_visible_version_is_independent_of_engine_compatibility )
{
	Version version;
	version.setVersion(4, 5, 2, 0, "cmake", "Linux", "", "");
	CHECK_STR(version.getPlayerVisibleVersion().str(), "Generals Modernized v1.0.0");
	CHECK_STR(version.getReleaseVersion().str(), "v4.5.2");
	CHECK_EQ(version.getVersionNumber(), (4U << 16) | 5U);
	version.setVersion(2, 10, 3, 7, "cmake", "Linux", "", "");
	CHECK_STR(version.getPlayerVisibleVersion().str(), "Generals Modernized v1.0.0");
	CHECK_STR(version.getReleaseVersion().str(), "v2.10.3");
	CHECK_EQ(version.getVersionNumber(), (2U << 16) | 10U);
}

TEST(original_main_menu_preference_defaults_and_round_trips_independently)
{
	GlobalData *saved = TheWritableGlobalData;
	GlobalData *scratch = NEW GlobalData;
	TheWritableGlobalData = scratch;
	const OptionDef *menu = findOptionDef("UseOriginalMainMenu");
	CHECK(menu != NULL);
	if (menu) {
		// An existing profile lacks only the new key: its chosen rendering and HD stay intact.
		UserPreferences preferences;
		preferences["ClassicGraphics"] = "no";
		preferences["WaterStyle"] = "1";
		preferences["HDPackUnits"] = "yes";
		loadOptionsFromPreferences(preferences);
		CHECK(scratch->m_useOriginalMainMenu);
		CHECK_EQ(menu->kind, OPTION_BOOL);
		CHECK_EQ(menu->apply, APPLY_SHELL_REBUILD);
		CHECK_EQ(optionDefaultValue(*menu), 1);
		CHECK_STR(menu->widgetName, "OptionsMenu.wnd:CheckUseOriginalMainMenu");
		for (const char *choice : {"no", "yes", "no"}) {
			preferences["UseOriginalMainMenu"] = choice;
			loadOptionsFromPreferences(preferences);
			CHECK_EQ(menu->get(), strcmp(choice, "yes") == 0 ? 1 : 0);
			saveOptionsToPreferences(preferences);
			CHECK_STR(preferences["UseOriginalMainMenu"].str(), choice);
			CHECK(!scratch->m_classicGraphics);
			CHECK_EQ(scratch->m_waterStyle, 1);
			CHECK(scratch->m_hdPackUnits);
		}
		// Defaults selects Original again; the persisted explicit Zero Hour choice remains no
		// until Accept writes the widgets through the normal catalog path.
		menu->set(optionDefaultValue(*menu));
		CHECK(scratch->m_useOriginalMainMenu);
		CHECK_STR(preferences["UseOriginalMainMenu"].str(), "no");
	}
	delete scratch;
	TheWritableGlobalData = saved;
}

TEST(accepted_water_graphics_can_change_before_startup_resources_reload)
{
	GlobalData *saved = TheWritableGlobalData;
	GlobalData *scratch = NEW GlobalData;
	TheWritableGlobalData = scratch;
	UserPreferences preferences;
	preferences["ClassicGraphics"] = "yes";
	preferences["WaterStyle"] = "1";
	loadOptionsFromPreferences(preferences);
	CHECK(ModernWater::UsesOriginalGraphics());

	ModernWater::ApplyOriginalGraphics(false);
	findOptionDef("UseOriginalMainMenu")->set(0);
	CHECK(!ModernWater::UsesOriginalGraphics());
	CHECK(scratch->m_classicGraphics);
	CHECK_EQ(scratch->m_waterStyle, 1);
	ModernWater::ApplyOriginalGraphics(true);
	CHECK(ModernWater::UsesOriginalGraphics());
	CHECK_EQ(scratch->m_waterStyle, 1);

	preferences["ClassicGraphics"] = "no";
	loadOptionsFromPreferences(preferences);
	CHECK(!ModernWater::UsesOriginalGraphics());
	TheWritableGlobalData = saved;
	delete scratch;
}

TEST( native_options_keep_filter_and_reflection_preferences_independent )
{
	GlobalData *saved = TheWritableGlobalData;
	GlobalData *scratch = NEW GlobalData;
	TheWritableGlobalData = scratch;

	// The original separate controls must keep the latent detail when the parent effect is off.
	UserPreferences preferences;
	preferences["TextureFilter"] = "1";
	preferences["Anisotropy"] = "6";
	preferences["WaterReflectionEnabled"] = "no";
	preferences["WaterReflection"] = "2";
	loadOptionsFromPreferences(preferences);
	saveOptionsToPreferences(preferences);
	CHECK_STR(preferences["TextureFilter"].str(), "1");
	CHECK_STR(preferences["Anisotropy"].str(), "6");
	CHECK_STR(preferences["WaterReflectionEnabled"].str(), "no");
	CHECK_STR(preferences["WaterReflection"].str(), "2");

	preferences["TextureFilter"] = "2";
	preferences["WaterReflectionEnabled"] = "yes";
	loadOptionsFromPreferences(preferences);
	CHECK_EQ(scratch->m_textureFilterMode, 2);
	CHECK_EQ(scratch->m_anisotropyLevel, 6);
	CHECK(scratch->m_waterReflectionEnabled);
	CHECK_EQ(scratch->m_waterReflection, 2);

	delete scratch;
	TheWritableGlobalData = saved;
}

TEST(hd_pack_preferences_start_stock_ignore_legacy_and_round_trip_all_selections)
{
	GlobalData *saved = TheWritableGlobalData;
	GlobalData *scratch = NEW GlobalData;
	TheWritableGlobalData = scratch;
	static const char *const keys[] = {"HDPackTextures", "HDPackUnits", "HDPackMaps", "HDPackSkins"};
	UserPreferences preferences;
	preferences["ClassicGraphics"] = "no";
	preferences["HDTextures"] = "yes";
	preferences["DetailedModels"] = "yes";
	loadOptionsFromPreferences(preferences);
	for (const char *key : keys) CHECK_EQ(findOptionDef(key)->get(), 0);
	CHECK(findOptionDef("HDTextures") == NULL);
	CHECK(findOptionDef("DetailedModels") == NULL);
	for (unsigned mask = 0; mask < 16; ++mask) {
		for (unsigned i = 0; i < 4; ++i) preferences[keys[i]] = (mask & (1U << i)) ? "YeS" : "no";
		loadOptionsFromPreferences(preferences);
		for (unsigned i = 0; i < 4; ++i) {
			CHECK_EQ(findOptionDef(keys[i])->get(), (mask & (1U << i)) ? 1 : 0);
			CHECK_EQ(findOptionDef(keys[i])->apply, APPLY_RESTART);
		}
		saveOptionsToPreferences(preferences);
		FILE *fp = ::tmpfile();
		CHECK(fp != NULL);
		if (fp) {
			for (const auto &entry : preferences) ::fprintf(fp, "%s = %s\n", entry.first.str(), entry.second.str());
			CHECK_EQ(getEarlyHDPackMaskIn(fp), mask);
			::fclose(fp);
		}
		CHECK_STR(preferences["HDTextures"].str(), "yes");
		CHECK_STR(preferences["DetailedModels"].str(), "yes");
	}
	for (const char *value : {"true", "on", "1", "", "yess"}) {
		for (const char *key : keys) preferences[key] = value;
		loadOptionsFromPreferences(preferences);
		for (const char *key : keys) CHECK_EQ(findOptionDef(key)->get(), 0);
	}
	delete scratch;
	TheWritableGlobalData = saved;
}

TEST(early_hd_pack_selection_requires_explicit_yes_and_ignores_legacy_keys)
{
	FILE *fp = ::tmpfile();
	CHECK(fp != NULL);
	if (!fp) return;
	::fputs("ClassicGraphics = no\nHDTextures = yes\nDetailedModels = yes\n", fp);
	CHECK_EQ(getEarlyHDPackMaskIn(fp), 0u);
	::fseek(fp, 0, SEEK_END);
	::fputs("hDpAcKtExTuReS = YeS\nHDPackUnits = true\nHDPackMaps = no\nHDPackSkins = yes\nHDPackSkins = no\n", fp);
	CHECK_EQ(getEarlyHDPackMaskIn(fp), (unsigned)HDPacks::Textures);
	::fclose(fp);
}

TEST(original_menu_missing_assets_do_not_rewrite_the_saved_preference)
{
	GlobalData *savedData = TheWritableGlobalData;
	ImageCollection *savedImages = TheMappedImageCollection;
	GlobalData *scratch = NEW GlobalData;
	TheWritableGlobalData = scratch;
	TheMappedImageCollection = NULL;
	for (const char *choice : {"yes", "no"})
	{
		UserPreferences preferences;
		preferences["UseOriginalMainMenu"] = choice;
		loadOptionsFromPreferences(preferences);
		CHECK(!OriginalMainMenuAvailable());
		CHECK_EQ(scratch->m_useOriginalMainMenu, strcmp(choice, "yes") == 0);
		saveOptionsToPreferences(preferences);
		CHECK_STR(preferences["UseOriginalMainMenu"].str(), choice);
	}
	TheMappedImageCollection = savedImages;
	TheWritableGlobalData = savedData;
	delete scratch;
}
