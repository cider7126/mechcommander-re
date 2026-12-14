// Scenario::init's probe (tests/differential/test_scninit.py, MC1-186): the sections run on a Scenario, with
// UpdateDisplay and the static noise stood in for by state (an aSystem with no movie and the mouse section taken;
// useSound 0), and every global they write in the original's layout.
#include <array>
#include <cstddef>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <new>
#include <unordered_map>
#include <utility>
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
#include "Object/artlry.h"
#include "Object/cmponent.h"
#include "Object/collsn.h"
#include "Object/contact.h"
#include "Object/comndr.h"
#include "Object/group.h"
#include "Object/elemntl.h"
#include "Object/fire.h"
#include "Object/gameobj.h"
#include "Object/gvehicl.h"
#include "Object/mech.h"
#include "Object/mover.h"
#include "Object/objque.h"
#include "Object/objtype.h"
#include "Object/objwtch.h"
#include "Object/smokmgr.h"
#include "Object/team.h"
#include "Object/train.h"
#include "Object/warrior.h"
#include "Sound/soundsys.h"
#include "Terrain/terrain.h"
#include "Terrain/terrmap.h"
#include "Vfx/vfx.h"
#include "gui/aport.h"
#include "gui/display.h"
#include "Vfx/sprites.h"
#include "abl/ablgame.h"
#include "abl/ablgen.h"
#include "ai/move.h"
#include "gui/asystem.h"
#include "gui/events.h"
#include "main.h"
#include "mission/scenario.h"
#include "network/multplyr.h"
#include "gui/atextbox.h"
#include "sprite/mactor.h"
#include "sprite/sprtmgr.h"
#include "iface/iface.h"

#if defined(_WIN32)
#define PROBE extern "C" __declspec(dllexport)
#else
#define PROBE extern "C" __attribute__((visibility("default")))
#endif

namespace {
struct Global {
  uint32_t address;
  void* where;
  uint32_t size;
};
#define G(name, addr) {addr, &name, sizeof name}
const Global globals[] = {
    G(TacOrderQueuePos, 0x007f04f4), G(NumCameraDrones, 0x007dd018), G(events.turn, 0x007f09c0),
    G(createdPartRoster, 0x00808ca8), G(currentCreatorPart, 0x00809438), G(MaxVisualRadius, 0x008093fc),
    G(WeaponRange, 0x00791888), G(DefaultAttackRange, 0x00791894), G(visualRangeTable, 0x008087c0),
    G(forceAlways, 0x00809f6c), G(drawRevealedTacMap, 0x00809424), G(footPrints, 0x007a1c44),
    G(tonnageDivisor, 0x007a1c48), G(resourcesPerTonDivided, 0x007a1c4c), G(globalPlayerSkills, 0x00808fd0),
    G(globalEnemySkills, 0x00808c9c), G(globalPlayerWeapons, 0x00808c90), G(globalEnemyWeapons, 0x00808fc8),
    G(globalSalvageModifier, 0x008093e4), G(WarpFactor, 0x007a9e30), G(MechClassWeights, 0x00790d80),
    G(DefaultMechJumpCost, 0x00790e54), G(DefaultMechCrashAvoidSelf, 0x00790e40),
    G(DefaultMechCrashAvoidPath, 0x00790e44), G(DefaultMechCrashBlockSelf, 0x00790e48),
    G(DefaultMechCrashBlockPath, 0x00790e4c), G(DefaultMechCrashYieldTime, 0x00790e50),
    G(MechPilotCheckConditions, 0x00790e2c), G(MechPilotCheckTerrainEffect, 0x007de54c),
    G(AttackerMoveModifier, 0x00790d30), G(MechHitLocationTable, 0x00790d94), G(TargetMoveModifierTable, 0x00790d58),
    G(CriticalHitTable, 0x00790d54), G(MechTransferHitTable, 0x00790e18), G(MechSalvageChance, 0x00790e3c),
    G(mechCollisionThreshold, 0x007de64c), G(objectCollisionThreshold, 0x007de650),
    G(tonnageCollisionThreshold, 0x007de654), G(treeDeflection, 0x007de658), G(mechPivotAngle, 0x007de65c),
    G(mechPivotThrottle, 0x007de660), G(GroundVehicleAttackerMoveModifier, 0x0078fd50),
    G(GroundVehicleCriticalHitTable, 0x0078fd60), G(gvCollisionThreshold, 0x007de508),
    G(gvObjectCollisionThreshold, 0x007de50c), G(gvTonnageCollisionThreshold, 0x007de510),
    G(gvTreeDeflection, 0x007de514), G(DefaultGroundVehicleCrashAvoidSelf, 0x007903ec),
    G(DefaultGroundVehicleCrashAvoidPath, 0x007903f0), G(DefaultGroundVehicleCrashBlockSelf, 0x007903f4),
    G(DefaultGroundVehicleCrashBlockPath, 0x007903f8), G(DefaultGroundVehicleCrashYieldTime, 0x007903fc),
    G(gvSweepTime, 0x007de518), G(gvWalkSpeed, 0x007de51c), G(gvHillSpeedFactor, 0x007de520),
    G(ElementalTargetNoJumpDistance, 0x0078f100), G(elmDamageOnImpact, 0x007dd0c8), G(MineDamage, 0x00808fd8),
    G(MineSplashDamage, 0x00808c8c), G(MineSplashRange, 0x00808bc0), G(MineExplosion, 0x00808c98),
    G(MineLayThrottle, 0x00808ca4), G(MineSweepThrottle, 0x00808fdc), G(MineWaitTime, 0x008093e0),
    G(totalSmokeSpheres, 0x00809428), G(totalSmokeShapeSize, 0x0080942c), G(maxFiresBurning, 0x007dd0d0),
    G(maxFireBurnTime, 0x0078f334), G(GameDifficulty, 0x007a5510), G(events.CurPlanet, 0x00807fe8),
    G(OverlayWeightTable, 0x00804728), G(worldUnitsPerMeter, 0x007a1c1c), G(metersPerWorldUnit, 0x007a1c20),
    G(singleStepMode, 0x0078db34), G(NumCommanders, 0x007dd08c), G(AlphaTable, 0x007f09d0),
    G(SpecialColor, 0x008021d0), G(ElementPool::size, 0x007f0964), G(ElementPool::dataEdge, 0x007f0968),
    G(ElementPool::elementCount, 0x007f096c),
};
#undef G
Scenario* siScenario = nullptr;
ScenarioInitState* siState = nullptr;
int32_t sgResult = 0;
SoundSystem* siSound = nullptr;
aSystem* siApplication = nullptr;
// UpdateDisplay's calls: the movie it finds shows (0x61e2e0 returns right after display) and counts them.
int32_t siDisplays = 0;
struct CountingMovie : aSmackerWindow {
  void display() override { ++siDisplays; }
};
CountingMovie* siMovie = nullptr;
MultiPlayer* siNet = nullptr;
char siMission[0x40] = {};
int32_t swResult = 0;
int32_t seResult = 0;

uint32_t address(const void* p) { return p != nullptr ? systemHeap->addressOf(p) : 0; }
uint32_t block(const void* p) { return p != nullptr ? heapObjectAddress(systemHeap, p) : 0; }
// 0..2 the clan, allied and Inner Sphere teams, 3 none, 4 another.
uint32_t teamIndex(const Team* t) {
  if (t == nullptr) return 3;
  return t == clanTeam ? 0 : t == alliedTeam ? 1 : t == innerSphereTeam ? 2 : 4;
}
}  // namespace

PROBE int32_t probe_si_count() { return int32_t(sizeof globals / sizeof globals[0]); }
PROBE void probe_si_table(uint32_t* addresses, uint32_t* sizes) {
  for (size_t i = 0; i < sizeof globals / sizeof globals[0]; i++) addresses[i] = globals[i].address, sizes[i] = globals[i].size;
}
// Every global's bytes, in the table's order (set: written from bytes instead).
PROBE uint32_t probe_si_globals(uint8_t* bytes, int32_t set) {
  uint32_t n = 0;
  for (const Global& g : globals) {
    if (set != 0) std::memcpy(g.where, bytes + n, g.size);
    else std::memcpy(bytes + n, g.where, g.size);
    n += g.size;
  }
  return n;
}

// The paths the sections read with; the stand-ins' state; a fresh Scenario.
PROBE void probe_si_setup(const char* shapes, const char* objects, const char* missions) {
  std::strcpy(shapesPath, shapes);
  std::strcpy(objectPath, objects);
  std::strcpy(missionPath, missions);
  std::strcpy(palettePath, "data\\palette\\");
  std::strcpy(saveTempPath, "data\\temp\\");
  if (siSound == nullptr) siSound = new SoundSystem;
  if (siApplication == nullptr) siApplication = new aSystem;
  if (siMovie == nullptr) siMovie = ::new (static_cast<void*>(new unsigned char[sizeof(CountingMovie)])) CountingMovie;
  siDisplays = 0;
  delete siScenario;
  siScenario = new Scenario;
}

// connectShape, waypointMarkers, MasterComponentList: read (out) or set (set != 0, from out).
PROBE void probe_si_pointers(int32_t set, uint8_t** out) {
  if (set != 0) {
    connectShape = out[0], waypointMarkers = out[1];
    MasterComponentList = reinterpret_cast<MasterComponent*>(out[2]);
    return;
  }
  out[0] = connectShape, out[1] = waypointMarkers, out[2] = reinterpret_cast<uint8_t*>(MasterComponentList);
}

// Section A (section 0; ABL's heaps from address on) or B (1), as Scenario::init runs them.
PROBE void probe_si_run(uint32_t ablAddress, int32_t section) {
  SoundSystem* const sound = soundSystem;
  aSystem* const app = application;
  const int32_t useBefore = useSound, critBefore = shell.inMouseCritSec;
  const int32_t overBefore = shell.movieOver;
  soundSystem = siSound, application = siApplication, useSound = 0, shell.inMouseCritSec = 1;
  siApplication->smackerMovie = siMovie, shell.movieOver = 0;
  if (section == 0) {
    HeapManager::nextHeapAddress = ablAddress;
    siState = new ScenarioInitState;
    siScenario->initPrelude();
  } else if (section == 1) {
    siScenario->initGameSystem(*siState);
  } else if (section == 2) {
    siScenario->initMissionFile(*siState, siMission);
  } else if (section == 3) {
    swResult = siScenario->initWorldSystems(*siState);
    if (swResult == 0) siScenario->initTerrain(nullptr);
  } else if (section == 4) {
    seResult = siScenario->initScript(*siState);
  } else if (section == 5) {
    siScenario->initParts();
  } else {
    events.scenario = siScenario;  // (Mission::StartScenario's, 0x72bb16: init runs on the global scenario)
    sgResult = siScenario->initFinish(*siState);
    delete siState;  // (init's return: its frame's names let go, 0x73676b..0x736797)
    siState = nullptr;
  }
  siApplication->smackerMovie = nullptr, shell.movieOver = overBefore;
  soundSystem = sound, application = app, useSound = useBefore, shell.inMouseCritSec = critBefore;
}

// UpdateDisplay's calls since probe_si_setup.
PROBE int32_t probe_si_displays() { return siDisplays; }

// probe_si_run's surroundings for each section, on (1) for a whole init run elsewhere (Mission::StartScenario's,
// test_mission_run.py), off (0) put back.
PROBE void probe_si_env(int32_t on) {
  static SoundSystem* sound = nullptr;
  static aSystem* app = nullptr;
  static int32_t use = 0, crit = 0, over = 0;
  if (on != 0) {
    sound = soundSystem, app = application, use = useSound, crit = shell.inMouseCritSec, over = shell.movieOver;
    soundSystem = siSound, application = siApplication, useSound = 0, shell.inMouseCritSec = 1;
    siApplication->smackerMovie = siMovie, shell.movieOver = 0;
    return;
  }
  siApplication->smackerMovie = nullptr, shell.movieOver = over;
  soundSystem = sound, application = app, useSound = use, shell.inMouseCritSec = crit;
}

// The scenario section G loaded, let go by Scenario::destroy (as EndScenario does), its palette kept as the game's.
PROBE void probe_si_destroy_loaded() {
  Scenario* const s = siScenario;
  if (s == nullptr) return;
  Palette* const before = s->savedPalette;
  s->savedPalette = nullptr;
  Terrain::terrainTacticalMap = nullptr;  // (probe_se_tacmap's stand-in, not the GUI heap's)
  s->destroy();
  if (before != nullptr) {
    before->destroy();
    delete before;
  }
  delete s;
  if (events.scenario == s) events.scenario = nullptr;
  siScenario = nullptr;
}

// The open GameSys.fit closed and deleted, its name freed, then ABLi_close (what the original's later sections and its destroy do).
PROBE void probe_si_end() {
  Scenario* const s = siScenario;
  if (s->scenarioFile != nullptr) {
    s->scenarioFile->close();
    delete s->scenarioFile;
    s->scenarioFile = nullptr;
  }
  if (gamePalette != nullptr && gamePalette != s->savedPalette) {
    gamePalette->destroy();
    delete gamePalette;
  }
  gamePalette = s->savedPalette;
  s->savedPalette = nullptr;
  for (int32_t i = 0; i < NumCommanders; ++i) {
    if (CommanderTable[i] != nullptr) {
      CommanderTable[i]->Commander::destroy();
      Commander::operator delete(CommanderTable[i]);
    }
    CommanderTable[i] = nullptr;
  }
  if (ElementList != nullptr) {
    ElementList->free();
    ElementBuffer::operator delete(ElementList);
    ElementList = nullptr;
  }
  ElementPool::free();
  if (siState != nullptr && siState->gameSys != nullptr) {
    siState->gameSys->close();
    delete siState->gameSys;
    siState->gameSys = nullptr;
  }
  delete siState;
  siState = nullptr;
  ABLi_close();
}

// The Scenario's words: +0x238, +0x278, +0x27c, +0x280, +0x284, +0x288 and +0x289 (bytes), whether +0x23c is set;
// then its queue: head == tail, the list's id (8 bytes), whether next, head and tail are set, blockNumber.
PROBE void probe_si_fields(uint32_t* out, uint8_t* id) {
  Scenario* const s = siScenario;
  out[0] = uint32_t(s->field238);
  std::memcpy(&out[1], &s->sightRange, 4);
  std::memcpy(&out[2], &s->field27c, 4);
  std::memcpy(&out[3], &s->maxWeaponRange, 4);
  std::memcpy(&out[4], &s->baseSensorRange, 4);
  out[5] = s->alwaysRevealed, out[6] = s->godMode;
  ObjectQueue* const q = s->scenarioObjectList;
  out[7] = q != nullptr;
  if (q == nullptr) return;
  out[8] = q->head == q->tail;
  ObjectQueueNode* const n = q->head;
  out[9] = n != nullptr;
  if (n == nullptr) return;
  std::memcpy(id, n->id, 8);
  out[10] = n->next != nullptr, out[11] = n->head != nullptr, out[12] = n->tail != nullptr;
  out[13] = uint32_t(n->blockNumber);
}

// GameDifficulty and the weapons' percentages (applyDifficultyWeapon's), for any test's shots.
PROBE void probe_difficulty(int32_t level, const int32_t* player, const int32_t* enemy) {
  GameDifficulty = level;
  globalPlayerWeapons[0] = player[0], globalPlayerWeapons[1] = player[1];
  globalEnemyWeapons[0] = enemy[0], globalEnemyWeapons[1] = enemy[1];
}

// The mission's name and the network game (none when on is 0); homeTeam and TeamTable cleared (a run that leaves
// them would keep last run's freed teams, whose addresses the two sides' allocators reuse differently).
PROBE void probe_si_mission(const char* name, int32_t on, int32_t localTeam, int32_t localPlayer) {
  std::snprintf(siMission, sizeof siMission, "%s", name);
  if (siNet == nullptr) siNet = ::new MultiPlayer;  // (not in systemHeap: the original side's is outside it)
  siNet->localTeam = localTeam, siNet->localPlayer = localPlayer;
  events.MPlayer = on != 0 ? siNet : nullptr;
  homeTeam = nullptr;
  TeamTable[0] = TeamTable[1] = TeamTable[2] = nullptr;
}

// What section C made, in the original's words (pointers into systemHeap as their blocks' addresses):
// the Scenario's (scenarioFile set, savedPalette, +0x244, +0x24c..+0x258, +0x25c, +0x28c) at 0; gamePalette's block
// and its 0xb8 bytes as 46 words at 8; each team (clan, allied, Inner Sphere: set, then +0x04..+0x24 less +0x10,
// +0x410, +0x7fc, +0x800, +0x804..+0x814) at 60; homeTeam and TeamTable[0..2] at 105; the six commanders (block,
// +0x04, its team, +0x8c..+0x98, groups set) at 109; HomeCommander's index at 157; ElementList at 158.
PROBE void probe_si_made(uint32_t* out, char* paletteName) {
  std::memset(out, 0, 180 * 4);
  Scenario* const s = siScenario;
  std::memcpy(paletteName, s->paletteName, sizeof s->paletteName);
  out[0] = s->scenarioFile != nullptr, out[1] = block(s->savedPalette), out[2] = s->duration;
  out[3] = uint32_t(s->numLargeStrikes), out[4] = uint32_t(s->numSmallStrikes);
  out[5] = uint32_t(s->numSensorStrikes), out[6] = uint32_t(s->numCameraStrikes), out[7] = s->musicTune;
  std::memcpy(&out[8], &s->cycleLength, 4);
  const Palette* const p = gamePalette;
  out[9] = block(p);
  if (p != nullptr) {
    uint32_t* const f = out + 10;
    f[0] = uint32_t(uint16_t(p->numColors)) | uint32_t(uint16_t(p->firstWord)) << 16;
    f[1] = address(p->rgb), f[2] = p->paletteSize, f[3] = address(p->bwPalette), f[4] = address(p->fadeDeltas);
    f[5] = address(p->extractPalettes), f[6] = uint32_t(p->maxFadeDelta), f[7] = uint32_t(p->fadeReady);
    f[8] = uint32_t(p->fadeTarget), f[9] = p->fadeColor[0] | p->fadeColor[1] << 8 | p->fadeColor[2] << 16;
    f[10] = address(p->depthTables), f[11] = uint32_t(p->numDepthAtHazeLevelTables), f[12] = address(p->depthTable);
    f[13] = uint32_t(p->numDepthHazeEntries), f[14] = uint32_t(p->numDepthHazeEntriesShift);
    f[15] = uint32_t(p->hazePaletteOffset);
    std::memcpy(f + 16, p->paletteFileName, 48);
    f[28] = address(p->paletteData), f[29] = uint32_t(p->field74), f[30] = uint32_t(p->numBitmapHazeLevelsCopy);
    f[31] = uint32_t(p->numBitmapHazeLevels), f[32] = uint32_t(p->numColorRanges);
    f[33] = uint32_t(p->numExtractPalettes), f[34] = address(p->colorRanges), f[35] = uint32_t(p->numAllFadeTables);
    f[36] = uint32_t(p->numFadeTables), f[37] = address(p->fadeTables), f[38] = address(p->allFadeTables);
    const int32_t tail[7] = {p->hazeShift, p->hazeOne, p->hazeHalf, p->minHazeDepth, p->maxHazeDepth,
                             p->altitudeShift, p->maxAltitude};
    std::memcpy(f + 39, tail, sizeof tail);
  }
  const Team* const teams[3] = {clanTeam, alliedTeam, innerSphereTeam};
  for (int k = 0; k < 3; k++) {
    uint32_t* const t = out + 60 + k * 15;
    const Team* const team = teams[k];
    t[0] = team != nullptr;
    if (team == nullptr) continue;
    t[1] = uint32_t(team->id), t[2] = uint32_t(team->alignment), t[3] = uint32_t(team->rosterSize);
    t[4] = uint32_t(team->field14), t[5] = uint32_t(team->field18), t[6] = uint32_t(team->field1c);
    t[7] = uint32_t(team->contactsPerFrame), t[8] = uint32_t(team->nextSensor);
    t[9] = uint32_t(team->lists.numLOSContacts), t[10] = uint32_t(team->lists.numSensorContacts);
    t[11] = uint32_t(team->lists.numEnemyContacts), t[12] = team->sensorsBlock;
    t[13] = uint32_t(team->maxSensors), t[14] = uint32_t(team->numSensors);
  }
  out[105] = teamIndex(homeTeam);
  for (int k = 0; k < 3; k++) out[106 + k] = teamIndex(TeamTable[k]);
  for (int i = 0; i < 6; i++) {
    uint32_t* const c = out + 109 + i * 8;
    const Commander* const commander = CommanderTable[i];
    c[0] = block(commander);
    if (commander == nullptr) continue;
    c[1] = uint32_t(commander->id), c[2] = teamIndex(commander->team);
    c[3] = uint32_t(commander->numSmallStrikes), c[4] = uint32_t(commander->numLargeStrikes);
    c[5] = uint32_t(commander->numSensorStrikes), c[6] = uint32_t(commander->numCameraDrones);
    for (const MoverGroup* g : commander->groups) c[7] += g != nullptr;
  }
  out[157] = 7;
  for (int i = 0; i < 6; i++)
    if (HomeCommander == CommanderTable[i]) {
      out[157] = uint32_t(i);
      break;
    }
  if (HomeCommander == nullptr) out[157] = 6;
  const ElementBuffer* const e = ElementList;
  out[158] = block(e);
  if (e != nullptr) {
    out[159] = e->heap != nullptr, out[160] = e->elements != nullptr, out[161] = uint32_t(e->maxElements);
    out[162] = uint32_t(e->count), out[163] = uint32_t(e->maxGroups), out[164] = uint32_t(e->numGroups);
    out[165] = e->groups != nullptr, out[166] = uint32_t(e->groups != nullptr ? e->current - e->groups : -1);
    out[167] = uint32_t(e->groups != nullptr && e->lastGroup != nullptr ? e->lastGroup - e->order() : -1);
  }
}

// ---- Section D (MC1-196), test_scninit_world.py: what the section makes, each object made beside its block
// (heapObjectNew) recorded with the block, and ObjectBlockManager::updateAllObjects stood in (counted).
namespace {
std::unordered_map<const void*, std::pair<uint32_t, uint32_t>> swObjects;
std::vector<std::pair<uint32_t, uint32_t>> swGone;  // the blocks of those let go (their bytes the original's)
int32_t swUpdates = 0;
#define G(name, addr) {addr, &name, sizeof name}
const Global swGlobals[] = {
    G(dynamicFrameTiming, 0x00794734), G(newPosition, 0x007d8fa8), G(CollisionSystem::xGridSize, 0x007dd064),
    G(CollisionSystem::yGridSize, 0x007dd068), G(CollisionSystem::gridRadius, 0x007dd06c),
    G(CollisionSystem::maxObjects, 0x007dd070), G(CollisionSystem::maxCollisions, 0x007dd074),
    G(CollisionSystem::alertTime, 0x007dd07c), G(CollisionSystem::warningDist, 0x007dd080),
    G(SensorSystem::numSensors, 0x007dd0b8), G(leaveSwoopyOff, 0x007f0928), G(cellColToWorldCoord, 0x0080250c),
    G(cellToWorldCoord, 0x0080304c), G(tileColToWorldCoord, 0x00803058), G(tileRowToWorldCoord, 0x008035b8),
    G(cellRowToWorldCoord, 0x00803be8), G(tileMulMAPCELL_DIM, 0x00807be4), G(NumPathsInQueue, 0x00807ff0),
    G(MapCellDiagonal, 0x00807ff4), G(HalfMapCell, 0x00807ff8), G(VerticesMapSideDivTwo, 0x00807ffc),
    G(MetersMapSideDivTwo, 0x00808000), G(MetersPerCell, 0x00808014), G(usedBlockList, 0x00809498),
    G(moverBlockList, 0x008099cc),
};
#undef G
// The heaps D makes, in test_scninit_world.py's order.
HeapManager* swHeap(int32_t k) {
  switch (k) {
    case 0: return systemHeap;
    case 1: return objectCache;
    case 2: return ObjectTypeManager::objectTypeCache;
    case 3: return spriteManager != nullptr ? spriteManager->shapeHeap : nullptr;
    case 4: return spriteManager != nullptr ? spriteManager->dataHeap : nullptr;
    case 5: return AppearanceTypeList::appearanceHeap;
    case 6: return cameraList != nullptr ? cameraList->heap : nullptr;
    case 7: return craterManager != nullptr ? craterManager->craterHeap : nullptr;
    case 8: return craterManager != nullptr ? craterManager->shapeHeap : nullptr;
    case 9: return smokeManager != nullptr ? smokeManager->objectHeap : nullptr;
    case 10: return smokeManager != nullptr ? smokeManager->sphereHeap : nullptr;
    case 11: return CollisionSystem::collisionHeap;
    case 12: return Terrain::terrainHeap;
    default: return nullptr;
  }
}
constexpr int32_t SW_HEAPS = 13;
// A pointer as the original's would read: an object beside its block as the block, one inside a heap as its
// address there, 0, or 1 (somewhere else).
uint32_t swMapped(const void* p) {
  if (p == nullptr) return 0;
  if (auto it = swObjects.find(p); it != swObjects.end()) return it->second.first;
  for (int32_t k = 0; k < SW_HEAPS; k++) {
    HeapManager* h = swHeap(k);
    const auto* b = static_cast<const uint8_t*>(p);
    if (h != nullptr && h->heap != nullptr && b >= h->heap && b < h->heap + h->totalSize) return h->addressOf(p);
  }
  return 1;
}
}  // namespace

PROBE void probe_sd_setup() {
  heapObjectMade = [](const void* p, uint32_t address, uint32_t size) { swObjects[p] = {address, size}; };
  heapObjectFreed = [](const void* p) {
    if (auto it = swObjects.find(p); it != swObjects.end()) swGone.push_back(it->second), swObjects.erase(it);
  };
  terrainHooks.objectBlocksUpdateAll = [] { swUpdates++; };
  objectTypeManager = nullptr;  // probe_ot_setup's (the original's is 0 until startObjects)
}
PROBE int32_t probe_sd_result() { return swResult; }
PROBE int32_t probe_sd_updates() { return swUpdates; }
// The objects made beside their blocks, and those let go since: (block, size) pairs, as many as fit; the count.
PROBE int32_t probe_sd_objects(uint32_t* out, int32_t max) {
  int32_t n = 0;
  for (const auto& [p, b] : swObjects) {
    if (n < max) out[2 * n] = b.first, out[2 * n + 1] = b.second;
    n++;
  }
  for (const auto& b : swGone) {
    if (n < max) out[2 * n] = b.first, out[2 * n + 1] = b.second;
    n++;
  }
  return n;
}
PROBE void probe_sd_heaps(HeapManager** out) {
  for (int32_t k = 0; k < SW_HEAPS; k++) out[k] = swHeap(k);
}
PROBE int32_t probe_sd_count() { return int32_t(sizeof swGlobals / sizeof swGlobals[0]); }
PROBE void probe_sd_table(uint32_t* addresses, uint32_t* sizes) {
  for (size_t i = 0; i < sizeof swGlobals / sizeof swGlobals[0]; i++)
    addresses[i] = swGlobals[i].address, sizes[i] = swGlobals[i].size;
}
PROBE void probe_sd_globals(uint8_t* bytes) {
  for (const Global& g : swGlobals) std::memcpy(bytes, g.where, g.size), bytes += g.size;
}
// The pointers D sets, as swMapped reads them, in test_scninit_world.py's POINTERS order.
PROBE void probe_sd_pointers(uint32_t* out) {
  const void* const pointers[] = {
      craterManager, cameraList, spriteManager, appearanceTypeList, sensorSystemManager, potentialContactManager,
      smokeManager, collisionSystem, land, GameMap, GameObjectMap, PathManager, PathFindMap, GlobalMoveMap,
      objectTypeManager, ObjectTypeManager::objectFile, objectList, clanMechList, innerSphereMechList, iconList,
      weaponList, objectWatchers, SensorSystem::sortList, globalCollisionAlert, scaleTable, Terrain::terrainName,
      siScenario->sensorShapes[0], siScenario->sensorShapes[1], siScenario->sensorShapes[2],
      siScenario->sensorShapes[3], siScenario->sensorShapes[4], siScenario->sensorShapes[5]};
  for (size_t i = 0; i < sizeof pointers / sizeof pointers[0]; i++) out[i] = swMapped(pointers[i]);
}
// The Scenario's fields D reads into: +0xc, +0x60, +0x64, +0x68, +0xbc; the four names (0x50 each).
PROBE void probe_sd_fields(uint32_t* out, char* names) {
  const Scenario* s = siScenario;
  out[0] = s->cameraHeapSize, out[1] = s->objectHeapSize, out[2] = s->objectTypeHeapSize, out[3] = s->numObjects;
  out[4] = s->spriteHeapSize;
  std::memcpy(names, s->cameraFileName, 0x50), std::memcpy(names + 0x50, s->objectFileName, 0x50);
  std::memcpy(names + 0xa0, s->spriteFileName, 0x50), std::memcpy(names + 0xf0, s->terrainFileName, 0x50);
}
PROBE void probe_sd_land(Terrain** out) { out[0] = land; }
PROBE void probe_sd_memory(int32_t use90, uint32_t totalPhys, int32_t force32, int32_t force16) {
  use90PixelSprite = use90, memoryTotalPhys = totalPhys, force32MB = force32, force16MB = force16;
}
// Scenario::init's return after D (0x00732a19): its locals let go.
PROBE void probe_sd_return() {
  delete siState;
  siState = nullptr;
}

// ---- Section E (MC1-197), test_scninit_script.py: the tactical map's pane on the test's window, the globals and
// the Scenario's fields E writes, its pilots.
namespace {
WINDOW seWindow{};
PANE sePane{};
alignas(aPort) unsigned char sePortRoom[sizeof(aPort)];  // (never destroyed: aPort's destructor frees through the
aPort* sePort = nullptr;                                  // heaps, gone at exit; its operator new is guiHeap's)
alignas(TacticalMap) uint8_t seTacMapStorage[sizeof(TacticalMap)];  // (an aObject: not destroyed at exit)
TacticalMap& seTacMap = *::new (seTacMapStorage) TacticalMap;
char seTitle[0x400] = {};
int32_t seTitles = 0;
#define G(name, addr) {addr, &name, sizeof name}
const Global seGlobals[] = {
    G(NumMarines, 0x007de524), G(missionAppName, 0x00808fe0), G(WindowTitle, 0x007f050c),
    G(MechWarrior::numWarriors, 0x007f04e4),
};
#undef G
}  // namespace

PROBE int32_t probe_se_tacmap_made() { return Terrain::terrainTacticalMap != nullptr; }
PROBE void probe_se_tacmap(uint8_t* buffer, int32_t xMax, int32_t yMax) {
  seWindow = WINDOW{buffer, xMax, yMax, nullptr, nullptr};
  sePane = PANE{&seWindow, 0, 0, xMax, yMax};
  if (sePort == nullptr) sePort = ::new (static_cast<void*>(sePortRoom)) aPort;
  sePort->frameValue = &sePane;
  seTacMap.mapPort = sePort;
  Terrain::terrainTacticalMap = buffer != nullptr ? &seTacMap : nullptr;
  ::display.setTitle = [](const char* title) {
    std::snprintf(seTitle, sizeof seTitle, "%s", title);
    seTitles++;
  };
}
// The last title the port's display was given; how many.
PROBE int32_t probe_se_titles(char* out) {
  std::memcpy(out, seTitle, sizeof seTitle);
  return seTitles;
}
// The ABL sizes ABLi_init is given (0x007a5464..0x007a547c), as system.cfg's [ABL] block sets them.
PROBE void probe_se_abl_sizes(const uint32_t* v) {
  AblSymbolTableHeapSize = v[0], AblStackHeapSize = v[1], AblCodeHeapSize = v[2], AblRunTimeStackSize = v[3];
  AblMaxCodeBlockSize = v[4], AblMaxRegisteredModules = v[5], AblMaxStaticVariables = v[6];
}
PROBE int32_t probe_se_result() { return seResult; }
PROBE int32_t probe_se_count() { return int32_t(sizeof seGlobals / sizeof seGlobals[0]); }
PROBE void probe_se_table(uint32_t* addresses, uint32_t* sizes) {
  for (size_t i = 0; i < sizeof seGlobals / sizeof seGlobals[0]; i++)
    addresses[i] = seGlobals[i].address, sizes[i] = seGlobals[i].size;
}
PROBE void probe_se_globals(uint8_t* bytes) {
  for (const Global& g : seGlobals) std::memcpy(bytes, g.where, g.size), bytes += g.size;
}
// +0x1b0, +0x1b4, +0x1b8 (as nonzero), +0x1bc, +0x214, +0x218 (its block), +0x21c; +0x160 (0x50 bytes).
PROBE void probe_se_fields(uint32_t* out, char* script) {
  const Scenario* s = siScenario;
  out[0] = uint32_t(s->scriptHandle), out[1] = s->module, out[2] = s->moduleParams != 0, out[3] = s->multiplayHandler;
  out[4] = uint32_t(s->numWarriors), out[5] = block(s->warriors), out[6] = s->captureChance;
  std::memcpy(script, s->scenarioScript, 0x50);
}
PROBE MechWarrior* probe_se_warrior(int32_t i) { return siScenario->warriors[i]; }

// ---- Section F (MC1-198).
PROBE int32_t probe_sf_count() { return siScenario->numParts; }
// Part i's bytes as the original's 0x58 (its object's pointer left 0), and its object.
PROBE GameObject* probe_sf_part(int32_t i, uint8_t* image) {
  std::memset(image, 0, 0x58);
  if (siScenario->parts == nullptr) return nullptr;
  const ScenarioPart& p = siScenario->parts[i];
  auto put = [image](int off, const void* v, size_t n) { std::memcpy(image + off, v, n); };
  put(0x04, &p.objectNumber, 4), put(0x08, &p.paintScheme, 4), put(0x0c, &p.awake, 4), put(0x10, &p.onMap, 4);
  put(0x14, &p.destroyed, 4), put(0x18, &p.x, 4), put(0x1c, &p.y, 4), put(0x20, &p.z, 4), put(0x24, &p.velocity, 4);
  put(0x28, &p.rotation, 4), put(0x2c, &p.gesture, 4), put(0x30, &p.alignment, 1), put(0x31, &p.team, 1);
  put(0x32, p.pad32, 2), put(0x34, &p.commanderId, 4), put(0x38, &p.field38, 4), put(0x3c, &p.controlType, 4);
  put(0x40, &p.controlData, 4), put(0x44, p.profile, 12), put(0x50, &p.warriorIndex, 4), put(0x54, &p.unitNumber, 4);
  return p.object;
}
PROBE int32_t probe_sf_class(const GameObject* o) { return o != nullptr ? o->objectClass : -1; }
// The table's block (systemHeap's address), InfluenceRadius and InfluenceTime's bits, trainManager made.
PROBE void probe_sf_globals(uint32_t* out) {
  out[0] = siScenario->parts != nullptr ? heapObjectAddress(systemHeap, siScenario->parts) : 0;
  std::memcpy(out + 1, &InfluenceRadius, 4), std::memcpy(out + 2, &InfluenceTime, 4);
  out[3] = trainManager != nullptr;
}
// A port pointer's original address (the block of an object beside its block, or a heap's address); 1: neither.
PROBE uint32_t probe_sf_mapped(const void* p) { return swMapped(p); }
// The sides' teams (clanTeam, alliedTeam, innerSphereTeam).
PROBE void probe_sf_teams(Team** out) { out[0] = clanTeam, out[1] = alliedTeam, out[2] = innerSphereTeam; }

// ---- Section G (MC1-199).
PROBE int32_t probe_sg_result() { return sgResult; }
// The Scenario's and the world's words G sets (floats as their bits; pointers as their blocks, 1 for elsewhere).
PROBE void probe_sg_fields(uint32_t* out) {
  const Scenario* s = siScenario;
  auto bits = [](float f) {
    uint32_t v;
    std::memcpy(&v, &f, 4);
    return v;
  };
  int32_t k = 0;
  out[k++] = uint32_t(s->timeLimit), out[k++] = uint32_t(s->timeWarningA), out[k++] = uint32_t(s->timeWarningB);
  out[k++] = uint32_t(s->numObjectives);
  out[k++] = s->objectives != nullptr ? systemHeap->addressOf(s->objectives) : 0;
  out[k++] = s->output, out[k++] = uint32_t(s->noise), out[k++] = uint32_t(s->noiseOdds), out[k++] = uint32_t(s->turnsB);
  out[k++] = s->scenarioFile != nullptr;
  for (Team* t : {clanTeam, alliedTeam, innerSphereTeam})
    out[k++] = t != nullptr ? uint32_t(t->field14) : 0, out[k++] = t != nullptr ? uint32_t(t->field18) : 0;
  out[k++] = uint32_t(currentCreatorPart), out[k++] = uint32_t(startMusic), out[k++] = uint32_t(events.scenarioEndTurn);
  out[k++] = bits(events.scenarioTime), out[k++] = MissionStartTime, out[k++] = bits(runningTime);
  out[k++] = bits(events.actualTime), out[k++] = connectShape != nullptr, out[k++] = swMapped(eye);
}
PROBE void probe_sg_objectives(uint8_t* out) {
  std::memset(out, 0, 0x3f0);
  if (siScenario->objectives != nullptr) std::memcpy(out, siScenario->objectives, 0x3f0);
}
PROBE void probe_sg_roster(int32_t* out) {
  for (int32_t k = 0; k < kCreatedPartRosterSize; k++) out[2 * k] = createdPartRoster[k].part, out[2 * k + 1] = createdPartRoster[k].created;
}
// Commander c's group g: its block, id, count, movers (their blocks), point, disbandOnNoPoint; 0 for none.
PROBE int32_t probe_sg_group(int32_t c, int32_t g, uint32_t* out) {
  std::memset(out, 0, 17 * 4);
  Commander* const commander = c < NumCommanders ? CommanderTable[c] : nullptr;
  MoverGroup* const group = commander != nullptr ? commander->getGroup(g) : nullptr;
  if (group == nullptr) return 0;
  out[0] = heapObjectAddress(systemHeap, group), out[1] = uint32_t(group->id), out[2] = uint32_t(group->numMovers);
  for (int32_t k = 0; k < 12; k++) out[3 + k] = swMapped(group->movers[k]);
  out[15] = swMapped(group->point), out[16] = uint32_t(group->disbandOnNoPoint);
  return 1;
}
// A team's roster: its block and part ids (as many as fit); its size.
PROBE int32_t probe_sg_team_roster(int32_t which, uint32_t* out, int32_t room) {
  Team* const t = which == 0 ? clanTeam : which == 1 ? alliedTeam : innerSphereTeam;
  if (t == nullptr) return -1;
  out[0] = t->roster != nullptr ? systemHeap->addressOf(t->roster) : 0;
  for (int32_t k = 0; k < t->rosterSize && k + 1 < room; k++) out[1 + k] = uint32_t(t->roster[k]);
  return t->rosterSize;
}
// The interface's calls G's groups make (InterfaceObject::setPoint 0x6d3180, AddMech 0x6d0450), logged: kind 71 or
// 72, then the arguments.
namespace {
std::vector<std::array<uint32_t, 5>> sgLog;
}
PROBE void probe_sg_hooks() {
  sgLog.clear();
  interfaceHooks.called = [](uint32_t address, int32_t partId, int32_t groupId, int32_t awake, int32_t arg) {
    if (address == 0x6d3180) sgLog.push_back({71, uint32_t(partId), uint32_t(groupId), 0, 0});
    if (address == 0x6d0450) sgLog.push_back({72, uint32_t(partId), uint32_t(groupId), uint32_t(awake), uint32_t(arg)});
  };
  // F's network rosters (MultiPlayer 0x6059c0, 0x605a20, 0x605960), logged as 73, 74, 75.
  scenarioHooks.addToMoverRoster = [](Mover* m) { sgLog.push_back({73, swMapped(m), 0, 0, 0}); };
  scenarioHooks.addToPlayerMoverRoster = [](int32_t player, Mover* m) {
    sgLog.push_back({74, uint32_t(player), swMapped(m), 0, 0});
  };
  scenarioHooks.addToLocalMovers = [](Mover* m) { sgLog.push_back({75, swMapped(m), 0, 0, 0}); };
}
PROBE int32_t probe_sg_log(uint32_t* out, int32_t room) {
  int32_t n = 0;
  for (const auto& e : sgLog)
    for (uint32_t v : e)
      if (n < room) out[n++] = v;
  return int32_t(sgLog.size());
}
// A network game's check-in (MultiPlayer::sendPlayerCheckIn 0x6067d0): the message buffer at +0x8, isServer, the
// local player's id; the unported calls logged (kind 1 handleAppPlayerCheckIn, 2 SendMessageToServerGuaranteed).
namespace {
uint8_t sgMessage[0x400];
std::vector<std::array<uint32_t, 5>> sgNetLog;
}
int32_t sgHeld = 0;
PROBE void probe_sg_net(int32_t isServer, uint32_t playerId, int32_t preset) {
  MultiPlayer* const net = static_cast<MultiPlayer*>(events.MPlayer);
  std::memset(sgMessage, 0xcd, sizeof sgMessage);
  sgNetLog.clear();
  net->messageBuffer = sgMessage, net->isServer = isServer, net->localMovers[0] = nullptr, net->chatCallback = nullptr;
  for (int32_t& v : net->checkedIn) v = preset;
  static uint32_t id;
  id = playerId;
  net->sessionManager = &testSessionPlayers({id}, id);
  multiPlayerHooks.handleAppPlayerCheckIn = [](uint32_t from, const void* message) {
    sgNetLog.push_back({1, from, uint32_t(static_cast<const uint8_t*>(message) - sgMessage), 0, 0});
  };
  sgHeld = testSessionManager().x58->count;
}
// The message's first 16 bytes, checkedIn[6], the chat callback (1 ScenarioChatCallback), then the log.
PROBE int32_t probe_sg_net_state(uint8_t* message, int32_t* checked, uint32_t* log, int32_t room) {
  const MultiPlayer* const net = static_cast<MultiPlayer*>(events.MPlayer);
  // the check-ins sent to the server: held in the manager's server list (the message's copy, from messageBuffer)
  SessionManager& manager = testSessionManager();
  int32_t i = 0;
  for (FIDPMsgLink* at = manager.x58->head; at; at = at->next)
    if (i++ >= sgHeld) sgNetLog.push_back({2, 0, at->message->dataSize, 0, 0});
  while (manager.x58->count > 0) {  // (back to the empty queue)
    manager.emptyQueue->Add(manager.x58->Head());
    manager.x58->TossHead();
  }
  sgHeld = 0;
  std::memcpy(message, sgMessage, 16);
  std::memcpy(checked, net->checkedIn, sizeof net->checkedIn);
  int32_t n = 0;
  for (const auto& e : sgNetLog)
    for (uint32_t v : e)
      if (n < room) log[n++] = v;
  return net->chatCallback == ScenarioChatCallback ? int32_t(sgNetLog.size()) : -1 - int32_t(sgNetLog.size());
}
// Each of the six commanders: +0x8c..+0x98 (the strikes), its team (0 clan, 1 allied, 2 Inner Sphere, 3 none, 4
// another).
PROBE void probe_sg_commanders(uint32_t* out) {
  for (int32_t c = 0; c < 6; c++) {
    const Commander* const k = CommanderTable[c];
    uint32_t* const o = out + 5 * c;
    if (k == nullptr) {
      std::memset(o, 0, 20);
      continue;
    }
    o[0] = uint32_t(k->numSmallStrikes), o[1] = uint32_t(k->numLargeStrikes);
    o[2] = uint32_t(k->numSensorStrikes), o[3] = uint32_t(k->numCameraDrones);
    const Team* const t = k->team;
    o[4] = t == nullptr ? 3 : t == clanTeam ? 0 : t == alliedTeam ? 1 : t == innerSphereTeam ? 2 : 4;
  }
}
