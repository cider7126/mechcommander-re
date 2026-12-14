// Scenario::init's sections A to D (docs/scenario.md, "Loading a mission") through the port alone, plain and under
// the address sanitizer: the files and keys that are not there, a network game's sides and players, a terrain named
// to init, and applyDifficultyWeapon's edges.
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <limits>
#include <string>
#include <vector>

#include "Appear/apprtype.h"
#include "netsession.h"
#include "Camera/camera.h"
#include "Camera/camlist.h"
#include "Color/Color.h"
#include "Engine/celement.h"
#include "Engine/ceglist.h"
#include "Engine/crater.h"
#include "Lib/Heap.h"
#include "Lib/Inifile.h"
#include "Lib/aError.h"
#include "Object/artlry.h"
#include "Object/cmponent.h"
#include "Object/collsn.h"
#include "Object/comndr.h"
#include "Object/contact.h"
#include "Object/elemntl.h"
#include "Object/fire.h"
#include "Object/gameobj.h"
#include "Object/gvehicl.h"
#include "Object/mech.h"
#include "Object/mover.h"
#include "Object/train.h"
#include "Object/object.h"
#include "Object/objque.h"
#include "Object/objtype.h"
#include "Object/smokmgr.h"
#include "Object/team.h"
#include "Object/warrior.h"
#include "Sound/soundsys.h"
#include "Terrain/terrain.h"
#include "Terrain/terrmap.h"
#include "Terrain/terrtxm.h"
#include "abl/ablgame.h"
#include "Vfx/sprites.h"
#include "abl/ablgen.h"
#include "ai/move.h"
#include "check.h"
#include "gui/asystem.h"
#include "gui/events.h"
#include "main.h"
#include "mission/scenario.h"
#include "network/multplyr.h"
#include "network/multplyr.h"
#include "sprite/mactor.h"
#include "sprite/sprtmgr.h"

namespace {

std::string reports;  // the Asserts' and Fatals' texts (each answered "ignore")
int32_t reportCount = 0;

#define GLOBALS(X)                                                                                                \
  X(TacOrderQueuePos) X(NumCameraDrones) X(createdPartRoster) X(currentCreatorPart) X(MaxVisualRadius)          \
  X(WeaponRange) X(DefaultAttackRange) X(visualRangeTable) X(forceAlways) X(drawRevealedTacMap) X(footPrints)   \
  X(tonnageDivisor) X(resourcesPerTonDivided) X(globalPlayerSkills) X(globalEnemySkills) X(globalPlayerWeapons) \
  X(globalEnemyWeapons) X(globalSalvageModifier) X(WarpFactor) X(MechClassWeights) X(DefaultMechJumpCost)       \
  X(DefaultMechCrashAvoidSelf) X(DefaultMechCrashAvoidPath) X(DefaultMechCrashBlockSelf)                        \
  X(DefaultMechCrashBlockPath) X(DefaultMechCrashYieldTime) X(MechPilotCheckConditions)                        \
  X(MechPilotCheckTerrainEffect) X(AttackerMoveModifier) X(MechHitLocationTable) X(TargetMoveModifierTable)    \
  X(CriticalHitTable) X(MechTransferHitTable) X(MechSalvageChance) X(mechCollisionThreshold)                    \
  X(objectCollisionThreshold) X(tonnageCollisionThreshold) X(treeDeflection) X(mechPivotAngle)                  \
  X(mechPivotThrottle) X(GroundVehicleAttackerMoveModifier) X(GroundVehicleCriticalHitTable)                   \
  X(gvCollisionThreshold) X(gvObjectCollisionThreshold) X(gvTonnageCollisionThreshold) X(gvTreeDeflection)     \
  X(DefaultGroundVehicleCrashAvoidSelf) X(DefaultGroundVehicleCrashAvoidPath)                                  \
  X(DefaultGroundVehicleCrashBlockSelf) X(DefaultGroundVehicleCrashBlockPath)                                  \
  X(DefaultGroundVehicleCrashYieldTime) X(gvSweepTime) X(gvWalkSpeed) X(gvHillSpeedFactor)                      \
  X(ElementalTargetNoJumpDistance) X(elmDamageOnImpact) X(MineDamage) X(MineSplashDamage) X(MineSplashRange)    \
  X(MineExplosion) X(MineLayThrottle) X(MineSweepThrottle) X(MineWaitTime) X(totalSmokeSpheres)                \
  X(totalSmokeShapeSize) X(maxFiresBurning) X(maxFireBurnTime) X(GameDifficulty) X(shapesPath) X(objectPath)   \
  X(missionPath) X(connectShape) X(waypointMarkers) X(MasterComponentList) X(soundSystem) X(application)        \
  X(useSound) X(events.CurPlanet) X(OverlayWeightTable) X(worldUnitsPerMeter) X(metersPerWorldUnit)             \
  X(singleStepMode) X(NumCommanders) X(CommanderTable) X(HomeCommander) X(clanTeam) X(alliedTeam)               \
  X(innerSphereTeam) X(homeTeam) X(TeamTable) X(gamePalette) X(ElementList) X(AlphaTable) X(SpecialColor)      \
  X(ElementPool::poolHeap) X(ElementPool::size) X(ElementPool::dataEdge) X(ElementPool::elementCount)           \
  X(palettePath) X(saveTempPath) X(events.MPlayer) X(systemHeap) X(warriorPath) X(NumMarines) X(missionAppName)   \
  X(WindowTitle) X(appName) X(MechWarrior::numWarriors) X(Terrain::terrainTacticalMap) X(events.scenario) X(eye)  \
  X(startMusic) X(events.scenarioTime) X(events.actualTime) X(events.scenarioEndTurn) X(MissionStartTime)       \
  X(runningTime) X(multiPlayerHooks)

// Every global the sections set, copied before and put back after; the stand-ins' state for UpdateDisplay and the
// static noise; the reports kept.
struct Saved {
  std::vector<std::vector<uint8_t>> copies;
  AssertHooks hooks = assertHooks;
  int32_t turn = events.turn, critSec = shell.inMouseCritSec;
  SoundSystem sound;
  MasterComponent parts[1];
  UserHeap heap;
  Saved() {
#define X(name) \
  copies.emplace_back(reinterpret_cast<const uint8_t*>(&name), reinterpret_cast<const uint8_t*>(&name) + sizeof name);
    GLOBALS(X)
#undef X
    reports.clear();
    reportCount = 0;
    assertHooks.stopMovies = [] {};
    assertHooks.symbolFromAddress = [](uint32_t) { return ""; };
    assertHooks.locationFromAddress = [](uint32_t) { return ""; };
    assertHooks.captureAddress = []() -> uint32_t { return 0; };
    assertHooks.initStackWalk = [] {};
    assertHooks.walkStack = []() -> uint32_t { return 0; };
    assertHooks.processorDetails = [](FixedLengthString&) {};
    assertHooks.machineDetails = [](FixedLengthString&) {};
    assertHooks.gameDetails = [](FixedLengthString&) {};
    assertHooks.hideCursor = [] {};
    assertHooks.showDialog = [](const char*, uint32_t) {
      reports += std::string(assertState.exceptionText ? assertState.exceptionText : "") + "\n";
      reportCount++;
      assertState.errorReturn = ERROR_RETURN_IGNORE;
    };
    static aSystem* const app = new aSystem;  // (kept: an aSystem made outside a window system can't be destroyed)
    soundSystem = &sound, application = app, useSound = 0, shell.inMouseCritSec = 1;
    connectShape = nullptr, waypointMarkers = nullptr;
    MasterComponentList = parts;  // (compbas.csv is the game's: not read here)
    clanTeam = alliedTeam = innerSphereTeam = homeTeam = nullptr;
    TeamTable[0] = TeamTable[1] = TeamTable[2] = nullptr;
    std::memset(CommanderTable, 0, sizeof CommanderTable);
    HomeCommander = nullptr, gamePalette = nullptr, ElementList = nullptr, ElementPool::poolHeap = nullptr;
    events.MPlayer = nullptr;
    palettePath[0] = saveTempPath[0] = '\0';
    EXPECT(heap.init(0x400000, "scninit system") == 0);
    systemHeap = &heap;
  }
  ~Saved() {
    for (Team* team : {clanTeam, alliedTeam, innerSphereTeam})
      if (team != nullptr) {
        team->Team::destroy();
        ::operator delete(team);
      }
    std::free(connectShape);
    ::operator delete(waypointMarkers);
    size_t k = 0;
#define X(name) std::memcpy(&name, copies[k].data(), sizeof name), k++;
    GLOBALS(X)
#undef X
    assertHooks = hooks;
    events.turn = turn, shell.inMouseCritSec = critSec;
  }
};

std::string folder(const char* name) {
  const std::string dir = std::string(MCG_TEST_TMP) + "/scninit_bounds/" + name + "/";
  std::filesystem::remove_all(dir);
  std::filesystem::create_directories(dir);
  return dir;
}

void write(const std::string& name, const std::string& text) { std::ofstream(name, std::ios::binary) << text; }

// A gamesys.fit of every block B reads, the numbers all different (without the line or block named).
std::string gamesys(const std::string& drop = "", const std::string& dropBlock = "") {
  // (a list over lines of nine: FitIniFile reads lines of up to 254 bytes)
  auto list = [](int32_t n, int32_t (*value)(int32_t)) {
    std::string text;
    for (int32_t i = 0; i < n; i++) text += std::to_string(value(i)) + (i + 1 < n ? (i % 9 == 8 ? ",\r\n" : ",") : "");
    return text;
  };
  const std::string table = list(256, [](int32_t i) { return i * 3; });
  const std::string terrain = list(64, [](int32_t i) { return i + 1; });
  const std::string hits = list(132, [](int32_t i) { return i % 8; });
  struct Block {
    const char* name;
    std::vector<std::pair<const char*, std::string>> lines;
  };
  const std::vector<Block> blocks = {
      {"General",
       {{"MaxVisualRange", "f MaxVisualRange = 500.0"},
        {"FireVisualRange", "f FireVisualRange = 250.0"},
        {"MaxWeaponRange", "f MaxWeaponRange = 400.0"},
        {"WeaponRange", "f[3] WeaponRange = 90.0, 180.0, 270.0"},
        {"DefaultAttackRange", "f DefaultAttackRange = 80.0"},
        {"BaseSensorRange", "f BaseSensorRange = 333.0"},
        {"VisualRangeTable", "l[256] VisualRangeTable = " + table},
        {"AlwaysRevealed", "uc AlwaysRevealed = 1"},
        {"GodMode", "uc GodMode = 2"},
        {"RevealTacMap", "uc RevealTacMap = 255"},
        {"BonusTonnageDivisor", "l BonusTonnageDivisor = 7"},
        {"BonusPointsPerTon", "l BonusPointsPerTon = 9"}}},
      {"DifficultySettings",
       {{"PlayerSkills", "l[2] PlayerSkills = 110, 90"},
        {"EnemySkills", "l[2] EnemySkills = 80, 120"},
        {"PlayerWeapons", "l[2] PlayerWeapons = 125, 75"},
        {"EnemyWeapons", "l[2] EnemyWeapons = 50, 150"},
        {"SalvageChance", "l[2] SalvageChance = 40, 20"}}},
      {"Multiplayer", {{"WarpFactor", "f WarpFactor = 1.75"}}},
      {"Mech:Class",
       {{"MaxLightMech", "f MaxLightMech = 35.0"}, {"MaxHeavyMech", "f MaxHeavyMech = 75.0"}}},
      {"Mech:Movement",
       {{"JumpCost", "l JumpCost = 4321"},
        {"PilotCheckConditions", "l[2] PilotCheckConditions = 31, 32"},
        {"PilotCheckTerrainEffect", "l[64] PilotCheckTerrainEffect = " + terrain}}},
      {"Mech:FireWeapon",
       {{"AttackerMoveModifier", "l[9] AttackerMoveModifier = 1, 2, 3, 4, 5, 6, 7, 8, 9"},
        {"HitLocationTable", "c[132] HitLocationTable = " + hits},
        {"TargetMoveModifierTable", "l[10] TargetMoveModifierTable = 10, 11, 12, 13, 14, 15, 16, 17, 18, 19"}}},
      {"Mech:Damage",
       {{"CriticalHitTable", "c[4] CriticalHitTable = 50, 60, 70, 80"},
        {"MechTransferHitTable", "c[8] MechTransferHitTable = 7, 6, 5, 4, 3, 2, 1, 0"},
        {"MechSalvageChance", "l MechSalvageChance = 33"}}},
      {"Mech:Collision",
       {{"collisionThreshold", "f collisionThreshold = 1.5"},
        {"objectThreshold", "f objectThreshold = 2.5"},
        {"tonnageThreshold", "f tonnageThreshold = 3.5"},
        {"treeDeflection", "f treeDeflection = 4.5"},
        {"pivotAngle", "f pivotAngle = 5.5"},
        {"pivotThrottle", "f pivotThrottle = 6.5"}}},
      {"GroundVehicle:FireWeapon", {{"AttackerMoveModifier", "l[4] AttackerMoveModifier = 21, 22, 23, 24"}}},
      {"GroundVehicle:Damage", {{"CriticalHitTable", "l[11] CriticalHitTable = 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11"}}},
      {"GroundVehicle:Collision",
       {{"gvcollisionThreshold", "f collisionThreshold = 7.5"},
        {"gvobjectThreshold", "f objectThreshold = 8.5"},
        {"gvtonnageThreshold", "f tonnageThreshold = 9.5"},
        {"gvtreeDeflection", "f treeDeflection = 10.5"}}},
      {"GroundVehicle:Movement",
       {{"CrashYieldTime", "f CrashYieldTime = 2.25"},
        {"SweeperSlowTime", "f SweeperSlowTime = 4.25"},
        {"WalkSpeed", "f WalkSpeed = 11.0"},
        {"HillSpeedFactor", "f HillSpeedFactor = 0.75"}}},
      {"Mine",
       {{"BaseDamage", "f BaseDamage = 12.0"},
        {"SplashDamage", "f SplashDamage = 6.0"},
        {"SplashRange", "f SplashRange = 40.0"},
        {"Explosion", "l Explosion = 77"},
        {"MineWaitTime", "f MineWaitTime = 3.0"}}},
      {"Smoke", {{"MaxSmokeSpheres", "l MaxSmokeSpheres = 64"}, {"TotalSmokeShapeSize", "l TotalSmokeShapeSize = 99"}}},
      {"Fire", {{"MaxFiresBurning", "l MaxFiresBurning = 12"}, {"MaxFireBurnTime", "f MaxFireBurnTime = 20.0"}}},
  };
  std::string text = "FITini\r\n";
  for (const Block& b : blocks) {
    if (dropBlock == b.name) continue;
    text += std::string("[") + b.name + "]\r\n";
    for (const auto& line : b.lines)
      if (drop != line.first) text += line.second + "\r\n";
  }
  return text + "FITend\r\n";
}

// What section C made (as Scenario::destroy frees it; the teams are freed by the next run's C or by Saved).
struct Made {
  int32_t curPlanet, numCommanders, homeCommander, home, table[3], strikes[2][4], groups;
  uint32_t duration;
  uint8_t tune;
  float cycleLength;
  bool palette, file, list;
  const Palette* saved;
  int32_t maxElements, maxGroups;
  int32_t teams[3][3];  // each team's id, alignment, maxSensors (-9: none)
  char paletteName[0x50];
};
Made made;

int32_t teamIndex(const Team* t) {
  if (t == nullptr) return 3;
  return t == clanTeam ? 0 : t == alliedTeam ? 1 : t == innerSphereTeam ? 2 : 4;
}

void note(Scenario* s) {
  made = {};
  made.curPlanet = events.CurPlanet, made.numCommanders = NumCommanders, made.home = teamIndex(homeTeam);
  for (int k = 0; k < 3; k++) made.table[k] = teamIndex(TeamTable[k]);
  made.homeCommander = 7;
  for (int i = 0; i < 6; i++)
    if (HomeCommander == CommanderTable[i]) {
      made.homeCommander = i;
      break;
    }
  if (HomeCommander == nullptr) made.homeCommander = 6;
  for (int i = 0; i < 2; i++)
    if (const Commander* c = CommanderTable[i]) {
      const int32_t v[4] = {c->numSmallStrikes, c->numLargeStrikes, c->numSensorStrikes, c->numCameraDrones};
      std::memcpy(made.strikes[i], v, sizeof v);
    }
  for (const Commander* c : CommanderTable)
    if (c != nullptr)
      for (const MoverGroup* g : c->groups) made.groups += g != nullptr;
  const Team* teams[3] = {clanTeam, alliedTeam, innerSphereTeam};
  for (int k = 0; k < 3; k++) {
    made.teams[k][0] = made.teams[k][1] = made.teams[k][2] = -9;
    if (teams[k] != nullptr)
      made.teams[k][0] = teams[k]->id, made.teams[k][1] = teams[k]->alignment, made.teams[k][2] = teams[k]->maxSensors;
  }
  made.duration = s->duration, made.tune = s->musicTune, made.cycleLength = s->cycleLength;
  made.saved = s->savedPalette;
  made.palette = gamePalette != nullptr, made.file = s->scenarioFile != nullptr, made.list = ElementList != nullptr;
  made.maxElements = ElementList != nullptr ? ElementList->maxElements : -1;
  made.maxGroups = ElementList != nullptr ? ElementList->maxGroups : -1;
  std::memcpy(made.paletteName, s->paletteName, sizeof made.paletteName);
}

void freeMade(Scenario* s) {
  if (s->scenarioFile != nullptr) {
    s->scenarioFile->close();
    delete s->scenarioFile;
  }
  if (gamePalette != nullptr && gamePalette != s->savedPalette) {
    gamePalette->destroy();
    delete gamePalette;
  }
  gamePalette = s->savedPalette;
  for (int32_t i = 0; i < NumCommanders; ++i) {
    if (CommanderTable[i] != nullptr) {
      CommanderTable[i]->Commander::destroy();
      Commander::operator delete(CommanderTable[i]);
    }
    CommanderTable[i] = nullptr;
  }
  HomeCommander = nullptr;
  if (ElementList != nullptr) {
    ElementList->free();
    ElementBuffer::operator delete(ElementList);
    ElementList = nullptr;
  }
  ElementPool::free();
}

// Sections A and B (and C, with a mission's name) on a Scenario, the files from dir (the paths empty, dir the
// current folder: the paths hold 80 bytes), then the open files' end.
void run(const std::string& dir, const char* mission = nullptr) {
  const std::filesystem::path before = std::filesystem::current_path();
  std::filesystem::current_path(dir);
  shapesPath[0] = missionPath[0] = objectPath[0] = '\0';
  auto* scenario = new Scenario;
  ScenarioInitState state;
  scenario->initPrelude();
  scenario->initGameSystem(state);
  if (mission != nullptr) {
    scenario->initMissionFile(state, mission);
    note(scenario);
    freeMade(scenario);
  }
  state.gameSys->close();
  delete state.gameSys;
  ABLi_close();
  delete scenario->scenarioObjectList->head;
  delete scenario->scenarioObjectList;
  delete scenario;
  std::filesystem::current_path(before);
}

}  // namespace

// Every file and key there: each global holds its own value, the tables filled to their ends and no further.
TEST(scninit_full_files) {
  Saved saved;
  const std::string dir = folder("full");
  write(dir + "connect.shp", std::string(37, 'c'));
  write(dir + "waypoints.shp", std::string(41, 'w'));
  write(dir + "gamesys.fit", gamesys());
  GameDifficulty = 2;
  run(dir);
  EXPECT(reports == "FADA0000 -  could not load Mover System in GameSys \nFADA0000 -  could not load Elemental System in "
                    "GameSys \n");  // (their blocks are diff_mover_gs's and the elementals' tests')
  EXPECT(connectShape != nullptr && connectShape[36] == 'c');
  EXPECT(waypointMarkers != nullptr && waypointMarkers[40] == 'w');
  EXPECT(MaxVisualRadius == float(500.0 * 1.4142) && WeaponRange[2] == 270.0f && DefaultAttackRange == 80.0f);
  EXPECT(visualRangeTable[0] == 0 && visualRangeTable[255] == 765);
  EXPECT(drawRevealedTacMap == 255 && forceAlways == 0 && footPrints == 1);
  EXPECT(tonnageDivisor == 7 && resourcesPerTonDivided == 9);
  EXPECT(globalPlayerWeapons[0] == 125 && globalEnemyWeapons[1] == 150 && globalSalvageModifier[1] == 20);
  EXPECT(MechSalvageChance == 20);  // GameDifficulty 2: SalvageChance's second
  EXPECT(MechClassWeights[1] == 35.0f && MechClassWeights[2] == 75.0f && MechClassWeights[3] == 75.0f);
  EXPECT(DefaultMechJumpCost == 4321 && MechPilotCheckTerrainEffect[63] == 64);
  EXPECT(AttackerMoveModifier[8] == 9 && MechHitLocationTable[11][10] == 131 % 8);
  EXPECT(TargetMoveModifierTable[4][1] == 19 && CriticalHitTable[3] == 80 && MechTransferHitTable[7] == 0);
  EXPECT(mechPivotThrottle == 6.5f && GroundVehicleAttackerMoveModifier[3] == 24);
  EXPECT(GroundVehicleCriticalHitTable[10] == 11 && gvTreeDeflection == 10.5f);
  EXPECT(DefaultGroundVehicleCrashYieldTime == 2.25f && gvHillSpeedFactor == 0.75f);
  EXPECT(MineExplosion == 77 && MineLayThrottle == 0x32 && MineSweepThrottle == 0x32 && MineWaitTime == 3.0f);
  EXPECT(totalSmokeShapeSize == 99 && maxFiresBurning == 12 && maxFireBurnTime == 20.0f);
  EXPECT(WarpFactor == 1.75f);
}

// No shapes and no gamesys.fit: the shapes left as they were, every read Asserted and the run goes on to the end.
TEST(scninit_missing_files) {
  Saved saved;
  const std::string dir = folder("missing");
  run(dir);
  EXPECT(connectShape == nullptr && waypointMarkers == nullptr);
  EXPECT(reports.find(" Could not open GameSys.Fit file ") != std::string::npos);
  EXPECT(reports.find(" COuld not find max fire burn time in gameSys ") != std::string::npos);
  EXPECT(reportCount == 34);
}

// Each block and each key in turn not there: what is Asserted, and nothing written past a table.
TEST(scninit_missing_keys) {
  Saved saved;
  const std::string dir = folder("keys");
  const char* blocks[] = {"General", "DifficultySettings", "Multiplayer", "Mech:Class", "Mech:Movement",
                          "Mech:FireWeapon", "Mech:Damage", "Mech:Collision", "GroundVehicle:FireWeapon",
                          "GroundVehicle:Damage", "GroundVehicle:Collision", "GroundVehicle:Movement", "Mine", "Smoke",
                          "Fire"};
  for (const char* block : blocks) {
    write(dir + "gamesys.fit", gamesys("", block));
    reports.clear();
    run(dir);
    EXPECT(!reports.empty());
  }
  write(dir + "gamesys.fit", gamesys("DefaultAttackRange"));
  reports.clear();
  run(dir);
  EXPECT(reports.find("DefaultAttackRange") == std::string::npos && DefaultAttackRange == 75.0f);
  write(dir + "gamesys.fit", gamesys("HitLocationTable"));
  reports.clear();
  run(dir);
  EXPECT(reports.find(" could not load Mech System in GameSys ") != std::string::npos);
  write(dir + "gamesys.fit", gamesys("WalkSpeed"));
  reports.clear();
  run(dir);
  EXPECT(reports.find(" could not load Ground Vehicle System in GameSys ") != std::string::npos);
}

// applyDifficultyWeapon: the difficulty's percentage, cut to quarters, kept from 0 to 255; NaN becomes 0.
TEST(scninit_apply_difficulty_weapon) {
  Saved saved;
  globalPlayerWeapons[0] = 75, globalPlayerWeapons[1] = 150;
  globalEnemyWeapons[0] = 50, globalEnemyWeapons[1] = 200;
  GameDifficulty = 1;
  EXPECT(applyDifficultyWeapon(10.0f, 1) == 10.0f && applyDifficultyWeapon(10.3f, 0) == 10.25f);
  EXPECT(applyDifficultyWeapon(-0.1f, 1) == 0.0f && applyDifficultyWeapon(-3.0f, 1) == 0.0f);
  EXPECT(applyDifficultyWeapon(300.0f, 0) == 255.0f && applyDifficultyWeapon(255.0f, 0) == 255.0f);
  EXPECT(applyDifficultyWeapon(std::numeric_limits<float>::quiet_NaN(), 1) == 0.0f);
  EXPECT(applyDifficultyWeapon(std::numeric_limits<float>::infinity(), 1) == 0.0f);
  GameDifficulty = 0;
  EXPECT(applyDifficultyWeapon(10.0f, 1) == 7.5f && applyDifficultyWeapon(10.0f, 0) == 5.0f);
  GameDifficulty = 2;
  EXPECT(applyDifficultyWeapon(10.1f, 1) == 15.0f && applyDifficultyWeapon(200.0f, 0) == 255.0f);
}

namespace {
// A mission's .fit of every key C reads (without the line or block named).
std::string missionFit(const std::string& drop = "", const std::string& dropBlock = "", bool allies = true) {
  std::string table;
  for (int32_t i = 0; i < 256; i++) table += std::to_string(1000 - i) + (i + 1 < 256 ? (i % 9 == 8 ? ",\r\n" : ",") : "");
  const std::vector<std::pair<const char*, std::vector<std::pair<const char*, std::string>>>> blocks = {
      {"Planet", {{"Setting", "l Setting = 1"}}},
      {"PaletteSystem", {{"PaletteSystem", "st PaletteSystem = \"nopalette\""}}},
      {"Teams", {{"AlliedTeam", allies ? "b AlliedTeam = TRUE" : "b AlliedTeam = FALSE"}}},
      {"Artillery",
       {{"NumLargeStrikes", "l NumLargeStrikes = 2"},
        {"NumSmallStrikes", "l NumSmallStrikes = 3"},
        {"NumSensorStrikes", "l NumSensorStrikes = 4"},
        {"NumCameraStrikes", "l NumCameraStrikes = 5"}}},
      {"Music", {{"scenarioTuneNum", "uc scenarioTuneNum = 7"}}},
      {"GameScale",
       {{"WorldUnitsPerMeter", "f WorldUnitsPerMeter = 6.5"},
        {"MetersPerWorldUnit", "f MetersPerWorldUnit = 0.25"},
        {"Duration", "ul Duration = 90"},
        {"CycleLength", "f CycleLength = 0.5"},
        {"SingleStep", "ul SingleStep = 1"},
        {"VisualRangeTable", "l[256] VisualRangeTable = " + table}}},
      {"ElementSystem",
       {{"ElementHeapSize", "ul ElementHeapSize = 4096"},
        {"MaxElements", "ul MaxElements = 30"},
        {"MaxGroups", "ul MaxGroups = 8"}}},
  };
  std::string text = "FITini\r\n";
  for (const auto& [name, lines] : blocks) {
    if (dropBlock == name) continue;
    text += std::string("[") + name + "]\r\n";
    for (const auto& line : lines)
      if (drop != line.first) text += line.second + "\r\n";
  }
  return text + "FITend\r\n";
}

// The reports less the palette's and AlphaPal.ini's (the game's files, never in these folders) and B's (GameSys).
bool quietMission() {
  size_t at = 0;
  while (at < reports.size()) {
    const size_t end = reports.find('\n', at);
    const std::string line = reports.substr(at, end - at);
    if (line.find("gamePalette") == std::string::npos && line.find("alphapal") == std::string::npos &&
        line.find("GameSys") == std::string::npos)
      return false;
    at = end == std::string::npos ? reports.size() : end + 1;
  }
  return true;
}

std::string missionDir(const char* name, const std::string& fit) {
  const std::string dir = folder(name);
  write(dir + "gamesys.fit", gamesys());
  if (!fit.empty()) write(dir + "mis.fit", fit);
  return dir;
}
}  // namespace

// Every key of C there (but the palette, which is the game's): the planet, the teams with allies, the commanders'
// strikes, the scale, the visual range table and the element list, each as the file says.
TEST(scninit_mission_full) {
  Saved saved;
  const std::string dir = missionDir("mission_full", missionFit());
  for (int32_t row = 0; row < 5; row++)
    for (int32_t i : {8, 9, 143, 144}) OverlayWeightTable[row * 0x2a3 + i] = 5;
  Palette* const up = new Palette;
  gamePalette = up;
  run(dir, "mis");
  EXPECT(made.saved == up && gamePalette == up);  // the palette up kept at +0x210 (put back by the end's destroy)
  delete up;
  gamePalette = nullptr;
  EXPECT(reports.find(" could not start gamePalette ") != std::string::npos);
  EXPECT(reports.find("Could not open alphapal.ini") != std::string::npos);
  EXPECT(quietMission());
  EXPECT(made.curPlanet == 1 && made.palette && made.file && std::strcmp(made.paletteName, "nopalette") == 0);
  for (int32_t row = 0; row < 5; row++) {
    const int32_t* r = OverlayWeightTable + row * 0x2a3;
    EXPECT(r[8] == 5 && r[9] == 0 && r[143] == 0 && r[144] == 5);
  }
  EXPECT(made.teams[0][0] == 1 && made.teams[0][1] == -1 && made.teams[0][2] == 0x80);
  EXPECT(made.teams[1][0] == 2 && made.teams[1][1] == 1 && made.teams[2][0] == 0 && made.teams[2][1] == 1);
  EXPECT(made.home == 2 && made.table[0] == 2 && made.table[1] == 0 && made.table[2] == 1);
  EXPECT(made.numCommanders == 3 && made.homeCommander == 0 && made.groups == 3 * MAX_GROUPS);
  EXPECT(made.strikes[0][0] == 3 && made.strikes[0][1] == 2 && made.strikes[0][2] == 4 && made.strikes[0][3] == 5);
  EXPECT(made.strikes[1][0] == 999 && made.strikes[1][3] == 999);
  EXPECT(made.tune == 7 && made.duration == 90 && made.cycleLength == 0.5f);
  EXPECT(worldUnitsPerMeter == 6.5f && metersPerWorldUnit == 0.25f && singleStepMode == 1);
  EXPECT(visualRangeTable[0] == 1000 && visualRangeTable[255] == 745);
  EXPECT(made.list && made.maxElements == 60 && made.maxGroups == 16);
}

// No mission file in either folder, and each block and key in turn not there: Asserted, the load goes on, the teams
// and commanders made all the same; a heap size of 0 fails the pool, and no elements and no groups the list.
TEST(scninit_mission_missing) {
  Saved saved;
  const int32_t savedPlanet = events.CurPlanet;
  events.CurPlanet = 0;  // no Planet block leaves it as it was
  run(missionDir("mission_missing", ""), "mis");
  EXPECT(reports.find(" could not open scenario file ") != std::string::npos);
  EXPECT(reports.find(" could not find MaxGroups in ElementSystem block in Scenario File ") != std::string::npos);
  EXPECT(reports.find(" could not Start ElementSystem ") != std::string::npos);
  EXPECT(reports.find(" could not start ElementList ") != std::string::npos);
  EXPECT(made.numCommanders == 2 && made.homeCommander == 0 && made.teams[1][0] == -9 && made.list);
  EXPECT(made.curPlanet == 0 && made.tune == 0);
  const char* blocks[] = {"Planet", "Teams", "Artillery", "Music", "GameScale", "ElementSystem"};
  for (const char* block : blocks) {
    const std::string dir = missionDir("mission_blocks", missionFit("", block));
    reports.clear();
    run(dir, "mis");
    EXPECT((std::strcmp(block, "Planet") == 0) == quietMission());
  }
  const char* keys[] = {"Setting", "AlliedTeam", "NumLargeStrikes", "NumCameraStrikes", "scenarioTuneNum",
                        "WorldUnitsPerMeter", "MetersPerWorldUnit", "Duration", "CycleLength", "SingleStep",
                        "VisualRangeTable", "ElementHeapSize", "MaxElements", "MaxGroups"};
  for (const char* key : keys) {
    const std::string dir = missionDir("mission_keys", missionFit(key));
    reports.clear();
    run(dir, "mis");
    const bool quiet = std::strcmp(key, "Setting") == 0 || std::strncmp(key, "Num", 3) == 0 ||
                       std::strcmp(key, "SingleStep") == 0 || std::strcmp(key, "VisualRangeTable") == 0;
    EXPECT(quiet == quietMission());
  }
  events.CurPlanet = savedPlanet;
}

// A network game: six commanders, the home team by the player's side, the home commander by the player's number; a
// third side is a Fatal, and a number past the six gives no home commander (the original reads past the table).
TEST(scninit_mission_network) {
  Saved saved;
  MultiPlayer net;
  events.MPlayer = &net;
  const std::string dir = missionDir("mission_network", missionFit("", "", false));
  net.localTeam = 1, net.localPlayer = 5;
  run(dir, "mis");
  EXPECT(made.numCommanders == 6 && made.home == 0 && made.homeCommander == 5 && made.maxElements == 120);
  EXPECT(made.strikes[0][0] == 0 && made.strikes[1][0] == 0);
  net.localTeam = 2, net.localPlayer = 9;
  reports.clear();
  run(dir, "mis");
  EXPECT(reports.find(" Must Be Clan or InnerSphere in Multiplayer! ") != std::string::npos);
  EXPECT(made.homeCommander == 6);
  events.MPlayer = nullptr;
}

namespace {
// A mission's .fit with section D's blocks too (without the line or block named): its files never there.
std::string worldFit(const std::string& drop = "", const std::string& dropBlock = "") {
  const std::vector<std::pair<const char*, std::vector<std::pair<const char*, const char*>>>> blocks = {
      {"SensorContactShape", {{"shapeName", "st shapeName = \"blip\""}}},
      {"CraterSystem",
       {{"NumCraters", "l NumCraters = 10"},
        {"CraterShapeSize", "ul CraterShapeSize = 4095"},
        {"CraterFile", "st CraterFile = \"feet\""}}},
      {"CameraSystem", {{"CameraHeapSize", "ul CameraHeapSize = 8191"}, {"CameraFileName", "st CameraFileName = \"cams\""}}},
      {"ObjectSystem",
       {{"ObjectHeapSize", "ul ObjectHeapSize = 65535"},
        {"ObjectTypeHeapSize", "ul ObjectTypeHeapSize = 65535"},
        {"NumObjects", "ul NumObjects = 50"},
        {"ObjectFileName", "st ObjectFileName = \"objs\""}}},
      {"SpriteSystem",
       {{"SpriteHeapSize", "ul SpriteHeapSize = 65535"},
        {"SpriteFileName", "st SpriteFileName = \"sprs\""},
        {"SpriteManagerHeapSize", "ul SpriteManagerHeapSize = 65535"},
        {"SpriteDataHeapSize", "ul SpriteDataHeapSize = 4095"},
        {"ShapeFileName", "st ShapeFileName = \"shps\""}}},
      {"SpriteManager",
       {{"LegHeapSize", "ul LegHeapSize = 4095"},
        {"TorsoHeapSize", "ul TorsoHeapSize = 4095"},
        {"RightArmHeapSize", "ul RightArmHeapSize = 4095"},
        {"LeftArmHeapSize", "ul LeftArmHeapSize = 4095"},
        {"TotalMechs", "ul TotalMechs = 3"}}},
      {"TerrainSystem", {{"TerrainFileName", "st TerrainFileName = \"land\""}}},
      {"PotentialContactManager", {{"MaxPotentialContacts", "l MaxPotentialContacts = 50"}}},
      {"Smoke Manager",
       {{"NumSmokeTypes", "l NumSmokeTypes = 0"},
        {"MaxSmokesPerType", "l MaxSmokesPerType = 10"},
        {"SmokeSphereHeapSize", "ul SmokeSphereHeapSize = 4095"}}},
      {"CollisionSystem",
       {{"XGridSize", "ul XGridSize = 4"},
        {"YGridSize", "ul YGridSize = 4"},
        {"GridRadius", "ul GridRadius = 200"},
        {"MaxObjects", "ul MaxObjects = 30"},
        {"MaxCollisions", "ul MaxCollisions = 10"},
        {"MaxPending", "ul MaxPending = 4"},
        {"CollisionHeapSize", "ul CollisionHeapSize = 16383"},
        {"WarningDist", "f WarningDist = 250.0"},
        {"AlertTime", "f AlertTime = 2.5"},
        {"NumAlerts", "ul NumAlerts = 4"}}},
  };
  std::string text = missionFit();
  text.resize(text.size() - std::strlen("FITend\r\n"));
  for (const auto& [name, lines] : blocks) {
    if (dropBlock == name) continue;
    text += std::string("[") + name + "]\r\n";
    for (const auto& line : lines)
      if (drop != line.first) text += std::string(line.second) + "\r\n";
  }
  return text + "FITend\r\n";
}

// What D made, and its result.
struct World {
  int32_t result;
  bool crater, cameras, sprites, appearances, sensors, contacts, smoke, collisions, land, map, objectMap, paths,
      pathMap, globalMap, objectTypes;
  int32_t shapes;  // the sensor shapes read
  char terrainFileName[0x50];
};
World world;

// As Scenario::destroy lets D's go (0x00736a50).
void freeWorld(Scenario* s) {
  if (collisionSystem != nullptr) {
    collisionSystem->destroy();
    CollisionSystem::operator delete(collisionSystem);
    collisionSystem = nullptr;
  }
  if (craterManager != nullptr) {
    craterManager->destroy();
    delete craterManager;
    craterManager = nullptr;
  }
  if (land != nullptr) {
    land->destroy();
    land->~Terrain();
    BaseObject::operator delete(land);
    land = nullptr;
  }
  endObjects();
  if (sensorSystemManager != nullptr) {
    sensorSystemManager->destroy();
    delete sensorSystemManager;
    sensorSystemManager = nullptr;
    SensorSystem::sortList = nullptr;
    ContactSortList = nullptr;
  }
  if (potentialContactManager != nullptr) {
    potentialContactManager->destroy();
    potentialContactManager->~PotentialContactManager();
    heapObjectDelete(systemHeap, potentialContactManager);
    potentialContactManager = nullptr;
  }
  if (objectTypeManager != nullptr) {
    objectTypeManager->destroy();
    delete objectTypeManager;
    objectTypeManager = nullptr;
  }
  for (uint8_t*& shape : s->sensorShapes) {
    if (shape != nullptr) systemHeap->free(shape);
    shape = nullptr;
  }
  if (smokeManager != nullptr) {
    smokeManager->destroy();
    delete smokeManager;
    smokeManager = nullptr;
  }
  if (appearanceTypeList != nullptr) {
    appearanceTypeList->destroy();
    delete appearanceTypeList;
    appearanceTypeList = nullptr;
  }
  if (spriteManager != nullptr) {
    spriteManager->destroy();
    delete spriteManager;
    spriteManager = nullptr;
  }
  delete cameraList;
  cameraList = nullptr;
  eye = nullptr;
  if (GameMap != nullptr) {
    GameMap->destroy();
    delete GameMap;
    GameMap = nullptr;
  }
  if (GameObjectMap != nullptr) {
    GameObjectMap->destroy();
    delete GameObjectMap;
    GameObjectMap = nullptr;
  }
  if (GlobalMoveMap != nullptr) {
    GlobalMoveMap->destroy();
    delete GlobalMoveMap;
    GlobalMoveMap = nullptr;
  }
  if (PathFindMap != nullptr) {
    PathFindMap->destroy();
    delete PathFindMap;
    PathFindMap = nullptr;
  }
  if (PathManager != nullptr) {
    PathManager->destroy();
    delete PathManager;
    PathManager = nullptr;
  }
}

// The paths D reads, empty (the run's folder the current one), put back after.
struct WorldPaths {
  char saved[8][80];
  char* const paths[8] = {cameraPath, spritePath, CDspritePath, terrainPath, tilePath, tile90Path, objectPath,
                          shapesPath};
  WorldPaths() {
    for (int k = 0; k < 8; k++) std::memcpy(saved[k], paths[k], 80), paths[k][0] = '\0';
  }
  ~WorldPaths() {
    for (int k = 0; k < 8; k++) std::memcpy(paths[k], saved[k], 80);
  }
};

// Sections A to D on a mission from dir (D's terrain named, or the file's), what D made noted, then (D made) the
// next sections, then all let go.
void runWorld(const std::string& dir, const char* terrainName = nullptr,
              const std::function<void(Scenario*, ScenarioInitState&)>& next = nullptr) {
  const std::filesystem::path before = std::filesystem::current_path();
  std::filesystem::current_path(dir);
  WorldPaths paths;
  shapesPath[0] = missionPath[0] = objectPath[0] = '\0';
  auto* scenario = new Scenario;
  {
    ScenarioInitState state;
    scenario->initPrelude();
    scenario->initGameSystem(state);
    scenario->initMissionFile(state, "mis");
    note(scenario);
    world = {};
    world.result = scenario->initWorldSystems(state);
    if (world.result == 0) scenario->initTerrain(terrainName);
    world.crater = craterManager != nullptr, world.cameras = cameraList != nullptr;
    world.sprites = spriteManager != nullptr, world.appearances = appearanceTypeList != nullptr;
    world.sensors = sensorSystemManager != nullptr, world.contacts = potentialContactManager != nullptr;
    world.smoke = smokeManager != nullptr, world.collisions = collisionSystem != nullptr, world.land = land != nullptr;
    world.map = GameMap != nullptr, world.objectMap = GameObjectMap != nullptr, world.paths = PathManager != nullptr;
    world.pathMap = PathFindMap != nullptr, world.globalMap = GlobalMoveMap != nullptr;
    world.objectTypes = objectTypeManager != nullptr;
    for (const uint8_t* shape : scenario->sensorShapes) world.shapes += shape != nullptr;
    std::memcpy(world.terrainFileName, scenario->terrainFileName, sizeof world.terrainFileName);
    if (world.result == 0 && next) next(scenario, state);
    freeWorld(scenario);
    freeMade(scenario);
    if (state.gameSys != nullptr) {  // (G closes it)
      state.gameSys->close();
      delete state.gameSys;
    }
  }
  ABLi_close();
  delete scenario->scenarioObjectList->head;
  delete scenario->scenarioObjectList;
  delete scenario;
  std::filesystem::current_path(before);
}

bool reported(const char* text) { return reports.find(text) != std::string::npos; }
}  // namespace

// A mission folder for D: an empty object file (a packet file of none, for the object heaps), or none.
std::string worldDir(const char* name, const std::string& fit, bool objects = true) {
  const std::string dir = missionDir(name, fit);
  if (objects) write(dir + "objs.pak", "");
  return dir;
}

// D with none of its files there: each Asserted and D goes on; no object heap, so no terrain and no sensor system
// manager (the original crashes: docs/scenario.md); the maps made, their files not there.
TEST(scninit_world_no_files) {
  Saved saved;
  runWorld(worldDir("world_no_files", worldFit(), false));
  for (const char* text : {" could not open sensor shape file ", " no RAM for Large Sensor Shape ",
                           " could not Start CraterManager ", " could start CameraSystem ",
                           " could not Start ObjectSystem ", " could not Start SpriteManager ",
                           " Unable to init sensor system manager ", " no RAM for Terrain ", " could not start Game Map ",
                           " Could not open global Map "})
    EXPECT(reported(text));
  EXPECT(world.result == 0 && world.shapes == 0 && !world.land && !world.sensors);
  EXPECT(world.crater && world.cameras && world.sprites && world.appearances && world.smoke && world.collisions);
  EXPECT(world.map && world.objectMap && world.paths && world.pathMap && world.globalMap);
  EXPECT(std::strcmp(world.terrainFileName, "land") == 0);
}

// An object file and nothing else: the terrain made, its file not there.
TEST(scninit_world_objects_only) {
  Saved saved;
  runWorld(worldDir("world_objects", worldFit()));
  EXPECT(!reported(" could not Start ObjectSystem ") && reported(" could not start Terrain System "));
  EXPECT(world.result == 0 && world.land && world.sensors && world.objectTypes);
}

// Each of D's blocks and keys not there in turn: Asserted (the contact manager's and collision system's by their
// inits' results), D goes on (a smoke manager that can't start ends init with its result).
TEST(scninit_world_missing) {
  Saved saved;
  const char* blocks[] = {"SensorContactShape", "CraterSystem", "CameraSystem", "ObjectSystem", "SpriteSystem",
                          "SpriteManager", "TerrainSystem", "PotentialContactManager", "Smoke Manager",
                          "CollisionSystem"};
  for (const char* block : blocks) {
    reports.clear();
    runWorld(worldDir("world_blocks", worldFit("", block)));
    EXPECT((world.result != 0) == (std::strcmp(block, "Smoke Manager") == 0));
    EXPECT(world.result != 0 || world.map);
  }
  const char* keys[] = {"shapeName", "NumCraters", "CraterShapeSize", "CraterFile", "CameraHeapSize",
                        "CameraFileName", "ObjectHeapSize", "ObjectTypeHeapSize", "NumObjects", "ObjectFileName",
                        "SpriteHeapSize", "SpriteFileName", "SpriteManagerHeapSize", "SpriteDataHeapSize",
                        "ShapeFileName", "LegHeapSize", "TorsoHeapSize", "RightArmHeapSize", "LeftArmHeapSize",
                        "TotalMechs", "TerrainFileName", "MaxPotentialContacts", "NumSmokeTypes", "MaxSmokesPerType",
                        "SmokeSphereHeapSize", "XGridSize", "CollisionHeapSize", "NumAlerts"};
  for (const char* key : keys) {
    reports.clear();
    runWorld(worldDir("world_keys", worldFit(key)));
    EXPECT(reported(" could not find") || reported(" could not Find") || world.result != 0 ||
           reported(" could not start PotentialContactManager ") || reported(" could not start Collision System "));
  }
}

// A terrain named to init (the game never names one): its file name from _splitpath, the first 79 characters kept;
// the maps and paths not made (0x007335eb).
TEST(scninit_world_terrain_named) {
  Saved saved;
  runWorld(worldDir("world_named", worldFit()), "c:\\games\\maps\\island.ter");
  EXPECT(std::strcmp(world.terrainFileName, "island") == 0 && reported(" could not start Terrain System "));
  EXPECT(world.land && !world.map && !world.objectMap && !world.paths && !world.pathMap && !world.globalMap);
  const std::string longName = "x:\\" + std::string(120, 'n') + ".ter";
  runWorld(worldDir("world_named", worldFit()), longName.c_str());
  EXPECT(std::strlen(world.terrainFileName) == 79 && world.terrainFileName[78] == 'n');
}

namespace {
// A mission's .fit with section E's blocks too (without the line or block named; the lines given added to the
// Warriors block): pilots 1 and 2, their profiles never there, their brains "brain".
std::string scriptFit(const std::string& drop = "", const std::string& dropBlock = "", const std::string& more = "") {
  const std::vector<std::pair<const char*, std::vector<std::pair<const char*, std::string>>>> blocks = {
      {"ABLibraries", {{"Library0", "st Library0 = \"nolib\""}}},
      {"Script", {{"ScenarioScript", "st ScenarioScript = \"story\""}}},
      {"Warriors",
       {{"CaptureChance", "uc CaptureChance = 3"},
        {"NumWarriors", "ul NumWarriors = 2"},
        {"BrainParameterFile", "st BrainParameterFile = \"params\""}}},
      {"Warrior1", {{"Profile", "st Profile = \"pilot1\""}, {"Brain", "st Brain = \"brain\""}}},
      {"Warrior2",
       {{"Profile", "st Profile = \"pilot2\""}, {"Brain", "st Brain = \"brain\""}, {"NotMineYet", "b NotMineYet = TRUE"}}},
  };
  std::string text = worldFit();
  text.resize(text.size() - std::strlen("FITend\r\n"));
  const char* const terrain = "st TerrainFileName = \"land\"\r\n";  // (D's last block: E reads the picture there)
  text.insert(text.find(terrain) + std::strlen(terrain), "st TacMapGifName = \"reveal\"\r\n");
  for (const auto& [name, lines] : blocks) {
    if (dropBlock == name) continue;
    text += std::string("[") + name + "]\r\n";
    for (const auto& line : lines)
      if (drop != line.first) text += line.second + "\r\n";
    if (std::strcmp(name, "Warriors") == 0) text += more;
  }
  return text + "FITend\r\n";
}

// What E made, and its result.
struct Script {
  int32_t result, handle, multiplayHandler, warriors, numWarriors, marines;
  bool module, table;
  uint8_t captureChance;
  std::string title, windowTitle;
  struct Pilot {
    bool made, brain;
    int32_t number, notMineYet;
    std::string brainName;
  } pilots[3];
};
Script script;
bool noMap = false;  // E run with no tactical map

// E on a mission folder: its script, a brain and (unless not) the brain parameter file written there; what it made
// noted, then let go as Scenario::destroy does (0x00736a50).
void runScript(const std::string& dir, bool scriptFile = true) {
  if (scriptFile)
    write(dir + "story.abl",
          "module Story : integer;\nvar\n    integer x;\nfunction handlemessage : integer;\ncode\n    return(0);\n"
          "endfunction;\ncode\n    x = 1;\nendmodule.\n");
  write(dir + "brain.abl", "module Brain : integer;\nvar\n    static integer runs;\ncode\n    runs = runs + 1;\nendmodule.\n");
  write(dir + "params.fit", "FITini\r\n[Warrior1]\r\nl runs = 4\r\nFITend\r\n");
  script = {};
  warriorPath[0] = '\0';
  std::strcpy(appName, "MechCommander");
  runWorld(dir, nullptr, [](Scenario* s, ScenarioInitState& state) {
    s->module = 0, s->multiplayHandler = -7, s->captureChance = 0;
    TacticalMap* const map = Terrain::terrainTacticalMap;
    if (noMap) Terrain::terrainTacticalMap = nullptr;
    script.result = s->initScript(state);
    Terrain::terrainTacticalMap = map;
    script.handle = s->scriptHandle, script.multiplayHandler = s->multiplayHandler, script.module = s->module != 0;
    script.table = s->warriors != nullptr, script.numWarriors = s->numWarriors, script.marines = NumMarines;
    script.captureChance = s->captureChance, script.title = missionAppName, script.windowTitle = WindowTitle;
    for (int32_t i = 1; i <= 2 && script.table && i <= s->numWarriors; i++) {
      const MechWarrior* pilot = s->warriors[i];
      Script::Pilot& out = script.pilots[i];
      out.made = pilot != nullptr;
      if (pilot == nullptr) continue;
      out.brain = pilot->brain != 0, out.number = pilot->field18, out.notMineYet = pilot->notMineYet;
      out.brainName = pilot->brainName != nullptr ? pilot->brainName : "";
    }
    s->destroyWarriors();
    if (s->module != 0) {
      ABLModule::at(s->module)->destroy();
      ABLModule::operator_delete(s->module);
      s->module = 0;
    }
    s->moduleParams = 0;
  });
}
}  // namespace

// Every key of E there: the script and its handlemessage, the pilots made in order with their brains (their profiles
// not there: each Asserted, and setBrain names a pilot of no name "(null)"), the window's title.
TEST(scninit_script_full) {
  Saved saved;
  runScript(worldDir("script_full", scriptFit("", "ABLibraries")));
  EXPECT(script.result == 0 && script.handle >= 0 && script.module && script.multiplayHandler >= 0);
  EXPECT(script.title == "MechCommander -- story" && script.windowTitle == script.title);
  EXPECT(script.table && script.numWarriors == 2 && script.captureChance == 3 && script.marines == 0);
  for (int32_t i : {1, 2}) {
    EXPECT(script.pilots[i].made && script.pilots[i].brain && script.pilots[i].number == i);
    EXPECT(script.pilots[i].brainName == "brain" && script.pilots[i].notMineYet == (i == 2));
  }
  EXPECT(reported(" Could not open Warrior Profile File ") && !reported(" Could not start Warrior Brain "));
  EXPECT(!reported(" Bad Scenario Script ") && !reported(" Could not open Brain Parameter File "));
}

// No script (its block, its key or its file not there): Asserted; the module made but not started and handlemessage
// not looked for (the original reads the registry before its start: docs/scenario.md); the pilots still made.
TEST(scninit_script_no_script) {
  Saved saved;
  for (int32_t k = 0; k < 3; k++) {
    reports.clear();
    runScript(worldDir("script_none", scriptFit(k == 1 ? "ScenarioScript" : "", k == 0 ? "Script" : "ABLibraries")),
              k != 2);
    EXPECT(reported(" Bad Scenario Script ") && script.handle < 0);
    EXPECT(script.result == 0 && script.module && script.multiplayHandler == -7);
    EXPECT(script.pilots[1].made && script.pilots[2].made && script.pilots[2].brain);
  }
}

// A library not there: the Fatal (answered ignore), and E goes on with the libraries after it.
TEST(scninit_script_missing_library) {
  Saved saved;
  runScript(worldDir("script_library", scriptFit()));
  EXPECT(reported(" Cannot load ABL Library nolib ") && script.result == 0 && script.pilots[2].made);
}

// A revealed-map picture named and there with no tactical map: skipped (the original calls through 0).
TEST(scninit_script_gif_without_map) {
  Saved saved;
  noMap = true;
  const std::string dir = worldDir("script_gif", scriptFit("", "ABLibraries"));
  write(dir + "reveal.gif", std::string("GIF89a\x02\0\x02\0\0\0\0", 13) + std::string(32, '\0'));
  runScript(dir);
  noMap = false;
  EXPECT(script.result == 0 && script.pilots[1].made);
}

// No pilots: no table, the brain parameter file opened and nothing read from it; a brain parameter file not there:
// Asserted, each pilot's parameters read from the unopened file (none set); CaptureChance over 4 read as 2.
TEST(scninit_script_no_warriors) {
  Saved saved;
  std::string fit = scriptFit("NumWarriors", "ABLibraries", "ul NumWarriors = 0\r\n");
  runScript(worldDir("script_no_warriors", fit));
  EXPECT(script.result == 0 && !script.table && script.numWarriors == 0);
  EXPECT(!reported(" Could not open Brain Parameter File "));
  reports.clear();
  fit = scriptFit("BrainParameterFile", "ABLibraries", "st BrainParameterFile = \"absent\"\r\n");
  const size_t at = fit.find("uc CaptureChance = 3");
  fit.replace(at, std::strlen("uc CaptureChance = 3"), "uc CaptureChance = 5");
  runScript(worldDir("script_no_params", fit));
  EXPECT(reported(" Could not open Brain Parameter File ") && script.result == 0 && script.pilots[2].brain);
  EXPECT(script.captureChance == 2);
}

namespace {
// A mission for F: D's (worldFit), then these blocks.
std::string partsFit(const std::string& more) {
  std::string text = worldFit();
  text.resize(text.size() - std::strlen("FITend\r\n"));
  return text + more + "FITend\r\n";
}

std::string partBlock(int32_t i, const std::string& more) {
  return "[Part" + std::to_string(i) +
         "]\r\nul ObjectNumber = 5\r\nul ControlType = 2\r\nul ControlDataType = 1\r\nst ObjectProfile = \"NONE\"\r\n"
         "ul Pilot = 1\r\nf PositionX = 10\r\nf PositionY = 20\r\nf PositionZ = -1\r\nf Rotation = 45\r\n"
         "ul Gesture = 2\r\nf Velocity = 3\r\nl Active = 1\r\nl Exists = 1\r\nc MyIcon = 4\r\n" + more;
}

// What F made.
struct PartsRun {
  int32_t numParts;
  bool table, manager;
  int32_t trains;
  float influenceRadius;
  ScenarioPart part[4];
  bool objects;
};
PartsRun partsRun;

// F on a mission folder (an empty object file: no object can be made, each part's createPartObject a Fatal answered
// ignore); what it made noted, then let go as Scenario::destroy does (0x00736a50).
void runParts(const std::string& dir) {
  partsRun = {};
  runWorld(dir, nullptr, [](Scenario* s, ScenarioInitState&) {
    s->initParts();
    partsRun.numParts = s->numParts, partsRun.table = s->parts != nullptr, partsRun.manager = trainManager != nullptr;
    partsRun.trains = trainManager != nullptr ? trainManager->count : 0;
    partsRun.influenceRadius = InfluenceRadius;
    for (int32_t i = 0; i < 4 && s->parts != nullptr && i <= s->numParts; i++) {
      partsRun.part[i] = s->parts[i];
      partsRun.objects |= s->parts[i].object != nullptr;
    }
    if (trainManager != nullptr) {
      trainManager->destroy();
      delete trainManager;
      trainManager = nullptr;
    }
    if (s->parts != nullptr) heapObjectDelete(systemHeap, s->parts);
    s->parts = nullptr;
  });
}
}  // namespace

// Parts whose objects can't be made, named by the trains, carriers and buses, and part numbers past the table: each
// Asserted and skipped (the original reads the class through 0 or past the table: docs/scenario.md); the parts'
// keys read (TeamId 0 and 2 the player's, 1 the Clans', 7 the Fatal; CommanderId as an l line; PaintScheme and
// Captureable there and not).
TEST(scninit_parts_no_objects) {
  Saved saved;
  const std::string more =
      "[Parts]\r\nul NumParts = 3\r\n" + partBlock(1, "c TeamID = 2\r\nc CommanderID = 0\r\nl PaintScheme = 3\r\n") +
      partBlock(2, "c TeamID = 1\r\nl CommanderID = 1\r\nb Captureable = TRUE\r\n") +
      partBlock(3, "c TeamID = 7\r\nc CommanderID = 2\r\n") +
      "[Trains]\r\nl NumTrains = 2\r\n[Train0]\r\nl NumCars = 2\r\nl Car0 = 1\r\nl Car1 = 99\r\n"
      "[Train1]\r\nl NumCars = 0\r\n"
      "[Elemental Carriers]\r\nl Carriers = 2\r\n[ECarrier0]\r\nl Carrier = 2\r\nl Elemental0 = 3\r\nl Elemental1 = 99\r\n"
      "[ECarrier1]\r\nl Carrier = 99\r\nl Elemental0 = 1\r\n"
      "[BusBlock]\r\nl Buses = 2\r\n[Bus0]\r\nl Bus = 3\r\nl Passenger0 = 1\r\n[Bus1]\r\nl Bus = 99\r\n";
  runParts(worldDir("parts_no_objects", partsFit(more)));
  EXPECT(partsRun.table && partsRun.numParts == 3 && !partsRun.objects && partsRun.influenceRadius == -1.0f);
  EXPECT(partsRun.manager && partsRun.trains == 2);
  const ScenarioPart* p = partsRun.part;
  EXPECT(p[1].objectNumber == 5 && p[1].team == 2 && p[1].alignment == 1 && p[1].commanderId == 0);
  EXPECT(p[1].paintScheme == 3 && p[1].unitNumber == 0 && p[1].velocity == 3.0f && p[1].field38 == 4);
  EXPECT(p[2].team == 1 && p[2].alignment == -1 && p[2].commanderId == 1 && p[2].paintScheme == -1);
  EXPECT(p[2].unitNumber == 1 && p[3].team == 7 && p[3].commanderId == 2);
  EXPECT(std::strcmp(p[1].profile, "NONE") == 0 && p[1].warriorIndex == 1 && p[1].awake == 1 && p[1].onMap == 1);
  for (const char* text : {"Couldnt create object number 5", " Bad TeamId for Part ", "Illegal part number for train car",
                           " Need at least one car in train...", "Illegal carrier object", "Illegal elemental object",
                           "Illegal part number for elemental carrier", "Illegal bus object"})
    EXPECT(reported(text));
  EXPECT(!reported(" Could not find CommanderId in PartNumber Block ") && !reported("Illegal passenger"));
}

// No parts (NumParts 0, or no [Parts] block): no table, and the trains, carriers and buses that name parts find no
// objects.
TEST(scninit_parts_none) {
  Saved saved;
  for (int32_t k = 0; k < 2; k++) {
    reports.clear();
    const std::string more = std::string(k == 0 ? "[Parts]\r\nul NumParts = 0\r\n" : "") +
                             "[Trains]\r\nl NumTrains = 1\r\n[Train0]\r\nl NumCars = 1\r\nl Car0 = 0\r\n"
                             "[Elemental Carriers]\r\nl Carriers = 1\r\n[ECarrier0]\r\nl Carrier = 0\r\nl Elemental0 = 0\r\n"
                             "[BusBlock]\r\nl Buses = 1\r\n[Bus0]\r\nl Bus = 0\r\nl Passenger0 = 0\r\n";
    runParts(worldDir("parts_none", partsFit(more)));
    EXPECT(!partsRun.table && partsRun.numParts == 0 && partsRun.manager && partsRun.trains == 1);
    EXPECT(reported(" Could not find Parts Block ") == (k == 1) && reported("Illegal carrier object"));
    EXPECT(reported("Illegal bus object") && !reported("Couldnt create object number"));
  }
}

namespace {
// What G made, and its result.
struct FinishRun {
  int32_t result, numObjectives, timeLimit, turnsB, noise, noiseOdds, endTurn;
  bool table, fileOpen, gameSysOpen, eye;
  uint8_t output;
  ScenarioObjective objectives[SCENARIO_MAX_OBJECTIVES];
};
FinishRun finishRun;
std::function<void(Scenario*)> beforeFinish, afterFinish;

// F then G on a mission folder (F's objects never made: the groups' mates name parts with none); what G made noted,
// then let go as Scenario::destroy does (0x00736a50).
void runFinish(const std::string& dir) {
  finishRun = {};
  runWorld(dir, nullptr, [](Scenario* s, ScenarioInitState& state) {
    s->initParts();
    events.scenario = s;
    if (beforeFinish) beforeFinish(s);
    finishRun.result = s->initFinish(state);
    if (afterFinish) afterFinish(s);
    finishRun.numObjectives = s->numObjectives, finishRun.table = s->objectives != nullptr;
    finishRun.timeLimit = s->timeLimit, finishRun.turnsB = s->turnsB, finishRun.noise = s->noise;
    finishRun.noiseOdds = s->noiseOdds, finishRun.endTurn = events.scenarioEndTurn, finishRun.output = s->output;
    finishRun.fileOpen = s->scenarioFile != nullptr, finishRun.gameSysOpen = state.gameSys != nullptr;
    finishRun.eye = eye != nullptr;
    if (s->objectives != nullptr) {
      std::memcpy(finishRun.objectives, s->objectives, sizeof finishRun.objectives);
      systemHeap->free(s->objectives);
      s->objectives = nullptr;
    }
    if (trainManager != nullptr) {
      trainManager->destroy();
      delete trainManager;
      trainManager = nullptr;
    }
    if (s->parts != nullptr) heapObjectDelete(systemHeap, s->parts);
    s->parts = nullptr;
  });
  beforeFinish = afterFinish = nullptr;
}

std::string objectiveBlock(int32_t i) {
  return "[Objective" + std::to_string(i) + "]\r\nst Name = \"goal " + std::to_string(i) +
         "\"\r\nul Type = 1\r\nf TimeLeft = 30\r\nul Status = 2\r\nl Points = " + std::to_string(i * 10) + "\r\n";
}
}  // namespace

// Eleven objectives: Asserted (" Too Many Objectives "), the nine the block holds read and the two past it read and
// let go (the original writes them past its block: docs/fixes.md); the scenario's file and the game's system file
// closed, the clock and the turns set.
TEST(scninit_finish_objectives_past_nine) {
  Saved saved;
  std::string more = "[Objectives]\r\nul NumObjectives = 11\r\n";
  for (int32_t i = 0; i < 11; i++) more += objectiveBlock(i);
  runFinish(worldDir("finish_objectives", partsFit(more + "[Output]\r\nl Kind = 1\r\n")));
  EXPECT(reported(" Too Many Objectives ") && finishRun.result == 0 && finishRun.table);
  EXPECT(finishRun.numObjectives == 11 && finishRun.timeLimit == -1);
  for (int32_t i = 0; i < SCENARIO_MAX_OBJECTIVES; i++) {
    const ScenarioObjective& o = finishRun.objectives[i];
    EXPECT(std::string(o.name) == "goal " + std::to_string(i) && o.type == 1 && o.status == 2);
    EXPECT(o.resource == i * 10 && o.timer == 30.0f && o.radius == 0.0f && o.x == -99.0f && o.z == -99.0f);
  }
  EXPECT(!finishRun.fileOpen && !finishRun.gameSysOpen && finishRun.output == 1);
  EXPECT(finishRun.turnsB == 10 && finishRun.noise == 1 && finishRun.noiseOdds == 100 && finishRun.endTurn == -1);
}

// No objectives block, groups whose mates name parts with no object, none, past the table and below 0, a group
// with no Mates (Asserted, the last group's kept), and no Output block: G goes to its end.
TEST(scninit_finish_no_objectives_or_objects) {
  Saved saved;
  const std::string more = std::string("[Parts]\r\nul NumParts = 1\r\n") + partBlock(1, "") +
                           "[Commander0Group:0]\r\nl[12] Mates = 1, 0, 99, -4, 2, 0, 0, 0, 0, 0, 0, 0\r\n"
                           "[Commander0Group:1]\r\nl Other = 1\r\n"
                           "[Commander1Group:0]\r\nl[12] Mates = 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1\r\n";
  runFinish(worldDir("finish_no_objectives", partsFit(more)));
  EXPECT(reported(" Could not find Objective Block ") && reported(" Could not find numObjectives in Objective Block "));
  EXPECT(reported(" could not find Mates in Group in Scenario File "));
  EXPECT(finishRun.result == 0 && !finishRun.table && finishRun.numObjectives == 0 && finishRun.output == 0);
  EXPECT(!finishRun.fileOpen && !finishRun.gameSysOpen && currentCreatorPart == 0);
}

// A network game with no clan team, a commander gone, no HomeCommander and no cameras: each passed over (the
// original reads through 0: docs/fixes.md); the check-in sent to the server, the chat callback set.
TEST(scninit_finish_network_without_teams) {
  Saved saved;
  static MultiPlayer net;
  static uint8_t message[0x20];
  net = MultiPlayer{};
  std::memset(message, 0xcd, sizeof message);
  net.messageBuffer = message, net.localPlayer = 3, net.localTeam = 1;
  SessionManager& manager = testSessionClear();
  net.sessionManager = &manager;
  const int32_t held = manager.x58->count;
  static Team* clan;
  static Commander* second;
  static Commander* home;
  static CameraList* cameras;
  beforeFinish = [](Scenario*) {
    events.MPlayer = &net;
    clan = clanTeam, second = CommanderTable[1], home = HomeCommander, cameras = cameraList;
    clanTeam = nullptr, CommanderTable[1] = nullptr, HomeCommander = nullptr, cameraList = nullptr;
  };
  afterFinish = [](Scenario*) {
    events.MPlayer = nullptr;
    clanTeam = clan, CommanderTable[1] = second, HomeCommander = home, cameraList = cameras;
  };
  const std::string more = "[Objectives]\r\nul NumObjectives = 2\r\nul NumInnerSphereObjectives = 1\r\n"
                           "ul NumClanObjectives = 1\r\n" + objectiveBlock(0) + objectiveBlock(1) +
                           "[Commander:1]\r\nl NumSmallStrikes = 4\r\n";
  runFinish(worldDir("finish_network", partsFit(more)));
  EXPECT(finishRun.result == 0 && finishRun.table && !finishRun.eye && manager.x58->count == held + 1);
  const FIDPMessage* sent = manager.x58->head->message;
  for (FIDPMsgLink* at = manager.x58->head; at; at = at->next) sent = at->message;
  EXPECT(sent->dataSize == 10 && std::memcmp(sent->buffer, message, 10) == 0);
  EXPECT(net.chatCallback != nullptr && message[0] == 0x0f && message[1] == 0x10 && message[8] == 3 && message[9] == 1);
  EXPECT(message[2] == 0 && message[7] == 0 && message[10] == 0xcd);
  EXPECT(!reported(" Incorrect # of objectives "));
}

// The check-in with no message buffer: nothing sent (the original writes through 0: docs/fixes.md); the server's
// handed to its own handler with the player's id.
TEST(scninit_finish_check_in) {
  Saved saved;
  static uint32_t from;
  static int32_t handled;
  handled = 0, from = 0;
  multiPlayerHooks.handleAppPlayerCheckIn = [](uint32_t id, const void*) { from = id, handled++; };
  MultiPlayer net;
  net.sessionManager = &testSessionPlayers({77}, 77);
  const int32_t held = testSessionManager().x58->count;
  net.isServer = 1;
  EXPECT(net.sendPlayerCheckIn() == 0 && handled == 0);
  uint8_t message[10] = {};
  net.messageBuffer = message;
  EXPECT(net.sendPlayerCheckIn() == 0 && handled == 1 && from == 77 && message[0] == 0x0f && message[1] == 0x10);
  EXPECT(testSessionManager().x58->count == held);
  net.isServer = 0;
  EXPECT(net.sendPlayerCheckIn() == 0 && handled == 1 && testSessionManager().x58->count == held + 1);
  net.sessionManager = nullptr;  // (no session manager: nothing sent, docs/fixes.md)
  EXPECT(net.sendPlayerCheckIn() == 0 && handled == 1 && testSessionManager().x58->count == held + 1);
}
