// The trains (docs/trains.md): where the original reads or writes through address 0, past its memory or through a
// train it freed, the port's guards (FIX (A), docs/fixes.md). Each runs a case the original would take out of
// bounds; under the address sanitizer, a read or write past our memory (or of a freed train) fails the run.
#include <cstdint>
#include <limits>
#include <cstdlib>
#include <filesystem>
#include <new>
#include <string>
#include <vector>

#include "Camera/camera.h"
#include "Engine/ceglist.h"
#include "Lib/Heap.h"
#include "Lib/writefolder.h"
#include "Object/gameobj.h"
#include "Object/artlry.h"
#include "Object/objque.h"
#include "Object/team.h"
#include "Object/train.h"
#include "Object/wchunk.h"
#include "Sound/soundsys.h"
#include "Terrain/terrain.h"
#include "ai/move.h"
#include "check.h"
#include "crt/rand.h"
#include "fixes/fixes.h"
#include "gui/asystem.h"
#include "gui/events.h"
#include "main.h"
#include "mission/scenario.h"

namespace {

constexpr int32_t kSide = 40;  // the map's vertices a side, 128 m each: tile (20, 20) under 0, 0

std::string asserts;  // the Asserts' texts (each answered "ignore")

// A world with no mission but the heaps and, here, a map whose cells are our own (so the sanitizer sees past them):
// no train manager, sound system, camera, draw list, object list, home team or scenario until a test sets one.
struct World {
  UserHeap cache, sys;
  UserHeap* savedCache = objectCache;
  UserHeap* savedSystem = systemHeap;
  ScenarioMap* savedMap = GameMap;
  TrainManager* savedManager = trainManager;
  SoundSystem* savedSound = soundSystem;
  ObjectQueue* savedList = objectList;
  Team* savedTeam = homeTeam;
  Scenario* savedScenario = events.scenario;
  ElementBuffer* savedElements = ElementList;
  Camera* savedEye = eye;
  int32_t savedMine = MineExplosion, savedExtents = drawExtents;
  AssertHooks savedAsserts = assertHooks;
  int32_t vbs = Terrain::verticesBlockSide, bms = Terrain::blocksMapSide;
  float mpv = Terrain::metersPerVertex, one = Terrain::OneOvermetersPerVertex;
  float cell = Terrain::metersPerVertexDivMAPCELL_DIM, side = Terrain::metersMapSide;
  float frame = shell.frameLength;
  TrainCarType type;
  ScenarioMap* map = nullptr;
  MapTile* mapCells = nullptr;  // (ScenarioMap::init's, put back for its destroy)
  std::vector<MapTile> tiles = std::vector<MapTile>(kSide * kSide, MapTile{0, 0});
  std::vector<TrainCar*> cars;

  World() {
    asserts.clear();
    const std::string dir = std::string(MCG_TEST_TMP) + "/trains_bounds";
    std::filesystem::create_directories(dir);
    setWriteFolder(dir);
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
    EXPECT(cache.init(0x40000, "trains objects") == 0);
    EXPECT(sys.init(0x40000, "trains system") == 0);
    objectCache = &cache;
    systemHeap = &sys;
    trainManager = nullptr, soundSystem = nullptr, objectList = nullptr, homeTeam = nullptr;
    events.scenario = nullptr, ElementList = nullptr, eye = nullptr;
    MineExplosion = -1, drawExtents = 0;
    shell.frameLength = 0.05f;
    Terrain::verticesBlockSide = 20, Terrain::blocksMapSide = 2, Terrain::metersPerVertex = 128.0f;
    Terrain::OneOvermetersPerVertex = 1.0f / 128.0f, Terrain::metersPerVertexDivMAPCELL_DIM = 128.0f / 3.0f;
    Terrain::metersMapSide = float(kSide) * 128.0f;
    map = new ScenarioMap;
    map->init(kSide, kSide);
    mapCells = map->map;
    map->map = tiles.data();
    GameMap = map;
    type.acceleration = 2, type.deceleration = 3, type.topSpeed = 20, type.damage = 40, type.tonnageClass = 30;
  }
  ~World() {
    for (TrainCar* c : cars) delete c;
    if (trainManager != nullptr) {
      trainManager->destroy();
      delete trainManager;
    }
    map->map = mapCells;
    map->destroy();
    delete map;
    objectCache = savedCache, systemHeap = savedSystem, GameMap = savedMap, trainManager = savedManager;
    soundSystem = savedSound, objectList = savedList, homeTeam = savedTeam, events.scenario = savedScenario;
    ElementList = savedElements, eye = savedEye;
    MineExplosion = savedMine, drawExtents = savedExtents;
    assertHooks = savedAsserts;
    Terrain::verticesBlockSide = vbs, Terrain::blocksMapSide = bms, Terrain::metersPerVertex = mpv;
    Terrain::OneOvermetersPerVertex = one, Terrain::metersPerVertexDivMAPCELL_DIM = cell;
    Terrain::metersMapSide = side;
    shell.frameLength = frame;
    cache.destroy();
    sys.destroy();
    setWriteFolder("");
  }
  MapTile& tileAt(int32_t row, int32_t col) { return tiles[size_t(row * kSide + col)]; }
  // A car of the test's type at a spot (deleted with the world).
  TrainCar* car(float x, float y) {
    auto* c = new (0xd4u) TrainCar;
    c->objectType = &type;
    c->position = {x, y, 0.0f};
    c->setTonnage(type.tonnageClass);
    c->damage = float(type.damage);
    cars.push_back(c);
    return c;
  }
};

// The middle of a tile, in world units.
float tileX(int32_t col) { return (float(col) - kSide / 2 + 0.5f) * 128.0f; }
float tileY(int32_t row) { return (kSide / 2 - float(row) - 0.5f) * 128.0f; }

}  // namespace

// A train on the map's last tile moving along its track: its cells past the last column (and row) aren't marked, as
// the original's were, past the map's cells; a car whose map position is off the map derailed; a car off the map
// checked for mines.
TEST(trains_track_off_the_map) {
  World world;
  for (int32_t direction : {45, -45, 135, -135}) {
    auto* train = new Train;
    train->direction = direction;
    TrainCar* c = world.car(tileX(kSide - 1) + 60.0f, tileY(kSide - 1) - 60.0f);
    EXPECT(train->AddCar(c) == 1);
    train->targetSpeed = 10;
    train->RecalcInfo();
    for (int32_t k = 0; k < 4; k++) train->Update();
    EXPECT(c->train == train);
    delete train;  // (its car's place let go by its destructor)
    c->train = nullptr;
  }
  // Its bits set in the last tile (bit 15 + k for its cells).
  EXPECT((world.tileAt(kSide - 1, kSide - 1).word1 & 0xffff8000u) != 0);
  // Derailed with a map position off the map: no water or bridge looked for there.
  auto* train = new Train;
  TrainCar* c = world.car(0, 0);
  EXPECT(train->AddCar(c) == 1);
  _ObjectPosition place;
  place.row = kSide + 5, place.col = -3;
  c->objPosition = &place;
  trainManager = new TrainManager;
  c->derail(0.0f);
  EXPECT(c->derailed == 1);
  EXPECT(c->train != nullptr && c->train != train);  // (split off: alone on a train of its own)
  c->objPosition = nullptr;
  // Off the map, mines looked for: none, nothing marked.
  TrainCar* far = world.car(1.0e6f, -1.0e6f);
  far->mineCheck();
  far->update();
  EXPECT(far->onMap == 0);
}

// A car that splits off its train when the manager has its 64 trains: it stays on its train (the original put it
// on a train at address 0); one slot free, the car alone gets it and the cars after it stay (the original put them
// on a train at address 0 too).
TEST(trains_split_with_the_manager_full) {
  World world;
  trainManager = new TrainManager;
  auto* train = trainManager->CreateTrain();
  TrainCar* a = world.car(0, 0);
  TrainCar* b = world.car(0, 0);
  TrainCar* c = world.car(0, 0);
  EXPECT(train->AddCar(a) == 1 && train->AddCar(b) == 2 && train->AddCar(c) == 3);
  while (trainManager->CreateTrain() != nullptr) {
  }
  EXPECT(trainManager->count == 64);
  EXPECT(train->RemoveCar(b, 0) == 3);
  EXPECT(b->train == train && train->numCars == 3);
  // (one let go by hand: RemoveTrain at 64 takes the count to -1, trains_manager_count_past_its_ends)
  Train* last = trainManager->trains[63];
  trainManager->trains[63] = nullptr;
  trainManager->count = 63;
  delete last;
  EXPECT(trainManager->count == 63);
  EXPECT(train->RemoveCar(a, 0) == 2);  // alone on the 64th; b and c stay
  EXPECT(a->train == trainManager->trains[63] && a->train->numCars == 1);
  EXPECT(b->train == train && c->train == train && train->head->car == b);
}

// The manager's count past its ends: RemoveTrain at 64 (the slot past the last is the count), at 0 and below; a
// train made at -1. The manager in memory of its own size, so the sanitizer sees the word before it.
TEST(trains_manager_count_past_its_ends) {
  World world;
  void* block = std::malloc(sizeof(TrainManager));
  auto* manager = ::new (block) TrainManager;
  std::vector<Train*> made;
  for (Train* t; (t = manager->CreateTrain()) != nullptr;) made.push_back(t);
  EXPECT(manager->count == 64);
  manager->RemoveTrain(made[0]);
  EXPECT(manager->count == -1);
  EXPECT(manager->trains[63] == nullptr);  // (the original's slot 63 held the count, 64, as a train)
  Train* lost = manager->CreateTrain();  // at -1: made, in no slot
  EXPECT(lost != nullptr && manager->count == 0);
  manager->RemoveTrain(lost);
  manager->RemoveTrain(lost);
  EXPECT(manager->count == -2);
  for (Train*& t : manager->trains) t = nullptr;
  for (Train* t : made) delete t;
  delete lost;
  manager->~TrainManager();
  std::free(block);
}

// No manager: a train's last car removed, a car derailed into the water.
TEST(trains_without_a_manager) {
  World world;
  auto* train = new Train;
  TrainCar* a = world.car(0, 0);
  EXPECT(train->AddCar(a) == 1);
  EXPECT(train->RemoveCar(a, 1) == 0);  // the train let go
  auto* other = new Train;
  TrainCar* b = world.car(tileX(3), tileY(4));
  EXPECT(other->AddCar(b) == 1);
  _ObjectPosition place;
  place.row = 4, place.col = 3;
  b->objPosition = &place;
  world.tileAt(4, 3).word0 = 0x2b;  // water
  b->derail(0.0f);
  EXPECT(b->removed == 1 && b->derailed == 1);
  EXPECT(other->head == nullptr);  // (its places let go; the train itself kept, as the original)
  b->objPosition = nullptr;
  delete other;
}

// The car behind derailing first splits the train ahead of this one and frees it (this car its second): this car's
// derail doesn't then take itself off the freed train.
TEST(trains_derail_after_the_train_is_freed) {
  World world;
  trainManager = new TrainManager;
  Train* train = trainManager->CreateTrain();
  TrainCar* a = world.car(0, 0);
  TrainCar* b = world.car(0, 0);
  EXPECT(train->AddCar(a) == 1 && train->AddCar(b) == 2);
  a->speed = 1.0f;   // a derails its next (b, already off)
  b->speed = -1.0f;  // b derails its previous (a) first
  train->speed = 0.0f;
  b->derail(5.0f);
  EXPECT(a->derailed == 1 && b->derailed == 1);
  EXPECT(!trainIsLive(train));
  EXPECT(a->train != b->train && a->train->numCars == 1 && b->train->numCars == 1);
  EXPECT(trainIsLive(a->train) && trainIsLive(b->train));
  // A car whose train doesn't hold it: derailed, nothing found (an Assert, then out).
  auto* stray = world.car(0, 0);
  stray->train = a->train;
  stray->derail(0.0f);
  EXPECT(stray->derailed == 0);
  EXPECT(asserts.find("Can't find carEntry") != std::string::npos);
  stray->train = nullptr;
}

// A car in a world with no map, mission, home team, sound system, camera, draw list, object list or train, and no
// appearance: each of its functions as play calls them.
TEST(trains_car_bare_world) {
  World world;
  GameMap = nullptr;
  TrainCar* c = world.car(0, 0);
  c->firstUpdate = 0;
  EXPECT(c->update() == 1);
  EXPECT(c->onMap == 0);
  c->onMap = 1;
  EXPECT(c->onScreen() == 0);
  c->mineCheck();
  const vector_3d at = c->relativePosition(30.0f, 10.0f, 0);
  EXPECT(at.x == 0.0f && at.y == 0.0f);
  EXPECT(c->isRevealed() == 0);
  c->field24 = 1;
  c->handleStaticCollision();  // (no object list)
  // Seen as a fire (contact 2) with no mission, then with one and no draw list; seen with a sound and no system.
  Team team;
  homeTeam = &team;
  _PotentialContact contact;
  c->potentialContact = &contact;
  contact.contactType[0] = 2;
  c->render();
  Scenario scenario;
  uint8_t shape[16] = {'1', '.', '1', '0', 1};
  scenario.sensorShapes[0] = scenario.sensorShapes[2] = scenario.sensorShapes[4] = shape;
  events.scenario = &scenario;
  c->render();
  contact.contactType[0] = 1;
  c->windowsVisible = events.turn;
  c->sound = 3;
  c->render();
  EXPECT(c->sound == -1);
  c->windowsVisible = events.turn - 1;
  c->sound = 4;
  c->render();
  EXPECT(c->sound == -1);
  drawExtents = 1;
  c->render();  // (no camera)
  c->potentialContact = nullptr;
  // Hit to its end with no train; hit by a unit with no train; its type's init with no type.
  BigGameObject unit;
  unit.objectClass = 2;
  unit.setTonnage(40);
  EXPECT(world.type.handleCollision(c, &unit) == 0);
  _WeaponShotInfo shot;
  shot.init(&unit, 0, 100.0f, 0, 0.0f);
  EXPECT(c->handleWeaponHit(&shot, 0) == 0);
  EXPECT(c->status == 2);
  EXPECT(c->init(nullptr) == int32_t(0xdefc0003));
}

// A derail with no map position, and onto a bridge with no terrain, no object list or no bridge there.
// An object with no type on the car's terrain block list: with the bug fixes on, the check steps past it to the
// next; the original's loop never moved on and the game hung (as the fixes off do, not run here).
TEST(trains_object_without_type_on_block) {
  World world;
  const bool saved = mcfix::options().bugFixes;
  mcfix::options().bugFixes = true;
  TrainCar* c = world.car(0, 0);
  c->onMap = 1, c->field24 = 1;
  int32_t block = -1, vertex = -1;
  c->getBlockAndVertexNumber(block, vertex);
  EXPECT(block >= 0);
  ObjectQueue queue;
  const std::string name = "TBlk" + std::to_string(block);
  ObjectQueueNode list(name.c_str());
  queue.addList(&list);
  objectList = &queue;
  GameObject none, plain;
  none.objectType = nullptr;
  plain.objectType = &world.type;
  list.head = &none, none.queueNext = &plain, plain.queueNext = nullptr, list.tail = &plain;
  c->handleStaticCollision();  // returns: past the one with no type and the plain object
  EXPECT(objectList->findList(name.c_str()) == &list);
  plain.objectType = nullptr;
  list.head = list.tail = nullptr;
  queue.head = queue.tail = nullptr;
  objectList = nullptr;
  mcfix::options().bugFixes = saved;
}

TEST(trains_derail_without_a_place) {
  World world;
  trainManager = new TrainManager;
  for (int32_t k = 0; k < 3; k++) {
    Train* train = trainManager->CreateTrain();
    TrainCar* c = world.car(tileX(6), tileY(7));
    EXPECT(train->AddCar(c) == 1);
    _ObjectPosition place;
    place.row = 7, place.col = 6;
    world.tileAt(7, 6).word1 = 0x3e;  // a bridge
    Terrain::verticesBlockSide = k == 1 ? 0 : 20;
    if (k > 0) c->objPosition = &place;
    c->derail(0.0f);
    EXPECT(c->derailed == 1 && c->removed == 0);
    c->objPosition = nullptr;
  }
}

// A heap with no room: a car added makes no place (the Assert answered).
TEST(trains_with_the_heap_full) {
  World world;
  UserHeap tiny;
  EXPECT(tiny.init(0x1000, "trains tiny") == 0);
  while (tiny.malloc(0x20) != nullptr) {
  }
  auto* train = new Train;  // (made before the heap fills)
  TrainCar* c = world.car(0, 0);
  systemHeap = &tiny;
  EXPECT(train->AddCar(c) == 0);
  EXPECT(c->train == nullptr && train->head == nullptr);
  EXPECT(asserts.find("Not enough memory") != std::string::npos);
  systemHeap = &world.sys;
  delete train;
  tiny.destroy();
}

// A NaN derail angle turns the car as a negative one (0x69b83d: C0), not as 0 (MC1-373): with the same draws, the
// same frame.
TEST(trains_derail_nan_angle) {
  World world;
  auto turned = [&world](float angle) {
    auto* train = new Train;
    TrainCar* car = world.car(0, 0);
    EXPECT(train->AddCar(car) == 1);
    crt_srand(7);
    car->derail(angle);
    EXPECT(car->derailed == 1);
    delete train;
    return car->frame;
  };
  const frame_of_ref nan = turned(std::numeric_limits<float>::quiet_NaN());
  const frame_of_ref negative = turned(-5.0f);
  const frame_of_ref zero = turned(0.0f);
  EXPECT(nan.i.x == negative.i.x && nan.i.y == negative.i.y && nan.j.x == negative.j.x && nan.j.y == negative.j.y);
  EXPECT(nan.i.x != zero.i.x || nan.i.y != zero.i.y);
}
