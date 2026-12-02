#pragma once

#include "Common/AsciiString.h"
#include <cstdio>

enum { CLASSIC_MAX_PLAYERS = 8 };

// The old protocol/snapshot identifiers stay reserved. They are not playable content in this build.
inline const char *ClassicUnsupportedContentMessage()
{
	return "This map, replay, save or scenario requires removed Reforged content, such as Turkiye, extra "
		"ranks/talents, more than eight seats, Direct Strike, Apocalypse or Art of Defense. Choose an original Zero Hour army/map, or open this file with "
		"the older Reforged build that created it. The original file has not been changed.";
}

inline const char *ClassicUnsupportedPaletteMessage()
{
	return "This save or replay uses a removed Reforged player color outside the original eight-color palette. "
		"Open it with the older Reforged build that created it. For a new match, choose an original color. "
		"The original file has not been changed.";
}

inline const char *ClassicUnsupportedMatchRulesMessage()
{
	return "This match uses advanced AI ratings or personalities while Enhanced Strategic AI is off. "
		"Enable Enhanced Strategic AI in the host rules, or select Easy, Medium or Hard with the Normal personality. "
		"Driverless takeover seats do not require enhanced AI.";
}

inline Bool ClassicRemovedTemplateName(const AsciiString &name)
{
	// Exact former provider IDs, compared against INI.big, INIZH.big and PatchINI.big.
	// Prefixes alone never reserve independently authored map-owned templates.
	static const char *const removed[] = {
		"AmericaJetCargoPlaneDropZone",
		"AnthraxBombGammaTalent",
		"AnthraxBombTalent",
		"ApocalypseAcidGob",
		"ApocalypseBileGob",
		"ApocalypseBoneDartBeam",
		"ApocalypseBoneShell",
		"ApocalypseBoneSpear",
		"ApocalypsePoisonField",
		"ApocalypseShockerPulse",
		"ApocalypseZombie",
		"ApocalypseZombieAbomination",
		"ApocalypseZombieBileLobber",
		"ApocalypseZombieBloater",
		"ApocalypseZombieBloatSack",
		"ApocalypseZombieBoneMortar",
		"ApocalypseZombieBreach",
		"ApocalypseZombieBroodBat",
		"ApocalypseZombieBroodCarrier",
		"ApocalypseZombieBroodling",
		"ApocalypseZombieBroodmother",
		"ApocalypseZombieBrute",
		"ApocalypseZombieBurner",
		"ApocalypseZombieBurrower",
		"ApocalypseZombieCarrionBat",
		"ApocalypseZombieColossus",
		"ApocalypseZombieCrawler",
		"ApocalypseZombieGasbag",
		"ApocalypseZombieGasDiver",
		"ApocalypseZombieHound",
		"ApocalypseZombieHowler",
		"ApocalypseZombieJuggernaut",
		"ApocalypseZombieLeech",
		"ApocalypseZombiePlagueKing",
		"ApocalypseZombieRotmother",
		"ApocalypseZombieRunner",
		"ApocalypseZombieScreecher",
		"ApocalypseZombieShieldBearer",
		"ApocalypseZombieShocker",
		"ApocalypseZombieSiegeRam",
		"ApocalypseZombieSpineLancer",
		"ApocalypseZombieSpitter",
		"ApocalypseZombieSporeDrifter",
		"ApocalypseZombieStalker",
		"ApocalypseZombieWyrm",
		"Chem_PoisonFieldGammaLargeToxinTalent",
		"Chem_ScudStormMissileTalent",
		"ChinaClusterMineTalent",
		"ClusterMinesBombTalent",
		"DaisyCutterBombTalent",
		"DaisyCutterGasTalent",
		"Demo_ScudStormMissileTalent",
		"EMPPulseBombTalent",
		"EMPPulseEffectSpheroidTalent",
		"FactionTurkiye",
		"GPSScrambler_InvisibleMarkerTalent",
		"LaneWar_ChinaInfantryBlackLotus",
		"LaneWar_Infa_ChinaInfantryBlackLotus",
		"LaneWar_Nuke_ChinaInfantryBlackLotus",
		"LaneWar_Tank_ChinaInfantryBlackLotus",
		"LaneWarFortress",
		"LaneWarWatchTower",
		"MOABTalent",
		"PoisonFieldAnthraxBombTalent",
		"PoisonFieldAnthraxGammaBombTalent",
		"PoisonFieldLargeTalent",
		"PoisonFieldUpgradedLargeTalent",
		"PoisonFieldUpgradedLargeToxinTalent",
		"Reforged_BigJetCrashImpact",
		"Reforged_JetCrashFire",
		"Reforged_JetCrashImpact",
		"ReforgedShellGroundCheck",
		"ReforgedTankWreckFire",
		"ReforgedTankWreckSmoke",
		"ScudStormMissileTalent",
		"SupW_SDILasers",
		"Turkiye",
		"TurkiyeAirfield",
		"TurkiyeAkinciHulk",
		"TurkiyeAlpaguDrone",
		"TurkiyeAltayGunHulk",
		"TurkiyeAltayHulk",
		"TurkiyeAltayTurretHulk",
		"TurkiyeBarracks",
		"TurkiyeBayraktarHulk",
		"TurkiyeBeretDesignator",
		"TurkiyeBeretKarguDrone",
		"TurkiyeBeretKemankes",
		"TurkiyeBeretTB2Flyby",
		"TurkiyeCommandCenter",
		"TurkiyeCrateParachute",
		"TurkiyeElectronicWarfareMarker",
		"TurkiyeFirtinaHulk",
		"TurkiyeFirtinaShellProjectile",
		"TurkiyeGokbeyHull",
		"TurkiyeHarekatMerkezi",
		"TurkiyeInfantryAlpagu",
		"TurkiyeInfantryEngineer",
		"TurkiyeInfantryMaroonBeret",
		"TurkiyeInfantryMehmetcik",
		"TurkiyeInfantryPilot",
		"TurkiyeInfantrySpotter",
		"TurkiyeInfantrySungur",
		"TurkiyeJetAkinci",
		"TurkiyeJetCargoPlane",
		"TurkiyeJetKizilelma",
		"TurkiyeKapalicarsi",
		"TurkiyeKarguBase",
		"TurkiyeKarguDrone",
		"TurkiyeKarguDroneDive",
		"TurkiyeKirpiDeadHull",
		"TurkiyeKizilelmaHulk",
		"TurkiyeKoralHulk",
		"TurkiyeKorkutHulk",
		"TurkiyeLandMine",
		"TurkiyeParachute",
		"TurkiyePatriotBattery",
		"TurkiyePowerPlant",
		"TurkiyeRadarTower",
		"TurkiyeSakaryaHulk",
		"TurkiyeSakaryaLauncherHulk",
		"TurkiyeSatelliteGuidanceMarker",
		"TurkiyeSiper",
		"TurkiyeSupplyCenter",
		"TurkiyeSupplyTruckHulk",
		"TurkiyeTankAltay",
		"TurkiyeTankKoral",
		"TurkiyeTayfunMissile",
		"TurkiyeTayfunMissileTalent",
		"TurkiyeUavReconMarker",
		"TurkiyeVehicleBayraktar",
		"TurkiyeVehicleCobra",
		"TurkiyeVehicleFirtina",
		"TurkiyeVehicleGokbey",
		"TurkiyeVehicleHumveeDeadHull",
		"TurkiyeVehicleKirpi",
		"TurkiyeVehicleKorkut",
		"TurkiyeVehicleKorkutTurret",
		"TurkiyeVehicleSakarya",
		"TurkiyeVehicleSupplyTruck",
		"TurkiyeWarFactory",
	};
	for (Int i = 0; i < (Int)(sizeof(removed) / sizeof(removed[0])); ++i)
		if (name.compareNoCase(removed[i]) == 0)
			return TRUE;
	return FALSE;
}

inline Bool ClassicRemovedGeneratorStyle(const AsciiString &style)
{
	return style.compareNoCase("lane") == 0 || style.compareNoCase("directstrike") == 0
		|| style.compareNoCase("apocalypse") == 0 || style.compareNoCase("aod") == 0;
}

inline Bool ClassicRemovedMapName(const AsciiString &path)
{
	const char *leaf = path.str();
	for (const char *at = leaf; *at; ++at)
		if (*at == '/' || *at == '\\')
			leaf = at + 1;
	if (!AsciiString(leaf).startsWithNoCase("rmg_v"))
		return FALSE;
	Int version, seed, players, cells, used = -1;
	if (std::sscanf(leaf + 5, "%d_%d_%dp_%dc_%n", &version, &seed, &players, &cells, &used) != 4 || used < 0)
		return FALSE;
	AsciiString style(leaf + 5 + used);
	style.toLower();
	return style == "lane" || style == "lane.map" || style == "directstrike" || style == "directstrike.map"
		|| style == "apocalypse" || style == "apocalypse.map" || style == "aod" || style == "aod.map";
}
