// Scenario::init (0x0072ff50..0x007367ae), the original's L:\mcx\mission\Scenario.cpp, in sections (docs/scenario.md,
// "Loading a mission").
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

#include "Lib/Cident.h"
#include "Lib/File.h"
#include "Lib/Heap.h"
#include "Lib/Inifile.h"
#include "Appear/apprtype.h"
#include "Camera/camera.h"
#include "Camera/camlist.h"
#include "Color/Color.h"
#include "Engine/celement.h"
#include "Engine/ceglist.h"
#include "Engine/crater.h"
#include "Lib/Packet.h"
#include "Lib/aError.h"
#include "Object/artlry.h"
#include "Object/cmponent.h"
#include "Object/collsn.h"
#include "Object/contact.h"
#include "Object/comndr.h"
#include "Object/elemntl.h"
#include "Object/fire.h"
#include "Object/gvehicl.h"
#include "Object/mech.h"
#include "Object/mover.h"
#include "Object/object.h"
#include "Object/objque.h"
#include "Object/objtype.h"
#include "Object/smokmgr.h"
#include "Object/team.h"
#include "Object/train.h"
#include "Object/warrior.h"
#include "Sound/soundsys.h"
#include "Terrain/terrain.h"
#include "Terrain/terrmap.h"
#include "abl/ablgame.h"
#include "Vfx/sprites.h"
#include "abl/ablgen.h"
#include "ai/move.h"
#include "crt/ftol.h"
#include "crt/splitpath.h"
#include "crt/x87.h"
#include "gui/asystem.h"
#include "gui/atextbox.h"
#include "gui/display.h"
#include "gui/events.h"
#include "main.h"
#include "mission/scenario.h"
#include "network/multplyr.h"
#include "sprite/mactor.h"
#include "sprite/sprtmgr.h"

char missionPath[80] = "data\\missions\\";
char missionAppName[0x400];  // 0x00808fe0
float InfluenceRadius = -1.0f;  // 0x007a1c30
float InfluenceTime = 0.0f;     // 0x00809414

// MCX.EXE 2.99.7.2601 @ 0x0072ff50 ?init@Scenario@@QAEJPAD0@Z (Scenario::init)
int32_t Scenario::init(char* missionName, char* terrainName) {
  ScenarioInitState state;
  initPrelude();
  initGameSystem(state);
  initMissionFile(state, missionName);
  if (const int32_t result = initWorldSystems(state); result != 0) return result;
  initTerrain(terrainName);
  if (const int32_t result = initScript(state); result != 0) return result;
  initParts();
  return initFinish(state);
}

// Scenario::init 0x0072ff50..0x0073031d.
void Scenario::initPrelude() {
  TacOrderQueuePos = 0;
  NumCameraDrones = 0;
  {
    FullPathFileName name;
    name.init(shapesPath, "connect", ".shp");
    File file;
    if (file.open(name, READ, 0x32) == 0) {
      connectShape = static_cast<uint8_t*>(std::malloc(file.fileSize()));
      if (connectShape != nullptr) file.read(connectShape, int32_t(file.fileSize()));
      file.close();
    }
  }
  {
    FullPathFileName name;
    name.init(shapesPath, "waypoints", ".shp");
    File file;
    if (file.open(name, READ, 0x32) == 0) {
      // FIX (A): docs/fixes.md (Scenario::initPrelude).
      ::operator delete(waypointMarkers);
      waypointMarkers = static_cast<uint8_t*>(::operator new(file.fileSize(), std::nothrow));
      if (waypointMarkers != nullptr) file.read(waypointMarkers, int32_t(file.fileSize()));
      file.close();
    }
  }
  ABLi_init(AblSymbolTableHeapSize, AblStackHeapSize, AblCodeHeapSize, AblRunTimeStackSize,
            AblMaxCodeBlockSize, AblMaxRegisteredModules, AblMaxStaticVariables,
            ABLDebuggerPrintCallback, 0, 0, 0);
  events.turn = 0;
  field238 = 0;
  ObjectQueue* queue = new (std::nothrow) ObjectQueue;
  if (queue != nullptr) {
    queue->tail = nullptr;
    queue->head = nullptr;
    ObjectQueueNode* list = queue->head;
    while (list != nullptr && !(*list == DEFAULT_LIST_ID)) list = list->next;
    if (list == nullptr) {
      list = new (std::nothrow) ObjectQueueNode(DEFAULT_LIST_ID);
      if (list != nullptr) queue->addList(list);
    }
    queue->tail = list;
    queue->head = queue->tail;
  }
  scenarioObjectList = queue;
  std::memset(createdPartRoster, 0, sizeof createdPartRoster);
  currentCreatorPart = 0;
  UpdateDisplay(0, 1, 100, 1, 0);
  soundSystem->playStaticNoise();
}

// Scenario::init 0x0073031d..0x00730bb3: GameSys.fit, left open in state for the later sections.
void Scenario::initGameSystem(ScenarioInitState& state) {
  state.gameSysName.init(missionPath, "gamesys", ".fit");
  FitIniFile* const f = new FitIniFile;
  state.gameSys = f;
  if (f == nullptr) Fatal(0xfaaf0001, " Game System File ");
  int32_t result = f->open(state.gameSysName, READ, 0x32);
  auto check = [&result](const char* message) { Assert(result == 0, uint32_t(result), message); };
  check(" Could not open GameSys.Fit file ");
  result = f->seekBlock("General");
  check(" Could not find General Block in GameSys ");
  result = f->readIdFloat("MaxVisualRange", sightRange);
  check(" Could not find MaxVisualRange in GameSys ");
  MaxVisualRadius = float(double(sightRange) * 1.4142);
  result = f->readIdFloat("FireVisualRange", field27c);
  check(" Could not find FireVisualRange in GameSys ");
  result = f->readIdFloat("MaxWeaponRange", maxWeaponRange);
  check(" Could not find MaxWeaponRange in GameSys ");
  result = f->readIdFloatArray("WeaponRange", WeaponRange, 3);
  check(" Could not find WeaponRange in GameSys ");
  result = f->readIdFloat("DefaultAttackRange", DefaultAttackRange);
  if (result != 0) DefaultAttackRange = 75.0f;
  result = f->readIdFloat("BaseSensorRange", baseSensorRange);
  check(" Could not find BaseSensorRange in GameSys ");
  result = f->readIdLongArray("VisualRangeTable", visualRangeTable, 0x100);
  check(" Could not find Visual Range Table ");
  UpdateDisplay(0, 1, 30, 1, 2);
  if (MasterComponentList == nullptr) {
    FullPathFileName name;
    name.init(objectPath, "compbas", ".csv");
    result = initMasterComponentListEXCEL(
        name, 0xff, x87Result(float(double(sightRange) / double(maxWeaponRange)), sightRange, maxWeaponRange),
        baseSensorRange);
    check(" Could not load compBas.csv ");
  }
  result = f->readIdUChar("AlwaysRevealed", alwaysRevealed);
  check(" Could not find AlwaysRevealed in GameSys ");
  result = f->readIdUChar("GodMode", godMode);
  if (result != 0) godMode = 0;
  result = f->readIdUChar("AlwaysDraw", forceAlways);
  if (result != 0) forceAlways = 0;
  uint8_t revealTacMap = 0;
  result = f->readIdUChar("RevealTacMap", revealTacMap);
  if (result != 0) revealTacMap = 0;
  drawRevealedTacMap = revealTacMap;
  result = f->readIdUChar("FootPrints", footPrints);
  if (result != 0) footPrints = 1;
  result = f->readIdLong("BonusTonnageDivisor", tonnageDivisor);
  check(" No Tonnage divisor in GameSys ");
  result = f->readIdLong("BonusPointsPerTon", resourcesPerTonDivided);
  check(" No Bonus points per Ton in GameSys ");
  InitDifficultySettings(f);
  result = loadMoverGameSystem(f, sightRange);
  check(" could not load Mover System in GameSys ");
  result = loadMultiplayerGameSystem(f);
  check(" could not load Multiplayer System in GameSys ");
  result = loadMechGameSystem(f);
  check(" could not load Mech System in GameSys ");
  if (GameDifficulty == 0) MechSalvageChance = globalSalvageModifier[0];
  else if (GameDifficulty == 2) MechSalvageChance = globalSalvageModifier[1];
  result = loadGroundVehicleGameSystem(f);
  check(" could not load Ground Vehicle System in GameSys ");
  result = loadElementalGameSystem(f);
  check(" could not load Elemental System in GameSys ");
  result = f->seekBlock("Mine");
  check(" Could not find Mine Block in GameSys ");
  result = f->readIdFloat("BaseDamage", MineDamage);
  check(" Could not find Damage variable in Mine Block in GameSys ");
  result = f->readIdFloat("SplashDamage", MineSplashDamage);
  check(" Could not find Splash Damage variable in Mine Block in GameSys ");
  result = f->readIdFloat("SplashRange", MineSplashRange);
  check(" Could not find Splash Range variable in Mine Block in GameSys ");
  result = f->readIdLong("Explosion", MineExplosion);
  check(" Could not find Explosion variable in Mine Block in GameSys ");
  result = f->readIdLong("MineLayThrottle", MineLayThrottle);
  if (result != 0) MineLayThrottle = 0x32;
  result = f->readIdLong("MineSweepThrottle", MineSweepThrottle);
  if (result != 0) MineSweepThrottle = 0x32;
  result = f->readIdFloat("MineWaitTime", MineWaitTime);
  check(" Could not find mine Wait time in Mine Block ");
  result = f->seekBlock("Smoke");
  check(" Could not find Smoke Block in GameSys ");
  result = f->readIdLong("MaxSmokeSpheres", totalSmokeSpheres);
  check(" Could not find total Smoke Count in GameSys ");
  result = f->readIdLong("TotalSmokeShapeSize", totalSmokeShapeSize);
  check(" Could not find total Smoke Shape Size in GameSys ");
  result = f->seekBlock("Fire");
  check(" Could not find Fire Block in GameSys ");
  result = f->readIdLong("MaxFiresBurning", maxFiresBurning);
  check(" COuld not find max fires burning in gameSys ");
  result = f->readIdFloat("MaxFireBurnTime", maxFireBurnTime);
  check(" COuld not find max fire burn time in gameSys ");
  UpdateDisplay(0, 1, 30, 1, 5);
}

// Scenario::init 0x00730bb3..0x00731b55: the mission's .fit, left open in scenarioFile.
void Scenario::initMissionFile(ScenarioInitState& state, const char* missionName) {
  state.missionName.init(missionPath, missionName, ".fit");
  scenarioFile = new FitIniFile;
  Assert(scenarioFile != nullptr, 0, " no RAM for scenario file ");
  FitIniFile* const f = scenarioFile;
  int32_t result = f->open(state.missionName, READ, 0x32);
  if (result != 0) {
    state.missionName.init(saveTempPath, missionName, ".fit");
    result = f->open(state.missionName, READ, 0x32);
    Assert(result == 0, uint32_t(result), " could not open scenario file ");
  }
  auto check = [&result](const char* message) { Assert(result == 0, uint32_t(result), message); };
  result = f->seekBlock("Planet");
  if (result == 0) {
    f->readIdLong("Setting", events.CurPlanet);  // 0x00730cec: docs/scenario.md (Loading a mission)
    check(" could not find Setting in Planet Block ");
  }
  if (events.CurPlanet == 1) {
    for (int32_t i = 0; i < 5; i++)
      for (int32_t j = 0; j < 0x87; j++) OverlayWeightTable[i * 0x2a3 + 9 + j] = 0;
  }
  result = f->seekBlock("PaletteSystem");
  check(" could not find PaletteSystem Block ");
  result = f->readIdString("PaletteSystem", paletteName, 0x4f);
  check(" could not find PaletteSystem in PaletteSystem Block ");
  savedPalette = gamePalette;
  Palette* const palette = new Palette;
  if (palette != nullptr) palette->init();
  gamePalette = palette;
  Assert(gamePalette != nullptr, uint32_t(result), " no RAM for gamePalette ");
  if (gamePalette != nullptr) {  // FIX (A): docs/fixes.md (Scenario::initMissionFile).
    result = gamePalette->init(paletteName);
    check(" could not start gamePalette ");
    InitAlphaLookup(reinterpret_cast<VFX_RGB*>(gamePalette->rgb));
    application->activatePalette(gamePalette->rgb, 10, 0xf6);
  }
  UpdateDisplay(0, 1, 20, 1, 7);
  result = f->seekBlock("Teams");
  check(" Could not find Teams Block ");
  int32_t allied = 0;
  result = f->readIdBoolean("AlliedTeam", allied);
  check(" Could not find AlliedTeam in Teams Block ");
  auto remake = [](Team*& team, int32_t alignment, int32_t id) {
    if (team != nullptr) {
      team->Team::destroy();
      ::operator delete(team);
    }
    team = new (std::nothrow) Team;
    if (team == nullptr) return;  // FIX (A): docs/fixes.md (Scenario::initMissionFile).
    team->alignment = alignment;
    team->init(id, 0x80);
  };
  remake(clanTeam, -1, 1);
  TeamTable[1] = clanTeam;
  if (alliedTeam != nullptr) {
    alliedTeam->Team::destroy();
    ::operator delete(alliedTeam);
    alliedTeam = nullptr;
  }
  if (allied != 0) {
    remake(alliedTeam, 1, 2);
    TeamTable[2] = alliedTeam;
  }
  remake(innerSphereTeam, 1, 0);
  TeamTable[0] = innerSphereTeam;
  UpdateDisplay(0, 1, 30, 1, 10);
  result = f->seekBlock("Artillery");
  check(" could not find Artillery block in Scenario File ");
  numCameraStrikes = numSensorStrikes = numSmallStrikes = numLargeStrikes = 0;
  f->readIdLong("NumLargeStrikes", numLargeStrikes);
  f->readIdLong("NumSmallStrikes", numSmallStrikes);
  f->readIdLong("NumSensorStrikes", numSensorStrikes);
  f->readIdLong("NumCameraStrikes", numCameraStrikes);
  auto makeCommanders = [] {
    for (int32_t i = 0; i < NumCommanders; i++) {
      Commander* const commander = new Commander;
      if (commander != nullptr) commander->Commander::init();
      CommanderTable[i] = commander;
      if (commander != nullptr) commander->setId(i);  // FIX (A): docs/fixes.md (Scenario::initMissionFile).
    }
  };
  MultiPlayer* const net = static_cast<MultiPlayer*>(events.MPlayer);
  if (net != nullptr) {
    NumCommanders = 6;
    makeCommanders();
    if (net->localTeam == 0) homeTeam = innerSphereTeam;
    else if (net->localTeam == 1) homeTeam = clanTeam;
    else Fatal(0, " Must Be Clan or InnerSphere in Multiplayer! ");
    // FIX (A): docs/fixes.md (Scenario::initMissionFile).
    HomeCommander = net->localPlayer >= 0 && net->localPlayer < 6 ? CommanderTable[net->localPlayer] : nullptr;
  } else {
    homeTeam = innerSphereTeam;
    NumCommanders = alliedTeam != nullptr ? 3 : 2;
    makeCommanders();
    HomeCommander = CommanderTable[0];
    if (HomeCommander != nullptr) {  // FIX (A): docs/fixes.md (Scenario::initMissionFile).
      HomeCommander->setNumSmallStrikes(numSmallStrikes);
      HomeCommander->setNumLargeStrikes(numLargeStrikes);
      HomeCommander->setNumSensorStrikes(numSensorStrikes);
      HomeCommander->setNumCameraDrones(numCameraStrikes);
    }
    if (Commander* const enemy = CommanderTable[1]; enemy != nullptr) {
      enemy->setNumSmallStrikes(999);
      enemy->setNumLargeStrikes(999);
      enemy->setNumSensorStrikes(999);
      enemy->setNumCameraDrones(999);
    }
  }
  UpdateDisplay(0, 1, 30, 1, 13);
  result = f->seekBlock("Music");
  check(" could not find Music block in Scenario File ");
  result = f->readIdUChar("scenarioTuneNum", musicTune);
  check(" could not find ScenarioTuneNum in Music block in Scenario File ");
  result = f->seekBlock("GameScale");
  check(" could not find GameScale block in Scenario File ");
  result = f->readIdFloat("WorldUnitsPerMeter", worldUnitsPerMeter);
  check(" could not find worldUnitsperMeter in GameScale block in Scenario File ");
  result = f->readIdFloat("MetersPerWorldUnit", metersPerWorldUnit);
  check(" could not find MetersperWorldUnit in GameScale block in Scenario File ");
  result = f->readIdULong("Duration", duration);
  check(" could not find Duration in GameScale block in Scenario File ");
  result = f->readIdFloat("CycleLength", cycleLength);
  check(" could not find CycleLength in GameScale block in Scenario File ");
  uint32_t singleStep = 0;
  result = f->readIdULong("SingleStep", singleStep);
  singleStepMode = int32_t(singleStep);
  int32_t table[0x100] = {};  // FIX (A): docs/fixes.md (Scenario::initMissionFile).
  result = f->readIdLongArray("VisualRangeTable", table, 0x100);
  if (result == 0) std::memcpy(visualRangeTable, table, sizeof table);
  result = f->seekBlock("ElementSystem");
  check(" could not find ElementSystem block in Scenario File ");
  uint32_t heapSize = 0;
  result = f->readIdULong("ElementHeapSize", heapSize);
  check(" could not find ElementHeapSize in ElementSystem block in Scenario File ");
  uint32_t maxElements = 0;
  result = f->readIdULong("MaxElements", maxElements);
  check(" could not find MaxElements in ElementSystem block in Scenario File ");
  uint32_t maxGroups = 0;
  result = f->readIdULong("MaxGroups", maxGroups);
  check(" could not find MaxGroups in ElementSystem block in Scenario File ");
  if (net != nullptr) heapSize <<= 1;
  result = ElementPool::init(int32_t(heapSize));
  check(" could not Start ElementSystem ");
  ElementList = new ElementBuffer;
  Assert(ElementList != nullptr, uint32_t(result), " no RAM for ElementList ");
  if (net != nullptr) maxGroups <<= 2, maxElements <<= 2;
  else maxGroups <<= 1, maxElements <<= 1;
  if (ElementList != nullptr) {  // FIX (A): docs/fixes.md (Scenario::initMissionFile).
    result = ElementList->init(int32_t(maxElements), 0, int32_t(maxGroups));
    check(" could not start ElementList ");
  }
  UpdateDisplay(0, 1, 30, 1, 15);
}

// Scenario::init 0x00731b55..0x00732b6f; a smoke failure's result is init's (0x00732a19, 0x00732a70).
int32_t Scenario::initWorldSystems(ScenarioInitState& state) {
  FitIniFile* const f = scenarioFile;
  int32_t result = f->seekBlock("SensorContactShape");
  auto check = [&result](const char* message) { Assert(result == 0, uint32_t(result), message); };
  check(" could not find SensorContactShape block in Scenario File ");
  char shapeName[0x50] = {};  // ebp-0xd4; FIX (A): docs/fixes.md (Scenario::initWorldSystems).
  result = f->readIdString("shapeName", shapeName, 0x4f);
  check(" could not find ShapeName in SensorContactShape block in Scenario File ");
  state.shapePath.init(spritePath, shapeName, ".pak");
  PacketFile shapes;
  result = shapes.open(state.shapePath, READ, 0x32);
  if (result != 0) {
    FullPathFileName cdPath;
    cdPath.init(CDspritePath, shapeName, ".pak");
    result = shapes.open(cdPath, READ, 0x32);
    check(" could not open sensor shape file ");
  }
  for (int32_t i = 0; i < 6; i++) {
    shapes.seekPacket(i);
    sensorShapes[i] = static_cast<uint8_t*>(systemHeap->malloc(uint32_t(shapes.getPacketSize())));
    Assert(sensorShapes[i] != nullptr, uint32_t(result), " no RAM for Large Sensor Shape ");
    if (sensorShapes[i] != nullptr) shapes.readPacket(i, sensorShapes[i]);  // FIX (A): docs/fixes.md (Scenario::initWorldSystems).
  }
  shapes.close();

  int32_t numCraters = 0;
  uint32_t craterShapeSize = 0;
  result = f->seekBlock("CraterSystem");
  check(" could not find CraterSystem Block in Scenario File ");
  result = f->readIdLong("NumCraters", numCraters);
  check(" could not find NumCraters in CraterSystem Block in Scenario File ");
  result = f->readIdULong("CraterShapeSize", craterShapeSize);
  check(" could not find CraterShapeSize in CraterSystem Block in Scenario File ");
  char craterFile[0x10] = {};  // ebp-0x9d8; FIX (A): docs/fixes.md (Scenario::initWorldSystems).
  result = f->readIdString("CraterFile", craterFile, 0xf);
  check(" could not find CraterFile in CraterSystem Block in Scenario File ");
  craterManager = new CraterManager;
  Assert(craterManager != nullptr, uint32_t(result), " no RAM for Crater Manager ");
  if (craterManager != nullptr) {  // FIX (A): docs/fixes.md (Scenario::initWorldSystems).
    result = craterManager->init(numCraters, craterShapeSize, craterFile);
    check(" could not Start CraterManager ");
  }

  result = f->seekBlock("CameraSystem");
  check(" could not Find CameraSystem Block ");
  result = f->readIdULong("CameraHeapSize", cameraHeapSize);
  check(" could not Find CameraHeapSize in CameraSystem Block ");
  result = f->readIdString("CameraFileName", cameraFileName, 0x4f);
  check(" could not Find CameraFileName in CameraSystem Block ");
  cameraList = new CameraList;
  Assert(cameraList != nullptr, uint32_t(result), " no RAM for CameraList ");
  if (cameraList != nullptr) {  // FIX (A): docs/fixes.md (Scenario::initWorldSystems).
    result = cameraList->init(cameraFileName, cameraHeapSize);
    check(" could start CameraSystem ");
  }
  UpdateDisplay(0, 1, 30, 1, 20);

  result = f->seekBlock("ObjectSystem");
  check(" could not Find ObjectSystem Block ");
  result = f->readIdULong("ObjectHeapSize", objectHeapSize);
  check(" could not Find objectHeapSize in ObjectSystem Block ");
  result = f->readIdULong("ObjectTypeHeapSize", objectTypeHeapSize);
  check(" could not Find ObjectTypeHeapSzize in ObjectSystem Block ");
  result = f->readIdULong("NumObjects", numObjects);
  check(" could not Find NumObjects in ObjectSystem Block ");
  result = f->readIdString("ObjectFileName", objectFileName, 0x4f);
  check(" could not Find ObjectFileName in ObjectSystem Block ");
  result = startObjects(objectFileName, int32_t(objectTypeHeapSize), int32_t(objectHeapSize), int32_t(numObjects));
  check(" could not Start ObjectSystem ");

  result = f->seekBlock("SpriteSystem");
  check(" could not Find SpriteSystem Block ");
  result = f->readIdULong("SpriteHeapSize", spriteHeapSize);
  check(" could not Find SpriteHeapSize in SpriteSystem Block ");
  uint32_t managerHeapSize = 0;
  result = f->readIdULong("SpriteManagerHeapSize", managerHeapSize);
  check(" could not Find SpriteManagerHeapSize in SpriteSystem Block ");
  uint32_t dataHeapSize = 0;
  result = f->readIdULong("SpriteDataHeapSize", dataHeapSize);
  check(" could not Find SpriteDataHeapSize in SpriteSystem Block ");
  result = f->readIdString("SpriteFileName", spriteFileName, 0x4f);
  check(" could not Find SpriteFileName in SpriteSystem Block ");
  char shapeFileName[0x50];  // ebp-0x128
  result = f->readIdString("ShapeFileName", shapeFileName, 0x4f);
  check(" could not Find ShapeFileName in SpriteSystem Block ");
  spriteManager = new (std::nothrow) SpriteManager;
  Assert(spriteManager != nullptr, uint32_t(result), " no RAM for SpriteManager ");
  result = f->seekBlock("SpriteManager");
  check(" could not Find SpriteManager Block ");
  // FIX (A): docs/fixes.md (Scenario::initWorldSystems).
  uint32_t legs = 0, torso = 0, rightArm = 0, leftArm = 0, totalMechs = 0;  // ebp-0x9c4, -0x188, -0x84, -0x80, -0x4
  result = f->readIdULong("LegHeapSize", legs);
  check(" could not Find LegHeapSize in SpriteManager Block ");
  result = f->readIdULong("TorsoHeapSize", torso);
  check(" could not Find TorsoHeapSize in SpriteManager Block ");
  result = f->readIdULong("RightArmHeapSize", rightArm);
  check(" could not Find RightArmHeapSize in SpriteManager Block ");
  result = f->readIdULong("LeftArmHeapSize", leftArm);
  check(" could not Find LeftArmHeapSize in SpriteManager Block ");
  result = f->readIdULong("TotalMechs", totalMechs);
  check(" could not Find TotalMechs in SpriteManager Block ");
  int32_t shapeHeapSize = int32_t(managerHeapSize + legs + torso + rightArm + leftArm);  // ebp-0x59c
  if (use90PixelSprite != 0 && memoryTotalPhys >= 60000000 && force32MB == 0 && force16MB == 0)
    shapeHeapSize = int32_t(uint32_t(shapeHeapSize) << 1);
  else if (use90PixelSprite != 0 && memoryTotalPhys >= 32000000 && force16MB == 0)
    shapeHeapSize += shapeHeapSize >> 1;
  else
    shapeHeapSize >>= 1;
  if (spriteManager != nullptr) {  // FIX (A): docs/fixes.md (Scenario::initWorldSystems).
    result = spriteManager->init(uint32_t(shapeHeapSize), dataHeapSize, shapeFileName);
    check(" could not Start SpriteManager ");
  }

  appearanceTypeList = new (std::nothrow) AppearanceTypeList;
  if (appearanceTypeList != nullptr) AppearanceTypeList::appearanceHeap = nullptr;
  Assert(appearanceTypeList != nullptr, uint32_t(result), " no RAM for AppearanceList ");
  if (appearanceTypeList != nullptr)  // FIX (A): docs/fixes.md (Scenario::initWorldSystems).
    result = appearanceTypeList->init(spriteFileName, spriteHeapSize);
  Assert(appearanceTypeList != nullptr, uint32_t(result), " could not start AppearanceList ");  // 0x007328ae

  sensorSystemManager = new SensorSystemManager;
  Assert(sensorSystemManager != nullptr, 0, " Unable to init sensor system manager ");
  if (sensorSystemManager != nullptr) {  // FIX (A): docs/fixes.md (Scenario::initWorldSystems).
    result = sensorSystemManager->init(state.gameSys);
    check(" could not start Sensor System Manager ");
  }
  // 0x00732974 systemHeap->malloc(0x1c)
  void* const contacts = heapObjectNew(systemHeap, sizeof(PotentialContactManager), 0x1c);
  potentialContactManager = contacts != nullptr ? ::new (contacts) PotentialContactManager : nullptr;
  Assert(potentialContactManager != nullptr, uint32_t(result), " no RAM for PotentialContactManager ");
  if (potentialContactManager != nullptr) {  // FIX (A): docs/fixes.md (Scenario::initWorldSystems).
    result = potentialContactManager->init(f);
    check(" could not start PotentialContactManager ");
  }
  UpdateDisplay(0, 1, 20, 1, 25);

  smokeManager = new SmokeManager;
  if (smokeManager == nullptr) return int32_t(0xdcdc0017);
  result = smokeManager->init(f);
  if (result != 0) return result;
  UpdateDisplay(0, 1, 30, 1, 35);

  collisionSystem = new CollisionSystem;
  if (collisionSystem == nullptr) Assert(false, uint32_t(result), " no RAM for Collision System ");
  if (collisionSystem != nullptr) {  // FIX (A): docs/fixes.md (Scenario::initWorldSystems).
    result = collisionSystem->init(f);
    check(" could not start Collision System ");
  }
  UpdateDisplay(0, 1, 30, 1, 37);
  return 0;
}

// Scenario::init 0x00732b6f..0x007335eb.
void Scenario::initTerrain(const char* terrainName) {
  FitIniFile* const f = scenarioFile;
  int32_t result = 0;
  auto check = [&result](const char* message) { Assert(result == 0, uint32_t(result), message); };
  auto makeLand = [&]() {
    // FIX (A): docs/fixes.md (Scenario::initWorldSystems).
    void* const block = objectCache != nullptr ? BaseObject::operator new(sizeof(Terrain), 0x30) : nullptr;
    land = block != nullptr ? ::new (block) Terrain : nullptr;
    if (land != nullptr) land->init();
    Assert(land != nullptr, uint32_t(result), " no RAM for Terrain ");
  };
  if (terrainName != nullptr) {
    makeLand();
    char name[0x100];  // FIX (A): docs/fixes.md (Scenario::initWorldSystems).
    crt_splitpath(terrainName, nullptr, nullptr, name, nullptr);
    std::snprintf(terrainFileName, sizeof terrainFileName, "%s", name);
    if (land != nullptr) {  // FIX (A): docs/fixes.md (Scenario::initWorldSystems).
      result = land->init(terrainFileName);
      check(" could not start Terrain System ");
    }
    return;
  }
  result = f->seekBlock("TerrainSystem");
  check(" could not find TerrainSystem block ");
  result = f->readIdString("TerrainFileName", terrainFileName, 0x4f);
  check(" could not find TerrainFileName in TerrainSystem block ");
  makeLand();
  if (land != nullptr) {  // FIX (A): docs/fixes.md (Scenario::initWorldSystems).
    result = land->init(terrainFileName);
    check(" could not start Terrain System ");
  }
  UpdateDisplay(0, 1, 30, 1, 50);

  GameMap = new ScenarioMap;
  if (GameMap == nullptr) Assert(false, uint32_t(result), " no RAM for Game Map ");
  FullPathFileName mapName;
  mapName.init(terrainPath, terrainFileName, ".dat");
  File* mapFile = new File;
  Assert(mapFile != nullptr, uint32_t(result), " no RAM for Map File");
  if (mapFile != nullptr) {  // FIX (A): docs/fixes.md (Scenario::initWorldSystems).
    result = mapFile->open(mapName, READ, 0x32);
    check(" could not start Game Map ");
    if (GameMap != nullptr) GameMap->init(mapFile);  // FIX (A): docs/fixes.md (Scenario::initWorldSystems).
    mapFile->close();
    delete mapFile;
  }
  UpdateDisplay(0, 1, 30, 1, 60);

  GameObjectMap = new ObjectMap;
  Assert(GameObjectMap != nullptr, uint32_t(result), " no RAM for Game Object Map ");
  if (GameObjectMap != nullptr) GameObjectMap->init(GameMap);  // FIX (A): docs/fixes.md (Scenario::initWorldSystems).
  PathManager = new MovePathManager;
  if (PathManager != nullptr) PathManager->init();
  PathFindMap = new MoveMap;
  Assert(PathFindMap != nullptr, uint32_t(result), " no RAM for Path Find Map ");
  if (PathFindMap != nullptr)  // FIX (A): docs/fixes.md (Scenario::initWorldSystems).
    PathFindMap->init(SimpleMovePathRange * 2 + 1, SimpleMovePathRange * 2 + 1);
  GlobalMoveMap = new GlobalMap;
  File* gmmFile = new File;
  FullPathFileName gmmName;
  gmmName.init(terrainPath, terrainFileName, ".gmm");
  if (gmmFile != nullptr) {  // FIX (A): docs/fixes.md (Scenario::initWorldSystems).
    result = gmmFile->open(gmmName, READ, 0x32);
    check(" Could not open global Map ");
    if (GlobalMoveMap != nullptr) GlobalMoveMap->init(gmmFile);  // FIX (A): docs/fixes.md (Scenario::initWorldSystems).
    gmmFile->close();
    delete gmmFile;
  }
  UpdateDisplay(0, 1, 30, 1, 65);
  if (land != nullptr) land->updateAllObjects();  // FIX (A): docs/fixes.md (Scenario::initWorldSystems).
  UpdateDisplay(0, 1, 30, 1, 70);
}

// Scenario::init 0x007335eb..0x007345a7; a module that can't be made ends init (0x007339ac).
int32_t Scenario::initScript(ScenarioInitState& state) {
  FitIniFile* const f = scenarioFile;
  char gifName[0x50];  // ebp-0x184
  int32_t result = f->readIdString("TacMapGifName", gifName, 0x4f);
  if (result == 0 && Terrain::terrainTacticalMap != nullptr)  // FIX (A): docs/fixes.md (Scenario::initScript).
    Terrain::terrainTacticalMap->setRevealedBitmap(gifName);

  result = f->seekBlock("ABLibraries");
  if (result == 0) {
    int32_t library = 0;  // ebp-0xac8
    while (result == 0) {
      char key[0x200], libraryName[0x200];  // ebp-0xac4, -0xcc8
      std::snprintf(key, sizeof key, "Library%d", library++);
      result = f->readIdString(key, libraryName, 0x1ff);
      if (result != 0) continue;
      FullPathFileName libraryPath;
      libraryPath.init(missionPath, libraryName, ".abx");
      int32_t numErrors = 0, numLines = 0;  // ebp-0xcd8, -0xcd4
      if (ABLi_loadLibrary(libraryPath, &numErrors, &numLines, nullptr, 0) != 0) {
        char message[0x200];  // ebp-0xed8
        std::snprintf(message, sizeof message, " Cannot load ABL Library %s ", libraryName);
        Fatal(0, message, nullptr);
      }
    }
  }
  UpdateDisplay(0, 1, 30, 1, 73);

  result = f->seekBlock("Script");
  Assert(result == 0, uint32_t(result), " could not find Script Block ");
  result = f->readIdString("ScenarioScript", scenarioScript, 0x4f);
  Assert(result == 0, uint32_t(result), " could not find ScenarioScript in Script Block ");
  std::snprintf(missionAppName, sizeof missionAppName, "%s -- %s", appName, scenarioScript);
  if (::display.setTitle != nullptr) ::display.setTitle(missionAppName);  // FIX (A): SetWindowTextA, docs/fixes.md (Display).
  std::strcpy(WindowTitle, missionAppName);
  UpdateDisplay(0, 1, 30, 1, 75);

  state.scriptName.init(missionPath, scenarioScript, ".abl");
  int32_t numErrors = 0, numLines = 0;  // ebp-0x9b4, -0x130
  scriptHandle = ABLi_preProcess(state.scriptName, &numErrors, &numLines, nullptr, 0);
  Assert(scriptHandle >= 0, uint32_t(scriptHandle), " Bad Scenario Script ");
  module = ABLModule::create();
  if (module == 0) return int32_t(0xfaaf000b);
  if (scriptHandle >= 0) {  // FIX (A): docs/fixes.md (Scenario::initScript).
    const int32_t moduleResult = ABLModule::at(module)->init(scriptHandle);  // ebp-0x5ac
    Assert(moduleResult == 0, uint32_t(result), " Error Starting Scenario Brain ");
  }
  ABLModule::at(module)->setName("Scenario");
  ABLModule::at(module)->step = 1;  // +0x3c
  moduleParams = kScenarioParams;  // FIX (A): docs/fixes.md (Scenario::initScript).
  Assert(moduleParams != 0, 0, " No RAM for Scenario Brain Parameters ");
  char handleMessage[] = "handlemessage";
  if (scriptHandle >= 0)  // FIX (A): docs/fixes.md (Scenario::initScript).
    multiplayHandler = ABLModule::at(module)->findFunction(handleMessage, 1);

  result = f->seekBlock("Warriors");
  Assert(result == 0, 0, " Could not find Warriors Block ");
  auto readCaptureChance = [&]() {
    result = f->readIdUChar("CaptureChance", captureChance);
    if (result != 0 || captureChance > 4) captureChance = 2;
  };
  readCaptureChance();
  result = f->readIdULong("NumWarriors", reinterpret_cast<uint32_t&>(numWarriors));
  Assert(result == 0, uint32_t(result), " Could not find NumWarriors in Warriors Block ");
  char brainParameterFile[0x400];  // ebp-0x58c
  result = f->readIdString("BrainParameterFile", brainParameterFile, 0x3ff);
  const bool brainParameters = result == 0;  // ebp-0x7c
  readCaptureChance();
  UpdateDisplay(0, 1, 30, 1, 77);

  NumMarines = 0;
  if (numWarriors != 0) {
    // FIX (A): docs/fixes.md (Scenario::initScript).
    warriors = static_cast<MechWarrior**>(
        heapObjectNew(systemHeap, size_t(uint32_t(numWarriors) + 1) * sizeof(MechWarrior*), uint32_t(numWarriors) * 4 + 4));
    Assert(warriors != nullptr, 0, " no RAM for Warriors ");
    if (warriors == nullptr) return 0;  // FIX (A): docs/fixes.md (Scenario::initScript).
    for (int32_t i = 0; i < numWarriors + 1; ++i) warriors[i] = nullptr;
    char profile[0x64] = {};  // ebp-0xf64; FIX (A): docs/fixes.md (Scenario::initScript).
    char brain[0x80] = {};    // ebp-0xff4; FIX (A): docs/fixes.md (Scenario::initScript).
    for (int32_t i = 1; i < numWarriors + 1; ++i) {
      char block[0x14];  // ebp-0xef4
      std::snprintf(block, sizeof block, "Warrior%d", i);
      result = f->seekBlock(block);
      Assert(result == 0, uint32_t(i), " Could not find Warrior Number Block ");
      result = f->readIdString("Profile", profile, 0x63);
      Assert(result == 0, 0, " Could not find Warrior Profile in Warrior Number Block ");
      MechWarrior* const warrior = new MechWarrior;
      if (warrior != nullptr) {
        for (TacticalOrder& order : warrior->tacOrder) order.init();
        warrior->lastTacOrder.init();
        warrior->curTacOrder.init();
        warrior->init();
      }
      warriors[i] = warrior;
      Assert(warrior != nullptr, 0, " No RAM for Warrior ");
      if (warrior == nullptr) continue;  // FIX (A): docs/fixes.md (Scenario::initScript).
      FullPathFileName profileName;  // ebp-0xee4
      profileName.init(warriorPath, profile, ".fit");
      FitIniFile* profileFile = new FitIniFile;  // ebp-0xf00
      Assert(profileFile != nullptr, 0, " No RAM for Warrior Profile File ");
      if (profileFile != nullptr) {  // FIX (A): docs/fixes.md (Scenario::initScript).
        result = profileFile->open(profileName, READ, 0x32);
        if (result != 0) {
          FitIniFile saved;  // ebp-0x105c
          FullPathFileName savedName;  // ebp-0xffc
          savedName.init(saveTempPath, profile, ".fit");
          int32_t loaded = saved.open(savedName, READ, 0x32);
          Assert(loaded == 0, uint32_t(loaded), " Could not open Warrior Profile File ");
          loaded = warrior->init(&saved);
          Assert(loaded == 0, uint32_t(loaded), " Could not load Warrior Profile ");
        } else {
          result = warrior->init(profileFile);
          Assert(result == 0, uint32_t(result), " Could not load Warrior Profile ");
        }
        profileFile->close();
        delete profileFile;
      }
      warrior->field18 = i;
      result = f->readIdString("Brain", brain, 0x7f);
      Assert(result == 0, uint32_t(result), " Could not find Warrior Brain in Warrior Number Block ");
      warrior->setBrainName(brain);
      FullPathFileName brainFile;  // ebp-0xef8
      brainFile.init(warriorPath, brain, ".abl");
      int32_t brainErrors = 0, brainLines = 0;  // ebp-0xf6c, -0xefc
      const int32_t handle = ABLi_preProcess(brainFile, &brainErrors, &brainLines, nullptr, 0);  // ebp-0xf68
      Assert(handle >= 0, uint32_t(handle), " Could not start Warrior Brain ");
      const int32_t set = warrior->setBrain(handle);  // ebp-0xf74
      Assert(set == 0, uint32_t(set), " Could Not Set Brain ");
      int32_t notMineYet = 0;  // ebp-0xf70
      result = f->readIdBoolean("NotMineYet", notMineYet);
      if (result != 0) notMineYet = 0;
      warrior->notMineYet = notMineYet;
    }
  }
  if (brainParameters) {
    FullPathFileName name;  // ebp-0x106c
    name.init(warriorPath, brainParameterFile, ".fit");
    FitIniFile* const file = new FitIniFile;  // ebp-0x1064
    Assert(file != nullptr, 0, " No RAM for Brain Parameter File ");
    if (file != nullptr) {  // FIX (A): docs/fixes.md (Scenario::initScript).
      result = file->open(name, READ, 0x32);
      Assert(result == 0, uint32_t(result), " Could not open Brain Parameter File ");
      for (uint32_t i = 1; i <= uint32_t(numWarriors); ++i)
        if (warriors[i] != nullptr) warriors[i]->loadBrainParameters(file, int32_t(i));  // FIX (A): docs/fixes.md (Scenario::initScript).
      file->close();
      delete file;
    }
  }
  return 0;
}

// Scenario::init 0x007345a7..0x00735822
void Scenario::initParts() {
  FitIniFile* const f = scenarioFile;
  int32_t result = f->seekBlock("Parts");
  Assert(result == 0, uint32_t(result), " Could not find Parts Block ");
  result = f->readIdULong("NumParts", reinterpret_cast<uint32_t&>(numParts));
  Assert(result == 0, uint32_t(result), " Could not find NumParts in Parts Block ");
  for (int32_t i = 0; i < 0xe00; i++) MoverRoster[i] = nullptr;
  if (numParts != 0) {
    const uint32_t count = uint32_t(numParts) + 1;
    // FIX (A): docs/fixes.md (Scenario::initParts).
    parts = static_cast<ScenarioPart*>(heapObjectNew(systemHeap, size_t(count) * sizeof(ScenarioPart), count * 0x58));
    Assert(parts != nullptr, 0, " no RAM for Parts ");
    if (parts != nullptr) std::memset(static_cast<void*>(parts), 0, size_t(count) * sizeof(ScenarioPart));
    for (int32_t i = 1; parts != nullptr && i < numParts + 1; i++) {  // FIX (A): docs/fixes.md (Scenario::initParts).
      UpdateDisplay(0, 1, 30, 1, crt_ftol(double(i) / double(numParts) * double(10.0f) + double(80.0f)));
      char block[0x10];  // ebp-0x1080
      std::snprintf(block, sizeof block, "Part%d", i);
      result = f->seekBlock(block);
      Assert(result == 0, uint32_t(result), " Could not find PartNumber Block ");
      ScenarioPart& part = parts[i];
      result = f->readIdULong("ObjectNumber", reinterpret_cast<uint32_t&>(part.objectNumber));
      Assert(result == 0, uint32_t(result), " Could not find ObjectNumber in PartNumber Block ");
      result = f->readIdULong("ControlType", reinterpret_cast<uint32_t&>(part.controlType));
      Assert(result == 0, uint32_t(result), " Could not find ControlType in PartNumber Block ");
      result = f->readIdULong("ControlDataType", reinterpret_cast<uint32_t&>(part.controlData));
      Assert(result == 0, uint32_t(result), " Could not find ControlDataType in PartNumber Block ");
      result = f->readIdString("ObjectProfile", part.profile, 9);
      Assert(result == 0, uint32_t(result), " Could not find ObjectProfile in PartNumber Block ");
      result = f->readIdULong("Pilot", reinterpret_cast<uint32_t&>(part.warriorIndex));
      Assert(result == 0, uint32_t(result), " Could not find Pilot in PartNumber Block ");
      result = f->readIdFloat("PositionX", part.x);
      Assert(result == 0, uint32_t(result), " Could not find PositionX in PartNumber Block ");
      result = f->readIdFloat("PositionY", part.y);
      Assert(result == 0, uint32_t(result), " Could not find PositionY in PartNumber Block ");
      result = f->readIdFloat("PositionZ", part.z);
      Assert(result == 0, uint32_t(result), " Could not find PositionZ in PartNumber Block ");
      result = f->readIdFloat("Rotation", part.rotation);
      Assert(result == 0, uint32_t(result), " Could not find Rotation in PartNumber Block ");
      result = f->readIdChar("TeamId", reinterpret_cast<char&>(part.team));
      Assert(result == 0, uint32_t(result), " Could not find TeamId in PartNumber Block ");
      switch (part.team) {
        case 0:
        case 2:
          part.alignment = 1;
          break;
        case 1:
          part.alignment = -1;
          break;
        default:
          Fatal(0, " Bad TeamId for Part ", nullptr);
      }
      char commander = 0;  // ebp-0x1074
      result = f->readIdChar("CommanderId", commander);
      if (result != 0) {
        result = f->readIdLong("CommanderId", part.commanderId);
        Assert(result == 0, uint32_t(result), " Could not find CommanderId in PartNumber Block ");
      } else {
        part.commanderId = commander;
      }
      result = f->readIdULong("Gesture", reinterpret_cast<uint32_t&>(part.gesture));
      Assert(result == 0, uint32_t(result), " Could not find Gesture in PartNumber Block ");
      result = f->readIdLong("PaintScheme", part.paintScheme);
      if (result != 0) part.paintScheme = -1;
      result = f->readIdFloat("Velocity", part.velocity);
      Assert(result == 0, uint32_t(result), " Could not find Velocity in PartNumber Block ");
      result = f->readIdLong("Active", part.awake);
      Assert(result == 0, uint32_t(result), " Could not find Active Flag in PartNumber Block ");
      result = f->readIdLong("Exists", part.onMap);
      Assert(result == 0, uint32_t(result), " Could not find Exists Flag in PartNumber Block ");
      for (int k = 0; k < 2; k++) {  // 0x734d6a, 0x734db6
        result = f->readIdChar("MyIcon", reinterpret_cast<char*>(&part.field38)[0]);
        Assert(result == 0, uint32_t(result), " Could not find MyIcon in PartNumber Block ");
      }
      result = f->readIdBoolean("Captureable", part.unitNumber);
      if (result != 0) part.unitNumber = 0;
      InfluenceRadius = -1.0f;
      InfluenceTime = 0.0f;
      createPartObject(i);
    }
  }
  UpdateDisplay(0, 1, 20, 1, 90);

  trainManager = nullptr;
  result = f->seekBlock("Trains");
  if (result == 0) {
    int32_t numTrains = 0;  // ebp-0x1098
    TrainManager* const manager = new TrainManager;
    if (manager != nullptr) manager->init();
    trainManager = manager;
    Assert(trainManager != nullptr, 0, "Couldn't create manager");
    result = f->readIdLong("NumTrains", numTrains);
    Assert(result == 0, uint32_t(result), " Could not find number of trains");
    int32_t numCars = 0;    // ebp-0x10a4
    int32_t partIndex = 0;  // ebp-0x10ac
    for (int32_t t = 0; t < numTrains; t++) {
      char block[0x10];  // ebp-0x1090
      std::snprintf(block, sizeof block, "Train%d", t);
      result = f->seekBlock(block);
      Assert(result == 0, uint32_t(result), " Could not find train block");
      result = f->readIdLong("NumCars", numCars);
      Assert(result == 0, uint32_t(result), " Could not find number of cars in train block");
      Assert(numCars > 0, uint32_t(result), " Need at least one car in train...");
      // FIX (A): docs/fixes.md (Scenario::initParts).
      Train* const train = trainManager != nullptr ? trainManager->CreateTrain() : nullptr;
      for (int32_t c = 0; c < numCars; c++) {
        std::snprintf(block, sizeof block, "Car%d", c);
        result = f->readIdLong(block, partIndex);
        Assert(result == 0, uint32_t(result), " Could not find a car in train block");
        Assert(partIndex <= numParts, 0, "Illegal part number for train car");
        // FIX (A): docs/fixes.md (Scenario::initParts).
        GameObject* const object =
            parts != nullptr && partIndex >= 0 && partIndex <= numParts ? parts[partIndex].object : nullptr;
        if (object == nullptr) continue;  // FIX (A): docs/fixes.md (Scenario::initParts).
        Assert(object->objectClass == 0x1d, 0, "Car in train block isn't a traincar!");
        if (object->objectClass != 0x1d || train == nullptr) continue;  // FIX (A): docs/fixes.md (Scenario::initParts).
        auto* const car = static_cast<TrainCar*>(object);
        train->AddCar(car);
        car->setPartId(t, c);  // vtable +0x1d0
        if (c != 0) continue;
        const float velocity = parts[partIndex].velocity;  // ebp-0x1348
        if (!(std::fabs(velocity) <= train->maxSpeed))
          train->targetSpeed = velocity > 0.0f ? train->maxSpeed : -train->maxSpeed;
        else
          train->targetSpeed = velocity;
        const float rotation = parts[partIndex].rotation;  // ebp-0x134c
        auto is = [rotation](double angle) { return std::isnan(rotation) || double(rotation) == angle; };
        if (!is(45.0) && !is(-45.0) && !is(135.0) && !is(-135.0))
          Fatal(crt_ftol(rotation), " Train Rotation Invalid.  (must be 45,-45,135,-135) ", nullptr);
        train->direction = crt_ftol(rotation);
      }
    }
  }
  UpdateDisplay(0, 1, 20, 1, 92);

  result = f->seekBlock("Elemental Carriers");
  if (result == 0) {
    int32_t numCarriers = 0;  // ebp-0x10b0
    result = f->readIdLong("Carriers", numCarriers);
    Assert(result == 0, uint32_t(result), " Could not find number of carriers");
    int32_t index = 0;  // ebp-0x10cc
    for (int32_t k = 0; k < numCarriers; k++) {
      char block[0x10];  // ebp-0x10c0
      std::snprintf(block, sizeof block, "ECarrier%d", k);
      result = f->seekBlock(block);
      Assert(result == 0, uint32_t(result), " Could not find carrier block");
      result = f->readIdLong("Carrier", index);
      Assert(result == 0, uint32_t(result), " Could not read carrier in carrier block");
      Assert(index < numParts, uint32_t(index), "Illegal part number for elemental carrier");
      // FIX (A): docs/fixes.md (Scenario::initParts).
      GameObject* const carrier = parts != nullptr && index >= 0 && index <= numParts ? parts[index].object : nullptr;
      const bool vehicle = carrier != nullptr && carrier->objectClass == 3;
      Assert(vehicle && static_cast<GroundVehicle*>(carrier)->canCarry != 0, 0, "Illegal carrier object");
      for (int32_t e = 0; e < 10; e++) {
        std::snprintf(block, sizeof block, "Elemental%d", e);
        result = f->readIdLong(block, index);
        if (result != 0) break;
        // FIX (A): docs/fixes.md (Scenario::initParts).
        GameObject* const elemental = parts != nullptr && index >= 0 && index <= numParts ? parts[index].object : nullptr;
        Assert(elemental != nullptr && elemental->objectClass == 4, 0, "Illegal elemental object");
        if (vehicle) static_cast<GroundVehicle*>(carrier)->carried[e] = elemental;  // FIX (A): docs/fixes.md (Scenario::initParts).
        if (elemental != nullptr && elemental->objectClass == 4)  // FIX (A): docs/fixes.md (Scenario::initParts).
          static_cast<Elemental*>(elemental)->carrier = carrier;
      }
    }
  }
  UpdateDisplay(0, 1, 20, 1, 93);

  result = f->seekBlock("BusBlock");
  if (result == 0) {
    int32_t numBuses = 0;  // ebp-0x10d8
    result = f->readIdLong("Buses", numBuses);
    Assert(result == 0, uint32_t(result), " Could not find number of buses");
    int32_t index = 0;  // ebp-0x10f4
    for (int32_t b = 0; b < numBuses; b++) {
      char block[0x10];  // ebp-0x10e8
      std::snprintf(block, sizeof block, "Bus%d", b);
      result = f->seekBlock(block);
      Assert(result == 0, uint32_t(result), " Could not find bus block");
      result = f->readIdLong("Bus", index);
      Assert(result == 0, uint32_t(result), " Could not read carrier in carrier block");
      Assert(index <= numParts, uint32_t(index), "Illegal part number for elemental carrier");
      // FIX (A): docs/fixes.md (Scenario::initParts).
      GameObject* const object = parts != nullptr && index >= 0 && index <= numParts ? parts[index].object : nullptr;
      const bool vehicle = object != nullptr && object->objectClass == 3;
      Assert(vehicle, 0, "Illegal bus object");
      if (!vehicle) continue;  // FIX (A): docs/fixes.md (Scenario::initParts).
      auto* const bus = static_cast<GroundVehicle*>(object);
      for (int32_t p = 0; p < 4 && p < int32_t(bus->seats); p++) {
        std::snprintf(block, sizeof block, "Passenger%d", p);
        result = f->readIdLong(block, index);
        if (result != 0) break;
        Assert(index <= numWarriors, 0, "Illegal passenger");
        // FIX (A): docs/fixes.md (Scenario::initParts).
        MechWarrior* const pilot = warriors != nullptr && index >= 0 && index <= numWarriors ? warriors[index] : nullptr;
        bus->seatPilots[p] = pilot;
      }
    }
  }
}

// Scenario::init 0x00735822..0x007367ae
int32_t Scenario::initFinish(ScenarioInitState& state) {
  FitIniFile* const f = scenarioFile;
  MultiPlayer* const net = static_cast<MultiPlayer*>(events.MPlayer);
  int32_t result = f->seekBlock("Objectives");
  Assert(result == 0, uint32_t(result), " Could not find Objective Block ");
  result = f->readIdLong("TimeLeft", timeLimit);
  if (result != 0) timeLimit = -1;
  timeWarningA = 0;
  timeWarningB = 0;
  result = f->readIdULong("NumObjectives", reinterpret_cast<uint32_t&>(numObjectives));
  Assert(result == 0, uint32_t(result), " Could not find numObjectives in Objective Block ");
  Assert(uint32_t(numObjectives) <= SCENARIO_MAX_OBJECTIVES, uint32_t(result), " Too Many Objectives ");
  if (net == nullptr) {
    if (innerSphereTeam != nullptr) {  // FIX (A): docs/fixes.md (Scenario::initFinish).
      innerSphereTeam->field14 = 0;
      innerSphereTeam->field18 = numObjectives;
    }
  } else {
    uint32_t innerSphere = 0;  // ebp-0x1100
    uint32_t clan = 0;         // ebp-0x1104
    result = f->readIdULong("NumInnerSphereObjectives", innerSphere);
    Assert(result == 0, uint32_t(result), " Could not find NumInnerSphereObjectives in Objective Block ");
    result = f->readIdULong("NumClanObjectives", clan);
    Assert(result == 0, uint32_t(result), " Could not find NumClanObjectives in Objective Block ");
    Assert(innerSphere + clan == uint32_t(numObjectives), uint32_t(result), " Incorrect # of objectives ");
    if (innerSphereTeam != nullptr) {  // FIX (A): docs/fixes.md (Scenario::initFinish).
      innerSphereTeam->field14 = 0;
      innerSphereTeam->field18 = int32_t(innerSphere);
    }
    if (clanTeam != nullptr) {  // FIX (A): docs/fixes.md (Scenario::initFinish).
      clanTeam->field14 = int32_t(innerSphere);
      clanTeam->field18 = int32_t(clan);
    }
  }
  if (numObjectives != 0) {
    objectives = static_cast<ScenarioObjective*>(systemHeap->malloc(0x3f0));
    Assert(objectives != nullptr, 0, " no RAM for Objectives ");
    if (objectives != nullptr) std::memset(objectives, 0, 0x3f0);  // FIX (A): docs/fixes.md (Scenario::initFinish).
    ScenarioObjective spare{};  // FIX (A): docs/fixes.md (Scenario::initFinish).
    for (int32_t i = 0; i < numObjectives; i++) {
      UpdateDisplay(0, 1, 20, 1, crt_ftol(double(i) / double(numObjectives) * double(5.0f) + double(93.0f)));
      char block[0x14];  // ebp-0x111c
      std::snprintf(block, sizeof block, "Objective%d", i);
      result = f->seekBlock(block);
      Assert(result == 0, uint32_t(i), " Could not find ObjectiveNumber Block ");
      // FIX (A): docs/fixes.md (Scenario::initFinish).
      ScenarioObjective& objective = objectives != nullptr && i < SCENARIO_MAX_OBJECTIVES ? objectives[i] : spare;
      result = f->readIdString("Name", objective.name, 0x4f);
      Assert(result == 0, uint32_t(result), " Could not find Name in Objective Block ");
      result = f->readIdULong("Type", objective.type);
      Assert(result == 0, uint32_t(result), " Could not find Type in Objective Block ");
      result = f->readIdFloat("TimeLeft", objective.timer);
      Assert(result == 0, uint32_t(result), " Could not find TimeLeft in Objective Block ");
      result = f->readIdULong("Status", objective.status);
      Assert(result == 0, uint32_t(result), " Could not find Status in Objective Block");
      result = f->readIdLong("Points", objective.resource);
      if (result != 0) objective.resource = 0;
      result = f->readIdFloat("Radius", objective.radius);
      if (result != 0) objective.radius = 0.0f;
      objective.x = objective.y = objective.z = -99.0f;
    }
    for (int32_t i = numObjectives; objectives != nullptr && i < SCENARIO_MAX_OBJECTIVES; i++) {
      objectives[i].type = 0xffffd8f1u;
      objectives[i].status = 0xffffd8f1u;
    }
  }

  int32_t mates[12] = {};  // ebp-0x11d8; FIX (A): docs/fixes.md (Scenario::initFinish).
  for (int32_t c = 0; c < NumCommanders; c++) {
    int32_t group = 0;  // ebp-0x1124
    UpdateDisplay(0, 1, 30, 1, 98);
    Commander* const commander = CommanderTable[c];
    char block[0x80];  // ebp-0x11a4
    std::snprintf(block, sizeof block, "Commander:%d", c);
    result = f->seekBlock(block);
    if (result == 0 && commander != nullptr) {  // FIX (A): docs/fixes.md (Scenario::initFinish).
      int32_t value = 0;  // ebp-0x11a8
      commander->setNumSmallStrikes(f->readIdLong("NumSmallStrikes", value) == 0 ? value : 0);
      commander->setNumLargeStrikes(f->readIdLong("NumLargeStrikes", value) == 0 ? value : 0);
      commander->setNumSensorStrikes(f->readIdLong("NumSensorStrikes", value) == 0 ? value : 0);
      commander->setNumCameraDrones(f->readIdLong("NumCameraDrones", value) == 0 ? value : 0);
    }
    std::snprintf(block, sizeof block, "Commander%dGroup:%d", c, group);
    result = f->seekBlock(block);
    while (result == 0) {
      int32_t selected = 0;  // ebp-0x11dc
      result = f->readIdLongArray("Mates", mates, 12);
      Assert(result == 0, uint32_t(result), " could not find Mates in Group in Scenario File ");
      // FIX (A): docs/fixes.md (Scenario::initFinish).
      MoverGroup* const movers = commander != nullptr ? commander->getGroup(group) : nullptr;  // vtable +0x18
      for (int32_t m = 0; m < 12; m++) {
        if (mates[m] <= 0) continue;
        const int32_t partId = c * 0x180 + group * 0xc + m + 0x200;
        // FIX (A): docs/fixes.md (Scenario::initFinish).
        ScenarioPart* const part = parts != nullptr && mates[m] <= numParts ? &parts[mates[m]] : nullptr;
        GameObject* const object = part != nullptr ? part->object : nullptr;
        if (object == nullptr) continue;  // FIX (A): docs/fixes.md (Scenario::initFinish).
        object->setPartId(partId);  // vtable +0x3c
        if (part->onMap == 0 && currentCreatorPart < kCreatedPartRosterSize) {  // FIX (A): docs/fixes.md (Scenario::initFinish).
          createdPartRoster[currentCreatorPart].part = partId;
          createdPartRoster[currentCreatorPart].created = 0;
          currentCreatorPart++;
        }
        if (movers == nullptr) continue;  // FIX (A): docs/fixes.md (Scenario::initFinish).
        movers->add(object);  // vtable +0x10
        if (selected != 0) continue;
        movers->selectPoint(1);
        selected = 1;
        GameObject* const point = movers->getPoint();  // vtable +0x24
        // FIX (A): docs/fixes.md (Scenario::initFinish).
        if (point != nullptr) commander->setTeam(point->getTeam());  // vtable +0x68, +0x14
      }
      if (net == nullptr && c == 1 && movers != nullptr) movers->setDisbandOnNoPoint(0);  // vtable +0x28
      group++;
      std::snprintf(block, sizeof block, "Commander%dGroup:%d", c, group);
      result = f->seekBlock(block);
    }
  }

  if (clanTeam != nullptr) clanTeam->buildRoster(this);  // FIX (A): docs/fixes.md (Scenario::initFinish).
  if (innerSphereTeam != nullptr) innerSphereTeam->buildRoster(this);  // FIX (A): docs/fixes.md (Scenario::initFinish).
  if (alliedTeam != nullptr) alliedTeam->buildRoster(this);
  if (HomeCommander != nullptr) {  // FIX (A): docs/fixes.md (Scenario::initFinish).
    if (net == nullptr) HomeCommander->setLocalMoverId(0);
    HomeCommander->addToGUI(1);
  }
  if (net != nullptr) {
    for (int32_t c = 0; c < NumCommanders; c++)
      if (CommanderTable[c] != HomeCommander && CommanderTable[c] != nullptr)  // FIX (A): docs/fixes.md (Scenario::initFinish).
        CommanderTable[c]->addToGUI(0);
  }
  events.scenarioTime = 0.0f;
  MissionStartTime = 0;
  runningTime = 0.0f;
  events.actualTime = 0.0f;
  if (state.gameSys != nullptr) {
    state.gameSys->close();  // vtable +0xc
    delete state.gameSys;
  }
  state.gameSys = nullptr;
  UpdateDisplay(0, 1, 30, 1, 100);
  eye = cameraList != nullptr ? cameraList->activateAllReady() : nullptr;  // FIX (A): docs/fixes.md (Scenario::initFinish).
  if (net != nullptr && eye != nullptr) eye->changeTarget(net->localMovers[0], 1);  // vtable +0x20
  for (ObjectQueueNode* list : {innerSphereMechList, clanMechList}) {
    for (BaseObject* o = list != nullptr ? list->head : nullptr; o != nullptr; o = o->queueNext)
      if (o->objectClass == 2) static_cast<BattleMech*>(o)->damageLoadedComponents();
  }
  if (f->seekBlock("Output") == 0) output = 1;
  f->close();  // vtable +0xc
  delete f;
  scenarioFile = nullptr;
  events.scenarioEndTurn = -1;
  turnsB = 10;
  startMusic = 1;
  if (net != nullptr) {
    net->chatCallback = ScenarioChatCallback;
    if (net->isServer != 0)
      for (int32_t k = 0; k < 6; k++) net->checkedIn[k] = 0;
    net->sendPlayerCheckIn();
  }
  noise = 1;
  noiseOdds = 100;
  std::free(connectShape);
  connectShape = nullptr;
  return 0;
}
