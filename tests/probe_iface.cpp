// The interface (src/iface/iface.cpp, parser.cpp; MC1-190, MC1-214) for tests/differential/test_iface.py:
// InterfaceObject on a block of its own, the control bar, its buttons and lances, the selection and the parser, on
// test_gui.py's screen (probe_aobj_reset makes it), over 40 scripted units (parts 0x200 on) in MoverRoster.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <new>
#include <vector>

#include "Color/Color.h"
#include "netsession.h"
#include "Lib/Packet.h"
#include "Object/comndr.h"
#include "Object/mover.h"
#include "Object/objtype.h"
#include "Object/objevnt.h"
#include "Object/team.h"
#include "Object/warrior.h"
#include "gui/afont.h"
#include "gui/aport.h"
#include "gui/display.h"
#include "iface/parser.h"
#include "Object/gameobj.h"
#include "Object/group.h"
#include "Object/objque.h"
#include "Sound/soundsys.h"
#include "gui/asystem.h"
#include "gui/events.h"
#include "gui/ahelp.h"
#include "iface/iface.h"
#include "Appear/appear.h"
#include "Camera/camera.h"
#include "Engine/bitflag.h"
#include "Lib/Heap.h"
#include "Object/cmponent.h"
#include "Object/mech.h"
#include "Object/tbldng.h"
#include "Terrain/terrain.h"
#include "ai/move.h"
#include "network/multplyr.h"
#include "Camera/viewwin.h"
#include "sprite/mactor.h"
#include "Terrain/terrmap.h"
#include "Object/objstandin.h"

#if defined(_WIN32)
#define PROBE extern "C" __declspec(dllexport)
#else
#define PROBE extern "C" __attribute__((visibility("default")))
#endif

namespace {
alignas(InterfaceObject) unsigned char ifStore[sizeof(InterfaceObject)];
InterfaceObject* ifo = nullptr;
std::vector<int32_t> ifLog;
uint32_t ifTick = 0;

void note(std::initializer_list<int32_t> entry) { ifLog.insert(ifLog.end(), entry); }

// An appearance found by its screen box alone (no type; recalcBounds leaves the box).
class IfApp : public Appearance {
 public:
  AppearanceType* getAppearanceType() override { return nullptr; }
  int32_t recalcBounds(Camera*) override { return 0; }
};

// An object whose virtuals answer as the test scripts them (the same words on the original's side, from +0x300).
template <class Base>
struct Scripted : Base {
  ObjectType kind;
  int32_t disabled = 0, visible = 0, destroyed = 0, contact = 0, tagged = 0, building = 0, captureable = 0, awake = 0,
          captured = 0, alignment = 0, revealed = 0, blocker = 0;
  float refitPoints = 0;
  Team* team = nullptr;
  vector_3d where{};
  vector_2d screen{};
  IfApp app;
  ObjectType* getObjectType() override { return &kind; }
  int32_t isDisabled() override { return disabled; }
  int32_t getWindowsVisible() override { return visible; }
  float getRefitPoints() override { return refitPoints; }
  vector_3d getPosition() override { return where; }
  Team* getTeam() override { return team; }
  int32_t getContactType(int32_t, int32_t& t) override {
    t = tagged;
    return contact;
  }
  vector_2d getScreenPos(int32_t) override { return screen; }
  int32_t isDestroyed() override { return destroyed; }
  int32_t isBuilding() override { return building; }
  int32_t isCaptureable() override { return captureable; }
  int32_t getAwake() override { return awake; }
  int32_t isCaptured() override { return captured; }
  int32_t getAlignment() override { return alignment; }
  int32_t isRevealed() override { return revealed; }
  GameObject* getCaptureBlocker(int32_t) override { return blocker != 0 ? this : nullptr; }
  void* getAppearance() override { return &app; }
  void setSelected(int32_t set) override { note({0xfc, this->partId, set}); }
};

// A unit: events, orders, needsRefit's argument and the weapon calls logged.
struct IfUnit : Scripted<BattleMech> {
  int32_t refit = 0, jump = 0;
  float effect = 0, jumpRange = 0;
  const char* name = nullptr;
  float getTotalEffectiveness() override { return effect; }
  int32_t needsRefit(int32_t ammoOnly) override {
    note({0x2f8, partId, ammoOnly});
    return refit;
  }
  int32_t canJump() override { return jump; }
  const char* getIfaceName() override { return name; }
  float getJumpRange(int32_t*, int32_t*) override { return jumpRange; }
  void calcWeaponEffectiveness(int32_t setMax) override { note({0x2ac, partId, setMax}); }
  void calcWeaponRangeRatings() override { note({0x2b0, partId}); }
  int32_t handleEvent(ObjectEvent* e) override {
    note({0x24, partId, e->value, e->field54});
    return 0;
  }
  int32_t handleTacticalOrder(TacticalOrder order, int32_t priority, int32_t pack) override {
    int32_t w[4];
    std::memcpy(w, &order.wayPoints[0], 12);
    note({0x1e8, partId, order.code, order.target != nullptr ? order.target->partId : -1, order.attackKind,
          order.attackRange, order.field108, int32_t(order.fieldd8), order.fieldec, order.field124, w[0], w[1], w[2],
          priority, pack, order.field104, order.fieldf8, order.fieldf0});
    order.destroy();
    return 0;
  }
};
struct IfBuilding : Scripted<TreeBuilding> {};
constexpr int32_t kUnits = 40;
alignas(IfUnit) unsigned char ifUnitStore[kUnits][sizeof(IfUnit)];
alignas(MechWarrior) unsigned char ifPilotStore[kUnits][sizeof(MechWarrior)];
IfUnit* ifUnits[kUnits] = {};
MechWarrior* ifPilots[kUnits] = {};
char ifNames[4][16] = {"Alpha", "Bravo Two", "", "Hunchback IIC"};
char ifPictures[20][16];
alignas(ObjectQueue) unsigned char ifQueueStore[sizeof(ObjectQueue)];
Commander ifCommander;
MoverGroup ifGroups[4];
SoundSystem ifSound;
alignas(Palette) unsigned char ifPaletteStore[sizeof(Palette)];
aFont ifFont;
ObjectQueueNode ifLists[2] = {ObjectQueueNode("clan"), ObjectQueueNode("is")};  // the Clans', the Inner Sphere's
Team* ifTeam = nullptr;
std::vector<uint8_t> ifFades, ifFontData;

int32_t iconIndex(const aObject* o) {
  aMechBar* bar = ifo->mechBar;
  for (int32_t i = 0; i < 12; i++)
    if (bar->buttons[i] != nullptr && bar->buttons[i] == o) return i;
  return -1;
}
int32_t childKind(const aObject* o) {
  aMechBar* bar = ifo->mechBar;
  for (int32_t i = 0; i < 4; i++)
    if (bar->lances[i] != nullptr && bar->lances[i] == o) return 100 + i;
  const auto* icon = dynamic_cast<const FriendlyMechIcon*>(o);
  return icon != nullptr ? icon->partId : -1;
}
// A port's pixels: their CRC-32 (zlib's), -1 with none.
int32_t portSum(aPort* port) {
  if (port == nullptr || port->bitmap() == nullptr || port->bitmap()->buffer == nullptr) return -1;
  uint32_t crc = 0xffffffffu;
  const int32_t n = port->width() * port->height();
  for (int32_t i = 0; i < n; i++) {
    crc ^= port->bitmap()->buffer[i];
    for (int32_t b = 0; b < 8; b++) crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
  }
  return int32_t(~crc);
}
void objectState(aObject* o, std::vector<int32_t>& out) {
  out.push_back(o->x());
  out.push_back(o->y());
  out.push_back(o->width());
  out.push_back(o->height());
  out.push_back(o->depthValue);
  out.push_back(o->showing);
  out.push_back(o->numChildren);
  for (int32_t k = 0; k < o->numChildren; k++) out.push_back(childKind(o->childList[k]));
}
}  // namespace

// What the icons draw with: art.pak (its packets 10, 3 and 4), the white font, the palette's haze levels and fade
// tables (copied), the clock.
PROBE void probe_if_art(PacketFile* art, const uint8_t* font, int32_t fontSize, int32_t haze, const uint8_t* fades,
                        int32_t fadeSize) {
  artFile = art;
  ifFontData.assign(font, font + fontSize);
  ifFontData.resize(size_t(fontSize) + 0x10000);
  ifFont.data = ifFontData.data();
  for (int32_t i = 0; i < 0x100; i++) ifFont.colors[i] = uint8_t(i);
  guiFonts.whiteFont = &ifFont;
  auto* palette = ::new (ifPaletteStore) Palette;
  ifFades.assign(fades, fades + fadeSize);
  palette->numBitmapHazeLevels = haze;
  palette->fadeTables = ifFades.data();
  gamePalette = palette;
  display.tickCount = [] { return ifTick; };
}
PROBE void probe_if_tick(uint32_t tick) { ifTick = tick; }

// Unit k (part 0x200 + k), as test_iface.py's unit() lays it out; v[0] 0 leaves the part with no object.
PROBE void probe_if_unit(int32_t k, const int32_t* v) {
  auto f = [](int32_t bits) {
    float x;
    std::memcpy(&x, &bits, 4);
    return x;
  };
  if (ifUnits[k] == nullptr) {
    ifUnits[k] = ::new (ifUnitStore[k]) IfUnit;
    ifPilots[k] = ::new (ifPilotStore[k]) MechWarrior;
    ifUnits[k]->body = new MoverBodyLocation[8];
    ifUnits[k]->armor = new MoverArmorLocation[16];
  }
  for (int32_t n = 0; n < 20; n++) std::snprintf(ifPictures[n], sizeof ifPictures[n], "PILOT%02d.tga", n);
  IfUnit* u = ifUnits[k];
  MoverRoster[k] = v[0] != 0 ? u : nullptr;
  u->partId = 0x200 + k;
  u->objectClass = v[1];
  u->kind.iconNumber = v[2];
  u->numBodyLocations = int8_t(v[3]);
  u->status = v[4];
  u->numWeapons = uint8_t(v[5]);
  u->localMoverId = v[6];
  u->disabled = v[7], u->visible = v[8], u->refit = v[9], u->jump = v[10];
  u->refitPoints = f(v[11]), u->effect = f(v[12]);
  u->name = v[13] >= 0 ? ifNames[v[13]] : nullptr;
  MechWarrior* pilot = ifPilots[k];
  u->pilot = v[14] != 0 ? pilot : nullptr;
  pilot->wounds = f(v[15]);
  pilot->field34 = v[16];
  pilot->callsign = v[17] >= 0 ? ifNames[v[17]] : nullptr;
  pilot->picture = ifPictures[v[77]];
  u->where = vector_3d{f(v[18]), f(v[19]), f(v[20])};
  u->group = nullptr;
  u->field18c = -1;
  for (int32_t i = 0; i < 8; i++) {
    u->body[i].curStructure = f(v[21 + 3 * i]);
    u->body[i].maxStructure = uint8_t(v[22 + 3 * i]);
    u->body[i].state = uint8_t(v[23 + 3 * i]);
  }
  auto* armor = static_cast<MoverArmorLocation*>(u->armor);
  for (int32_t i = 0; i < 16; i++) {
    armor[i].cur = f(v[45 + 2 * i]);
    armor[i].max = uint8_t(v[46 + 2 * i]);
  }
}

// The mech lists SelectVisibleMechs reads (units ks[0..n) in that order, all in the Clans' list when clan, else
// the Inner Sphere's; the other empty) and homeTeam's alignment.
PROBE void probe_if_lists(const int32_t* ks, int32_t n, int32_t clan, int32_t alignment) {
  if (ifTeam == nullptr) ifTeam = new Team;
  ifTeam->alignment = alignment;
  homeTeam = ifTeam;
  ifLists[0].head = ifLists[1].head = nullptr;
  BaseObject** at = &ifLists[clan != 0 ? 0 : 1].head;
  for (int32_t i = 0; i < n; i++) {
    *at = ifUnits[ks[i]];
    at = &ifUnits[ks[i]]->queueNext;
  }
  *at = nullptr;
  clanMechList = &ifLists[0];
  innerSphereMechList = &ifLists[1];
}

// The world: HomeCommander with four groups (ids given) of up to four units (group g's unit m is 4g + m; its +0x188
// set), the object list (MoverRoster's parts only), no parser.
PROBE void probe_if_world(const int32_t* ids, const int32_t* counts) {
  ifCommander = Commander{};
  for (int32_t g = 0; g < 4; g++) {
    ifGroups[g] = MoverGroup{};
    ifGroups[g].id = ids[g];
    ifGroups[g].numMovers = counts[g];
    for (int32_t m = 0; m < 4; m++) {
      IfUnit* u = ifUnits[4 * g + m];
      ifGroups[g].movers[m] = m < counts[g] ? u : nullptr;
      if (m < counts[g]) u->group = &ifGroups[g];
    }
    ifGroups[g].point = counts[g] > 0 ? ifUnits[4 * g] : nullptr;
    ifCommander.groups[g] = &ifGroups[g];
  }
  HomeCommander = &ifCommander;
  objectList = reinterpret_cast<ObjectQueue*>(ifQueueStore);
  soundSystem = &ifSound;
  useSound = 0;  // (the test's original side stands in for its samples)
  moveCallback = scrollCallback = nullptr;
  danceStep = 0, danceFrames = 0;
  ifLog.clear();
  interfaceHooks = InterfaceHooks{};
}

// The interface made (the constructor only) and set as theInterface.
PROBE void probe_if_make() {
  ifo = ::new (ifStore) InterfaceObject;
  events.theInterface = ifo;
}
PROBE int32_t probe_if_init(const char* path) {
  std::strncpy(interfacePath, path, sizeof interfacePath - 1);
  return ifo->init();
}

// InterfaceObject's fields in the original's order; pointers as 0 or 1.
PROBE int32_t probe_if_fields(int32_t* out) {
  const InterfaceObject& f = *ifo;
  int32_t n = 0;
  auto put = [&](int32_t v) { out[n++] = v; };
  int32_t world[3];
  std::memcpy(world, &f.mouseWorld, sizeof(world));
  for (int32_t v : {world[0], world[1], world[2], int32_t(f.numSelected), int32_t(f.field0e), f.viewDirection,
                    f.mapDirection, f.field18, int32_t(f.shuffleFrames), f.canCapture, f.captureBlocked, f.cursorBase})
    put(v);
  put(f.parser != nullptr);
  put(f.mechBar != nullptr);
  for (FriendlyMechIcon* r : f.reserve) put(r != nullptr ? r->partId : -1);
  for (int32_t v : {f.numReserve, f.field98}) put(v);
  put(f.tacMap != nullptr);
  for (int32_t v : {f.order, f.fielda4, int32_t(f.dragDistance), int32_t(f.scrollSpeed), int32_t(f.tacScrollSpeed),
                    int32_t(f.scrollStart), f.fieldb0, f.fieldb4})
    put(v);
  for (int32_t v : f.selected) put(v);
  for (MoverGroup* g : f.selectedLances) put(g != nullptr ? g->id : -1);
  put(f.numSelectedLances);
  int32_t bits;
  std::memcpy(&bits, &f.fieldfc, 4);
  put(bits);
  std::memcpy(&bits, &f.field100, 4);
  put(bits);
  for (int32_t v : {f.field104, f.field108, f.mouseClass, f.mouseObject ? 1 : 0}) put(v);
  put(f.selectedEnemy != nullptr ? f.selectedEnemy->partId : -1);
  for (uint32_t k : f.keys) put(int32_t(k));
  put(f.field24c);
  put(f.salvageIcon != nullptr);
  for (aFloatHelp* t : f.tags) put(t != nullptr);
  put(f.jumpMode);
  put(f.jumpCursor);
  // The parser: its subjects, its groups' ids, the counts, a path or none.
  if (const Parser* q = f.parser) {
    for (int32_t s : q->subjects) put(s);
    for (MoverGroup* g : q->groups) put(g != nullptr ? g->id : -1);
    put(q->numSubjects);
    put(q->numGroups);
    put(q->path != nullptr);
  }
  return n;
}

// The bar: its aBaseBar, dancing, its own object state; each button (part id, lance, active, placeX, step,
// field528, its object state); each lance (id, group, mover count, field4cc, its object state); the globals.
PROBE int32_t probe_if_bar(int32_t* out) {
  aMechBar* bar = ifo->mechBar;
  std::vector<int32_t> v;
  for (int32_t x : {int32_t(bar->maxButtons), bar->numButtons, bar->highlightId, bar->pressedId, bar->field10,
                    bar->buttonWidth, bar->buttonHeight, bar->field1c, bar->dancing})
    v.push_back(x);
  objectState(bar, v);
  for (FriendlyMechIcon* icon : bar->buttons) {
    if (icon == nullptr) {
      v.push_back(-1);
      continue;
    }
    for (int32_t x : {icon->partId, icon->lance, icon->active, icon->placeX, icon->step, icon->field528}) v.push_back(x);
    objectState(icon, v);
    v.push_back(icon->object != nullptr ? icon->object->partId : -1);
    for (int32_t x : {icon->flash, icon->numParts, icon->shapeX, icon->shapeY, int32_t(icon->lastDraw), icon->field530,
                      icon->field534})
      v.push_back(x);
    for (int32_t i = 0; i < 8; i++) v.insert(v.end(), {int32_t(icon->colors[i]), icon->changed[i], icon->dirty[i]});
    for (aPort* port : {icon->portValue, icon->savePort, icon->picture}) v.push_back(portSum(port));
  }
  for (LanceIcon* lance : bar->lances) {
    if (lance == nullptr) {
      v.push_back(-1);
      continue;
    }
    for (int32_t x : {lance->id, lance->group != nullptr ? lance->group->id : -1, lance->moverCount, lance->field4cc})
      v.push_back(x);
    objectState(lance, v);
  }
  for (int32_t x : {int32_t(danceStep), int32_t(danceFrames), int32_t(moveCallback != nullptr)}) v.push_back(x);
  std::memcpy(out, v.data(), v.size() * 4);
  return int32_t(v.size());
}

PROBE int32_t probe_if_log(int32_t* out) {
  std::memcpy(out, ifLog.data(), ifLog.size() * 4);
  const int32_t n = int32_t(ifLog.size());
  ifLog.clear();
  return n;
}

// ---- MC1-215: the mouse, the cursor, the tags, the strikes and the cheats.
namespace {
float bitsFloat(int32_t bits) {
  float x;
  std::memcpy(&x, &bits, 4);
  return x;
}
MoverInventoryItem ifInventory[kUnits][16];
int32_t ifAmmo[kUnits][12];
alignas(ScenarioMap) unsigned char ifMapStore[sizeof(ScenarioMap)];
std::vector<MapTile> ifTiles;
alignas(HeapManager) unsigned char ifSeenHeapStore[2][sizeof(HeapManager)];
ByteFlag ifSeen[2];
std::vector<uint8_t> ifSeenBytes[2];
alignas(TerrainWindow) unsigned char ifTerrainWindowStore[sizeof(TerrainWindow)];
alignas(Camera) unsigned char ifCameraStore[sizeof(Camera)];
// A camera window (handleEvent's drag box is a viewWindow's +0x4c0..+0x4cc).
struct IfCamWin : viewWindow {
  Camera* cam = nullptr;
  Camera* GetCamera() override { return cam; }
};
alignas(IfCamWin) unsigned char ifWinStore[sizeof(IfCamWin)];
IfCamWin* ifWin = nullptr;
alignas(IfBuilding) unsigned char ifBuildingStore[sizeof(IfBuilding)];
IfBuilding* ifBuilding = nullptr;
Team ifTeams[3];
Commander ifCommanders[2];
ObjectQueueNode ifEmptyNode("none");
ObjectQueueNode ifMechLists[2] = {ObjectQueueNode("clan3"), ObjectQueueNode("is3")};
alignas(MultiPlayer) unsigned char ifMPlayerStore[sizeof(MultiPlayer)];
char ifPlayerNames[6][0x20];
MultiPlayer* ifNetwork = nullptr;
alignas(MasterComponent) unsigned char ifMasterStore[0x9b * sizeof(MasterComponent)];

GameObject* objectOf(int32_t a) {  // test_iface.py's encoding: 0 none, 1 the building, 0x200 + k unit k
  if (a == 1) return ifBuilding;
  if (a >= 0x200 && a < 0x200 + kUnits) return ifUnits[a - 0x200];
  return nullptr;
}
int32_t partOfObject(const BaseObject* o) {
  if (o == nullptr) return -1;
  if (o == ifBuilding) return 1;
  return o->partId;
}
template <class T>
void answer(Scripted<T>* o, const int32_t* v) {
  o->contact = v[0], o->tagged = v[1], o->destroyed = v[2], o->building = v[3], o->captureable = v[4],
  o->awake = v[5], o->captured = v[6], o->alignment = v[7], o->revealed = v[8], o->blocker = v[9];
  o->team = v[10] == 0 ? nullptr : &ifTeams[v[10] - 1];
  o->screen = vector_2d{bitsFloat(v[11]), bitsFloat(v[12])};
  o->app.field08 = v[13];
  o->app.upperLeftX = bitsFloat(v[14]), o->app.upperLeftY = bitsFloat(v[15]);
  o->app.lowerRightX = bitsFloat(v[16]), o->app.lowerRightY = bitsFloat(v[17]);
  // (getScreenPos reads the owner's getPosition, a GameObject virtual: the scripted object stands in)
  o->app.object = reinterpret_cast<ObjectStandIn*>(static_cast<GameObject*>(o));
}
}  // namespace

// Unit k's (k -1: the building's) part-3 answers, as test_iface.py's answers() lays them out.
PROBE void probe_if_answers(int32_t k, const int32_t* v) {
  if (k < 0) {
    if (ifBuilding == nullptr) ifBuilding = ::new (ifBuildingStore) IfBuilding;
    IfBuilding* b = ifBuilding;
    answer(b, v);
    b->partId = 0x3000;
    b->objectClass = v[18];
    b->refitPoints = bitsFloat(v[19]);
    b->name = v[20] >= 0 ? ifNames[v[20]] : nullptr;
    b->mechBay = v[21];
    b->disabled = v[22], b->visible = v[23];
    b->where = vector_3d{bitsFloat(v[24]), bitsFloat(v[25]), bitsFloat(v[26])};
    b->position = b->where;
    return;
  }
  IfUnit* u = ifUnits[k];
  answer(u, v);
  u->jumpRange = bitsFloat(v[18]);
  std::memcpy(u->field7c4, &v[19], 4);
  u->numArmorLocations = uint8_t(v[20]);
  u->numOther = uint8_t(v[21]);
  u->numAmmoTypes = int8_t(v[22]);
  u->inventory = ifInventory[k];
  for (int32_t i = 0; i < 16; i++) {  // (the original's 0x1c bytes an item; its last, the data pointer, none)
    std::memcpy(&ifInventory[k][i], &v[23 + 7 * i], 0x18);
    ifInventory[k][i].data = nullptr;
  }
  u->ammoTypeTotals = v[23 + 16 * 7] != 0 ? ifAmmo[k] : nullptr;
  std::memcpy(ifAmmo[k], &v[24 + 16 * 7], sizeof ifAmmo[k]);
  u->legStatus = int8_t(v[36 + 16 * 7]), u->torsoStatus = int8_t(v[37 + 16 * 7]);
  u->position = u->where;
  if (MechWarrior* pilot = ifPilots[k]) std::memcpy(pilot->skills, &v[38 + 16 * 7], 4);
  u->body[6].state = uint8_t(v[39 + 16 * 7]);
  u->body[7].state = uint8_t(v[40 + 16 * 7]);
}

// Pilot k's orders (getTacOrderQueue's): +0xd74, its order's id, first way point and +0x130/+0x134, the queue.
PROBE void probe_if_queue(int32_t k, const int32_t* v) {
  MechWarrior* pilot = ifPilots[k];
  static QueuedTacOrder queues[kUnits][16];
  pilot->fieldd74 = v[0];
  pilot->tacOrder[1].id = uint32_t(v[1]);
  pilot->tacOrder[1].wayPoints[0] = vector_3d{bitsFloat(v[2]), bitsFloat(v[3]), bitsFloat(v[4])};
  pilot->tacOrder[1].field130 = v[5];
  std::memcpy(&pilot->tacOrder[1].field134, &v[6], 4);
  pilot->fieldd80[0] = uint8_t(v[7]);
  pilot->queuedOrders = queues[k];
  std::memcpy(queues[k], &v[8], sizeof queues[k]);
}

// The part-3 world, as test_iface.py's world3() lays it out: the map, what each side sees, the teams, the camera
// window, the mech lists (units, then the building, by an id each), the commanders, MPlayer, the master list.
PROBE void probe_if_world3(const int32_t* w, const uint8_t* master) {
  int32_t at = 0;
  auto next = [&] { return w[at++]; };
  const int32_t side = next();
  Terrain::metersPerVertex = bitsFloat(next());
  Terrain::OneOvermetersPerVertex = bitsFloat(next());
  MetersPerCell = bitsFloat(next());
  VerticesMapSideDivTwo = bitsFloat(next());
  MetersMapSideDivTwo = bitsFloat(next());
  metersPerWorldUnit = bitsFloat(next());
  for (int32_t i = 0; i < side; i++) tileRowToWorldCoord[i] = bitsFloat(next());
  for (int32_t i = 0; i < side; i++) tileColToWorldCoord[i] = bitsFloat(next());
  auto* map = ::new (ifMapStore) ScenarioMap;
  ifTiles.assign(size_t(side) * size_t(side), MapTile{0, 0});
  for (MapTile& t : ifTiles) t.word0 = uint32_t(next()), t.word1 = uint32_t(next());
  map->map = ifTiles.data();
  map->height = map->width = side;
  GameMap = map;
  for (int32_t s = 0; s < 2; s++) {
    auto* heap = ::new (ifSeenHeapStore[s]) HeapManager;
    ifSeenBytes[s].assign(size_t(side) * size_t(side), 0);
    for (uint8_t& b : ifSeenBytes[s]) b = uint8_t(next());
    heap->heap = ifSeenBytes[s].data();
    heap->memReserved = 1;
    heap->totalSize = heap->committedSize = uint32_t(side * side);
    ifSeen[s].flagHeap = heap;
    ifSeen[s].rows = ifSeen[s].columns = uint32_t(side);
    ifSeen[s].totalFlags = ifSeen[s].totalRAM = uint32_t(side * side);
  }
  Terrain::terrainVisibleBits = &ifSeen[0];
  Terrain::ClanVisibleBits = &ifSeen[1];
  for (int32_t t = 0; t < 3; t++) {
    ifTeams[t].id = t;
    ifTeams[t].alignment = t == 1 ? -1 : 1;
  }
  innerSphereTeam = &ifTeams[0], clanTeam = &ifTeams[1], alliedTeam = &ifTeams[2];
  homeTeam = &ifTeams[next()];
  auto* window = ::new (ifTerrainWindowStore) TerrainWindow;
  window->topLeft = vector_2d{bitsFloat(next()), bitsFloat(next())};
  auto* camera = ::new (ifCameraStore) Camera;
  camera->terrainWindow = window;
  camera->cameraScale = next();
  Terrain::visibleVerticesPerSide = next();
  if (ifWin == nullptr) ifWin = ::new (ifWinStore) IfCamWin;
  ifWin->cam = camera;
  objectQueueHooks.eventCamera = [](aObject* win) { return win->GetCamera(); };
  if (ifBuilding == nullptr) ifBuilding = ::new (ifBuildingStore) IfBuilding;  // (listed before its answers)
  usedBlockList[0] = -1;
  objectList->head = objectList->tail = &ifEmptyNode;
  events.turn = next();
  // The lists: the Clans', the Inner Sphere's, the object list's node, each a count and its members (-1 the building).
  for (int32_t l = 0; l < 3; l++) {  // (the third: the object list's own node)
    BaseObject** link = l < 2 ? &ifMechLists[l].head : &ifEmptyNode.head;
    for (int32_t n = next(); n > 0; n--) {
      const int32_t k = next();
      BaseObject* o = k < 0 ? static_cast<BaseObject*>(ifBuilding) : ifUnits[k];
      *link = o;
      link = &o->queueNext;
    }
    *link = nullptr;
  }
  clanMechList = &ifMechLists[0];
  innerSphereMechList = &ifMechLists[1];
  for (int32_t c = 0; c < 2; c++) {
    ifCommanders[c] = Commander{};
    ifCommanders[c].id = c;
    CommanderTable[c] = &ifCommanders[c];
  }
  ifCommander.id = next();
  ifCommander.team = &ifTeams[next()];
  if (next() != 0) {
    auto* mp = ::new (ifMPlayerStore) MultiPlayer;
    mp->isServer = next();
    mp->serverId = uint32_t(next());
    for (int32_t r = 0; r < 6; r++)
      for (int32_t i = 0; i < 12; i++) {
        const int32_t k = next();
        mp->commanders[r][i] = k < 0 ? nullptr : ifUnits[k];
      }
    testSessionClear();
    for (int32_t r = 0; r < 6; r++) {
      std::snprintf(ifPlayerNames[r], sizeof ifPlayerNames[r], "....Player %d", r);
      if (r != 4) testSessionAdd(uint32_t(r + 1), r, ifPlayerNames[r]);
    }
    mp->sessionManager = &testSessionManager();
    multiPlayerHooks.sendPlayerArtillery = [](uint32_t player, int32_t kind, vector_3d where, int32_t seconds) {
      int32_t xyz[3];
      std::memcpy(xyz, &where, 12);
      note({0x6076b0, int32_t(player), kind, xyz[0], xyz[1], xyz[2], seconds});
    };
    ifNetwork = mp;
  } else {
    ifNetwork = nullptr;
  }
  events.MPlayer = nullptr;
  std::memcpy(ifMasterStore, master, sizeof ifMasterStore);
  MasterComponentList = reinterpret_cast<MasterComponent*>(ifMasterStore);
  application->fieldae0 = 0;
  application->cursor = application->cursorType = 0;
  selectedBuilding = nullptr;
}

// Unit k's (-1: the building's) refit points and needsRefit's answer (test_iface.py's select_one).
PROBE void probe_if_refit(int32_t k, float points, int32_t refit) {
  if (k < 0) {
    ifBuilding->refitPoints = points;
    return;
  }
  ifUnits[k]->refitPoints = points;
  ifUnits[k]->refit = refit;
}

// The building at (x, y) (its position and getPosition's answer), its alignment and MechBay.
PROBE void probe_if_place(float x, float y, int32_t alignment, int32_t mechBay) {
  ifBuilding->position.x = ifBuilding->where.x = x;
  ifBuilding->position.y = ifBuilding->where.y = y;
  ifBuilding->alignment = alignment;
  ifBuilding->mechBay = mechBay;
}

// MC1-216: handleEvent's world. The main holder (its active pane scripted), the tactical map (its virtuals logged,
// IsHidden scripted), its four artillery buttons and its eight palette buttons, the last the zoom (their events and
// draws logged), the stand-ins
// for SetDisplayType and sendPlayerOrder logged (the map's IsShowing too, which ends TogglePalette); test_iface.py's init4 makes the same on its side.
namespace {
int32_t paneCode(const aObject* pane);
struct IfHolder : aMainWindow {
  aObject* active = nullptr;
  aObject* GetActivePane() override { return active; }
  void SetActivePane(aObject* pane) override {
    note({0x160, paneCode(pane)});
    active = pane;
  }
};
struct IfMap : TacticalMap {
  int32_t hiddenAnswer = 0;
  void HideMe(int32_t hide) override { note({0x108, hide}); }
  int32_t IsHidden() override {
    note({0x10c});
    return hiddenAnswer;
  }
  void handleEvent(aEvent* e) override { note({0x54, e->type}); }
  int32_t IsShowing() override {  // TogglePalette's first call (0x73ec98): not showing, so it ends
    note({0x104});
    return 0;
  }
};
struct IfArt : ArtilleryButton {
  int32_t index = 0;
  void handleEvent(aEvent* e) override { note({0x5400 + index, e->type, e->key}); }
  void draw() override { note({0x4000 + index}); }
};
struct IfPal : ToolPalButton {
  int32_t index = 0;
  void draw() override { note({0x7600 + index}); }
};
alignas(IfHolder) unsigned char ifHolderStore[sizeof(IfHolder)];
alignas(IfMap) unsigned char ifTacStore[sizeof(IfMap)];
alignas(IfArt) unsigned char ifArtStore[4][sizeof(IfArt)];
alignas(IfPal) unsigned char ifPalStore[8][sizeof(IfPal)];
IfHolder* ifHolder = nullptr;
IfMap* ifTac = nullptr;
alignas(16) unsigned char ifScenarioDummy[16];
int32_t paneCode(const aObject* pane) {
  if (pane == nullptr) return 0;
  if (pane == ifWin) return 1;
  if (pane == ifHolder) return 2;
  const int32_t i = iconIndex(pane);
  return i >= 0 ? 3 + i : -1;
}
}  // namespace

PROBE void probe_if_unhook() { tacticalMapHooks.setDisplayType = nullptr, tacticalMapHooks.draw = nullptr; }

PROBE void probe_if_world4(const int32_t* orders) {
  if (ifHolder == nullptr) {
    ifHolder = ::new (ifHolderStore) IfHolder;
    ifTac = ::new (ifTacStore) IfMap;
    for (int32_t i = 0; i < 4; i++) {
      auto* art = ::new (ifArtStore[i]) IfArt;
      art->index = i;
      ifTac->artilleryButtons[i] = art;
    }
    for (int32_t i = 0; i < 8; i++) {
      auto* pal = ::new (ifPalStore[i]) IfPal;
      pal->index = i;
      ifTac->palButtons[i] = pal;
    }
  }
  mainHolder = ifHolder;
  for (MechWarrior* pilot : ifPilots)
    if (pilot != nullptr) pilot->field464 = 1;  // (no executeTacOrderQueue: the pilots' own story)
  ifTac->field7c4 = 0;
  ifTac->shown = nullptr;
  ifTac->chatWindow = nullptr;
  for (ArtilleryButton* art : ifTac->artilleryButtons) art->armed = 0;
  for (int32_t i = 0; i < 8; i++) {
    auto* pal = static_cast<ToolPalButton*>(ifTac->palButtons[i]);
    pal->disabled = pal->pushed = 0;
    pal->order = orders[i];
  }
  ifo->tacMap = ifTac;
  tacticalMapHooks.setDisplayType = [](TacticalMap*, int32_t type) { note({0x744e10, type}); };
  tacticalMapHooks.draw = [](TacticalMap*) {};  // 0x7438e4: draw's own IsShowing call is not logged (test_iface.py toggle_shows)
  parserHooks.sendPlayerOrder = [](uint32_t from, TacticalOrder* order, int32_t sort, int32_t numParts, int32_t* parts,
                                   int32_t numGroups, MoverGroup**, int32_t flag) {
    note({0x607220, int32_t(from), sort, numParts});
    for (int32_t i = 0; i < numParts; i++) note({parts[i]});
    int32_t w[3];
    std::memcpy(w, &order->wayPoints[0], 12);
    note({numGroups, flag, order->code, order->unitOrder, int32_t(order->fieldd8), order->fieldec, order->fieldf0,
          order->field1c, w[0], w[1], w[2], int32_t(order->id), order->fieldf8, order->attackKind, order->attackRange,
          order->field104, order->field108, partOfObject(order->target)});
  };
}

// handleEvent's state (test_iface.py's 'hstate'): a's bits jumpMode, jumpCursor + 1 (2 bits), +0x104, the drag
// target (the window), IsHidden's answer, BunnyStrikesOn, gamePaused, gameAsked, only45Pixel, the results screen,
// the map, the network game, eye, the scenario, the active pane (2 bits: the window, none, button 0), the grabbed
// object (the window or none); b, c +0xfc and
// +0x100 (a float's bits); d the application's +0xae0 (bit 0) and cursor (bits 1..5), the camera's scale (bits 8..9:
// 1, 100, 50, 2), +0xb0 (bit 10) and the interface's +0x24c (bit 11).
void setHandleState(int32_t a, int32_t b, int32_t c, int32_t d) {
  ifo->jumpMode = a & 1;
  ifo->jumpCursor = ((a >> 1) & 3) - 1;
  ifo->field104 = (a >> 3) & 1;
  dragTarget = (a >> 4) & 1 ? ifWin : nullptr;
  ifTac->hiddenAnswer = (a >> 5) & 1;
  events.BunnyStrikesOn = (a >> 6) & 1;
  events.gamePaused = (a >> 7) & 1;
  events.gameAsked = (a >> 8) & 1;
  only45Pixel = (a >> 9) & 1;
  events.EventsToMissionResultsScreen = (a >> 10) & 1;
  Terrain::terrainTacticalMap = (a >> 11) & 1 ? ifTac : nullptr;
  events.MPlayer = (a >> 12) & 1 ? ifNetwork : nullptr;
  eye = (a >> 13) & 1 ? ifWin->cam : nullptr;
  events.scenario = (a >> 14) & 1 ? reinterpret_cast<Scenario*>(ifScenarioDummy) : nullptr;
  const int32_t active = (a >> 15) & 3;
  ifHolder->active = active == 0 ? static_cast<aObject*>(ifWin) : active == 2 ? ifo->mechBar->GetButtonFromIndex(0) : nullptr;
  ifo->fieldfc = bitsFloat(b);
  ifo->field100 = bitsFloat(c);
  application->fieldae0 = d & 1;
  application->cursor = (d >> 1) & 0x1f;
  application->grabbedObjectValue = (a >> 17) & 1 ? ifWin : nullptr;
  static const int32_t scales[4] = {1, 100, 50, 2};
  ifWin->cam->cameraScale = scales[(d >> 8) & 3];
  ifWin->cam->fieldB0 = (d >> 10) & 1;
  ifo->field24c = (d >> 11) & 1;
}

// One handleEvent (test_iface.py's 'handleEvent'): a's low word the type, then alt, ctrl, shift, left (bits 16..19)
// and the event's object (bits 20..21: none, the window, the window under the main holder, button 0); b the scan code,
// x and wParam; c y; d the interface's order (low byte), mouseClass (bits 8..10) and mouseObject (an object's code,
// from bit 16).
void runHandleEvent(int32_t a, int32_t b, int32_t c, int32_t d) {
  aEvent e{};
  e.type = a & 0xffff;
  e.alt = uint8_t((a >> 16) & 1);
  e.ctrl = uint8_t((a >> 17) & 1);
  e.shift = uint8_t((a >> 18) & 1);
  e.left = uint8_t((a >> 19) & 1);
  const int32_t sel = (a >> 20) & 3;
  e.object = sel == 0 ? nullptr : sel == 3 ? static_cast<aObject*>(ifo->mechBar->GetButtonFromIndex(0)) : ifWin;
  ifWin->parent = sel == 2 ? ifHolder : nullptr;
  e.scanCode = int16_t(b);
  e.x = b;
  e.y = c;
  e.wParam = uint32_t(b);
  ifo->order = d & 0xff;
  ifo->mouseClass = (d >> 8) & 7;
  ifo->mouseObject = objectOf(d >> 16);
  ifo->handleEvent(&e);
}

// MPlayer, the world's or none (only the mouse and the strikes run in a network game).
PROBE void probe_if_net(int32_t on) { events.MPlayer = on != 0 ? ifNetwork : nullptr; }

// What part 3 leaves: the cursor, the tag, the building chosen, each unit's armor, body, statuses, inventory, ammo
// and pilot's skills, the salvage icon's list.
PROBE int32_t probe_if_state3(int32_t* out) {
  std::vector<int32_t> v;
  auto bits = [](float f) {
    int32_t b;
    std::memcpy(&b, &f, 4);
    return b;
  };
  v.push_back(application->cursor);
  v.push_back(application->cursorType);
  v.push_back(partOfObject(ifo->mouseObject));
  v.push_back(partOfObject(selectedBuilding));
  if (aFloatHelp* tag = ifo->tags[0]) {
    objectState(tag, v);
    v.push_back(tag->backColor());
    v.push_back(tag->color);
    v.push_back(partOfObject(tag->object));
    for (int32_t i = 0; i < 0x40; i += 4) {
      int32_t w;
      std::memcpy(&w, tag->text + i, 4);
      v.push_back(w);
    }
    v.push_back(portSum(tag->portValue) != -1);
  }
  for (aFloatHelp* tag : ifo->tags) v.push_back(tag != nullptr ? tag->showing : -2);
  for (int32_t k = 0; k < kUnits; k++) {
    IfUnit* u = ifUnits[k];
    if (u == nullptr) continue;
    for (int32_t i = 0; i < 16; i++) v.push_back(bits(static_cast<MoverArmorLocation*>(u->armor)[i].cur));
    for (int32_t i = 0; i < 8; i++) v.push_back(bits(u->body[i].curStructure));
    v.push_back(u->legStatus);
    v.push_back(u->torsoStatus);
    for (int32_t i = 0; i < 16; i++) {
      int32_t w[6];
      std::memcpy(w, &ifInventory[k][i], 24);
      v.insert(v.end(), w, w + 6);
    }
    v.insert(v.end(), ifAmmo[k], ifAmmo[k] + 12);
    int32_t skills;
    std::memcpy(&skills, ifPilots[k]->skills, 4);
    v.push_back(skills);
  }
  if (auto* icon = static_cast<aSalvageIcon*>(ifo->salvageIcon))
    for (aSalvageIcon::Node* n = icon->list; n != nullptr; n = n->next) v.push_back(partOfObject(n->object));
  // MC1-216: what handleEvent leaves.
  if (ifTac != nullptr) {
    v.push_back(paneCode(dragTarget));
    for (float x : {ifWin->boxFrom.x, ifWin->boxFrom.y, ifWin->boxTo.x, ifWin->boxTo.y}) v.push_back(bits(x));
    v.push_back(int32_t(shell.scrollWait));
    v.push_back(Terrain::forceRedraw);
    v.push_back(events.FirstReturn);
    v.push_back(application->fieldae0);
    v.push_back(paneCode(ifHolder->active));
    v.push_back(paneCode(application->grabbedObject()));
    Camera* const cam = ifWin->cam;
    for (int32_t x : {cam->cameraScale, cam->fieldB0, bits(cam->position.x), bits(cam->position.y), bits(cam->position.z)})
      v.push_back(x);
    v.push_back(partOfObject(ifTac->shown));
    for (MoverGroup& g : ifGroups) {
      v.push_back(g.numMovers);
      for (int32_t m = 0; m < 4; m++) v.push_back(partOfObject(g.movers[m]));
      v.push_back(partOfObject(g.point));
    }
    for (IfUnit* u : ifUnits) v.push_back(u->group != nullptr ? u->group->id : -1);
    for (ArtilleryButton* art : ifTac->artilleryButtons) v.push_back(art->armed);
    for (aObject* b : ifTac->palButtons) {
      v.push_back(static_cast<ToolPalButton*>(b)->disabled);
      v.push_back(static_cast<ToolPalButton*>(b)->pushed);
    }
    for (int32_t k = 0; k < kUnits; k++) {
      MechWarrior* const pilot = ifPilots[k];
      if (ifUnits[k] == nullptr) continue;
      v.push_back(int32_t(pilot->fieldd80[0]));
      v.push_back(pilot->fieldd7c);
      v.push_back(int32_t(pilot->fieldd88));
      int32_t q[16 * 6] = {};
      if (pilot->queuedOrders != nullptr) std::memcpy(q, pilot->queuedOrders, sizeof q);
      v.insert(v.end(), q, q + 16 * 6);
    }
  }
  std::memcpy(out, v.data(), v.size() * 4);
  return int32_t(v.size());
}


// One call (test_iface.py's OPS, in order); its result.
PROBE int32_t probe_if_op(int32_t op, int32_t a, int32_t b, int32_t c, int32_t d) {
  aMechBar* bar = ifo->mechBar;
  auto partOf = [](FriendlyMechIcon* icon) { return icon != nullptr ? icon->partId : -1; };
  switch (op) {
    case 0: return ifo->AddMech(a, b, c, d);
    case 1: ifo->ActivateMech(a); return 0;
    case 2: ifo->RemoveMech(a); return 0;
    case 3: return partOf(ifo->GetMechIconFromID(a));
    case 4: bar->PlaceButtons(a); return 0;
    case 5: DancingButtons(); return 0;
    case 6: return bar->RemoveButton(int16_t(a));
    case 7: return bar->RemoveButton(uint32_t(a));
    case 8: return partOf(bar->GetButtonFromID(a));
    case 9:
      if (FriendlyMechIcon* icon = bar->GetButtonFromID(a)) icon->field528 = b;
      return 0;
    case 10: bar->highlightId = a, bar->pressedId = b; return 0;
    case 11: bar->display(); return 0;
    case 12: return bar->InitLances();
    case 13: return bar->lances[a] != nullptr ? bar->lances[a]->getNumActiveMovers() : -9;
    case 14:
      if (bar->lances[a] != nullptr) bar->lances[a]->ShowTest();
      return 0;
    case 15: ifo->UpdateInterface(); return 0;
    case 16: ifUnits[4 * a + b]->disabled = c; return 0;
    case 17:
      if (a == 0) bar->cleanUp();
      else bar->DestroyLances();
      return 0;
    case 18: {
      LanceIcon* lance = bar->GetLanceIconFromID(a);
      for (int32_t i = 0; i < 4; i++)
        if (lance != nullptr && bar->lances[i] == lance) return i;
      return -1;
    }
    case 19: bar->resize(a, b); return 0;
    case 20: return ifo->IsSelected(a);
    case 21: return iconIndex(bar->GetButtonFromIndex(int16_t(a)));
    case 22:
      delete ifo->parser;
      ifo->parser = nullptr;
      if (a != 0) {
        ifo->parser = new Parser;
        ifo->parser->init();
      }
      return 0;
    case 23:
      ifo->selected[a] = b;
      ifo->numSelected = int16_t(c);
      return 0;
    case 24: ifo->SelectMech(a); return 0;
    case 25: ifo->DeselectMech(a); return 0;
    case 26: ifo->SelectEnemy(a); return 0;
    case 27:
      ifo->selectedEnemy = static_cast<GameObject*>(a != 0 ? MoverRoster[a - 0x200] : nullptr);
      ifo->DeselectEnemy();
      return 0;
    case 28: ifo->SelectLance(&ifGroups[a]); return 0;
    case 29: ifo->DeselectLance(&ifGroups[a]); return 0;
    case 30: ifo->ClearMechSelection(); return 0;
    case 31: return ifo->IsOurs(int16_t(a));
    case 32: return ifo->JumperSelected();
    case 33: return ifo->AnySelected(a);
    case 34: ifo->setPoint(a, b); return 0;
    case 35: return ifo->IsSelected(&ifGroups[a]);
    case 36: return ifo->parser->AddSubject(a, b);
    case 37: return ifo->parser->AddSubject(&ifGroups[a], b);
    case 38: ifo->parser->RemoveSubject(a); return 0;
    case 39: ifo->parser->RemoveSubject(&ifGroups[a]); return 0;
    case 40: return ifo->parser->IsSubject(a);
    case 41: return ifo->parser->IsSubject(&ifGroups[a]);
    case 42: ifo->parser->ClearSubjects(); return 0;
    case 43: return ifo->parser->GetSubject(int16_t(a));
    case 44: {  // an order (code a, at unit b or none, attack kind c), sent sorted or not (d)
      TacticalOrder order;
      order.init();
      order.init(0, a, 0);
      order.target = static_cast<GameObject*>(b != 0 ? MoverRoster[b - 0x200] : nullptr);
      order.attackKind = c;
      const int32_t r = ifo->parser->SendTacOrder(order, d);
      order.destroy();
      return r;
    }
    case 45: case 46: case 47: case 48: {  // button a: draw, display, enter, leave
      FriendlyMechIcon* icon = bar->GetButtonFromIndex(int16_t(a));
      if (icon == nullptr) return -1;
      if (op == 45) icon->draw();
      else if (op == 46) icon->display();
      else if (op == 47) icon->enter();
      else icon->leave();
      return 0;
    }
    case 49: ifTick = uint32_t(a); return 0;
    case 50: {  // button a's event: type b, the interface's order c, shift d
      FriendlyMechIcon* icon = bar->GetButtonFromIndex(int16_t(a));
      if (icon == nullptr) return -1;
      ifo->order = c;
      aEvent event{};
      event.type = b;
      event.shift = d;
      mechIconHandleEvent(icon, &event);
      return 0;
    }
    case 51: {  // button a's box: color b, its corners -1
      FriendlyMechIcon* icon = bar->GetButtonFromIndex(int16_t(a));
      if (icon == nullptr) return -1;
      icon->drawBox(uint8_t(b), -1, -1, -1, -1);
      return 0;
    }
    case 52: bar->GetButtonFromIndex(int16_t(a))->flash = b; return 0;
    case 53: ifo->SelectVisibleMechs(); return 0;
    case 54: {  // a way point (a, b, c a float's bits), run d
      vector_3d point;
      std::memcpy(&point.x, &a, 4);
      std::memcpy(&point.y, &b, 4);
      std::memcpy(&point.z, &c, 4);
      return ifo->parser->AddObjectLoc(point, d);
    }
    case 55: ifo->parser->PatrolUp(); return 0;
    case 56: ifo->parser->TraverseUp(); return 0;
    // MC1-215 (test_iface.py's OPS from setCursorOffset on).
    case 57: {
      vector_2d m{bitsFloat(a), bitsFloat(b)};
      ifo->setCursorOffset(m);
      return ifo->cursorBase;
    }
    case 58: return ifo->refitCheck(objectOf(a));
    case 59: return ifo->getFixedCheck(objectOf(a));
    case 60: {  // a way point (a, b, c a float's bits), the object (d's low word) and queued (d >> 16)
      vector_3d at{bitsFloat(a), bitsFloat(b), bitsFloat(c)};
      return ifo->JumpOK(at, objectOf(d & 0xffff), d >> 16);
    }
    case 61: HealAll(); return 0;
    case 62: DeadEye(); return 0;
    case 63: Test3(); return 0;
    case 64: ifo->HideTags(); return 0;
    case 65: ifo->WhackTags(); return 0;
    case 66: ifo->AddSalvageIcon(objectOf(a)); return 0;
    case 67: {  // the mouse at (a, b) over c (0 the camera window, 1 + i button i), the interface's order d's low
                // byte, jumpMode its next, mouseObject (an object's code) its high word
      aEvent event{};
      event.x = a, event.y = b;
      if (c == 0) event.object = ifWin;
      else event.object = bar->GetButtonFromIndex(int16_t(c - 1));
      if (event.object == nullptr) return -1;
      ifo->order = d & 0xff;
      ifo->jumpMode = (d >> 8) & 0xff;
      ifo->mouseObject = objectOf(d >> 16);
      ifo->UpdateMouseState(&event);
      return 0;
    }
    case 68: {  // a strike: type a, at the object b's position or c's way point (way points: test_iface.py's
                // STRIKE_POINTS), d: commander's, clan's, the time
      static const float points[4][3] = {{-1500.0f, 1200.0f, 3.0f}, {100.5f, -700.25f, 0.0f}, {0, 0, 0},
                                         {1700.0f, -1650.0f, 12.0f}};
      vector_3d where{points[c & 3][0], points[c & 3][1], points[c & 3][2]};
      ifo->CallStrike(a, c >= 0 ? &where : nullptr, objectOf(b), d & 1, (d >> 1) & 1, float(d >> 2) * 0.75f);
      return 0;
    }
    case 69:  // lance a's +0x4cc (setUnit's)
      if (bar->lances[a] != nullptr) bar->lances[a]->field4cc = b;
      return 0;
    case 70: setHandleState(a, b, c, d); return 0;
    case 71: runHandleEvent(a, b, c, d); return 0;
    default: return -99;
  }
}


// What the interface's destroy leaves; the world let go.
PROBE void probe_if_destroy() {
  if (ifo == nullptr) return;
  ifo->destroy();
  ifo->~InterfaceObject();
  ifo = nullptr;
  events.theInterface = nullptr;
  HomeCommander = nullptr;
  soundSystem = nullptr;
  useSound = 1;
  homeTeam = nullptr;
  clanMechList = innerSphereMechList = nullptr;
  objectList = nullptr;
  interfaceHooks = InterfaceHooks{};
}
