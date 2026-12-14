// The probe's effects (MC1-76): explosions, lights, debris, smoke and its manager, the craters, read and set in the
// original's layout and their functions called, with the world they reach set as the test's. For
// tests/differential/test_effects.py.
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>

#include "netplayer.h"
#include "Appear/apprtype.h"
#include "Camera/camera.h"
#include "Camera/camlist.h"
#include "Engine/celement.h"
#include "Engine/ceglist.h"
#include "Engine/cepoly.h"
#include "Engine/crater.h"
#include "Engine/elements.h"
#include "Color/Color.h"
#include "Lib/Heap.h"
#include "Lib/Inifile.h"
#include "Object/collsn.h"
#include "Object/debris.h"
#include "Object/explode.h"
#include "Object/jet.h"
#include "Object/mech.h"
#include "Object/light.h"
#include "Object/smoke.h"
#include "Object/smokmgr.h"
#include "Object/wchunk.h"
#include "Sound/soundsys.h"
#include "Terrain/terrain.h"
#include "crt/rand.h"
#include "gui/asystem.h"
#include "gui/display.h"
#include "gui/events.h"
#include "sprite/actor.h"
#include "sprite/armactor.h"
#include "sprite/mactor.h"
#include "sprite/sprtmgr.h"
#include "Vfx/vfx.h"

#if defined(_WIN32)
#define PROBE extern "C" __declspec(dllexport)
#else
#define PROBE extern "C" __attribute__((visibility("default")))
#endif

// probe_gameobj.cpp's: BigGameObject's 0x84 bytes and its pointers (7 words).
extern "C" void probe_go_get(GameObject* o, uint8_t* img, uint64_t* ptrs);
extern "C" void probe_go_set(GameObject* o, const uint8_t* img, const uint64_t* ptrs);
// probe.cpp's: a draw-list element's words (kind 4: a VFX shape).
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
uint64_t ptr(const void* p) { return reinterpret_cast<uint64_t>(p); }

uint32_t fxTick = 0;
int32_t fxMultiplayer = 0, fxServer = 0;
SmokeManager fxSmoke;
CraterManager fxCraters;
CollisionSystem fxCollisions;
CameraList fxCameras;
int32_t fxCameraAdded = 0;

// The jets' owner: a mech made of plain memory (nothing of its own run), the position, velocity and frame the test
// sets, and an appearance whose only word read is airborne.
struct FxMech : BattleMech {
  static void* operator new(size_t n) { return std::calloc(1, n); }
  static void operator delete(void*) {}
};
FxMech* fxMech = nullptr;

// An appearance's block in the appearances' heap (0 for none).
uint32_t appearanceBlock(const void* p) {
  return p != nullptr ? heapObjectAddress(AppearanceTypeList::appearanceHeap, p) : 0;
}

// A shape's place: (heap, address) for the sprite manager's shape heap (1), the smoke shapes' (2), the craters' (3);
// (0xff, 0) outside them all, (0, 0) none.
void shapePlace(const uint8_t* shape, uint32_t* out) {
  out[0] = out[1] = 0;
  if (shape == nullptr) return;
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

// ---- The objects

// The object's kind: 0 Explosion, 1 Light, 2 Debris, 3 Smoke, 4 Jet, -1 another.
PROBE int32_t probe_fx_kind(GameObject* o) {
  if (dynamic_cast<Jet*>(o) != nullptr) return 4;
  if (dynamic_cast<Explosion*>(o) != nullptr) return 0;
  if (dynamic_cast<Light*>(o) != nullptr) return 1;
  if (dynamic_cast<Debris*>(o) != nullptr) return 2;
  if (dynamic_cast<Smoke*>(o) != nullptr) return 3;
  return -1;
}
// Its block: a smoke's in the smoke manager's objects' heap, the others' in objectCache.
PROBE uint32_t probe_fx_block(GameObject* o) {
  if (o == nullptr) return 0;
  if (dynamic_cast<Smoke*>(o) != nullptr)
    return smokeManager != nullptr && smokeManager->objectHeap != nullptr
               ? heapObjectAddress(smokeManager->objectHeap, o)
               : 0;
  return BaseObject::blockOf(o);
}

// The object in the original's layout (0xd0 bytes at most). The pointers apart: BigGameObject's 7 (probe_go_get's),
// then [7] an appearance's block, [8] the explosion's light or the smoke's owner (pointers), [9] the smoke's puffs'
// address in the puffs' heap, [10] [11] its owner's position and velocity (pointers: their values in img past 0xb4).
PROBE void probe_fx_get(GameObject* o, uint8_t* img, uint64_t* ptrs) {
  std::memset(img, 0, 0xe0);
  std::memset(ptrs, 0, 12 * sizeof(uint64_t));
  probe_go_get(o, img, ptrs);
  if (auto* j = dynamic_cast<Jet*>(o)) {
    put(img, 0x84, j->justCreated), put(img, 0x8c, j->jetIndex);
    ptrs[7] = appearanceBlock(j->appearance);
    put(img, 0x98, j->lastHeight), put(img, 0x9c, j->falling), put(img, 0xa4, j->depth);
    ptrs[8] = ptr(j->light), ptrs[9] = ptr(j->smoke), ptrs[10] = j->owner != nullptr ? 1 : 0;
  } else if (auto* e = dynamic_cast<Explosion*>(o)) {
    ptrs[7] = appearanceBlock(e->appearance);
    put(img, 0x88, e->justCreated), put(img, 0x8c, e->timer), put(img, 0x90, e->damageChunk);
    put(img, 0x94, e->blastDone);
    ptrs[8] = ptr(e->light);
  } else if (auto* l = dynamic_cast<Light*>(o)) {
    ptrs[7] = appearanceBlock(l->appearance);
    put(img, 0x88, l->justCreated), put(img, 0x8c, l->done);
  } else if (auto* d = dynamic_cast<Debris*>(o)) {
    put(img, 0x84, d->justCreated);
    ptrs[7] = appearanceBlock(d->appearance);
    put(img, 0x8c, d->lastVisible), put(img, 0x90, d->field90), put(img, 0x94, d->decelRate);
    put(img, 0x98, d->animDone), put(img, 0x9c, d->stopped);
    put(img, 0xa0, d->velocity.x), put(img, 0xa4, d->velocity.y), put(img, 0xa8, d->velocity.z);
    const float* f = &d->frame.i.x;
    for (int k = 0; k < 9; k++) put(img, 0xac + 4 * k, f[k]);
  } else if (auto* s = dynamic_cast<Smoke*>(o)) {
    put(img, 0x84, s->starting), put(img, 0x88, s->endTime), put(img, 0x8c, s->nextTime);
    put(img, 0x90, s->nextSphere);
    ptrs[8] = ptr(s->owner);
    put(img, 0x98, s->ownerHotSpot);
    ptrs[10] = ptr(s->ownerPosition), ptrs[11] = ptr(s->ownerVelocity);
    if (s->ownerPosition != nullptr) std::memcpy(img + 0xb4, s->ownerPosition, 12);
    if (s->ownerVelocity != nullptr) std::memcpy(img + 0xc0, s->ownerVelocity, 12);
    ptrs[9] = s->spheres != nullptr && smokeManager != nullptr && smokeManager->sphereHeap != nullptr
                  ? smokeManager->sphereHeap->addressOf(s->spheres)
                  : 0;
    put(img, 0xa8, s->fieldA8), put(img, 0xac, s->numSpheres), put(img, 0xb0, s->depth);
  }
}

// Fields set from the original's layout (the pointers kept): BigGameObject's, then the class's.
PROBE void probe_fx_set(GameObject* o, const uint8_t* img) {
  uint64_t ptrs[7];
  uint8_t base[0x84];
  probe_go_get(o, base, ptrs);
  std::memcpy(base, img, 0x84);
  probe_go_set(o, base, ptrs);
  if (auto* j = dynamic_cast<Jet*>(o)) {
    j->justCreated = at<int32_t>(img, 0x84), j->jetIndex = at<int32_t>(img, 0x8c);
    j->lastHeight = at<float>(img, 0x98), j->falling = at<int32_t>(img, 0x9c), j->depth = at<int32_t>(img, 0xa4);
  } else if (auto* e = dynamic_cast<Explosion*>(o)) {
    e->justCreated = at<int32_t>(img, 0x88), e->timer = at<float>(img, 0x8c);
    e->damageChunk = at<float>(img, 0x90), e->blastDone = at<int32_t>(img, 0x94);
  } else if (auto* l = dynamic_cast<Light*>(o)) {
    l->justCreated = at<int32_t>(img, 0x88), l->done = at<int32_t>(img, 0x8c);
  } else if (auto* d = dynamic_cast<Debris*>(o)) {
    d->justCreated = at<int32_t>(img, 0x84), d->lastVisible = at<int32_t>(img, 0x8c);
    d->field90 = at<int32_t>(img, 0x90), d->decelRate = at<float>(img, 0x94);
    d->animDone = at<int32_t>(img, 0x98), d->stopped = at<int32_t>(img, 0x9c);
    d->velocity = {at<float>(img, 0xa0), at<float>(img, 0xa4), at<float>(img, 0xa8)};
    float* f = &d->frame.i.x;
    for (int k = 0; k < 9; k++) f[k] = at<float>(img, 0xac + 4 * k);
  } else if (auto* s = dynamic_cast<Smoke*>(o)) {
    s->starting = at<int32_t>(img, 0x84), s->endTime = at<uint32_t>(img, 0x88);
    s->nextTime = at<uint32_t>(img, 0x8c), s->nextSphere = at<int32_t>(img, 0x90);
    s->ownerHotSpot = at<uint32_t>(img, 0x98), s->fieldA8 = at<int32_t>(img, 0xa8);
    s->depth = at<int32_t>(img, 0xb0);
  }
}

// A smoke's puffs (numSpheres of 0x38 bytes each, the original's layout): read, and set.
PROBE int32_t probe_fx_spheres(GameObject* o, uint8_t* out, int32_t room) {
  auto* s = dynamic_cast<Smoke*>(o);
  if (s == nullptr || s->spheres == nullptr) return 0;
  const int32_t n = s->numSpheres * 0x38 < room ? s->numSpheres * 0x38 : room;
  std::memcpy(out, s->spheres, size_t(n));
  return n;
}
PROBE void probe_fx_set_spheres(GameObject* o, const uint8_t* in) {
  auto* s = dynamic_cast<Smoke*>(o);
  if (s != nullptr && s->spheres != nullptr) std::memcpy(s->spheres, in, size_t(s->numSpheres) * 0x38);
}

// The functions, by number (test_effects.py's FUNCTIONS). Arguments: words; the answer in out[0..8].
PROBE int32_t probe_fx_call(GameObject* o, int32_t fn, const uint64_t* a, uint64_t* out) {
  auto* debris = dynamic_cast<Debris*>(o);
  auto* smoke = dynamic_cast<Smoke*>(o);
  auto* jet = dynamic_cast<Jet*>(o);
  auto I = [&](int k) { return int32_t(uint32_t(a[k])); };
  auto V = [&](int k) { return vector_3d{fl(a[k]), fl(a[k + 1]), fl(a[k + 2])}; };
  for (int k = 0; k < 9; k++) out[k] = 0;
  switch (fn) {
    case 0: out[0] = uint32_t(o->update()); return 1;
    case 1: o->render(); return 1;
    case 2:
      out[0] = jet != nullptr ? uint32_t(jet->isVisible()) : uint32_t(static_cast<BigGameObject*>(o)->onScreen());
      return 1;
    case 3: o->handleStaticCollision(); return 1;
    case 4: out[0] = uint32_t(o->kill()); return 1;
    case 5: o->init(); return 1;
    case 6: out[0] = bits(o->getExtentRadius()); return 1;
    case 7: o->setExtentRadius(fl(a[0])); return 1;
    case 8: out[0] = uint32_t(o->getObjectType()->handleCollision(o, reinterpret_cast<GameObject*>(a[0]))); return 1;
    case 9: out[0] = uint32_t(o->getObjectType()->handleDestruction(o, nullptr)); return 1;
    case 10: {
      float angle = fl(a[0]);
      if (debris) debris->randomAngle(angle);
      out[0] = bits(angle);
      return 1;
    }
    case 11: if (debris) debris->setPaintScheme(I(0)); return 1;
    case 12: {
      const vector_3d v = o->getVelocity();
      out[0] = bits(v.x), out[1] = bits(v.y), out[2] = bits(v.z);
      return 1;
    }
    case 13: o->setVelocity(V(0)); return 1;
    case 14: {
      const frame_of_ref f = o->getFrame();
      const float* w = &f.i.x;
      for (int k = 0; k < 9; k++) out[k] = bits(w[k]);
      return 1;
    }
    case 15: {
      frame_of_ref f;
      float* w = &f.i.x;
      for (int k = 0; k < 9; k++) w[k] = fl(a[k]);
      o->setFrame(f);
      return 1;
    }
    case 16: if (smoke) smoke->stopSmoking(); return 1;
    case 17: if (smoke) smoke->startSmoking(); return 1;
    case 18: if (smoke) out[0] = uint32_t(smoke->isVisible(I(0))); return 1;
    case 19: if (smoke) smoke->newSmokeSphere(); return 1;
    case 20: if (smoke) smoke->setOwner(reinterpret_cast<BaseObject*>(a[0])); return 1;
    case 21: if (smoke) smoke->setOwnerPosition(V(0)); return 1;
    case 22: if (smoke) smoke->setOwnerVelocity(V(0)); return 1;
    case 23: {
      void* p = nullptr;
      if (auto* e = dynamic_cast<Explosion*>(o)) p = e->getAppearancePtr();
      if (auto* l = dynamic_cast<Light*>(o)) p = l->getAppearancePtr();
      if (debris) p = debris->getAppearance();
      if (smoke) p = smoke->getAppearancePtr();
      if (jet) p = jet->getAppearancePtr();
      out[0] = appearanceBlock(p);
      return 1;
    }
    case 24: o->destroy(); return 1;
    case 25: if (jet) jet->setOwner(a[0] != 0 ? fxMech : nullptr); return 1;
    default: return 0;
  }
}

// The jets' owner: its position (3), velocity (3) and frame (9), and whether its actor is airborne.
PROBE void probe_fx_jet_owner(const float* v, int32_t airborne) {
  if (fxMech == nullptr) {
    fxMech = new FxMech;
    fxMech->appearance = static_cast<MechActor*>(std::calloc(1, sizeof(MechActor)));
  }
  fxMech->position = {v[0], v[1], v[2]};
  fxMech->velocity = {v[3], v[4], v[5]};
  std::memcpy(&fxMech->frame.i.x, v + 6, 9 * sizeof(float));
  static_cast<MechActor*>(fxMech->appearance)->airborne = airborne;
}

PROBE void probe_fx_create_explosion(int32_t type, float x, float y, float z, float damage, float radius) {
  vector_3d at{x, y, z};
  CreateExplosion(type, at, damage, radius);
}
PROBE void probe_fx_delete(GameObject* o) { delete o; }
PROBE uint32_t probe_fx_total_smokes() { return totalSmokes; }

// ---- The world

// The numbers the world gives: f: frameLength, worldUnitsPerMeter; i: turn, the random seed, the tick, multiplayer,
// the server, gamePaused. The collision system (a fresh one, its fields 0) and multiplayer's answers.
PROBE void probe_fx_world(const float* f, const int32_t* i) {
  shell.frameLength = f[0];
  worldUnitsPerMeter = f[1];
  events.turn = i[0];
  crt_srand(uint32_t(i[1]));
  fxTick = uint32_t(i[2]);
  fxMultiplayer = i[3];
  fxServer = i[4];
  setTestNetwork(i[3], i[4]);
  events.gamePaused = i[5];
  display.tickCount = [] { return fxTick; };
  collisionSystem = &fxCollisions;
  soundSystem = nullptr;
}
PROBE uint32_t probe_fx_seed() { return crt::randSeed(); }
PROBE void probe_fx_unhook() {
  collisionSystem = nullptr;
  display = headlessDisplay();
}

// Camera 1 (and the eye, the same camera): the fields probe_ar_eye doesn't set from the original's 0x100 bytes
// (active, the screen's positions), and the camera list holding it.
PROBE void probe_fx_camera(const uint8_t* w) {
  Camera& c = *eye;
  c.screen100 = {at<float>(w, 0x24), at<float>(w, 0x28)};
  c.screen50 = {at<float>(w, 0x2c), at<float>(w, 0x30)};
  c.lastScreen100 = {at<float>(w, 0x34), at<float>(w, 0x38)};
  c.lastScreen50 = {at<float>(w, 0x3c), at<float>(w, 0x40)};
  c.active = at<int32_t>(w, 0xd8);
  if (!fxCameraAdded) {
    fxCameras.add(&c);
    fxCameraAdded = 1;
  }
  cameraList = &fxCameras;
}

// A polygon element as the draw lists give it (kind 6): its depth, active, its data (0xac bytes), the texture (its
// address in systemHeap, -1 outside it), the texture's size, whether it has a table. Returns the words written.
int32_t probe_fx_polygon(const PolygonElement* poly, uint32_t* out) {
  int32_t n = 0;
  out[n++] = 6;
  out[n++] = uint32_t(bits(poly->depth)), out[n++] = uint32_t(poly->active);
  std::memcpy(out + n, &poly->data, 0xac);
  const uint8_t* texture = poly->data.texture;
  UserHeap* sys = systemHeap;
  const bool inSystem = sys != nullptr && sys->heap != nullptr && texture >= sys->heap &&
                        texture < sys->heap + sys->totalSize;
  out[n + 0xac / 4] = texture == nullptr ? 0u : inSystem ? sys->addressOf(texture) : 0xffffffffu;
  out[n + 0xb0 / 4] = uint32_t(poly->data.textureWidth), out[n + 0xb4 / 4] = uint32_t(poly->data.textureHeight);
  out[n + 0xb8 / 4] = poly->data.table != nullptr ? 1u : 0u;
  return n + 0xbc / 4;
}

// The draw list: its groups (depth's bits, sortable, count), then each element's kind (4: VFX; 6: a polygon; 9
// another). A VFX element: its shape's place (shapePlace, 2 words) and its words (probe_dl_element's, 14). A polygon:
// its depth's bits, active, and its data's 0xbc bytes in the original's layout, its texture as its address in
// systemHeap (0xffffffff elsewhere, 0 none), its table 1 when set. Returns the words.
PROBE int32_t probe_fx_list(uint32_t* out, int32_t room) {
  ElementBuffer& b = *ElementList;
  int32_t n = 0;
  out[n++] = uint32_t(b.numGroups);
  for (int32_t g = 0; g < b.numGroups && n + 3 < room; g++) {
    const ElementGroup& grp = b.groups[g];
    out[n++] = uint32_t(bits(grp.depth)), out[n++] = uint32_t(grp.sortable), out[n++] = uint32_t(grp.count);
  }
  out[n++] = uint32_t(b.count);
  for (int32_t i = 0; i < b.count && n + 64 < room; i++) {
    if (const auto* poly = dynamic_cast<const PolygonElement*>(b.elements[i])) {
      n += probe_fx_polygon(poly, out + n);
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
    // Its recolor table: 1 + its offset in gamePalette's fade tables, 0xffffffff elsewhere, 0 none (probe_ar_list's).
    if (v->table != nullptr) {
      const uint8_t* f = gamePalette ? gamePalette->fadeTables : nullptr;
      const bool in = f != nullptr && v->table >= f && v->table < f + size_t(gamePalette->numFadeTables) * 0x100;
      out[n + 7] = in ? uint32_t(v->table - f) + 1 : 0xffffffffu;
    }
    n += k;
  }
  return n;
}

// ---- SmokeManager

// The scenario's totals, then init with the FIT file's "Smoke Manager" block (opened by the test, probe_fit_open);
// smokeManager the probe's.
PROBE int32_t probe_fx_smoke_init(FitIniFile* fit, int32_t spheres, int32_t shapeSize) {
  totalSmokeSpheres = spheres;
  totalSmokeShapeSize = shapeSize;
  fxSmoke = SmokeManager{};
  smokeManager = &fxSmoke;
  return fxSmoke.init(fit);
}
// Its fields: the counts, the four unused, the heaps' addresses, spheresLeft; then totalSmokes.
PROBE void probe_fx_smoke_fields(uint32_t* out) {
  const SmokeManager& m = fxSmoke;
  out[0] = uint32_t(m.numSmokeTypes), out[1] = uint32_t(m.maxSmokesPerType);
  out[2] = uint32_t(m.field08), out[3] = uint32_t(m.field0c), out[4] = uint32_t(m.field10);
  out[5] = uint32_t(m.field14);
  out[6] = m.objectHeap != nullptr ? m.objectHeap->heapAddress : 0;
  out[7] = m.sphereHeap != nullptr ? m.sphereHeap->heapAddress : 0;
  out[8] = uint32_t(m.spheresLeft);
  out[9] = totalSmokes;
}
PROBE UserHeap* probe_fx_smoke_heap(int32_t which) { return which == 0 ? fxSmoke.objectHeap : fxSmoke.sphereHeap; }
PROBE void probe_fx_smoke_destroy() { fxSmoke.destroy(); }
PROBE void probe_fx_no_smoke_manager() { smokeManager = nullptr; }
PROBE void probe_fx_smoke_manager() { smokeManager = &fxSmoke; }
// getSpheres (count asked; its address in the puffs' heap, and the count after) and freeSpheres.
PROBE uint32_t probe_fx_get_spheres(int32_t count, int32_t* after) {
  SmokeSphere* s = fxSmoke.getSpheres(count);
  *after = count;
  return s != nullptr ? fxSmoke.sphereHeap->addressOf(s) : 0;
}
PROBE void probe_fx_free_spheres(uint32_t address, int32_t count) {
  fxSmoke.freeSpheres(address != 0 ? reinterpret_cast<SmokeSphere*>(fxSmoke.sphereHeap->at(address)) : nullptr, count);
}

// ---- CraterManager

PROBE int32_t probe_fx_crater_init(int32_t count, uint32_t size, const char* name) {
  fxCraters = CraterManager{};
  craterManager = &fxCraters;
  return fxCraters.init(count, size, name);
}
// Its fields: the heaps' addresses (0 for none), the sizes, the file (set or not), the counts, the ring's address
// in its heap, the table's address.
PROBE void probe_fx_crater_fields(uint32_t* out) {
  const CraterManager& m = fxCraters;
  out[0] = m.craterHeap != nullptr ? m.craterHeap->heapAddress : 0;
  out[1] = m.shapeHeap != nullptr ? m.shapeHeap->heapAddress : 0;
  out[2] = m.craterHeapSize, out[3] = m.shapeHeapSize, out[4] = m.craterFile != nullptr ? 1u : 0u;
  out[5] = uint32_t(m.numCraters), out[6] = uint32_t(m.nextCrater);
  out[7] = m.craters != nullptr && m.craterHeap != nullptr
               ? m.craterHeap->heapAddress + uint32_t(reinterpret_cast<uint8_t*>(m.craters) - m.craterHeap->heap)
               : 0;
  out[8] = uint32_t(m.numShapes), out[9] = uint32_t(m.halfShapes), out[10] = m.shapeTable;
}
PROBE HeapManager* probe_fx_crater_heap(int32_t which) {
  return which == 0 ? fxCraters.craterHeap : static_cast<HeapManager*>(fxCraters.shapeHeap);
}
PROBE int32_t probe_fx_crater_add(int32_t type, float x, float y, float z, int32_t frame) {
  vector_3d at{x, y, z};
  return fxCraters.addCrater(type, at, frame);
}
PROBE void probe_fx_crater_render() { fxCraters.render(); }
PROBE int32_t probe_fx_crater_update() { return fxCraters.update(); }
// getCrater (never called by the game): its shape's place.
PROBE void probe_fx_crater_get(int32_t index, uint32_t* out) { shapePlace(fxCraters.getCrater(index), out); }
PROBE void probe_fx_crater_destroy() { fxCraters.destroy(); }
// The shape heap's page past its end (CraterManager::slack): its size, and up to room bytes of it.
PROBE int32_t probe_fx_crater_slack(uint8_t* out, int32_t room) {
  const int32_t n = int32_t(fxCraters.slack.size());
  for (int32_t k = 0; k < n && k < room; k++) out[k] = fxCraters.slack[size_t(k)];
  return n;
}
PROBE void probe_fx_no_craters() { craterManager = nullptr; }
