// The probe's artillery (MC1-63): startObjects and createObject, the strikes and camera drones they make read and
// set in the original's layout, their functions called, and the world they reach stood in for (logged). For
// tests/differential/test_artlry.py.
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <new>
#include <vector>

#include "netplayer.h"
#include "Appear/apprtype.h"
#include "Camera/camera.h"
#include "Lib/Heap.h"
#include "Object/artlry.h"
#include "Object/collsn.h"
#include "Object/gameobj.h"
#include "Object/object.h"
#include "Object/objque.h"
#include "Object/objtype.h"
#include "Object/objwtch.h"
#include "Object/wchunk.h"
#include "Sound/soundsys.h"
#include "Terrain/terrain.h"
#include "ai/move.h"
#include "crt/rand.h"
#include "fixes/fixes.h"
#include "gui/asystem.h"
#include "gui/events.h"
#include "sprite/gvactor.h"

#if defined(_WIN32)
#define PROBE extern "C" __declspec(dllexport)
#else
#define PROBE extern "C" __attribute__((visibility("default")))
#endif

// probe_gameobj.cpp's: BigGameObject's 0x84 bytes and its pointers (7 words).
extern "C" void probe_go_get(GameObject* o, uint8_t* img, uint64_t* ptrs);
extern "C" void probe_go_set(GameObject* o, const uint8_t* img, const uint64_t* ptrs);

namespace {

template <class T>
T at(const uint8_t* img, int off) {
  T v;
  std::memcpy(&v, img + off, sizeof v);
  return v;
}
template <class T>
void put(uint8_t* img, int off, T v) {
  std::memcpy(img + off, &v, sizeof v);
}
uint64_t bits(float f) {
  uint32_t u;
  std::memcpy(&u, &f, 4);
  return u;
}
float fl(uint64_t w) {
  float f;
  const uint32_t u = uint32_t(w);
  std::memcpy(&f, &u, 4);
  return f;
}

// What the stand-ins saw, in order: each entry its length, a kind, then its words.
std::vector<uint64_t> arLog;
CollisionSystem arCollisions;
void log(std::initializer_list<uint64_t> words) {
  arLog.push_back(words.size());
  arLog.insert(arLog.end(), words);
}
uint64_t ptr(const void* p) { return reinterpret_cast<uint64_t>(p); }
uint64_t vec(float f) { return bits(f); }

int32_t arMultiplayer = 0, arServer = 0;
float arSight = 0;
ScenarioMap arMap;
std::vector<MapTile> arTiles;

}  // namespace

// ---- Object.cpp

// The port's manager, objectList and watchers let go (not their memory: the test's heaps go with them), so
// startObjects makes them anew.
PROBE void probe_art_unstart() {
  objectTypeManager = nullptr;
  objectList = nullptr;
  objectWatchers = nullptr;
}
PROBE int32_t probe_art_start(const char* name, int32_t typeHeap, int32_t objectHeap, int32_t watchers) {
  return startObjects(name, typeHeap, objectHeap, watchers);
}
PROBE GameObject* probe_art_create(int32_t typeNum) { return createObject(typeNum); }
PROBE uint32_t probe_art_next_id() { return NextIdNumber; }
PROBE void probe_art_set_next_id(uint32_t id) { NextIdNumber = id; }

// ---- The objects

// The object's block in objectCache, its kind (0 Artillery, 1 CameraDrone, -1 neither).
PROBE uint32_t probe_art_block(GameObject* o) { return o ? BaseObject::blockOf(o) : 0; }
PROBE int32_t probe_art_kind(GameObject* o) {
  if (dynamic_cast<Artillery*>(o) != nullptr) return 0;
  if (dynamic_cast<CameraDrone*>(o) != nullptr) return 1;
  return -1;
}

// The object in the original's layout (0xd8 bytes a strike, 0xc4 a drone). The pointers apart: BigGameObject's 7
// (probe_go_get's), then the sensor, explosionsDone (systemHeap's address) and the appearance (its block).
PROBE void probe_art_get(GameObject* o, uint8_t* img, uint64_t* ptrs) {
  std::memset(img, 0, 0xd8);
  std::memset(ptrs, 0, 10 * sizeof(uint64_t));
  probe_go_get(o, img, ptrs);
  if (auto* a = dynamic_cast<Artillery*>(o)) {
    put(img, 0x84, a->justCreated), put(img, 0x88, a->currentFrame), put(img, 0x8c, a->frameTime);
    put(img, 0x90, a->lastFrame), put(img, 0x94, a->boundsLeft), put(img, 0x98, a->boundsTop);
    put(img, 0x9c, a->boundsRight), put(img, 0xa0, a->boundsBottom), put(img, 0xa4, a->timeToImpact);
    put(img, 0xa8, a->timeToLaunch), put(img, 0xac, a->sensorRange), put(img, 0xb0, a->sensorTime);
    ptrs[7] = ptr(a->sensor);
    put(img, 0xb8, a->startTime), put(img, 0xbc, a->impactDone), put(img, 0xc0, a->sensorActive);
    std::memcpy(img + 0xc4, a->timeString, 8);
    put(img, 0xcc, a->commanderLast), put(img, 0xd0, a->soundPlayed);
    ptrs[8] = a->explosionsDone != nullptr ? systemHeap->addressOf(a->explosionsDone) : 0;
  } else if (auto* d = dynamic_cast<CameraDrone*>(o)) {
    put(img, 0x84, d->direction), put(img, 0x85, d->step), put(img, 0x88, d->targetRow);
    put(img, 0x8c, d->targetCol), put(img, 0x90, d->velocity), put(img, 0x94, d->health);
    const float* f = &d->frame.i.x;
    for (int k = 0; k < 9; k++) put(img, 0x98 + 4 * k, f[k]);
    put(img, 0xbc, d->startTime);
    ptrs[9] = heapObjectAddress(AppearanceTypeList::appearanceHeap, d->appearance);
  }
}

// Fields set from the original's layout (the pointers kept): BigGameObject's that the test varies, then the class's.
PROBE void probe_art_set(GameObject* o, const uint8_t* img) {
  uint64_t ptrs[7];
  uint8_t base[0x84];
  probe_go_get(o, base, ptrs);
  std::memcpy(base, img, 0x84);
  probe_go_set(o, base, ptrs);
  if (auto* a = dynamic_cast<Artillery*>(o)) {
    a->justCreated = at<int32_t>(img, 0x84), a->currentFrame = at<uint32_t>(img, 0x88);
    a->frameTime = at<float>(img, 0x8c), a->lastFrame = at<int32_t>(img, 0x90);
    a->boundsLeft = at<float>(img, 0x94), a->boundsTop = at<float>(img, 0x98);
    a->boundsRight = at<float>(img, 0x9c), a->boundsBottom = at<float>(img, 0xa0);
    a->timeToImpact = at<float>(img, 0xa4), a->timeToLaunch = at<float>(img, 0xa8);
    a->sensorRange = at<float>(img, 0xac), a->sensorTime = at<float>(img, 0xb0);
    a->startTime = at<float>(img, 0xb8), a->impactDone = at<int32_t>(img, 0xbc);
    a->sensorActive = at<int32_t>(img, 0xc0);
    std::memcpy(a->timeString, img + 0xc4, 8);
    a->commanderLast = at<int32_t>(img, 0xcc), a->soundPlayed = at<int32_t>(img, 0xd0);
  } else if (auto* d = dynamic_cast<CameraDrone*>(o)) {
    d->direction = at<int8_t>(img, 0x84), d->step = at<int8_t>(img, 0x85);
    d->targetRow = at<int32_t>(img, 0x88), d->targetCol = at<int32_t>(img, 0x8c);
    d->velocity = at<float>(img, 0x90), d->health = at<int32_t>(img, 0x94);
    float* f = &d->frame.i.x;
    for (int k = 0; k < 9; k++) f[k] = at<float>(img, 0x98 + 4 * k);
    d->startTime = at<float>(img, 0xbc);
  }
}
PROBE void probe_art_set_list_next(GameObject* o, GameObject* next) { o->queueNext = next; }
PROBE void probe_art_set_obj_position(GameObject* o, int32_t row, int32_t col) {
  auto* b = static_cast<BigGameObject*>(o);
  if (b->objPosition == nullptr) b->objPosition = new _ObjectPosition;
  b->objPosition->row = row;
  b->objPosition->col = col;
}

// The functions, by number (test_artlry.py's FUNCTIONS). Arguments: words; the answer in out[0..2].
PROBE int32_t probe_art_call(GameObject* o, int32_t fn, const uint64_t* a, uint64_t* out) {
  auto* art = dynamic_cast<Artillery*>(o);
  auto* drone = dynamic_cast<CameraDrone*>(o);
  auto I = [&](int k) { return int32_t(uint32_t(a[k])); };
  out[0] = out[1] = out[2] = 0;
  switch (fn) {
    case 0: out[0] = uint32_t(o->update()); return 1;
    case 1: out[0] = uint32_t(o->handleEvent(reinterpret_cast<ObjectEvent*>(a[0]))); return 1;
    case 2: o->handleStaticCollision(); return 1;
    case 3: out[0] = uint32_t(o->kill()); return 1;
    case 4: o->init(); return 1;
    case 5: if (art) art->setJustCreated(); return 1;
    case 6: if (art) art->setSensorData(reinterpret_cast<Team*>(a[0]), fl(a[1]), fl(a[2])); return 1;
    case 7: if (art) out[0] = uint32_t(art->recalcBounds(reinterpret_cast<Camera*>(a[0]))); return 1;
    case 8: if (drone) drone->findNextTargetTile(); return 1;
    case 9: {
      _WeaponShotInfo shot;
      shot.attacker = reinterpret_cast<GameObject*>(a[0]);
      shot.masterId = I(1), shot.damage = fl(a[2]), shot.hitLocation = I(3), shot.entryAngle = fl(a[4]);
      out[0] = uint32_t(o->handleWeaponHit(&shot, I(5)));
      return 1;
    }
    case 10: {
      const frame_of_ref f = o->getFrame();
      out[0] = bits(f.i.x), out[1] = bits(f.j.y), out[2] = bits(f.k.z);
      return 1;
    }
    case 11: out[0] = uint32_t(o->getObjectType()->handleCollision(o, reinterpret_cast<GameObject*>(a[0]))); return 1;
    case 12: out[0] = uint32_t(o->getObjectType()->handleDestruction(o, nullptr)); return 1;
    case 13: o->destroy(); return 1;
    case 14: out[0] = uint32_t(o->getObjectType()->ObjectType::handleDestruction(o, nullptr)); return 1;
    default: return 0;
  }
}

// CallArtillery with a position.
PROBE void probe_art_call_artillery(int32_t commander, int32_t type, float x, float y, float z, int32_t time,
                                   int32_t last) {
  CallArtillery(commander, type, vector_3d{x, y, z}, time, last);
}
// objectList's first list's first and last (to pair what CallArtillery and update add).
PROBE void probe_art_first_list(uint64_t* out) {
  ObjectQueueNode* l = objectList ? objectList->head : nullptr;
  out[0] = l ? ptr(l->head) : 0;
  out[1] = l ? ptr(l->tail) : 0;
}

// ArtilleryChunk: build, then pack, unpack and equalTo on the words given.
PROBE void probe_art_chunk(int32_t c, int32_t t, float x, float y, float z, int32_t secs, uint32_t data, int32_t* out) {
  ArtilleryChunk k;
  k.build(c, t, vector_3d{x, y, z}, secs);
  out[0] = k.commanderId, out[1] = k.strikeType, out[2] = k.row, out[3] = k.col, out[4] = k.seconds;
  k.pack();
  out[5] = int32_t(k.data);
  ArtilleryChunk u;
  u.data = data;
  u.unpack();
  out[6] = u.commanderId, out[7] = u.strikeType, out[8] = u.row, out[9] = u.col, out[10] = u.seconds;
  out[11] = k.equalTo(&u);
  ArtilleryChunk v = k;
  out[12] = k.equalTo(&v);
}

// ---- The world

// The stand-ins (each call logged): the interface, the multiplayer chunks, the map's cells' positions, the object
// map and the scenario's sight range. The collision system is a real one (a fresh one, its fields 0), as the
// original's; the teams, sensors, commanders and contacts are the real ones (tests/differential/sides.py).
PROBE void probe_art_hooks() {
  arLog.clear();
  artilleryHooks = ArtilleryHooks{};
  artilleryHooks.refreshStrikeButtons = []() { log({6}); };
  artilleryHooks.addArtilleryChunk = [](int32_t c, int32_t t, vector_3d p, int32_t time) {
    log({7, uint32_t(c), uint32_t(t), vec(p.x), vec(p.y), vec(p.z), uint32_t(time)});
  };
  artilleryHooks.addMineChunk = [](int32_t r, int32_t c, int32_t s, int32_t n, int32_t k) {
    log({8, uint32_t(r), uint32_t(c), uint32_t(s), uint32_t(n), uint32_t(k)});
  };
  artilleryHooks.mapTileCellToWorldPos = [](int32_t r, int32_t c, int32_t cr, int32_t cc, vector_3d& p) {
    log({10, uint32_t(r), uint32_t(c), uint32_t(cr), uint32_t(cc)});
    p = vector_3d{float(c * 10 + cc), float(r * 10 + cr), 3.0f};
  };
  // The object map places it: its tile from its position (as test_artlry.py's stand-in does).
  artilleryHooks.addToObjectMap = [](GameObject* a) {
    log({13, ptr(a)});
    auto* b = static_cast<BigGameObject*>(a);
    if (b->objPosition == nullptr) b->objPosition = new _ObjectPosition;
    b->objPosition->row = int32_t(std::floor((double(MetersMapSideDivTwo) - b->position.y) / Terrain::metersPerVertex));
    b->objPosition->col = int32_t(std::floor((double(b->position.x) + MetersMapSideDivTwo) / Terrain::metersPerVertex));
  };
  artilleryHooks.updateObjectMap = [](GameObject* a, int32_t arg) { log({14, ptr(a), uint32_t(arg)}); };
  artilleryHooks.scenarioSightRange = []() -> float { return arSight; };
  artilleryHooks.markRadiusSeen = [](vector_3d& p, vector_3d& f, float arc, float range, uint8_t who) {
    log({18, vec(p.x), vec(p.y), vec(p.z), vec(f.x), vec(f.y), vec(f.z), bits(arc), bits(range), who});
  };
  gameObjectHooks = GameObjectHooks{};
  gameObjectHooks.removeFromObjectMap = [](GameObject* o) { log({19, ptr(o)}); };
  collisionSystem = &arCollisions;
}
PROBE void probe_art_unhook() {
  artilleryHooks = ArtilleryHooks{};
  gameObjectHooks = GameObjectHooks{};
  collisionSystem = nullptr;
}
PROBE int32_t probe_art_log(uint64_t* out, int32_t n) {
  const int32_t size = int32_t(arLog.size());
  for (int32_t k = 0; k < size && k < n; k++) out[k] = arLog[size_t(k)];
  arLog.clear();
  return size;
}

// The numbers the world gives: the clock, the frame, the turn, the scales, the map, the mines, the drones,
// multiplayer, the sight range, the random seed, the terrain blocks' sides (i[6] to i[8], the home commander and the
// teams' alignments, set through sides.py).
PROBE void probe_art_world(const float* f, const int32_t* i) {
  shell.frameLength = f[0];
  events.scenarioTime = f[1];
  worldUnitsPerMeter = f[2];
  metersPerWorldUnit = f[3];
  Terrain::metersPerVertex = f[4];
  Terrain::metersMapSide = f[5];
  MineSplashDamage = f[6];
  MineSplashRange = f[7];
  arSight = f[8];
  events.turn = i[0];
  Terrain::blocksMapSide = i[1];
  MineExplosion = i[2];
  NumCameraDrones = i[3];
  arMultiplayer = i[4];
  arServer = i[5];
  setTestNetwork(i[4], i[5]);
  crt_srand(uint32_t(i[9]));
  Terrain::verticesBlockSide = i[10];
  Terrain::verticesMapSide = i[11];
  Terrain::OneOververticesBlockSide = f[9];
  // The map's scales, as the terrain sets them from MetersPerVertex and the map's side (f[9]: its vertices).
  Terrain::OneOvermetersPerVertex = f[10];
  Terrain::metersPerVertexDivMAPCELL_DIM = f[11];
  MetersPerCell = f[11];
  VerticesMapSideDivTwo = f[12];
  MetersMapSideDivTwo = f[13];
  for (int32_t k = 0; k < MAX_MAP_TILES; k++) {
    tileColToWorldCoord[k] = float(double(k) * f[4] - f[13]);
    tileRowToWorldCoord[k] = float(double(f[13]) - double(k) * f[4]);
  }
  soundSystem = nullptr;
  land = nullptr;
}
PROBE uint32_t probe_art_seed() { return crt::randSeed(); }
PROBE int32_t probe_art_drones() { return NumCameraDrones; }
PROBE GameObject* probe_art_bad_guy() { return BadGuy; }
PROBE void probe_art_set_bad_guy(GameObject* o) { BadGuy = o; }

// GameMap: rows x cols of cells (word1 given), the world-to-map tables worldToMapPos reads set as the original's.
PROBE void probe_art_map(int32_t rows, int32_t cols, const uint32_t* word1) {
  arTiles.assign(size_t(rows * cols), MapTile{0, 0});
  for (int32_t k = 0; k < rows * cols; k++) arTiles[size_t(k)].word1 = word1[k];
  arMap.map = arTiles.data();
  arMap.height = rows;
  arMap.width = cols;
  GameMap = &arMap;
}
PROBE void probe_art_map_get(uint32_t* word1) {
  for (size_t k = 0; k < arTiles.size(); k++) word1[k] = arTiles[k].word1;
}
// A camera of that view (recalcBounds reads its width and height).
// (Camera's own new takes the camera list's heap: these are the probe's.)
PROBE Camera* probe_art_camera(float width, float height) {
  static Camera cameras[8];
  static int32_t made = 0;
  Camera* c = &cameras[made++ & 7];
  c->width = width;
  c->height = height;
  return c;
}
// An object's type changed (a turret's or gate's, for handleCollision's buildings); the object deleted (its class's
// deleting destructor, into objectCache).
PROBE void probe_art_set_type(GameObject* o, ObjectType* type) { o->objectType = type; }
// A type's explosion (its +0x14: what ObjectType::createExplosion makes) and extent radius (+0x20).
PROBE void probe_art_set_explosion(ObjectType* type, int32_t typeNum, float extentRadius) {
  type->explosionObject = typeNum;
  type->extentRadius = extentRadius;
}
PROBE float probe_art_type_radius(ObjectType* type) { return type->extentRadius; }
// objectList's first list in order (up to n); the count.
PROBE int32_t probe_art_first_list_all(uint64_t* out, int32_t n) {
  int32_t k = 0;
  for (BaseObject* o = objectList && objectList->head ? objectList->head->head : nullptr; o != nullptr; o = o->queueNext, k++)
    if (k < n) out[k] = ptr(o);
  return k;
}
// The hang's object after the typeless one: a type whose handleCollision logs the pair it is asked about (12).
namespace {
struct CountingType : ObjectType {
  int32_t handleCollision(GameObject* collidee, GameObject* collider) override {
    log({12, ptr(collidee), ptr(collider)});
    return 0;
  }
  int32_t handleDestruction(GameObject*, GameObject*) override { return 0; }
};
}  // namespace
PROBE ObjectType* probe_art_counting_type(float extentRadius) {
  // (in static storage, never destroyed: a type's new is the types' heap's, and no destructor runs at exit)
  alignas(CountingType) static unsigned char storage[sizeof(CountingType)];
  static CountingType* type = ::new (static_cast<void*>(storage)) CountingType;
  type->extentRadius = extentRadius;
  type->explosionObject = -1;
  return type;
}
PROBE void probe_art_delete(GameObject* o) { delete o; }
// A terrain block's list ("TBlk<n>" or "RBlk<n>") added to objectList, and an object put on one.
PROBE ObjectQueueNode* probe_art_block_list(const char* name) {
  auto* list = new ObjectQueueNode(name);
  objectList->addList(list);
  return list;
}
PROBE void probe_art_list_add(ObjectQueueNode* list, GameObject* o) { list->addNode(o); }
PROBE void probe_art_no_map() { GameMap = nullptr; }
PROBE void probe_art_bug_fixes(int32_t on) { mcfix::options().bugFixes = on != 0; }
