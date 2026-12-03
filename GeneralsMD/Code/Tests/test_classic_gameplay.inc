#include "Common/LatchRestore.h"
#include "Common/WellKnownKeys.h"

// Independent reference facts: installed ZH INIZH.big Rank.ini has thresholds
// 0/800/1500/2500/5000 and science-point grants 1/1/1/1/3. This fixture exercises
// Player::addSkillPoints and cap behavior, rather than the rule-mask encoder.
struct ClassicGameplayWorld
{
  decltype(TheWritableGlobalData) data = TheWritableGlobalData;
  decltype(TheGameLogic) logic = TheGameLogic;
  decltype(TheTerrainLogic) terrain = TheTerrainLogic;
  decltype(TheGhostObjectManager) ghosts = TheGhostObjectManager;
  decltype(ThePartitionManager) partition = ThePartitionManager;
  decltype(TheScriptActions) actions = TheScriptActions;
  decltype(TheScriptConditions) conditions = TheScriptConditions;
  decltype(TheScriptEngine) scripts = TheScriptEngine;
  ClassicGameplayWorld()
  {
    TheWritableGlobalData = NEW GlobalData;
    TheTerrainLogic = NULL; TheGhostObjectManager = NULL; ThePartitionManager = NULL;
    TheScriptActions = NULL; TheScriptConditions = NULL; TheScriptEngine = NULL;
    TheGameLogic = NEW GameLogic;
  }
  ~ClassicGameplayWorld()
  {
    delete TheGameLogic;
    delete TheWritableGlobalData;
    TheWritableGlobalData = data; TheGameLogic = logic; TheTerrainLogic = terrain;
    TheGhostObjectManager = ghosts; ThePartitionManager = partition;
    TheScriptActions = actions; TheScriptConditions = conditions; TheScriptEngine = scripts;
  }
  void rules(UnsignedInt mask)
  {
    GameInfo game;
    game.setEnhancedRulesMask(mask);
    TheGameLogic->initializeMatchRules(&game, GAME_SKIRMISH);
  }
};

TEST(scripted_ai_skips_empty_teams_during_automatic_production)
{
  CHECK(bootOnce());
  ClassicGameplayWorld world;
  AI ai;
  ScriptEngine scripts;
  RankInfoStore ranks;
  LatchRestore<AI *> aiBinding(TheAI, &ai);
  LatchRestore<decltype(TheScriptEngine)> scriptBinding(TheScriptEngine, &scripts);
  LatchRestore<RankInfoStore *> rankBinding(TheRankInfoStore, &ranks);

  struct TeamProductionAI : AIPlayer
  {
    using AIPlayer::AIPlayer;
    using AIPlayer::isPossibleToBuildTeam;
  };

  Player player(1);
  *player.getMoney() = Money(500000);
  Dict teamProperties;
  // The Toxin General's unused worker team defines only unit counts.
  teamProperties.setInt(TheKey_teamUnitMinCount1, 5);
  teamProperties.setInt(TheKey_teamUnitMaxCount1, 5);
  TeamPrototype *team = newInstance(TeamPrototype)(NULL, AsciiString("EmptyTeam"), &player, FALSE, &teamProperties, 1);
  MemoryPoolObjectHolder teamHolder(team);
  TeamProductionAI controller(&player);
  Bool needsMoney = TRUE;
  CHECK(!controller.isPossibleToBuildTeam(team, TRUE, needsMoney));
  CHECK(!needsMoney);
  // An explicit script order can still create an empty team to run its actions.
  CHECK(controller.isPossibleToBuildTeam(team, FALSE, needsMoney));
}

TEST(classic_general_promotions_use_the_five_stock_thresholds_and_seven_science_points)
{
  CHECK(bootOnce());
  ClassicGameplayWorld world;
  auto savedRanks = TheRankInfoStore;
  auto savedBar = TheControlBar;
  TheControlBar = NULL;
  TheRankInfoStore = NEW RankInfoStore;
  TheRankInfoStore->init();
  static const Int xp[] = {0, 800, 1500, 2500, 5000};
  std::string ranks;
  for (Int rank = 1; rank <= 5; ++rank)
  {
    char block[180];
    snprintf(block, sizeof(block), "Rank %d\n SkillPointsNeeded = %d\n SciencePurchasePointsGranted = %d\nEnd\n",
      rank, xp[rank - 1], rank == 5 ? 3 : 1);
    ranks += block;
  }
  writeFile(TEST_INI, ranks.c_str());
  CHECK(loadIni(TEST_INI));
  {
    Player player(0);
    CHECK_EQ(player.getRankLevel(), 1);
    CHECK_EQ(player.getSciencePurchasePoints(), 1);
    for (Int rank = 2; rank <= 5; ++rank)
    {
      player.addSkillPoints(xp[rank - 1] - 1 - player.getSkillPoints());
      CHECK_EQ(player.getRankLevel(), rank - 1);
      CHECK(player.addSkillPoints(1));
      CHECK_EQ(player.getRankLevel(), rank);
    }
    CHECK_EQ(player.getSciencePurchasePoints(), 7);
    CHECK(!player.addSkillPoints(12000));
    CHECK_EQ(player.getSkillPoints(), 5000);
    CHECK_EQ(player.getRankLevel(), 5);
    CHECK(!player.isCapableOfPurchasingScience(SCIENCE_INVALID));
  }
  delete TheRankInfoStore;
  TheRankInfoStore = savedRanks;
  TheControlBar = savedBar;
  remove(TEST_INI);
}

TEST(classic_projectiles_do_not_lead_crossing_infantry_until_the_flight_rule_is_enabled)
{
  CHECK(bootOnce());
  ClassicGameplayWorld world;
  Coord3D toVictim, velocity;
  toVictim.set(100.0f, 0.0f, -20.0f);
  velocity.set(0.0f, 3.0f, 1.5f);
  // The Stinger's nontracking shot at scattered infantry is a point on the ground.
  // Original flight keeps that point. The optional intercept shifts it ~32.07 units.
  world.rules(0);
  Coord3D lead = Locomotor_projectileGroundLead(toVictim, velocity, 10.0f);
  CHECK_EQ(lead.x, 0.0f); CHECK_EQ(lead.y, 0.0f); CHECK_EQ(lead.z, 0.0f);
  world.rules(MATCH_RULE_ENHANCED_AIRCRAFT_FLIGHT | MATCH_RULE_ENHANCED_STRATEGIC_AI);
  lead = Locomotor_projectileGroundLead(toVictim, velocity, 10.0f);
  CHECK_EQ(lead.y, 0.0f); // independent options cannot change missile aim
  world.rules(MATCH_RULE_ENHANCED_PROJECTILE_FLIGHT);
  lead = Locomotor_projectileGroundLead(toVictim, velocity, 10.0f);
  CHECK_NEAR(lead.x, 0.0f, 0.001f);
  CHECK_NEAR(lead.y, 32.07135f, 0.01f);
  CHECK_EQ(lead.z, 0.0f); // the slope's vertical motion is not led
  velocity.zero();
  lead = Locomotor_projectileGroundLead(toVictim, velocity, 10.0f);
  CHECK_EQ(lead.y, 0.0f);
}

TEST(classic_retained_overlays_do_not_reintroduce_combat_economy_or_progression_fields)
{
  // Guard the effective default overlays, rather than trusting their filenames.
  const char *files[] = {"ClassicDataFixes.ini", "ClassicVisuals.ini"};
  const char *gameplay[] = {"PrimaryDamage", "SecondaryDamage", "PrimaryDamageRadius", "SecondaryDamageRadius",
    "AttackRange", "MinimumAttackRange", "ClipSize", "DelayBetweenShots", "ClipReloadTime",
    "MaxHealth", "Armor", "ArmorSet", "Weapon", "WeaponSet", "Locomotor", "Speed", "BuildCost", "BuildTime",
    "VisionRange", "ShroudClearingRange", "ExperienceValue", "ExperienceRequired", "SkillPointValue",
    "SkillPointsNeeded", "SciencePurchasePointsGranted", "TalentSciences", "BallisticFlightTime", "RegenDelay"};
  for (const char *file : files)
  {
    std::ifstream input(std::string(ZH_CODE_DIR) + "/Data/INI/" + file);
    CHECK(input.good());
    std::string line;
    while (std::getline(input, line))
    {
      line.erase(line.find(';') == std::string::npos ? line.size() : line.find(';'));
      const size_t eq = line.find('=');
      if (eq == std::string::npos) continue;
      std::string key = line.substr(0, eq);
      const size_t begin = key.find_first_not_of(" \t\r");
      if (begin == std::string::npos) continue;
      key = key.substr(begin, key.find_last_not_of(" \t\r") - begin + 1);
      for (const char *field : gameplay) CHECK(key != field);
      if (key == "Behavior" || key == "Body")
      {
        std::istringstream value(line.substr(eq + 1));
        std::string module;
        value >> module;
        CHECK_STR(module.c_str(), "SubObjectsUpgrade"); // drawing only; no new death/damage module
      }
    }
  }
}

TEST(classic_committed_foundations_use_stock_sight_targetability_and_defeat_rules)
{
  CHECK(bootOnce());
  ClassicGameplayWorld world;
  // Improved-original Object.cpp:5301 uses bounding-circle radius throughout construction.
  // A 300-range building with a 35-unit footprint must never scout 300 units at 1%.
  const Real progress[] = {0.0f, 0.1f, 50.0f, 99.9f, 100.0f};
  world.rules(0);
  for (Real percent : progress)
  {
    CHECK_NEAR(Object_shroudClearingRange(300.0f, TRUE, percent, 35.0f), 35.0f, 0.0001f);
    CHECK(!Object_isAwaitingBuilder(TRUE, percent));
    CHECK(Object_isAttackableStructure(TRUE, percent));
    CHECK(Object_keepsOwnerAlive(TRUE, percent));
    CHECK(!Object_deathIsSilent(TRUE, percent));
    CHECK(!Object_isPlanHiddenFrom(TRUE, percent, ENEMIES));
  }
  CHECK_NEAR(Object_shroudClearingRange(300.0f, FALSE, CONSTRUCTION_COMPLETE, 35.0f), 300.0f, 0.0001f);
  CHECK(!Object_constructionFootprintGoesDown(TRUE, 0.0f, 0.1f)); // placed already
  CHECK(!BuildAssistant_shroudBlocksBuilding(CELLSHROUD_CLEAR));
  CHECK(BuildAssistant_shroudBlocksBuilding(CELLSHROUD_FOGGED));
  CHECK(BuildAssistant_shroudBlocksBuilding(CELLSHROUD_SHROUDED));
  // No existing independently selected enhancement includes blueprint gameplay.
  world.rules(MATCH_RULE_SUPPORTED_MASK);
  CHECK_NEAR(Object_shroudClearingRange(300.0f, TRUE, 1.0f, 35.0f), 35.0f, 0.0001f);
  CHECK(!Object_isAwaitingBuilder(TRUE, 0.0f));

  // Preserve the recorded historical construction behavior on its existing provenance.
  GameInfo legacy;
  legacy.setEnhancedRulesMask(MATCH_RULE_LEGACY_MASK);
  legacy.setMatchRulesVersion(0);
  TheGameLogic->initializeMatchRules(&legacy, GAME_SKIRMISH);
  CHECK(Object_isAwaitingBuilder(TRUE, 0.0f));
  CHECK_NEAR(Object_shroudClearingRange(300.0f, TRUE, 0.0f, 35.0f), 0.0f, 0.0001f);
  CHECK_NEAR(Object_shroudClearingRange(300.0f, TRUE, 1.0f, 35.0f), 300.0f, 0.0001f);
  CHECK(Object_constructionFootprintGoesDown(TRUE, 0.0f, 0.1f));
  CHECK(!Object_isAttackableStructure(TRUE, 0.0f));
  CHECK(!Object_keepsOwnerAlive(TRUE, 0.0f));
  CHECK(Object_isPlanHiddenFrom(TRUE, 0.0f, ENEMIES));
  CHECK(!BuildAssistant_shroudBlocksBuilding(CELLSHROUD_FOGGED));
}
