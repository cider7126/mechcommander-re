#pragma once
// mission\Scenario: the original's L:\mcx\mission\Scenario.cpp, the global scenario at 0x00809404. docs/scenario.md.
#include <cstdint>

#include "Lib/Cident.h"


class MechWarrior;
class GameObject;
class Mover;
class ObjectQueue;
class Palette;
class aObject;

// An objective (0x70 bytes); its status holds 0xffffd8f1 while the slot is free (0x738046).
struct ScenarioObjective {
  char name[0x50];     // +0x00 (setupBonus's text)
  uint32_t type;       // +0x50
  float timer;         // +0x54 seconds, 0 for none
  uint32_t status;     // +0x58
  float x, y, z;       // +0x5c, +0x60, +0x64
  int32_t resource;    // +0x68 resource points
  float radius;        // +0x6c
};
static_assert(sizeof(ScenarioObjective) == 0x70, "ScenarioObjective");

// An area (0x10 bytes): its flag (+0xc) 0 for a circle, 1 for a box.
struct ScenarioArea {
  float x, y, z;       // +0x00, +0x04, +0x08
  uint8_t shape;       // +0x0c
  uint8_t pad[3];
};
static_assert(sizeof(ScenarioArea) == 0x10, "ScenarioArea");

// 0x58 bytes in the original.
struct ScenarioPart {
  GameObject* object;   // +0x00
  int32_t objectNumber; // +0x04 the object type createObject makes it from
  int32_t paintScheme;  // +0x08 its appearance's paint scheme (-1: its pilot's, +0x1c)
  int32_t awake;        // +0x0c
  int32_t onMap;        // +0x10 0: held back on scenarioObjectList
  int32_t destroyed;    // +0x14 not 0: createPartObject does nothing
  float x, y, z;        // +0x18
  float velocity;       // +0x24 a train's first car's: the train's speed
  float rotation;       // +0x28 degrees about the vertical
  int32_t gesture;      // +0x2c
  int8_t alignment;     // +0x30 -1 the Clans
  int8_t team;          // +0x31 0 Inner Sphere, 1 Clan, 2 allied
  int8_t pad32[2];
  int32_t commanderId;  // +0x34
  int32_t field38;      // +0x38
  int32_t controlType;  // +0x3c
  int32_t controlData;  // +0x40
  char profile[12];     // +0x44 its profile's name in profilePath, or NONE
  int32_t warriorIndex; // +0x50 its pilot's place in Scenario::warriors
  int32_t unitNumber;   // +0x54 a mech's captureable (+0x940)
};

constexpr uint32_t SCENARIO_FREE_OBJECTIVE = 0xffffd8f1;
constexpr int32_t SCENARIO_BAD_INDEX = int32_t(0xfaaf000c);
constexpr int32_t SCENARIO_MAX_OBJECTIVES = 9;

// What Scenario reads of the world that isn't ported: the network game (MPlayer, 0x007a9e2c) and the clock.
// The global scenario's (events.scenario, 0x00809404) pilots: +0x218 and +0x214, the hook's default.
MechWarrior** scenarioWarriors(int32_t* count);

void networkSendEndScenario(uint32_t to, int32_t result);
void networkProcessReceiveList();
void networkUpdateClients();
void networkAddToMoverRoster(Mover* mover);
void networkAddToPlayerMoverRoster(int32_t player, Mover* mover);
void networkAddToLocalMovers(Mover* mover);
struct ScenarioHooks {
  // +0x218, +0x214
  MechWarrior** (*warriors)(int32_t* count) = ::scenarioWarriors;  // reads Scenario +0x218, +0x214
  uint32_t (*timeGetTime)() = nullptr;            // __imp__timeGetTime (0x0077a304)
  void (*processReceiveList)() = networkProcessReceiveList;  // MultiPlayer::processReceiveList 0x006065e0; a test seam
  void (*updateClients)() = networkUpdateClients;            // MultiPlayer::updateClients 0x00608510; a test seam
  void (*sendEndScenario)(uint32_t code, int32_t result) = networkSendEndScenario;  // MultiPlayer::sendEndScenario 0x00607150; a test seam
  // test seams: MultiPlayer::addToMoverRoster 0x006059c0, addToPlayerMoverRoster 0x00605a20, addToLocalMovers 0x00605960
  void (*addToMoverRoster)(Mover* mover) = networkAddToMoverRoster;
  void (*addToPlayerMoverRoster)(int32_t player, Mover* mover) = networkAddToPlayerMoverRoster;
  void (*addToLocalMovers)(Mover* mover) = networkAddToLocalMovers;
};
extern ScenarioHooks scenarioHooks;

extern int32_t GameDifficulty;        // 0x007a5510 0 easy, 2 hard
extern int32_t globalPlayerSkills[2];  // 0x00808fd0 the player's skill percent at difficulty 0 and 2
extern int32_t globalEnemySkills[2];   // 0x00808c9c the enemy's
// MCX.EXE 2.99.7.2601 @ 0x0072fc60 ?applyDifficultySkill@@YAMMH@Z (applyDifficultySkill)
float applyDifficultySkill(float skill, int32_t isPlayer);
extern int32_t globalPlayerWeapons[2];    // 0x00808c90
extern int32_t globalEnemyWeapons[2];     // 0x00808fc8
extern int32_t globalSalvageModifier[2];  // 0x008093e4
extern float MaxVisualRadius;             // 0x008093fc
extern int32_t drawRevealedTacMap;        // 0x00809424
// MCX.EXE 2.99.7.2601 @ 0x0072fd00 ?applyDifficultyWeapon@@YAMMH@Z (applyDifficultyWeapon)
float applyDifficultyWeapon(float damage, int32_t isPlayer);
class FitIniFile;
// MCX.EXE 2.99.7.2601 @ 0x0072fe10 ?InitDifficultySettings@@YAXPAVFitIniFile@@@Z (InitDifficultySettings)
void InitDifficultySettings(FitIniFile* gameSystemFile);
extern float minFrameLength;          // 0x007a1c28
extern uint32_t MissionStartTime;     // 0x008093f0
extern float runningTime;             // 0x008093f4
extern int32_t collisionSwitch;       // 0x007a1c34
extern int32_t maxDeployTonnage;      // 0x008080ac
extern int32_t curDeployTonnage;      // 0x008080a8
extern uint8_t footPrints;            // 0x007a1c44
extern int32_t tonnageDivisor;        // 0x007a1c48
extern int32_t resourcesPerTonDivided;  // 0x007a1c4c
extern void* thisInstance;            // 0x007aaedc
extern int32_t endingScenario;        // 0x0080944c
extern uint8_t* waypointMarkers;      // 0x00809440
extern char missionPath[80];          // 0x0079433c system.cfg's missionPath ("data\missions\")
extern char missionAppName[0x400];     // 0x00808fe0
extern float InfluenceRadius;           // 0x007a1c30
extern float InfluenceTime;             // 0x00809414

class FitIniFile;
// Scenario::init's locals the sections share: the GameSys.fit name (-0x74) and the open file (-0x9e0).
struct ScenarioInitState {
  FullPathFileName gameSysName;
  FitIniFile* gameSys = nullptr;
  FullPathFileName missionName;  // ebp-0xd8
  FullPathFileName shapePath;    // ebp-0x594
  FullPathFileName scriptName;   // ebp-0x12c
};

class Scenario {
 public:
  FitIniFile* scenarioFile = nullptr;  // +0x000 the mission's .fit, open while it loads
  uint32_t cameraHeapSize = 0;         // +0x00c
  char cameraFileName[0x50] = {};      // +0x010
  uint32_t objectHeapSize = 0;         // +0x060
  uint32_t objectTypeHeapSize = 0;     // +0x064
  uint32_t numObjects = 0;             // +0x068
  char objectFileName[0x50] = {};      // +0x06c
  uint32_t spriteHeapSize = 0;         // +0x0bc
  char spriteFileName[0x50] = {};      // +0x0c0
  char terrainFileName[0x50] = {};     // +0x110
  char scenarioScript[0x50] = {};      // +0x160
  int32_t scriptHandle = 0;            // +0x1b0 its ABL module handle
  uint32_t module = 0;                 // +0x1b4 the mission's ABL module
  uint32_t moduleParams = 0;           // +0x1b8 its parameters
  uint32_t multiplayHandler = 0;       // +0x1bc the function that answers a network message
  char paletteName[0x50] = {};         // +0x1c0
  Palette* savedPalette = nullptr;     // +0x210 the palette held while the mission's is up
  int32_t numWarriors = 0;             // +0x214
  MechWarrior** warriors = nullptr;    // +0x218 (read from index 1)
  uint8_t captureChance = 0;           // +0x21c
  int32_t numParts = 0;                // +0x220
  ScenarioPart* parts = nullptr;       // +0x224
  int32_t numAreas = 0;                // +0x230
  ScenarioArea* areas = nullptr;       // +0x234
  int32_t field238 = 0;                // +0x238
  ObjectQueue* scenarioObjectList = nullptr;  // +0x23c the parts a script makes
  int32_t numObjectives = 0;           // +0x240
  uint32_t duration = 0;               // +0x244
  ScenarioObjective* objectives = nullptr;  // +0x248
  int32_t numLargeStrikes = 0;         // +0x24c
  int32_t numSmallStrikes = 0;         // +0x250
  int32_t numSensorStrikes = 0;        // +0x254
  int32_t numCameraStrikes = 0;        // +0x258
  uint8_t musicTune = 0;               // +0x25c
  uint8_t* sensorShapes[6] = {};       // +0x260
  float sightRange = 0;                // +0x278
  float field27c = 0;                  // +0x27c (the weapons' fire reveals this far about the shooter)
  float maxWeaponRange = 0;            // +0x280
  float baseSensorRange = 0;           // +0x284
  uint8_t alwaysRevealed = 0;          // +0x288
  uint8_t godMode = 0;                 // +0x289
  uint8_t output = 0;                  // +0x28a
  float cycleLength = 0;               // +0x28c
  int32_t timeLimit = 0;               // +0x290 seconds
  int32_t timeWarningA = 0;            // +0x294
  int32_t timeWarningB = 0;            // +0x298
  int32_t noise = 0;                   // +0x29c
  int32_t noiseOdds = 0;               // +0x2a0
  int32_t turnsA = 0;                  // +0x2a4
  int32_t turnsB = 0;                  // +0x2a8

  // MCX.EXE 2.99.7.2601 @ 0x0072ff50 ?init@Scenario@@QAEJPAD0@Z (Scenario::init)
  int32_t init(char* missionName, char* arg2);
  // Scenario::init 0x0072ff50..0x0073031d
  void initPrelude();
  // Scenario::init 0x0073031d..0x00730bb3
  void initGameSystem(ScenarioInitState& state);
  // Scenario::init 0x00730bb3..0x00731b55
  void initMissionFile(ScenarioInitState& state, const char* missionName);
  // Scenario::init 0x00731b55..0x00732b6f
  int32_t initWorldSystems(ScenarioInitState& state);
  // Scenario::init 0x00732b6f..0x007335eb
  void initTerrain(const char* terrainName);
  // Scenario::init 0x007335eb..0x007345a7
  int32_t initScript(ScenarioInitState& state);
  // Scenario::init 0x007345a7..0x00735822
  void initParts();
  // Scenario::init 0x00735822..0x007367ae
  int32_t initFinish(ScenarioInitState& state);
  // MCX.EXE 2.99.7.2601 @ 0x0072fa10 ?update@Scenario@@QAEJXZ (Scenario::update)
  int32_t update();
  // MCX.EXE 2.99.7.2601 @ 0x0072fc30 ?render@Scenario@@QAEJPAVaObject@@@Z (Scenario::render)
  int32_t render(aObject* window);
  // MCX.EXE 2.99.7.2601 @ 0x007368b0 ?run@Scenario@@QAEJXZ (Scenario::run)
  int32_t run();
  // MCX.EXE 2.99.7.2601 @ 0x00736a50 ?destroy@Scenario@@QAEXXZ (Scenario::destroy)
  void destroy();
  // MCX.EXE 2.99.7.2601 @ 0x007370f0 ?destroyWarriors@Scenario@@QAEXXZ (Scenario::destroyWarriors)
  void destroyWarriors();
  // MCX.EXE 2.99.7.2601 @ 0x007371b0 ?createPartObject@Scenario@@QAEXJ@Z (Scenario::createPartObject)
  void createPartObject(int32_t part);
  // MCX.EXE 2.99.7.2601 @ 0x007379d0 ?createScenarioObject@Scenario@@QAEXJ@Z (Scenario::createScenarioObject)
  void createScenarioObject(int32_t partId);
  // MCX.EXE 2.99.7.2601 @ 0x00737bf0 ?destroyPartObject@Scenario@@QAEXJ@Z (Scenario::destroyPartObject)
  void destroyPartObject(int32_t part);
  // MCX.EXE 2.99.7.2601 @ 0x00737c60 ?objectInArea@Scenario@@QAEHPAVGameObject@@J@Z (Scenario::objectInArea)
  int32_t objectInArea(GameObject* object, int32_t area);
  // MCX.EXE 2.99.7.2601 @ 0x00737d60 ?startObjectiveTimers@Scenario@@QAEXXZ (Scenario::startObjectiveTimers)
  void startObjectiveTimers();
  // MCX.EXE 2.99.7.2601 @ 0x00737dc0 ?setObjectiveTimer@Scenario@@QAEJJM@Z (Scenario::setObjectiveTimer)
  int32_t setObjectiveTimer(int32_t objective, float milliseconds);
  // MCX.EXE 2.99.7.2601 @ 0x00737e20 ?checkObjectiveTimer@Scenario@@QAEMJ@Z (Scenario::checkObjectiveTimer)
  float checkObjectiveTimer(int32_t objective);
  // MCX.EXE 2.99.7.2601 @ 0x00737eb0 ?setObjectiveStatus@Scenario@@QAEJJK@Z (Scenario::setObjectiveStatus)
  int32_t setObjectiveStatus(int32_t objective, uint32_t status);
  // MCX.EXE 2.99.7.2601 @ 0x00737ef0 ?checkObjectiveStatus@Scenario@@QAEKJ@Z (Scenario::checkObjectiveStatus)
  uint32_t checkObjectiveStatus(int32_t objective);
  // MCX.EXE 2.99.7.2601 @ 0x00737f30 ?setObjectiveType@Scenario@@QAEJJK@Z (Scenario::setObjectiveType)
  int32_t setObjectiveType(int32_t objective, uint32_t type);
  // MCX.EXE 2.99.7.2601 @ 0x00737f70 ?checkObjectiveType@Scenario@@QAEKJ@Z (Scenario::checkObjectiveType)
  uint32_t checkObjectiveType(int32_t objective);
  // MCX.EXE 2.99.7.2601 @ 0x00737fb0 ?setObjectivePos@Scenario@@QAEXJMMM@Z (Scenario::setObjectivePos)
  void setObjectivePos(int32_t objective, float x, float y, float z);
  // MCX.EXE 2.99.7.2601 @ 0x00737ff0 ?getResourcePoints@Scenario@@QAEJXZ (Scenario::getResourcePoints)
  int32_t getResourcePoints();
  // MCX.EXE 2.99.7.2601 @ 0x00738030 ?setupBonus@Scenario@@QAEXXZ (Scenario::setupBonus)
  void setupBonus();
  // MCX.EXE 2.99.7.2601 @ 0x00738100 ?handleMultiplayMessage@Scenario@@QAEXJJ@Z (Scenario::handleMultiplayMessage)
  void handleMultiplayMessage(int32_t code, int32_t param);
  // MCX.EXE 2.99.7.2601 @ 0x00738150 ?checkAnyoneInCombat@Scenario@@QAEXXZ (Scenario::checkAnyoneInCombat)
  void checkAnyoneInCombat();
};
