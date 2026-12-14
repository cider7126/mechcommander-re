// The probe's trains (MC1-81): train cars read and set in the original's layout and their functions called, the
// trains and their manager read, the hooks the cars reach logged. For tests/differential/test_trains.py (on
// test_effects.py's world: probe_effects.cpp).
#include <cstdint>
#include <cstring>
#include <vector>

#include "netplayer.h"
#include "Appear/apprtype.h"
#include "Color/Color.h"
#include "Engine/bitflag.h"
#include "Engine/celement.h"
#include "Engine/ceglist.h"
#include "Engine/crater.h"
#include "Engine/elements.h"
#include "Lib/Heap.h"
#include "Object/artlry.h"
#include "Object/smokmgr.h"
#include "Object/team.h"
#include "Object/train.h"
#include "Object/wchunk.h"
#include "Terrain/terrain.h"
#include "Vfx/canvas.h"
#include "ai/move.h"
#include "gui/events.h"
#include "sprite/gvactor.h"
#include "sprite/sprtmgr.h"
#include "mission/scenario.h"

#if defined(_WIN32)
#define PROBE extern "C" __declspec(dllexport)
#else
#define PROBE extern "C" __attribute__((visibility("default")))
#endif

// probe_gameobj.cpp's: BigGameObject's 0x84 bytes and its pointers (7 words).
extern "C" void probe_go_get(GameObject* o, uint8_t* img, uint64_t* ptrs);
extern "C" void probe_go_set(GameObject* o, const uint8_t* img, const uint64_t* ptrs);
// probe_effects.cpp's: an effect's kind (0..3, -1 another); a draw-list element's words.
extern "C" int32_t probe_fx_kind(GameObject* o);
extern "C" int32_t probe_dl_element(int32_t kind, const void* e, uint32_t* out);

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
uint32_t bits(float f) {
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
uint64_t ptr(const void* p) { return reinterpret_cast<uint64_t>(p); }

std::vector<uint64_t> trLog;
void log(std::initializer_list<uint64_t> words) {
  trLog.push_back(words.size());
  trLog.insert(trLog.end(), words);
}
int32_t trMultiplayer = 0, trServer = 0;
Scenario trScenario;
uint8_t trShapes[5][16];

// A block of systemHeap's (a car's name), its 32-bit address.
uint32_t systemBlock(const void* p) { return p != nullptr ? systemHeap->addressOf(p) : 0; }
// A train, an entry: their blocks (heapObjectNew's), 0 for none; a train no longer live, 0xdead.
uint32_t trainBlock(const Train* t) {
  if (t == nullptr) return 0;
  return trainIsLive(t) ? heapObjectAddress(systemHeap, t) : 0xdeadu;
}
uint32_t entryBlock(const TrainListEntry* e) { return e != nullptr ? heapObjectAddress(systemHeap, e) : 0; }
uint32_t appearanceBlock(const void* p) {
  return p != nullptr ? heapObjectAddress(AppearanceTypeList::appearanceHeap, p) : 0;
}

// A shape's place (probe_effects.cpp's shapePlace): the scenario's sensor shapes 0x10 + k; then (heap, address) for
// the sprite manager's shape heap (1), the smoke shapes' (2), the craters' (3); (0xff, 0) outside them, (0, 0) none.
void shapePlace(const uint8_t* shape, uint32_t* out) {
  out[0] = out[1] = 0;
  if (shape == nullptr) return;
  for (int k = 0; k < 5; k++)
    if (shape == trShapes[k]) {
      out[0] = uint32_t(0x10 + k);
      return;
    }
  UserHeap* heaps[3] = {spriteManager != nullptr ? spriteManager->shapeHeap : nullptr,
                        smokeManager != nullptr ? smokeManager->sphereHeap : nullptr,
                        craterManager != nullptr ? craterManager->shapeHeap : nullptr};
  for (int k = 0; k < 3; k++) {
    UserHeap* h = heaps[k];
    if (h != nullptr && h->heap != nullptr && shape >= h->heap && shape < h->heap + h->totalSize) {
      out[0] = uint32_t(k + 1);
      out[1] = h->addressOf(shape);
      return;
    }
  }
  out[0] = 0xff;
}

}  // namespace

// The object's kind: 7 a train car; else probe_fx_kind's.
PROBE int32_t probe_tr_kind(GameObject* o) {
  if (dynamic_cast<TrainCar*>(o) != nullptr) return 7;
  return probe_fx_kind(o);
}

// A car in the original's layout (0xd4 bytes). The pointers apart: BigGameObject's 7, then [7] the name's block in
// systemHeap, [8] the appearance's block, [9] the train's block (0xdead: one freed), [10] the train itself.
PROBE void probe_tr_get(GameObject* o, uint8_t* img, uint64_t* ptrs) {
  std::memset(img, 0, 0xe0);
  std::memset(ptrs, 0, 12 * sizeof(uint64_t));
  probe_go_get(o, img, ptrs);
  auto* c = dynamic_cast<TrainCar*>(o);
  if (c == nullptr) return;
  ptrs[7] = systemBlock(c->name), ptrs[8] = appearanceBlock(c->appearance);
  const float* f = &c->frame.i.x;
  for (int k = 0; k < 9; k++) put(img, 0x8c + 4 * k, f[k]);
  put(img, 0xb0, c->speed), put(img, 0xb4, c->derailed), put(img, 0xb8, c->removed), put(img, 0xbc, c->onMap);
  put(img, 0xc0, c->firstUpdate), put(img, 0xc4, c->damageTaken), put(img, 0xc8, c->lastHitAngle);
  put(img, 0xcc, c->sound);
  ptrs[9] = trainBlock(c->train), ptrs[10] = ptr(c->train);
}

// Fields set from the original's layout (the pointers kept).
PROBE void probe_tr_set(GameObject* o, const uint8_t* img) {
  uint64_t ptrs[7];
  uint8_t base[0x84];
  probe_go_get(o, base, ptrs);
  std::memcpy(base, img, 0x84);
  probe_go_set(o, base, ptrs);
  auto* c = dynamic_cast<TrainCar*>(o);
  if (c == nullptr) return;
  float* f = &c->frame.i.x;
  for (int k = 0; k < 9; k++) f[k] = at<float>(img, 0x8c + 4 * k);
  c->speed = at<float>(img, 0xb0), c->derailed = at<int32_t>(img, 0xb4), c->removed = at<int32_t>(img, 0xb8);
  c->onMap = at<int32_t>(img, 0xbc), c->firstUpdate = at<int32_t>(img, 0xc0);
  c->damageTaken = at<float>(img, 0xc4), c->lastHitAngle = at<float>(img, 0xc8), c->sound = at<int32_t>(img, 0xcc);
}

// A car's name (its text), the bytes written.
PROBE int32_t probe_tr_name(GameObject* o, char* out, int32_t room) {
  auto* c = dynamic_cast<TrainCar*>(o);
  if (c == nullptr || c->name == nullptr || room <= 0) return -1;
  const int32_t n = int32_t(std::strlen(c->name)) + 1;
  std::memcpy(out, c->name, size_t(n <= room ? n : room));
  return n;
}

// The functions, by number (test_trains.py's FUNCTIONS). Arguments: words (pointers as the port's); the answer in
// out[0..8].
PROBE int32_t probe_tr_call(GameObject* o, int32_t fn, const uint64_t* a, uint64_t* out) {
  auto* c = dynamic_cast<TrainCar*>(o);
  if (c == nullptr) return 0;
  auto G = [&](int k) { return reinterpret_cast<GameObject*>(a[k]); };
  auto V = [&](int k) { return vector_3d{fl(a[k]), fl(a[k + 1]), fl(a[k + 2])}; };
  auto* type = static_cast<TrainCarType*>(c->objectType);
  for (int k = 0; k < 9; k++) out[k] = 0;
  switch (fn) {
    case 0: out[0] = uint32_t(c->update()); return 1;
    case 1: c->render(); return 1;
    case 2: out[0] = uint32_t(c->onScreen()); return 1;
    case 4: out[0] = uint32_t(c->kill()); return 1;
    case 5: c->init(); return 1;
    case 14: {
      const frame_of_ref f = c->getFrame();
      const float* w = &f.i.x;
      for (int k = 0; k < 9; k++) out[k] = bits(w[k]);
      return 1;
    }
    case 15: {
      frame_of_ref f;
      float* w = &f.i.x;
      for (int k = 0; k < 9; k++) w[k] = fl(a[k]);
      c->setFrame(f);
      return 1;
    }
    case 30: c->handleStaticCollision(); return 1;
    case 31: {
      _WeaponShotInfo shot;
      shot.attacker = G(0), shot.masterId = int32_t(a[1]), shot.damage = fl(a[2]);
      shot.hitLocation = int32_t(a[3]), shot.entryAngle = fl(a[4]);
      out[0] = uint32_t(c->handleWeaponHit(a[5] != 0 ? &shot : nullptr, int32_t(a[6])));
      return 1;
    }
    case 32: {
      const vector_3d v = c->relativePosition(fl(a[0]), fl(a[1]), uint32_t(a[2]));
      out[0] = bits(v.x), out[1] = bits(v.y), out[2] = bits(v.z);
      return 1;
    }
    case 33: out[0] = bits(c->relFacingTo(V(0), int32_t(a[3]))); return 1;
    case 34: out[0] = uint32_t(c->isRevealed()); return 1;
    case 35: c->setPartId(int32_t(a[0]), int32_t(a[1])); return 1;
    case 36: c->derail(fl(a[0])); return 1;
    case 37: c->mineCheck(); return 1;
    case 38:
      out[0] = bits(c->GetMaxAccel()), out[1] = bits(c->GetMaxDecel()), out[2] = bits(c->GetMaxSpeed());
      return 1;
    case 39: out[0] = uint32_t(type->handleCollision(c, G(0))); return 1;
    case 40: out[0] = uint32_t(type->handleDestruction(c, nullptr)); return 1;
    case 41: out[0] = appearanceBlock(c->getAppearance()); return 1;
    default: return 0;
  }
}

// The manager: made (operator new and its constructor's init), let go (destroy, then its block when `free`).
PROBE TrainManager* probe_tr_manager_new() {
  trainManager = new TrainManager;
  return trainManager;
}
PROBE void probe_tr_manager_destroy(int32_t free) {
  if (trainManager == nullptr) return;
  trainManager->destroy();
  if (free != 0) {
    delete trainManager;
    trainManager = nullptr;
  }
}
// Its block, its slots (each train itself and its block) and count: out[0] the block, out[1 + 2k] slot k's train,
// out[2 + 2k] its block, out[129] the count.
PROBE void probe_tr_manager_get(uint64_t* out) {
  std::memset(out, 0, 130 * sizeof(uint64_t));
  if (trainManager == nullptr) return;
  out[0] = heapObjectAddress(systemHeap, trainManager);
  for (int k = 0; k < 64; k++)
    out[1 + 2 * k] = ptr(trainManager->trains[k]), out[2 + 2 * k] = trainBlock(trainManager->trains[k]);
  out[129] = uint32_t(trainManager->count);
}

// A train in the original's layout (0x2c bytes: its head as the entry's block), then its entries: each's block, its
// car (the port's), its next's and prev's blocks. Returns the words; -1 for a train no longer live.
PROBE int32_t probe_tr_train_get(Train* t, uint64_t* out, int32_t room) {
  if (t == nullptr || !trainIsLive(t)) return -1;
  int32_t n = 0;
  out[n++] = entryBlock(t->head), out[n++] = uint32_t(t->numCars);
  for (float f : {t->speed, t->accel, t->decel, t->maxSpeed, t->targetSpeed}) out[n++] = bits(f);
  out[n++] = uint32_t(t->direction);
  out[n++] = bits(t->position.x), out[n++] = bits(t->position.y), out[n++] = bits(t->position.z);
  for (TrainListEntry* e = t->head; e != nullptr && n + 4 <= room; e = e->next) {
    out[n++] = entryBlock(e), out[n++] = ptr(e->car), out[n++] = entryBlock(e->next), out[n++] = entryBlock(e->prev);
  }
  return n;
}
// Its speed, acceleration, deceleration, top and target speeds (floats' bits) and direction, from words.
PROBE void probe_tr_train_set(Train* t, const uint32_t* w) {
  t->speed = fl(w[0]), t->accel = fl(w[1]), t->decel = fl(w[2]), t->maxSpeed = fl(w[3]), t->targetSpeed = fl(w[4]);
  t->direction = int32_t(w[5]);
}

// The trains' functions (test_trains.py's TRAIN_FUNCTIONS); the answer (a float's bits for GetTotalTonnage, the new
// train for CreateTrain).
PROBE uint64_t probe_tr_train_call(Train* t, int32_t fn, GameObject* car, int32_t arg) {
  // (AddCar is given any object: it answers 0xdefc0005 for one that isn't a car, by its class)
  auto* c = static_cast<TrainCar*>(car);
  switch (fn) {
    case 0: return ptr(trainManager->CreateTrain());
    case 1: return uint32_t(t->AddCar(c));
    case 2: return uint32_t(t->RemoveCar(c, arg));
    case 3: t->RecalcInfo(); return 0;
    case 4: t->Update(); return 0;
    case 5: return bits(t->GetTotalTonnage());
    case 6: trainManager->RemoveTrain(t); return 0;
    case 7: trainManager->UpdateTrains(); return 0;
    case 8: t->destroy(); return 0;
    default: return 0;
  }
}
// Whether a train is live (the port's FIX (A)'s registry).
PROBE int32_t probe_tr_live(const Train* t) { return trainIsLive(t) ? 1 : 0; }
// The live trains among `n` pointers: each's block, 0 for one not live.
PROBE void probe_tr_blocks(const uint64_t* trains, int32_t n, uint32_t* out) {
  for (int32_t k = 0; k < n; k++) out[k] = trainBlock(reinterpret_cast<const Train*>(trains[k]));
}
// The map's height and width.
PROBE void probe_tr_map_size(int32_t* out) {
  out[0] = GameMap != nullptr ? GameMap->height : 0;
  out[1] = GameMap != nullptr ? GameMap->width : 0;
}
// A spot set on a visibility map (0 the home side's, 1 the Clans').
PROBE void probe_tr_reveal(int32_t which, uint32_t row, uint32_t col) {
  ByteFlag* f = which == 0 ? Terrain::terrainVisibleBits : Terrain::ClanVisibleBits;
  if (f != nullptr) f->setFlag(row, col);
}

// The world past test_effects.py's: drawExtents, MineDamage, the multiplayer server, the scenario (its sensor
// shapes, each `counts[k]` frames), the home team's number and id. After probe_fx_world (which sets its hooks).
PROBE void probe_tr_world(int32_t extents, float mineDamage, int32_t multiplayer, int32_t server, int32_t scenario,
                          const int32_t* counts, int32_t homeNumber, int32_t homeId) {
  drawExtents = extents;
  MineDamage = mineDamage;
  trMultiplayer = multiplayer, trServer = server;
  setTestNetwork(multiplayer, server);
  for (int k = 0; k < 5; k++) {
    std::memcpy(trShapes[k], "1.10", 4);
    put(trShapes[k], 4, counts[k]);
    trScenario.sensorShapes[k] = trShapes[k];
  }
  events.scenario = scenario != 0 ? &trScenario : nullptr;
  if (homeTeam != nullptr) homeTeam->id = homeNumber, homeTeam->alignment = homeId;
}

// The hooks the cars reach, logged as test_trains.py's stand-ins log: 8 a mine chunk, 9 a weapon hit chunk (the
// target, the damage's bits, the third word), 15 a contact made (its side, object, level, and the contact of the
// probe's given back), 20 one let go.
PROBE void probe_tr_hooks() {
  static bool registered = false;
  if (!registered) {
    sprites::registerTable(trShapes, sizeof trShapes);
    registered = true;
  }
  trLog.clear();
  trainHooks = TrainHooks{};
  trainHooks.addMineChunk = [](int32_t r, int32_t c, int32_t s, int32_t n, int32_t k) {
    log({8, uint32_t(r), uint32_t(c), uint32_t(s), uint32_t(n), uint32_t(k)});
  };
  gameObjectHooks = GameObjectHooks{};
  gameObjectHooks.removeFromObjectMap = [](GameObject* o) { log({19, ptr(o)}); };
}
PROBE void probe_tr_unhook() {
  trainHooks = TrainHooks{};
  gameObjectHooks = GameObjectHooks{};
  events.scenario = nullptr;
  drawExtents = 0;
}
// The log since last read: each entry its length, then its words. Returns the words.
PROBE int32_t probe_tr_log(uint64_t* out, int32_t n) {
  const int32_t size = int32_t(trLog.size());
  for (int32_t k = 0; k < size && k < n; k++) out[k] = trLog[size_t(k)];
  trLog.clear();
  return size;
}
// A contact's view by a team (its contactType byte).
PROBE void probe_tr_set_contact(_PotentialContact* c, int32_t team, int32_t type) {
  if (c != nullptr && team >= 0 && team < 3) c->contactType[team] = uint8_t(type);
}

// The map's cells (word0, word1 each), or one set.
PROBE int32_t probe_tr_cells(uint32_t* out, int32_t room) {
  if (GameMap == nullptr || GameMap->map == nullptr) return 0;
  const int32_t n = GameMap->width * GameMap->height;
  for (int32_t k = 0; k < n && 2 * k + 1 < room; k++)
    out[2 * k] = GameMap->map[k].word0, out[2 * k + 1] = GameMap->map[k].word1;
  return n;
}
PROBE void probe_tr_set_cell(int32_t index, uint32_t word0, uint32_t word1) {
  if (GameMap != nullptr) GameMap->map[index].word0 = word0, GameMap->map[index].word1 = word1;
}

// The draw list as probe_fx_list gives it, with the sensor shapes' places (0x10 + k) and an ellipse element as kind
// 7: its depth's bits, its center, axes (floats' bits) and color.
PROBE int32_t probe_tr_list(uint32_t* out, int32_t room) {
  ElementBuffer& b = *ElementList;
  int32_t n = 0;
  out[n++] = uint32_t(b.numGroups);
  for (int32_t g = 0; g < b.numGroups && n + 3 < room; g++) {
    const ElementGroup& grp = b.groups[g];
    out[n++] = bits(grp.depth), out[n++] = uint32_t(grp.sortable), out[n++] = uint32_t(grp.count);
  }
  out[n++] = uint32_t(b.count);
  for (int32_t i = 0; i < b.count && n + 64 < room; i++) {
    if (const auto* e = dynamic_cast<const EllipseElement*>(b.elements[i])) {
      out[n++] = 7;
      out[n++] = bits(e->depth), out[n++] = bits(e->center.x), out[n++] = bits(e->center.y);
      out[n++] = bits(e->axes.x), out[n++] = bits(e->axes.y), out[n++] = uint32_t(e->color);
      continue;
    }
    const auto* v = dynamic_cast<const VFXElement*>(b.elements[i]);
    if (v == nullptr) {
      out[n++] = 9;
      continue;
    }
    out[n++] = 4;
    shapePlace(v->shapes, out + n);
    n += 2;
    const int32_t k = probe_dl_element(4, v, out + n);
    if (v->table != nullptr) {
      const uint8_t* f = gamePalette ? gamePalette->fadeTables : nullptr;
      const bool in = f != nullptr && v->table >= f && v->table < f + size_t(gamePalette->numFadeTables) * 0x100;
      out[n + 7] = in ? uint32_t(v->table - f) + 1 : 0xffffffffu;
    }
    n += k;
  }
  return n;
}
