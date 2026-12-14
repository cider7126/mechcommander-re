// The mission results screen's probe (tests/differential/test_missionres.py, MC1-188): one MissionResultsScreen on
// the widgets' heaps, fonts and screen (probe.cpp's probe_wg_setup), its fields, pilots, objectives and globals set
// from the test's numbers, and its drawing calls run. The original's samples (0x73a6f0, 0x73a5d0) are logged here
// through missionResultsHooks.sound.
#include <cstdint>
#include <cstring>
#include <new>
#include <vector>

#include "Camera/camera.h"
#include "netsession.h"
#include "Color/Color.h"
#include "Lib/Heap.h"
#include "Object/mover.h"
#include "Object/team.h"
#include "Object/warrior.h"
#include "Sound/soundsys.h"
#include "Terrain/terrain.h"
#include "Terrain/terrmap.h"
#include "gui/abutton.h"
#include "gui/aport.h"
#include "gui/asystem.h"
#include "gui/events.h"
#include "gui/mouse.h"
#include "main.h"
#include "mission/mission.h"
#include "mission/scenario.h"
#include "network/multplyr.h"
#include "iface/iface.h"

#if defined(_WIN32)
#define PROBE extern "C" __declspec(dllexport)
#else
#define PROBE extern "C" __attribute__((visibility("default")))
#endif

namespace {
MissionResultsScreen* mrScreen = nullptr;
Scenario* mrScenario = nullptr;
Team* mrTeam = nullptr;
std::vector<MechWarrior*> mrWarriors;
std::vector<Mover*> mrMovers;
std::vector<char*> mrTexts;
std::vector<int32_t> mrSounds;  // pairs: betty, sample
std::vector<aObject*> mrIcons;
std::vector<aPort*> mrIconPorts;
ScenarioObjective mrObjectives[9];
MechWarrior* mrWarriorTable[17];
Mission mrMission;
MultiPlayer mrMultiPlayer;
// The tactical map the screen takes its text window from: removeChild (vtable +0x2c) is logged as the original's stub is.
struct MrTacticalMap : TacticalMap {
  void removeChild(aObject*) override;
};
alignas(MrTacticalMap) uint8_t mrTacticalMapStorage[sizeof(MrTacticalMap)];
MrTacticalMap* mrTacticalMap = nullptr;

void mrSound(int32_t betty, uint32_t sample) {
  mrSounds.push_back(betty);
  mrSounds.push_back(int32_t(sample));
}
std::vector<int32_t> mrIconIds;
// The interface the screen reads: its scroll rate and its units not on the bar (GetMechIconFromID), its bar empty.
InterfaceObject* mrInterface() {
  static InterfaceObject made;
  alignas(aMechBar) static unsigned char barStorage[sizeof(aMechBar)];  // (not on guiHeap, which the test compares)
  if (made.mechBar == nullptr) made.mechBar = ::new (barStorage) aMechBar;
  events.theInterface = &made;
  return &made;
}

// The screen's int fields by the original's offset.
int32_t* mrField(int32_t off) {
  MissionResultsScreen* s = mrScreen;
  switch (off) {
    case 0x4ac: return &s->stage;
    case 0x4b0: return &s->index;
    case 0x4b4: return &s->cursorY;
    case 0x4d4: return &s->pilotCount;
    case 0x4d8: return &s->stats[0];
    case 0x4dc: return &s->stats[1];
    case 0x4e0: return &s->stats[2];
    case 0x4e4: return &s->stats[3];
    case 0x4e8: return &s->stats[4];
    case 0x4ec: return &s->resourcePoints;
    case 0x4f0: return &s->scrollUp.left;
    case 0x4f4: return &s->scrollUp.top;
    case 0x4f8: return &s->scrollUp.right;
    case 0x4fc: return &s->scrollUp.bottom;
    case 0x500: return &s->scrollDown.left;
    case 0x504: return &s->scrollDown.top;
    case 0x508: return &s->scrollDown.right;
    case 0x50c: return &s->scrollDown.bottom;
    case 0x510: return &s->scrollTab.left;
    case 0x514: return &s->scrollTab.top;
    case 0x518: return &s->scrollTab.right;
    case 0x51c: return &s->scrollTab.bottom;
    case 0x54c: return reinterpret_cast<int32_t*>(&s->nextTick);
    case 0x550: return &s->objectiveHeader;
    case 0x554: return &s->skip;
    case 0x558: return &s->ended;
    default: return nullptr;
  }
}
const int32_t mrOffsets[] = {0x4ac, 0x4b0, 0x4b4, 0x4d4, 0x4d8, 0x4dc, 0x4e0, 0x4e4, 0x4e8, 0x4ec, 0x4f0, 0x4f4, 0x4f8,
                             0x4fc, 0x500, 0x504, 0x508, 0x50c, 0x510, 0x514, 0x518, 0x51c, 0x550, 0x554, 0x558};
}  // namespace

// The screen made on the widgets' setup: aObject::init(0x28, 0xf, 0x230, 0x1bc) and nothing of the screen's own init
// (its pictures come from art.pak). Its sample log and hooks cleared.
PROBE int32_t probe_res_make() {
  missionResultsHooks = MissionResultsHooks{};
  missionResultsHooks.sound = mrSound;
  mrInterface();
  mrSounds.clear();
  mrScreen = new MissionResultsScreen;
  const int32_t result = mrScreen->aObject::init(0x28, 0xf, 0x230, 0x1bc, nullptr);
  events.screenWindow->addChild(mrScreen);
  mrMission = Mission{};
  events.mission = &mrMission;
  mrMission.resultsScreen = mrScreen;
  return result;
}

PROBE void probe_res_detach() { events.screenWindow->removeChild(mrScreen); }

PROBE void probe_res_free() {
  if (mrScreen == nullptr) return;
  mrScreen->ended = 1;
  mrScreen->upArrow = mrScreen->downArrow = nullptr;
  mrScreen->destroy();
  delete mrScreen;
  mrScreen = nullptr;
  events.mission = nullptr;
}

PROBE void probe_res_set(int32_t off, int32_t value) {
  if (int32_t* f = mrField(off)) *f = value;
}

// The int fields (probe_res_set's), then the pointers as 0 or 1, the pilots' table scores and ranks.
PROBE int32_t probe_res_state(int32_t* out) {
  std::vector<int32_t> v;
  for (int32_t off : mrOffsets) v.push_back(*mrField(off));
  v.push_back(int32_t(mrScreen->nextTick));
  v.insert(v.end(), {mrScreen->donePort ? 1 : 0, mrScreen->failedPort ? 1 : 0, mrScreen->port4c4 ? 1 : 0,
                     mrScreen->text ? 1 : 0, mrScreen->pilots ? 1 : 0});
  if (mrScreen->pilots)
    for (int32_t k = 0; k < mrScreen->pilotCount; ++k) {
      const PilotRecord& r = mrScreen->pilots[k];
      int32_t who = -1;
      for (size_t w = 0; w < mrWarriors.size(); ++w)
        if (mrWarriors[w] == r.warrior) who = int32_t(w);
      v.insert(v.end(), {who, r.skills[0], r.skills[1], r.skills[2], r.skills[3], r.rank, r.score});
    }
  v.push_back(int32_t(mrMission.state));
  std::memcpy(out, v.data(), v.size() * sizeof(int32_t));
  return int32_t(v.size());
}

PROBE int32_t probe_res_pixels(uint8_t* out) {
  aPort* port = mrScreen->portValue;
  if (!port || !port->bits()) return 0;
  const size_t n = size_t(port->width()) * size_t(port->height());
  std::memcpy(out, port->bits(), n);
  return int32_t(n);
}

PROBE int32_t probe_res_sounds(int32_t* out) {
  std::memcpy(out, mrSounds.data(), mrSounds.size() * sizeof(int32_t));
  const int32_t n = int32_t(mrSounds.size());
  mrSounds.clear();
  return n;
}

// The pictures the screen draws with (TGA files): the done and failed ports (null name: none).
PROBE void probe_res_ports(const char* done, const char* failed) {
  if (done) {
    mrScreen->donePort = new aPort;
    mrScreen->donePort->init(done);
  }
  if (failed) {
    mrScreen->failedPort = new aPort;
    mrScreen->failedPort->init(failed);
  }
}

// The globals the screen reads: 0 scenarioResult, 1 Solo, 2 MouseTicks, 3 the network game (non-null), 4 actualTime
// (as a float's bits), 5 gameOver, 6 InDemo, 7 nextGameState, 8 globalGameSegment, 9 gamePaused, 10 isMPlayerGame,
// 11 the sound's none (the screen's samples are logged only), 12 MaxPilotSkill, 13 MinPilotSkill, 14 SensorSkill (floats' bits).
PROBE void probe_res_global(int32_t which, int32_t v) {
  float f;
  std::memcpy(&f, &v, 4);
  switch (which) {
    case 0: events.scenarioResult = uint32_t(v); break;
    case 1: Solo = v; break;
    case 2: mouse.MouseTicks = uint32_t(v); break;
    case 3: events.MPlayer = v ? static_cast<void*>(&mrMultiPlayer) : nullptr; break;
    case 4: events.actualTime = f; break;
    case 5: gameOver = v; break;
    case 6: InDemo = v; break;
    case 7: nextGameState = uint32_t(v); break;
    case 8: shell.globalGameSegment = v; break;
    case 9: events.gamePaused = v; break;
    case 10: isMPlayerGame = v; break;
    case 12: MaxPilotSkill = f; break;
    case 13: MinPilotSkill = f; break;
    case 14: SensorSkill = f; break;
    default: break;
  }
}

// The scenario: its 9 objectives (0x70 bytes each, the original's layout) and how many it says.
PROBE void probe_res_scenario(int32_t count, const uint8_t* objectives, int32_t warriorCount) {
  if (mrScenario == nullptr) mrScenario = static_cast<Scenario*>(::operator new(sizeof(Scenario)));
  std::memset(static_cast<void*>(mrScenario), 0, sizeof(Scenario));
  std::memcpy(mrObjectives, objectives, sizeof mrObjectives);
  mrScenario->numObjectives = count;
  mrScenario->objectives = mrObjectives;
  mrScenario->numWarriors = warriorCount;
  mrScenario->warriors = mrWarriorTable;
  events.scenario = mrScenario;
}

PROBE void probe_res_no_scenario() { events.scenario = nullptr; }

// The home team: its alignment and its objectives' first and count.
PROBE void probe_res_team(int32_t alignment, int32_t first, int32_t count) {
  if (mrTeam == nullptr) mrTeam = new Team;
  mrTeam->alignment = alignment;
  mrTeam->field14 = first;
  mrTeam->field18 = count;
  homeTeam = mrTeam;
}

PROBE void probe_res_no_team() { homeTeam = nullptr; }

// Warrior k (1-based in the scenario's table), a mover of its own: v (doubles): 0 rank, 1 status, 2 alignment, 3 on the
// home team (its team pointer), 4 the mover's id, 5 has a mover, 6 wounds, 7-13 kills, 14-17 skill levels, 18-21
// skill points, 22 picture (index in the TGA files, 0 none), 23 localMoverId, 24-39 the name's bytes.
PROBE void probe_res_warrior(int32_t k, const double* v, const char* const* pictures) {
  while (int32_t(mrWarriors.size()) <= k) {
    mrWarriors.push_back(::new MechWarrior);
    mrMovers.push_back(::new Mover);
    mrTexts.push_back(nullptr);
  }
  MechWarrior* w = mrWarriors[size_t(k)];
  Mover* m = mrMovers[size_t(k)];
  w->rank = int8_t(v[0]);
  w->field34 = int32_t(v[1]);
  w->alignment = int8_t(v[2]);
  w->team = v[3] != 0 ? homeTeam : nullptr;
  m->partId = int32_t(v[4]);
  w->vehicle = v[5] != 0 ? m : nullptr;
  w->wounds = float(v[6]);
  for (int32_t i = 0; i < 7; ++i) {
    const int32_t kills = int32_t(v[7 + i]);
    std::memcpy(w->field6c + 0x44 + 8 * i, &kills, 4);
  }
  for (int32_t i = 0; i < 4; ++i) {
    w->skillLevel[i] = float(v[14 + i]);
    w->skillPoints[i] = float(v[18 + i]);
  }
  w->picture = int32_t(v[22]) ? const_cast<char*>(pictures[int32_t(v[22]) - 1]) : nullptr;
  m->localMoverId = int32_t(v[23]);
  delete[] mrTexts[size_t(k)];
  char* name = new char[17];
  for (int32_t i = 0; i < 16; ++i) name[i] = char(int32_t(v[24 + i]));
  name[16] = 0;
  mrTexts[size_t(k)] = name;
  m->netPlayerName = name;
  mrWarriorTable[k] = w;
}

// The pilots' table: its rows' warriors (indexes), starts, ranks and scores.
PROBE void probe_res_pilots(int32_t count, const int32_t* rows) {
  ::operator delete(mrScreen->pilots);
  mrScreen->pilots = nullptr;
  mrScreen->pilotCount = count;
  if (count < 0) return;
  mrScreen->pilots = static_cast<PilotRecord*>(::operator new(sizeof(PilotRecord) * (size_t(count) + 1)));
  std::memset(static_cast<void*>(mrScreen->pilots), 0, sizeof(PilotRecord) * (size_t(count) + 1));
  for (int32_t i = 0; i < count; ++i) {
    PilotRecord& r = mrScreen->pilots[i];
    r.warrior = rows[7 * i] >= 0 ? mrWarriors[size_t(rows[7 * i])] : nullptr;
    for (int32_t s = 0; s < 4; ++s) r.skills[s] = rows[7 * i + 1 + s];
    r.rank = rows[7 * i + 5];
    r.score = rows[7 * i + 6];
  }
}

// The test's icon: the original side's is an aObject (its vtable), so its virtuals are aObject's here too.
struct ResIcon : FriendlyMechIcon {
  ~ResIcon() override { aObject::destroy(); }
  int32_t init(int32_t x, int32_t y, int32_t w, int32_t h, const char* name = nullptr) override {
    return aObject::init(x, y, w, h, name);
  }
  void destroy() override { aObject::destroy(); }
  void enter() override { aObject::enter(); }
  void leave() override { aObject::leave(); }
  void draw() override { aObject::draw(); }
  void display() override { aObject::display(); }
  void drawBox(uint8_t color, int32_t left, int32_t top, int32_t right, int32_t bottom) override {
    aObject::drawBox(color, left, top, right, bottom);
  }
};

// An icon the interface would give for a mover id: an aObject with a port of its own and a picture port.
PROBE void probe_res_icon(int32_t id, int32_t w, int32_t h, const uint8_t* pixels, const char* picture) {
  // (0x540 bytes on guiHeap, as the test's original side makes it)
  auto* icon = ::new (aObject::newBlock(sizeof(ResIcon), 0x540)) ResIcon;
  icon->init(0, 0, w, h, nullptr);
  icon->partId = id;
  if (pixels && icon->portValue && icon->portValue->bits()) std::memcpy(icon->portValue->bits(), pixels, size_t(w) * size_t(h));
  auto* pic = new aPort;
  if (picture) pic->init(picture);
  icon->picture = pic;
  InterfaceObject* in = mrInterface();
  if (in->numReserve < 24) in->reserve[in->numReserve++] = icon;
  mrIcons.push_back(icon);
  mrIconIds.push_back(id);
  mrIconPorts.push_back(pic);
}

PROBE void probe_res_scroll_text(aObject* text) { mrScreen->text = static_cast<aScrollTextObject*>(text); }

PROBE void probe_res_arrows(aObject* up, aObject* down) {
  mrScreen->upArrow = up;
  mrScreen->downArrow = down;
}

PROBE void probe_res_forget_icons() {
  InterfaceObject* in = mrInterface();
  for (FriendlyMechIcon*& icon : in->reserve) icon = nullptr;
  in->numReserve = 0;
  mrIcons.clear();
  mrIconIds.clear();
  mrIconPorts.clear();
}

// The screen's calls: 0 drawRPs, 1 drawStats, 2 drawObjectives, 3 drawPilots, 4 drawMPPilots(a), 5 drawMPObjectives,
// 6 display, 7 handleEvent(a type, b x, c y, d key, e wParam), 8 the move-on button's event, 9 the pilot switch's.
PROBE int32_t probe_res_call(int32_t which, int32_t a, int32_t b, int32_t c, int32_t d, int32_t e) {
  switch (which) {
    case 0: mrScreen->drawRPs(); break;
    case 1: mrScreen->drawStats(); break;
    case 2: mrScreen->drawObjectives(); break;
    case 3: mrScreen->drawPilots(); break;
    case 4: mrScreen->drawMPPilots(a); break;
    case 5: mrScreen->drawMPObjectives(); break;
    case 6: mrScreen->display(); break;
    case 7: {
      aEvent ev;
      ev.clear();
      ev.type = a;
      ev.x = b;
      ev.y = c;
      ev.key = uint8_t(d);
      ev.wParam = uint32_t(e);
      mrScreen->handleEvent(&ev);
      break;
    }
    default: break;
  }
  if (events.mission->resultsScreen == nullptr) mrScreen = nullptr;  // the move-on's routine let it go
  return 0;
}

PROBE int32_t probe_res_compare(int32_t kind, int32_t a, int32_t b) {
  PilotRecord x{}, y{};
  x.score = a, y.score = b;
  if (kind == 0) return ComparePilots(&x, &y);
  int32_t ca[2] = {0, a}, cb[2] = {0, b};
  return CompareCommanders(ca, cb);
}

// gamePalette's haze tables (the screen's display reads one: Palette::getHazePalette(-7)).
PROBE void probe_res_palette(int32_t levels, int32_t offset, const uint8_t* table, int32_t size) {
  alignas(16) static uint8_t storage[sizeof(Palette)];  // (no constructor: it takes memory from the heaps)
  Palette* palette = reinterpret_cast<Palette*>(storage);
  static std::vector<uint8_t> tables;
  tables.assign(table, table + size);
  palette->numBitmapHazeLevels = levels;
  palette->hazePaletteOffset = offset;
  palette->fadeTables = tables.data();
  gamePalette = palette;
}

// The game's palette's colors (+0x04): 768 bytes, as StartScenario's InitAlphaLookup reads them.
PROBE void probe_res_palette_rgb(const uint8_t* rgb) {
  static std::vector<uint8_t> colors;
  colors.assign(rgb, rgb + 0x300);
  gamePalette->rgb = colors.data();
}

// theInterface: its scroll rate (+0xae) and its bar's icons (GetMechIconFromID).
PROBE void probe_res_interface(int32_t rate) { mrInterface()->scrollStart = int16_t(rate); }

// ---- init and activate's worlds ----
namespace {
std::vector<int32_t> mrHookLog;      // 2 hide tags, 5 the tactical map's child removed
void MrTacticalMap::removeChild(aObject*) { mrHookLog.push_back(5); }
std::vector<SensorSystem*> mrSensors;
std::vector<std::vector<MoverArmorLocation>> mrArmor;
std::vector<std::vector<MoverBodyLocation>> mrBody;
ObjectQueueNode* mrClan = nullptr;
ObjectQueueNode* mrInner = nullptr;
}  // namespace

PROBE void probe_res_artpath(const char* dir) { std::snprintf(artPath, sizeof artPath, "%s", dir); }

// The screen made by its own init (the window's pictures from artPath), and put on the screen window.
PROBE int32_t probe_res_make_init(int32_t addChild) {
  missionResultsHooks = MissionResultsHooks{};
  missionResultsHooks.sound = mrSound;
  mrInterface();
  interfaceHooks.called = [](uint32_t address, int32_t, int32_t, int32_t, int32_t) {
    if (address == 0x6d2ba0) mrHookLog.push_back(2);
  };
  mrSounds.clear();
  mrHookLog.clear();
  mrScreen = new MissionResultsScreen;
  const int32_t result = mrScreen->init();
  if (addChild) events.screenWindow->addChild(mrScreen);
  mrMission = Mission{};
  events.mission = &mrMission;
  mrMission.resultsScreen = mrScreen;
  return result;
}

// Player n (numbered n, id n + 1) of MPlayer's session manager; player 0 starts the list again.
PROBE void probe_res_player(int32_t n, const char* name) {
  if (n == 0) testSessionClear();
  testSessionAdd(uint32_t(n + 1), n, name);
}
PROBE void probe_res_session(int32_t on) {
  mrMultiPlayer.sessionManager = on ? &testSessionManager() : nullptr;
  mrMultiPlayer.held = 0;
}
PROBE void probe_res_tactical_text(aObject* text) {
  if (mrTacticalMap == nullptr) mrTacticalMap = ::new (mrTacticalMapStorage) MrTacticalMap;
  mrTacticalMap->text = static_cast<aScrollTextObject*>(text);
  Terrain::terrainTacticalMap = mrTacticalMap;
}

// Warrior k's mover: its state, class, commander, sensor contacts and the armor and body it counts.
PROBE void probe_res_mover(int32_t k, int32_t status, int32_t awake, int32_t cls, int32_t commander, int32_t contacts,
                           int32_t hasSensor, int32_t armorCount, const float* armor, int32_t bodyCount,
                           const float* body) {
  Mover* m = mrMovers[size_t(k)];
  while (mrSensors.size() <= size_t(k)) {
    mrSensors.push_back(nullptr);
    mrArmor.emplace_back();
    mrBody.emplace_back();
  }
  m->status = status;
  m->flags = uint8_t(awake ? 1 : 0);
  m->objectClass = cls;
  m->commanderId = commander;
  if (mrSensors[size_t(k)] == nullptr) {
    alignas(16) static uint8_t dummy;
    (void)dummy;
    mrSensors[size_t(k)] = static_cast<SensorSystem*>(::operator new(sizeof(SensorSystem)));
    std::memset(static_cast<void*>(mrSensors[size_t(k)]), 0, sizeof(SensorSystem));
  }
  mrSensors[size_t(k)]->totalContacts = contacts;
  m->sensor = hasSensor ? mrSensors[size_t(k)] : nullptr;
  mrArmor[size_t(k)].assign(size_t(armorCount) + 1, MoverArmorLocation{});
  for (int32_t i = 0; i < armorCount; ++i) {
    mrArmor[size_t(k)][size_t(i)].cur = armor[2 * i];
    mrArmor[size_t(k)][size_t(i)].max = uint8_t(armor[2 * i + 1]);
  }
  m->armor = mrArmor[size_t(k)].data();
  m->numArmorLocations = uint8_t(armorCount);
  mrBody[size_t(k)].assign(size_t(bodyCount) + 1, MoverBodyLocation{});
  for (int32_t i = 0; i < bodyCount; ++i) {
    mrBody[size_t(k)][size_t(i)].curStructure = body[2 * i];
    mrBody[size_t(k)][size_t(i)].maxStructure = body[2 * i + 1];
  }
  m->body = mrBody[size_t(k)].data();
  m->numBodyLocations = int8_t(bodyCount);
}

PROBE void probe_res_callsign(int32_t k, int32_t on) {
  mrWarriors[size_t(k)]->callsign = on ? mrTexts[size_t(k)] : nullptr;
}

// The two mech lists: warriors' movers by index (-1 ends), chained by queueNext, the nodes' heads.
PROBE void probe_res_lists(const int32_t* clan, const int32_t* inner) {
  static ObjectQueueNode clanNode("clan"), innerNode("inner");
  mrClan = &clanNode, mrInner = &innerNode;
  for (auto [list, node] : {std::pair<const int32_t*, ObjectQueueNode*>{clan, mrClan}, {inner, mrInner}}) {
    node->head = nullptr;
    BaseObject* last = nullptr;
    for (int32_t i = 0; list[i] >= 0; ++i) {
      BaseObject* m = mrMovers[size_t(list[i])];
      m->queueNext = nullptr;
      if (last) last->queueNext = m; else node->head = m;
      last = m;
    }
  }
  clanMechList = mrClan;
  innerSphereMechList = mrInner;
}

PROBE int32_t probe_res_hook_log(int32_t* out) {
  for (size_t i = 0; i < mrHookLog.size(); ++i) out[i] = mrHookLog[i];
  const int32_t n = int32_t(mrHookLog.size());
  mrHookLog.clear();
  return n;
}

PROBE int32_t probe_res_activate() { return mrScreen->activate(); }

PROBE int32_t probe_res_misc(int32_t* out) {
  out[0] = somethingOnFire;
  out[1] = events.EventsToMissionResultsScreen;
  out[2] = interfaceUpdateCallback != nullptr;
  out[3] = scenarioCallback != nullptr;
  out[4] = mrMultiPlayer.held;
  out[5] = mrMultiPlayer.localPlayer;
  return 6;
}

PROBE void probe_res_mission_over(int32_t over) { mrMission.over = over; }

// A screen made by its own init, let go: its arrows and buttons are its own (destroy deletes them).
PROBE void probe_res_free_init() {
  if (mrScreen == nullptr) return;
  mrScreen->ended = 1;
  events.screenWindow->removeChild(mrScreen);
  mrScreen->destroy();
  delete mrScreen;
  mrScreen = nullptr;
  events.mission = nullptr;
}

PROBE void probe_res_calc_rank(int32_t k) { mrWarriors[size_t(k)]->calcRank(); }

// Warrior k's skills, skill points (as bits) and rank after activate.
PROBE void probe_res_warrior_state(int32_t k, int32_t* out) {
  MechWarrior* w = mrWarriors[size_t(k)];
  std::memcpy(out, w->skillLevel, 16);
  std::memcpy(out + 4, w->skillPoints, 16);
  out[8] = w->rank;
}

PROBE void probe_res_warrior_info(int32_t k, int32_t* out) {
  MechWarrior* w = mrWarriors[size_t(k)];
  Mover* m = w->vehicle;
  out[0] = m != nullptr;
  out[1] = m ? m->getAwake() : -9;
  out[2] = m ? m->objectClass : -9;
  out[3] = w->alignment;
  out[4] = m ? m->localMoverId : -9;
  out[5] = w->onHomeTeam();
  out[6] = homeTeam ? homeTeam->alignment : -9;
  out[7] = mrScenario ? mrScenario->numWarriors : -9;
  out[8] = mrScenario && mrScenario->warriors ? mrScenario->warriors[k] == w : -9;
}

PROBE void probe_res_callbacks(int32_t interfaceOn, int32_t scenarioOn) {
  interfaceUpdateCallback = scenarioCallback = nullptr;
  if (interfaceOn) {
    interfaceUpdateCallback = new aCallback;
    application->addCallback(interfaceUpdateCallback);
  }
  if (scenarioOn) {
    scenarioCallback = new aCallback;
    application->addCallback(scenarioCallback);
  }
}
