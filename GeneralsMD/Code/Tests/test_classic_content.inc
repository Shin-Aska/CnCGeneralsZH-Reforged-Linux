#include "Common/ClassicContent.h"

TEST(classic_content_refuses_only_the_removed_generated_styles)
{
	CHECK(ClassicRemovedMapName("Maps/RMG_v17_3_6p_256c_lane/RMG_v17_3_6p_256c_lane.map"));
	CHECK(ClassicRemovedMapName("RMG_v17_3_4p_256c_apocalypse"));
	CHECK(ClassicRemovedMapName("rmg_v17_3_2p_256c_aod.map"));
	CHECK(!ClassicRemovedMapName("Maps/Apocalypse Valley/Apocalypse Valley.map"));
	CHECK(!ClassicRemovedMapName("RMG_v17_3_2p_256c_twilight.map"));
	CHECK(!ClassicRemovedMapName("RMG_v17_3_2p_256c_t12345678_Apocalypse.map"));
	CHECK(!ClassicRemovedMapName("RMG_v17_3_2p_256c.map"));
}

TEST(classic_content_keeps_original_and_authored_template_names)
{
	CHECK(ClassicRemovedTemplateName("FactionTurkiye"));
	CHECK(ClassicRemovedTemplateName("TurkiyeCommandCenter"));
	CHECK(ClassicRemovedTemplateName("LaneWarFortress"));
	CHECK(ClassicRemovedTemplateName("ApocalypseBoneShell"));
	CHECK(!ClassicRemovedTemplateName("FactionBossGeneral"));
	CHECK(!ClassicRemovedTemplateName("FactionObserver"));
	CHECK(!ClassicRemovedTemplateName("PlyrCivilian"));
	CHECK(!ClassicRemovedTemplateName("GC_Chem_GLAInfantryRebel"));
	CHECK(!ClassicRemovedTemplateName("CustomMapTower"));
	CHECK(!ClassicRemovedTemplateName("ApocalypseWeatherTower"));
	CHECK(!ClassicRemovedTemplateName("TurkiyeMapAuthorBeacon"));
	CHECK(!ClassicRemovedTemplateName("LaneWarSceneryArch"));
}

TEST(classic_content_refuses_removed_cli_style_aliases)
{
	CHECK(ClassicRemovedGeneratorStyle("directstrike"));
	CHECK(ClassicRemovedGeneratorStyle("DiReCtStRiKe"));
	CHECK(ClassicRemovedGeneratorStyle("lane"));
	CHECK(ClassicRemovedGeneratorStyle("apocalypse"));
	CHECK(ClassicRemovedGeneratorStyle("aod"));
	CHECK(!ClassicRemovedGeneratorStyle("twilight"));
	CHECK(!ClassicRemovedGeneratorStyle("ApocalypseWeather"));
}

#include "Common/PlayerTemplate.h"
#include "GameClient/ChallengeGenerals.h"

TEST(classic_roster_keeps_twelve_armies_and_the_scripted_boss_start_lock)
{
	CHECK(bootOnce());
	PlayerTemplateStore *savedStore = ThePlayerTemplateStore;
	ChallengeGenerals *savedGenerals = TheChallengeGenerals;
	ChallengeGenerals generals;
	TheChallengeGenerals = &generals;
	ThePlayerTemplateStore = NEW PlayerTemplateStore;
	ThePlayerTemplateStore->init();
	const char *armies[] = {
		"America", "AmericaSuperWeaponGeneral", "AmericaLaserGeneral", "AmericaAirForceGeneral",
		"China", "ChinaTankGeneral", "ChinaInfantryGeneral", "ChinaNukeGeneral",
		"GLA", "GLAToxinGeneral", "GLADemolitionGeneral", "GLAStealthGeneral"
	};
	std::string data = "PlayerTemplate FactionCivilian\n  Side = Civilian\nEnd\n"
		"PlayerTemplate FactionObserver\n  Side = Observer\nEnd\n";
	for (Int i = 0; i < 12; ++i)
	{
		data += "PlayerTemplate Faction" + std::string(armies[i]) + "\n  Side = " + armies[i]
			+ "\n  StartingBuilding = OriginalCommandCenter\nEnd\n";
	}
	data += "PlayerTemplate FactionBossGeneral\n  Side = BossGeneral\n  StartingBuilding = OriginalBossCenter\nEnd\n"
		"ChallengeGenerals\n  GeneralPersona9\n    PlayerTemplate = FactionBossGeneral\n    StartsEnabled = No\n  End\nEnd\n";
	writeFile(TEST_INI, data.c_str());
	CHECK(loadIni(TEST_INI));
	std::vector<Int> candidates;
	GetRandomPoolCandidates(candidates);
	CHECK_EQ(candidates.size(), (size_t)12);
	for (Int i = 0; i < 12; ++i) CHECK(IsValidPlayerTemplatePick(i + 2));
	CHECK(!IsValidPlayerTemplatePick(0));
	CHECK(!IsValidPlayerTemplatePick(1)); // observer template data remains, lobby uses its reserved negative pick
	CHECK(IsValidPlayerTemplatePick(PLAYERTEMPLATE_OBSERVER));
	CHECK(!IsValidPlayerTemplatePick(14));
	CHECK(ThePlayerTemplateStore->getNthPlayerTemplate(14) != NULL); // still available to authored Challenge
	CHECK(IsValidPlayerTemplatePick(EncodeRandomPool(0xfffu)));
	CHECK(!IsValidPlayerTemplatePick(EncodeRandomPool(0x1fffu)));
	remove(TEST_INI);
	delete ThePlayerTemplateStore;
	ThePlayerTemplateStore = savedStore;
	TheChallengeGenerals = savedGenerals;
}
