// The interface (docs/iface.md, MC1-190, MC1-214, MC1-215, MC1-216) where the original reads or writes past its data or through
// address 0: the port's guards (FIX (A), docs/fixes.md), which the differential test keeps clear of; and a mission's
// StartScenario and EndScenario, which it leaves out. Under the address sanitizer, a read or write past our memory
// fails the run.
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <string>

#include "Lib/Heap.h"
#include "Lib/Packet.h"
#include "Lib/aError.h"
#include "Object/comndr.h"
#include "Object/gameobj.h"
#include "Object/group.h"
#include "Object/objque.h"
#include "Sound/soundsys.h"
#include "Terrain/terrain.h"
#include "Terrain/terrmap.h"
#include "check.h"
#include "main.h"
#include "gui/aport.h"
#include "gui/asystem.h"
#include "gui/atimer.h"
#include "gui/events.h"
#include "iface/iface.h"
#include "iface/parser.h"
#include "Lib/ffile.h"
#include "Object/mover.h"
#include "Object/objevnt.h"
#include "Object/objtype.h"
#include "Object/team.h"
#include "Object/warrior.h"
#include "Camera/camera.h"
#include "ai/move.h"
#include "Camera/viewwin.h"
#include "network/multplyr.h"

namespace {

std::string asserts;
int32_t orders = 0;

// A unit the interface can show: a mech picture (mi01.shp), no body locations, no pilot; its orders counted.
struct Unit : Mover {
  ObjectType kind;
  int32_t jump = 0;
  float range = 0;
  ObjectType* getObjectType() override { return &kind; }
  int32_t canJump() override { return jump; }
  float getJumpRange(int32_t*, int32_t*) override { return range; }
  const char* getIfaceName() override { return nullptr; }
  int32_t handleEvent(ObjectEvent*) override { return 0; }
  int32_t handleTacticalOrder(TacticalOrder order, int32_t, int32_t) override {
    orders++;
    order.destroy();
    return 0;
  }
};
alignas(Unit) unsigned char unitStore[8][sizeof(Unit)];

// ART.FST among the fast files (once for the binary), artPath "data\\art\\": the buttons' pictures.
void artFast() {
  static bool added = false;
  std::snprintf(artPath, sizeof artPath, "%s", "data\\art\\");
  if (added) return;
  added = true;
  auto** grown = static_cast<FastFile**>(std::calloc(size_t(maxFastFiles + 1), sizeof(FastFile*)));
  for (int32_t i = 0; i < maxFastFiles; i++) grown[i] = fastFiles[i];
  fastFiles = grown;
  maxFastFiles++;
  EXPECT(FastFileInit((std::string(MCG_GAME_DIR) + "/install/ART.FST").c_str()) != 0);
}

// The GUI heap, the application, a screen window, HomeCommander's four groups, and every global put back.
struct World {
  UserHeap* savedHeap = guiHeap;
  aSystem* savedApp = application;
  aSystem* madeApp = nullptr;
  InterfaceObject* savedInterface = events.theInterface;
  aObject* savedScreen = events.screenWindow;
  SoundSystem* savedSound = soundSystem;
  Commander* savedCommander = HomeCommander;
  ObjectQueue* savedList = objectList;
  TacticalMap* savedMap = Terrain::terrainTacticalMap;
  AssertHooks savedAsserts = assertHooks;
  InterfaceHooks savedHooks = interfaceHooks;
  PacketFile* savedArt = artFile;
  alignas(ObjectQueue) unsigned char queue[sizeof(ObjectQueue)] = {};
  aPort* savedScreenPort = screenPort;
  aPort madePort;
  aObject* screen = nullptr;
  SoundSystem sound;
  Commander commander;
  MoverGroup groups[4];
  InterfaceObject* made = nullptr;
  char savedArtPath[80] = {};
  Unit* units[8] = {};

  World() {
    guiHeap = new UserHeap;
    guiHeap->init(0x400000, "GuiHeap");
    if (application == nullptr) application = madeApp = new aSystem;
    application->screenWidth = 640, application->screenHeight = 480;
    application->timerManager = new aTimerManager;
    application->timerManager->Init();
    EXPECT(madePort.init(640, 480) == 0);
    screenPort = &madePort;
    screen = new aObject;
    screen->init(0, 0, 640, 480, nullptr);
    events.screenWindow = screen;
    soundSystem = &sound;
    for (int32_t g = 0; g < 4; g++) {
      groups[g].id = g;
      commander.groups[g] = &groups[g];
    }
    HomeCommander = &commander;
    objectList = reinterpret_cast<ObjectQueue*>(queue);
    artFile = new PacketFile;
    EXPECT(artFile->open((std::string(MCG_GAME_DIR) + "/install/data/art/ART.PAK").c_str()) == 0);
    asserts.clear();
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
      asserts += std::string(assertState.exceptionText ? assertState.exceptionText : "") + "\n";
      assertState.errorReturn = ERROR_RETURN_IGNORE;
    };
    interfaceHooks = InterfaceHooks{};
    moveCallback = scrollCallback = nullptr;
    std::memcpy(savedArtPath, artPath, sizeof savedArtPath);
    orders = 0;
  }
  // Unit k at part 0x200 + k in MoverRoster, its class cls.
  Unit* unit(int32_t k, int32_t cls = 2) {
    artFast();
    if (units[k] == nullptr) {
      units[k] = ::new (unitStore[k]) Unit;
      units[k]->body = new MoverBodyLocation[8];
      units[k]->armor = new MoverArmorLocation[16];
    }
    Unit* u = units[k];
    u->objectClass = cls;
    u->partId = 0x200 + k;
    u->kind.iconNumber = cls == 2 ? 1 : 100;
    u->numBodyLocations = 0;
    MoverRoster[k] = u;
    return u;
  }
  // The interface made and its init run (no iface.fit: init stops at the file, the bar made).
  InterfaceObject* iface() {
    made = new InterfaceObject;
    events.theInterface = made;
    EXPECT(made->init() != 0 && made->mechBar != nullptr);
    made->shuffleFrames = 0xf;
    return made;
  }
  ~World() {
    if (made != nullptr) {
      made->destroy();
      delete made;
    }
    screen->numChildren = 0;  // (the interface's children are let go with it)
    screen->destroy();
    delete screen;
    madePort.destroy();
    screenPort = savedScreenPort;
    application->timerManager->destroy();
    aTimerManager::operator delete(application->timerManager);
    application->timerManager = nullptr;
    delete guiHeap;
    guiHeap = savedHeap;
    delete madeApp;
    application = savedApp;
    events.theInterface = savedInterface;
    events.screenWindow = savedScreen;
    soundSystem = savedSound;
    HomeCommander = savedCommander;
    artFile->close();
    delete artFile;
    artFile = savedArt;
    objectList = savedList;
    for (int32_t k = 0; k < 8; k++)
      if (units[k] != nullptr) MoverRoster[k] = nullptr;
    std::memcpy(artPath, savedArtPath, sizeof savedArtPath);
    Terrain::terrainTacticalMap = savedMap;
    assertHooks = savedAsserts;
    interfaceHooks = savedHooks;
  }
};

alignas(16) uint8_t mapStorage[sizeof(TacticalMap)];

}  // namespace

// The game's calls of the interface with none made: nothing runs (the original calls through address 0; FIX (A),
// docs/fixes.md: theInterface). The observer sees each call.
TEST(iface_calls_without_an_interface) {
  World w;
  events.theInterface = nullptr;
  static int32_t seen = 0;
  seen = 0;
  interfaceHooks.called = [](uint32_t, int32_t, int32_t, int32_t, int32_t) { seen++; };
  interfaceStartScenario();
  interfaceEndScenario();
  interfaceAddMech(1, 0, 1, 1);
  interfaceActivateMech(1);
  interfaceRemoveMech(1);
  EXPECT(interfaceMechIcon(1) == nullptr);
  interfaceSetPoint(1, 1);
  interfaceObjectAttacked(1);
  EXPECT(seen == 8);
}

// AddMech (0x6d0450) off the bar past the reserve's 24 slots: the original writes on into the interface's next
// fields (FIX (A), docs/fixes.md: InterfaceObject::AddMech); the count still goes up, GetMechIconFromID reads only
// the 24.
TEST(iface_reserve_past_24) {
  World w;
  InterfaceObject* in = w.iface();
  for (int32_t i = 0; i < 26; i++) EXPECT(in->AddMech(100 + i, 0, 1, 0) == 0);
  for (int32_t i = 0; i < 24; i++) in->reserve[i]->partId = 100 + i;  // (no objects: SetID leaves the ids)
  EXPECT(in->numReserve == 26 && in->reserve[23]->partId == 123);
  EXPECT(in->GetMechIconFromID(123) == in->reserve[23]);
  EXPECT(in->GetMechIconFromID(125) == nullptr);
  in->numReserve = 24;
}

// CompareDistance (0x6d3a70): a NaN distance compares equal (test ah, 0x40 after fcomp: C3 set when unordered).
TEST(iface_compare_distance_nan) {
  struct Entry {
    GameObject* mover;
    float distance;
  };
  const Entry nan{nullptr, std::nanf("")}, one{nullptr, 1.0f}, two{nullptr, 2.0f};
  EXPECT(CompareDistance(&nan, &one) == 0 && CompareDistance(&one, &nan) == 0);
  EXPECT(CompareDistance(&one, &two) == -1 && CompareDistance(&two, &one) == 1 && CompareDistance(&one, &one) == 0);
}

// PlaceButtons (0x6caba0) with buttons whose lance is below 0: the original moves lances[lance], for -12..-1 the
// bar's buttons[12 + lance] (kept), below that past the bar (FIX (A), docs/fixes.md: aMechBar::PlaceButtons).
TEST(iface_place_negative_lance) {
  World w;
  InterfaceObject* in = w.iface();
  EXPECT(in->AddMech(7, -12, 1, 1) == 0 && in->AddMech(8, -100000, 1, 1) == 0);
  EXPECT(in->mechBar->InitLances() == 0);  // (PlaceButtons(0); no art: the pictures' asserts, ignored)
  EXPECT(in->mechBar->buttons[0]->y() == 2 && in->mechBar->buttons[1]->y() == 0xf);
}

// RemoveMech (0x6d05f0) for a button marked +0x528 whose lance has no lance icon: the original asserts and then reads
// through address 0 (FIX (A), docs/fixes.md: InterfaceObject::RemoveMech).
TEST(iface_remove_with_no_lance_icon) {
  World w;
  InterfaceObject* in = w.iface();
  w.unit(0);
  EXPECT(in->AddMech(0x200, 3, 1, 1) == 0);
  in->mechBar->buttons[0]->field528 = 1;
  in->RemoveMech(0x200);
  EXPECT(asserts.find("NULL lanceIcon") != std::string::npos);
}

// LanceIcon::init (0x6caf90) with no group for the lance: the original calls getId through address 0 (FIX (A),
// docs/fixes.md: LanceIcon). No art: the pictures' asserts, ignored.
TEST(iface_lance_without_a_group) {
  World w;
  w.commander.groups[2] = nullptr;
  auto* lance = new LanceIcon;
  lance->init(int16_t(2));
  EXPECT(lance->group == nullptr && lance->id == -1);
  lance->destroy();
  delete lance;
}

// LanceIcon::display (0x6cb2c0) for a lance whose id is past the eight colors: the original reads lanceColorArray on
// into the next data (FIX (A), docs/fixes.md: LanceIcon). Its pictures are blank ports.
TEST(iface_lance_color_past_eight) {
  World w;
  InterfaceObject* in = w.iface();
  auto* lance = new LanceIcon;
  EXPECT(lance->aObject::init(0, 2, 0x25, 0xd, nullptr) == 0);
  for (aPort** p : {&lance->gold, &lance->firstCap, &lance->shortLine, &lance->longLine, &lance->secondCap}) {
    *p = new aPort;
    EXPECT((*p)->init(4, 4) == 0);
  }
  lance->id = 9;
  lance->showing = 1;
  in->mechBar->addChild(lance);
  lance->display();
  lance->id = -3;
  lance->display();
  in->mechBar->removeChild(lance);
  lance->destroy();
  delete lance;
}

// A mission's start and end on the interface (StartScenario 0x6d01c0, EndScenario 0x6d0320) with buttons on the bar
// and in reserve, a tactical map made and not initialized: what each makes is let go.
TEST(iface_start_and_end_scenario) {
  World w;
  InterfaceObject* in = w.iface();
  TacticalMap* map = ::new (mapStorage) TacticalMap;
  Terrain::terrainTacticalMap = map;
  EXPECT(in->AddMech(3, 0, 1, 1) == 0 && in->AddMech(4, 1, 0, 1) == 0 && in->AddMech(5, 1, 1, 0) == 0);
  static int32_t ids = 0;
  ids = 0;
  map->videoWindow = nullptr;
  EXPECT(in->StartScenario() == 0);
  EXPECT(in->parser != nullptr && scrollCallback != nullptr && in->mechBar->lances[3] != nullptr);
  EXPECT(in->order == 0 && in->mouseClass == -1);
  in->EndScenario();
  EXPECT(in->parser == nullptr && scrollCallback == nullptr && in->mechBar->numButtons == 0);
  EXPECT(in->numReserve == 0 && in->reserve[0] == nullptr && in->mechBar->lances[0] == nullptr);
  map->~TacticalMap();
}

// SelectMech (0x6d0810) of a part with no object: the original asks it isDisabled through address 0 (FIX (A),
// docs/fixes.md: InterfaceObject::SelectMech); the part is chosen. JumperSelected (0x6d2c00) then answers no
// (FIX (A), docs/fixes.md: InterfaceObject::JumperSelected).
TEST(iface_select_part_with_no_object) {
  World w;
  InterfaceObject* in = w.iface();
  in->SelectMech(0x2f0);
  EXPECT(in->numSelected == 1 && in->selected[0] == 0x2f0);
  EXPECT(in->JumperSelected() == 0 && in->AnySelected(0) == 1 && in->AnySelected(1) == 0);
  w.unit(1)->jump = 1;
  in->selected[0] = 0x201;
  EXPECT(in->JumperSelected() == 1);
}

// SelectLance (0x6d0bb0) for a group with no lance icon: the original reads its +0x4cc through address 0 (FIX (A),
// docs/fixes.md: InterfaceObject::SelectLance); taken as a lance not made whole, its units chosen one by one. With
// no parser, ClearMechSelection (0x6d0d70) and RemoveMech (0x6d05f0) leave it be (FIX (A), docs/fixes.md:
// InterfaceObject: no parser).
TEST(iface_select_lance_without_its_icon) {
  World w;
  InterfaceObject* in = w.iface();
  in->parser = new Parser;
  for (int32_t k = 0; k < 3; k++) w.groups[1].movers[k] = w.unit(k);
  w.groups[1].numMovers = 3;
  in->SelectLance(&w.groups[1]);
  EXPECT(in->numSelected == 3 && in->numSelectedLances == 0 && in->parser->numSubjects == 3);
  delete in->parser;
  in->parser = nullptr;
  in->ClearMechSelection();
  EXPECT(in->numSelected == 0);
  EXPECT(in->AddMech(0x200, 1, 1, 1) == 0);
  in->mechBar->buttons[0]->field528 = 1;
  EXPECT(in->mechBar->InitLances() == 0);
  in->RemoveMech(0x200);
}

// setUnit (0x6d3070) over HomeCommander's four groups, one with a unit that has no button (FIX (A), docs/fixes.md:
// InterfaceObject::setUnit) and no lance icon for the lance asked: the groups set, the buttons' lances and points.
TEST(iface_set_unit) {
  World w;
  InterfaceObject* in = w.iface();
  in->parser = new Parser;
  GameObject* lance[3] = {w.unit(0), w.unit(1), w.unit(2)};
  EXPECT(in->AddMech(0x200, 5, 1, 1) == 0 && in->AddMech(0x201, 5, 1, 1) == 0);
  in->setUnit(2, 3, lance, 1);
  EXPECT(w.groups[2].numMovers == 3 && w.groups[2].point == lance[1]);
  EXPECT(in->mechBar->GetButtonFromID(0x200)->lance == 2 && in->mechBar->GetButtonFromID(0x201)->field528 == 1);
  in->setPoint(0x201, 0);
  in->setPoint(0x2f0, 1);
  EXPECT(in->mechBar->GetButtonFromID(0x201)->field528 == 0);
}

// The parser's order with no subjects, with twelve sorted (SortMoverList 0x6d3ab0: its entries are a pointer's size
// here; FIX (A), docs/fixes.md: SortMoverList), and a jump at no one (code 5 with no target: the original asserts and
// calls through address 0; FIX (A), docs/fixes.md: Parser::SendTacOrder).
TEST(iface_parser_orders) {
  World w;
  InterfaceObject* in = w.iface();
  Parser* q = in->parser = new Parser;
  TacticalOrder order;
  order.init();
  order.init(0, 0xa, 0);
  EXPECT(q->SendTacOrder(order, -1) == 0);
  for (int32_t k = 0; k < 8; k++) EXPECT(q->AddSubject(w.unit(k)->partId, 1) == 0);
  for (int32_t k = 0; k < 4; k++) EXPECT(q->AddSubject(0x2f0 + k, 1) == 0);
  EXPECT(q->AddSubject(0x2f8, 1) == int32_t(0xbbbb0000u));
  EXPECT(q->SendTacOrder(order, -1) == -1 && orders == 8);
  order.init(0, 5, 0);
  order.target = nullptr;
  q->SendTacOrder(order, 0);
  EXPECT(asserts.find("JumpToObject is NULL") != std::string::npos);
  q->AddObjectLoc(vector_3d{1, 2, 3}, 1);
  q->AddObjectLoc(vector_3d{4, 5, 6}, 0);
  q->PatrolUp();
  EXPECT(q->path == nullptr);
  order.destroy();
}

// A button's drawing at its edges: no unit (SetID found none: the original draws through address 0), a lance past
// the eight colors and below them (FIX (A), docs/fixes.md: FriendlyMechIcon::draw), a pilot whose picture never
// loaded (FIX (A), docs/fixes.md: FriendlyMechIcon::DrawPilot), enter with no bar (FIX (A), docs/fixes.md:
// aMechIcon::enter), the box, display.
TEST(iface_button_edges) {
  World w;
  w.iface();
  auto* icon = new FriendlyMechIcon;
  EXPECT(icon->init(0, 0, 0x34, 0x2e, nullptr) == 0);
  icon->SetID(0x2f0);
  EXPECT(icon->object == nullptr);
  icon->active = 1;
  for (int32_t lance : {9, -1, 2}) {
    icon->lance = lance;
    icon->draw();
  }
  Unit* u = w.unit(3);
  icon->SetID(0x203);
  EXPECT(icon->object == u && icon->partId == 0x203);
  MechWarrior pilot;
  pilot.callsign = nullptr;
  pilot.wounds = 2.0f;
  u->pilot = &pilot;
  icon->draw();
  u->pilot = nullptr;  // (enter's tag for a pilot: the interface's init made none here)
  icon->enter();
  icon->drawBox(0x1f, -1, -1, -1, -1);
  icon->showing = 1;
  icon->display();
  icon->SetFullUpdate(1);
  icon->aMechIcon::SetID(0x203);
  icon->destroy();
  delete icon;
}

// The button's events: no unit (the original reads its part id through address 0; FIX (A), docs/fixes.md:
// mechIconHandleEvent), the camera with no pane (FIX (A), docs/fixes.md: mechIconHandleEvent), a lance made of the
// chosen units (order 0x2a: setUnit, the bar placed, the lance chosen).
TEST(iface_button_events) {
  World w;
  InterfaceObject* in = w.iface();
  in->parser = new Parser;
  const int32_t savedUse = useSound;
  useSound = 0;  // (the world's SoundSystem has no samples)
  w.unit(0), w.unit(1);
  EXPECT(in->AddMech(0x200, 5, 1, 1) == 0 && in->AddMech(0x201, 5, 1, 1) == 0);
  EXPECT(in->mechBar->InitLances() == 0);
  FriendlyMechIcon* button = in->mechBar->GetButtonFromID(0x200);
  aEvent event{};
  event.type = 6;
  mechIconHandleEvent(button, &event);
  in->SelectMech(0x201);
  in->order = 0x2a;
  event.type = 1;
  mechIconHandleEvent(button, &event);
  event.type = 4;
  mechIconHandleEvent(button, &event);
  EXPECT(w.groups[1].numMovers == 2 && in->order == 0 && in->numSelectedLances == 1);
  GameObject* unit = button->object;
  button->object = nullptr;
  event.type = 1;
  mechIconHandleEvent(button, &event);
  event.type = 4;
  mechIconHandleEvent(button, &event);
  button->object = unit;
  useSound = savedUse;
}

// What MCX.EXE never calls, run once: aSalvageIcon::display (0x6c9e10) with an empty list, PaintSelBox (0x6c87f0),
// SelBoxEvent (0x6c8880) with no interface handler.
TEST(iface_never_called) {
  World w;
  w.iface();
  aSalvageIcon salvage;
  EXPECT(salvage.init(0, 0, 8, 8, nullptr) == 0);
  salvage.list = nullptr;
  salvage.display();
  PaintSelBox(&salvage);
  aEvent event{};
  SelBoxEvent(&salvage, &event);
  salvage.destroy();
}

namespace {
// A window with a camera (the game's camera window's GetCamera, vtable +0x100).
struct CameraWindow : aObject {
  Camera* cam = nullptr;
  Camera* GetCamera() override { return cam; }
};

// A map of one tile, every cell passable, for JumpOK's and the jump cursor's cellPassable; the globals put back.
struct OneTileMap {
  ScenarioMap* saved = GameMap;
  alignas(ScenarioMap) unsigned char store[sizeof(ScenarioMap)];
  MapTile tile{0xffffffffu, 0xffffffffu};
  // The map's geometry as before any ScenarioMap::init (an earlier test's init leaves its own): every place on the tile.
  float savedGeometry[3] = {MetersPerCell, VerticesMapSideDivTwo, MetersMapSideDivTwo};
  float savedRows[MAX_MAP_TILES], savedCols[MAX_MAP_TILES];
  OneTileMap() {
    std::memcpy(savedRows, tileRowToWorldCoord, sizeof savedRows);
    std::memcpy(savedCols, tileColToWorldCoord, sizeof savedCols);
    MetersPerCell = VerticesMapSideDivTwo = MetersMapSideDivTwo = 0.0f;
    std::memset(tileRowToWorldCoord, 0, sizeof tileRowToWorldCoord);
    std::memset(tileColToWorldCoord, 0, sizeof tileColToWorldCoord);
    auto* map = ::new (store) ScenarioMap;
    map->map = &tile;
    map->height = map->width = 1;
    GameMap = map;
  }
  ~OneTileMap() {
    reinterpret_cast<ScenarioMap*>(store)->map = nullptr;
    reinterpret_cast<ScenarioMap*>(store)->~ScenarioMap();
    GameMap = saved;
    MetersPerCell = savedGeometry[0], VerticesMapSideDivTwo = savedGeometry[1], MetersMapSideDivTwo = savedGeometry[2];
    std::memcpy(tileRowToWorldCoord, savedRows, sizeof savedRows);
    std::memcpy(tileColToWorldCoord, savedCols, sizeof savedCols);
  }
};
}  // namespace

// MC1-215's calls with no interface: interfaceHideTags (0x6d2ba0) and interfaceCallStrike (0x6d2990), as the camera,
// the mission and the scripts call them, the mouse's callback (0x6c88a0) and the cheats HealAll (0x6c88c0), DeadEye
// (0x6c8a20) and Test3 (0x6c8ac0): nothing runs (the original reads theInterface through address 0; FIX (A),
// docs/fixes.md: theInterface, HealAll). The observers see the calls.
TEST(iface_part3_without_an_interface) {
  World w;
  events.theInterface = nullptr;
  static int32_t seen = 0, strikes = 0;
  seen = strikes = 0;
  interfaceHooks.called = [](uint32_t, int32_t, int32_t, int32_t, int32_t) { seen++; };
  interfaceHooks.strikeCalled = [](int32_t, vector_3d*, GameObject*, int32_t, int32_t, float) { strikes++; };
  interfaceHideTags();
  interfaceCallStrike(0xf8, nullptr, nullptr, 0, 0, 0.0f);
  const int32_t turn = events.turn;
  events.turn = 5;
  UpdateMouseStateCallback();
  events.turn = turn;
  HealAll();
  DeadEye();
  Test3();
  EXPECT(seen == 3 && strikes == 1);
}

// An interface made and not initialized (no floating tags, no bar): HideTags (0x6d2ba0) and WhackTags (0x6d2bd0) skip
// the tags it has none of (the original calls each through address 0; FIX (A), docs/fixes.md: InterfaceObject::
// HideTags), the cheats find no bar (FIX (A), docs/fixes.md: HealAll).
TEST(iface_part3_before_init) {
  World w;
  auto* in = new InterfaceObject;
  events.theInterface = in;
  in->HideTags();
  in->WhackTags();
  HealAll();
  DeadEye();
  Test3();
  EXPECT(in->mechBar == nullptr && in->tags[0] == nullptr);
  events.theInterface = nullptr;
  delete in;
}

// UpdateMouseState (0x6d0eb0) with an event over no object (the original reads its +0x58 through address 0), over a
// button with the jump order and a unit chosen (the button has no camera: the original projects through address 0),
// with no tactical map (the original updates its palette through address 0): FIX (A), docs/fixes.md: InterfaceObject::
// UpdateMouseState. Then over a camera window in jump mode with a part chosen that has no object (the original asks
// it through address 0): the jump cursor over open ground.
TEST(iface_mouse_guards) {
  World w;
  OneTileMap map;
  InterfaceObject* in = w.iface();
  Terrain::terrainTacticalMap = nullptr;
  aEvent event{};
  in->UpdateMouseState(&event);
  EXPECT(in->cursorBase == 0 && in->mouseClass == -1);
  Unit* unit = w.unit(0);
  EXPECT(in->AddMech(0x200, 0, 1, 1) == 0);
  in->SelectMech(0x200);
  event.object = in->mechBar->GetButtonFromIndex(0);
  in->order = 0x11;
  in->UpdateMouseState(&event);
  EXPECT(in->mouseClass == 0 && in->mouseObject == unit);
  // The camera window: an empty terrain window (inverseProject answers its corner), no objects found.
  Team team;
  team.alignment = 1;
  Team* savedHome = homeTeam;
  homeTeam = &team;
  ObjectQueueNode lists[3] = {ObjectQueueNode("clan"), ObjectQueueNode("is"), ObjectQueueNode("none")};
  ObjectQueueNode* savedLists[2] = {clanMechList, innerSphereMechList};
  clanMechList = &lists[0];
  innerSphereMechList = &lists[1];
  objectList->head = objectList->tail = &lists[2];
  const int32_t savedUsed = usedBlockList[0];
  usedBlockList[0] = -1;
  const int32_t savedPerSide = Terrain::visibleVerticesPerSide;
  Terrain::visibleVerticesPerSide = 20;
  alignas(TerrainWindow) unsigned char windowStore[sizeof(TerrainWindow)];
  auto* terrain = ::new (windowStore) TerrainWindow;
  Camera camera;
  camera.terrainWindow = terrain;
  auto* view = new CameraWindow;
  view->cam = &camera;
  auto savedCamera = objectQueueHooks.eventCamera;
  objectQueueHooks.eventCamera = [](aObject* window) { return window->GetCamera(); };
  in->selected[1] = 0x2f0;
  in->numSelected = 2;
  in->jumpMode = 1;
  event.object = view;
  event.x = 40, event.y = 30;
  in->UpdateMouseState(&event);
  EXPECT(in->mouseClass == 7 && in->mouseObject == nullptr && in->jumpCursor == 2 && in->order == 0x11);
  objectQueueHooks.eventCamera = savedCamera;
  delete view;
  Terrain::visibleVerticesPerSide = savedPerSide;
  usedBlockList[0] = savedUsed;
  objectList->head = objectList->tail = nullptr;
  clanMechList = savedLists[0];
  innerSphereMechList = savedLists[1];
  homeTeam = savedHome;
}

// JumpOK (0x6d2c60) with a chosen part that has no object, a lance with an empty place (both asked through address 0
// in the original) and a pilot with its whole queue of 128 orders (the original's room holds 16): FIX (A),
// docs/fixes.md: InterfaceObject::JumpOK. Every order lies at the spot: in range.
TEST(iface_jump_ok_guards) {
  World w;
  OneTileMap map;
  InterfaceObject* in = w.iface();
  alignas(MechWarrior) static unsigned char pilotStore[sizeof(MechWarrior)];
  auto* pilot = ::new (pilotStore) MechWarrior;
  static QueuedTacOrder queue[0x7f];
  pilot->fieldd74 = 1;
  pilot->fieldd80[0] = 0x7f;
  pilot->queuedOrders = queue;
  Unit* unit = w.unit(1);
  unit->pilot = pilot;
  unit->range = 10.0f;
  in->selected[0] = 0x2f0;
  in->selected[1] = 0x201;
  in->numSelected = 2;
  w.groups[0].movers[1] = unit;
  w.groups[0].numMovers = 2;
  in->selectedLances[0] = &w.groups[0];
  in->numSelectedLances = 1;
  EXPECT(in->JumpOK(vector_3d{0, 0, 0}, nullptr, 1) == 1);
  queue[0x7e].firstWayPoint = vector_3d{50.0f, 0, 0};
  EXPECT(in->JumpOK(vector_3d{0, 0, 0}, nullptr, 1) == 0);
  unit->pilot = nullptr;
  w.groups[0].numMovers = 0;
}

// CallStrike (0x6d2990) on the table's last row (0x204) for team ids 2 and 3: past the table (FIX (A), docs/fixes.md:
// InterfaceObject::CallStrike), slopeTest's first word (a bad strike type: CallArtillery's Fatal), then kind 0.
TEST(iface_strike_past_the_table) {
  World w;
  InterfaceObject* in = w.iface();
  Team team;
  Team* saved = innerSphereTeam;
  innerSphereTeam = &team;
  vector_3d at{};
  team.id = 2;
  in->CallStrike(0x204, &at, nullptr, 0, 0, 1.0f);
  EXPECT(asserts.find("Bad StrikeType") != std::string::npos);
  team.id = 3;
  in->CallStrike(0x204, &at, nullptr, 0, 0, 1.0f);
  innerSphereTeam = saved;
}

namespace {
// The main holder: its active pane as the test sets it (GetActivePane, SetActivePane: vtable +0x154, +0x160).
struct Holder : aMainWindow {
  aObject* active = nullptr;
  aObject* GetActivePane() override { return active; }
  void SetActivePane(aObject* pane) override { active = pane; }
};

// mainHolder, MPlayer, the scenario and the network's sendPlayerOrder for a test, put back after.
struct HandleWorld {
  aMainWindow* savedHolder = mainHolder;
  void* savedNet = events.MPlayer;
  Scenario* savedScenario = events.scenario;
  ParserHooks savedParser = parserHooks;
  Holder holder;
  MultiPlayer net;
  alignas(16) unsigned char scenario[16] = {};
  HandleWorld() { mainHolder = &holder; }
  void networked() { events.MPlayer = &net; }
  void inMission() { events.scenario = reinterpret_cast<Scenario*>(scenario); }
  ~HandleWorld() {
    mainHolder = savedHolder;
    events.MPlayer = savedNet;
    events.scenario = savedScenario;
    parserHooks = savedParser;
  }
};

int32_t sentParts[2] = {};
QueuedTacOrder jumpQueue[16];
alignas(MechWarrior) unsigned char jumpPilotStore[sizeof(MechWarrior)];
}  // namespace

// handleEvent (0x6cc4c0) with no pane, in a network game as a client: a jump press makes its point with no camera
// (zeroed: the original's is its stack's), a chosen part with no button sends part 0 (the original reads its unit
// through address 0); the drag that follows grabs no pane (the original writes its box through address 0). FIX (A),
// docs/fixes.md: InterfaceObject::handleEvent.
TEST(iface_handle_event_no_pane) {
  World w;
  OneTileMap map;
  HandleWorld h;
  InterfaceObject* in = w.iface();
  auto* pilot = ::new (jumpPilotStore) MechWarrior;
  pilot->queuedOrders = jumpQueue;
  pilot->fieldd80[0] = 0;
  Unit* unit = w.unit(0);
  unit->pilot = pilot;
  EXPECT(in->AddMech(0x200, 0, 1, 1) == 0);
  in->selected[0] = 0x200;
  in->selected[1] = 0x2f0;
  in->numSelected = 2;
  in->jumpMode = 1;
  in->jumpCursor = 0;
  h.networked();
  h.net.isServer = 0;
  sentParts[0] = sentParts[1] = -1;
  parserHooks.sendPlayerOrder = [](uint32_t, TacticalOrder*, int32_t, int32_t n, int32_t* parts, int32_t,
                                   MoverGroup**, int32_t) {
    if (n == 2) sentParts[0] = parts[0], sentParts[1] = parts[1];
  };
  aEvent press{};
  press.type = 1;
  press.x = 10, press.y = 20;
  in->handleEvent(&press);
  EXPECT(sentParts[0] == 0x200 && sentParts[1] == 0);
  EXPECT(pilot->fieldd80[0] == 1 && pilot->fieldd7c == 1);
  EXPECT(jumpQueue[0].firstWayPoint.x == 0 && jumpQueue[0].firstWayPoint.y == 0 && jumpQueue[0].firstWayPoint.z == 0);
  in->jumpMode = 0;
  in->handleEvent(&press);
  EXPECT(in->field104 == 1);
  aEvent move{};
  move.type = 7;
  move.left = 1;
  move.x = 300, move.y = 300;
  in->handleEvent(&move);
  EXPECT(dragTarget == nullptr && application->fieldae0 == 1);
  unit->pilot = nullptr;
  pilot->~MechWarrior();
}

// A drag in a pane with no box (a plain window: the original writes its +0x4c0..+0x4cc past a smaller object), let
// go with a place on the bar holding no button (the original reads its +0x4ac through address 0): nothing chosen.
// Then a drag on a unit's button: its box in the button's own +0x4c0 words (changed[0..3]), as the original's,
// cleared when let go. FIX (A), docs/fixes.md: InterfaceObject::handleEvent.
TEST(iface_handle_event_drag_boxes) {
  World w;
  HandleWorld h;
  InterfaceObject* in = w.iface();
  in->parser = new Parser;
  w.unit(0);
  EXPECT(in->AddMech(0x200, 0, 1, 1) == 0);
  auto* pane = new aObject;
  pane->init(0, 0, 200, 100, nullptr);
  h.holder.active = pane;
  in->field104 = 1;
  aEvent move{};
  move.type = 7;
  move.object = pane;
  move.left = 1;
  move.x = 150, move.y = 90;
  in->handleEvent(&move);
  EXPECT(dragTarget == pane);
  in->field104 = 1;
  const int16_t saved = in->mechBar->numButtons;
  in->mechBar->numButtons = 2;
  aEvent up{};
  up.type = 4;
  up.object = pane;
  in->handleEvent(&up);
  in->mechBar->numButtons = saved;
  EXPECT(dragTarget == nullptr && in->numSelected == 0);
  FriendlyMechIcon* button = in->mechBar->GetButtonFromIndex(0);
  h.holder.active = button;
  in->field104 = 1;
  in->fieldfc = 2.0f, in->field100 = 3.0f;
  move.object = button;
  move.x = button->globalX() + 5, move.y = button->globalY() + 6;
  in->handleEvent(&move);
  float box[4];
  std::memcpy(box, button->changed, sizeof box);
  EXPECT(dragTarget == button && box[0] == 2.0f && box[1] == 3.0f && box[2] == 5.0f && box[3] == 6.0f);
  in->field104 = 1;
  up.object = button;
  in->handleEvent(&up);
  EXPECT(dragTarget == nullptr && button->changed[0] == 0 && button->changed[2] == 0);
  delete in->parser;
  in->parser = nullptr;
  pane->destroy();
  delete pane;
}

// The un-lance key over a chosen part with no button (the original reads its unit through address 0), and the
// network chat key with a map that has no chat window (the original reads its +0x4ac through address 0); then a
// click's lance order (0x29) with a chosen part that has no button: left out of the lance (the original passes the
// heap's bytes to setGroup). FIX (A), docs/fixes.md: InterfaceObject::handleEvent.
TEST(iface_handle_event_keys_and_lance) {
  World w;
  HandleWorld h;
  InterfaceObject* in = w.iface();
  in->parser = new Parser;
  Unit* unit = w.unit(0);
  EXPECT(in->AddMech(0x200, 0, 1, 1) == 0);
  EXPECT(in->mechBar->InitLances() == 0);
  h.inMission();
  in->selected[0] = 0x2f0;
  in->selected[1] = 0x200;
  in->numSelected = 2;
  in->keys[(0x1cc - 0x118) / 4] = 0x16;
  in->keys[(0x248 - 0x118) / 4] = 0x17;
  aEvent key{};
  key.type = 9;
  key.scanCode = 0x16;
  in->handleEvent(&key);
  EXPECT(in->mechBar->GetButtonFromID(0x200)->lance == 5);
  TacticalMap* map = ::new (mapStorage) TacticalMap;
  Terrain::terrainTacticalMap = map;
  map->chatWindow = nullptr;
  h.networked();
  static int32_t shownType = -1;
  shownType = -1;
  tacticalMapHooks.setDisplayType = [](TacticalMap*, int32_t type) { shownType = type; };  // (the map has no windows)
  key.scanCode = 0x17;
  in->handleEvent(&key);
  EXPECT(events.FirstReturn == 0 && in->field24c == 0 && shownType == 3);
  tacticalMapHooks.setDisplayType = nullptr;
  events.MPlayer = nullptr;
  Terrain::terrainTacticalMap = nullptr;
  map->~TacticalMap();
  in->selected[0] = 0x2f0;
  in->selected[1] = 0x200;
  in->numSelected = 2;
  in->field104 = 1;
  in->order = 0x29;
  in->mouseClass = 0;
  in->mouseObject = unit;
  const int32_t savedUse = useSound;
  useSound = 0;
  aEvent up{};
  up.type = 4;
  in->handleEvent(&up);
  useSound = savedUse;
  EXPECT(w.groups[0].numMovers == 1 && w.groups[0].movers[0] == unit && w.groups[0].point == unit);
  EXPECT(in->order == 0 && in->numSelectedLances == 1);
  w.groups[0].disband();
  delete in->parser;
  in->parser = nullptr;
}

// A click in classes 0 to 6 with no object under the mouse: no order, the interface updated (the original reads the
// object through address 0). FIX (A), docs/fixes.md: InterfaceObject::handleEvent.
TEST(iface_handle_event_click_on_nothing) {
  World w;
  HandleWorld h;
  InterfaceObject* in = w.iface();
  in->parser = new Parser;
  aEvent up{};
  up.type = 4;
  for (int32_t cls = 0; cls <= 6; cls++) {
    in->field104 = 1;
    in->order = 0x10;
    in->mouseClass = cls;
    in->mouseObject = nullptr;
    in->handleEvent(&up);
    EXPECT(in->order == 0x10 && orders == 0);
  }
  delete in->parser;
  in->parser = nullptr;
}
