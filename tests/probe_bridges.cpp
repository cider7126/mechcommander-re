// The probe's walls, bridges and forests (MiscTerrainObject, MC1-79): read and set in the original's layout, their
// functions called, the type's fields set, the long-range map's closeArea logged, bridge.cpp's cellArray and
// Terrain::forceRedraw read and set. For tests/differential/test_bridges.py (on test_terrobjs.py's world).
#include <cstdint>
#include <cstring>
#include <vector>

#include "Camera/camera.h"
#include "Object/bridge.h"
#include "Object/objevnt.h"
#include "Object/wchunk.h"
#include "Terrain/terrain.h"
#include "ai/move.h"

#if defined(_WIN32)
#define PROBE extern "C" __declspec(dllexport)
#else
#define PROBE extern "C" __attribute__((visibility("default")))
#endif

extern "C" void probe_go_get(GameObject* o, uint8_t* img, uint64_t* ptrs);
extern "C" void probe_go_set(GameObject* o, const uint8_t* img, const uint64_t* ptrs);
extern "C" int32_t probe_bd_kind(GameObject* o);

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


}  // namespace

// The object's kind: 13 a MiscTerrainObject; else probe_bd_kind's.
PROBE int32_t probe_mt_kind(GameObject* o) {
  if (dynamic_cast<MiscTerrainObject*>(o) != nullptr) return 13;
  return probe_bd_kind(o);
}

// The object in the original's layout (0x58 bytes). The pointers apart: GameObject's [0] type and [6] queueNext
// (probe_go_get's), [7] its fire.
PROBE void probe_mt_get(GameObject* o, uint8_t* img, uint64_t* ptrs) {
  uint8_t base[0x84];
  std::memset(img, 0, 0x58);
  std::memset(ptrs, 0, 12 * sizeof(uint64_t));
  probe_go_get(o, base, ptrs);
  std::memcpy(img, base, 0x38);
  auto* m = dynamic_cast<MiscTerrainObject*>(o);
  if (m == nullptr) return;
  put(img, 0x38, m->justCreated);
  put(img, 0x3c, m->vertexNumber), put(img, 0x40, m->blockNumber);
  put(img, 0x44, m->overlaySet);
  put(img, 0x48, m->damage);
  put(img, 0x4c, m->kind);
  ptrs[7] = reinterpret_cast<uint64_t>(m->fire);
  put(img, 0x54, m->destroyed);
}

// Fields set from the original's layout (the type, queueNext and fire kept).
PROBE void probe_mt_set(GameObject* o, const uint8_t* img) {
  uint64_t ptrs[7];
  uint8_t base[0x84];
  probe_go_get(o, base, ptrs);
  std::memcpy(base, img, 0x38);
  probe_go_set(o, base, ptrs);
  auto* m = dynamic_cast<MiscTerrainObject*>(o);
  if (m == nullptr) return;
  m->justCreated = at<int32_t>(img, 0x38);
  m->vertexNumber = at<int32_t>(img, 0x3c), m->blockNumber = at<int32_t>(img, 0x40);
  m->overlaySet = at<int32_t>(img, 0x44);
  m->damage = at<float>(img, 0x48);
  m->kind = at<int32_t>(img, 0x4c);
  m->destroyed = at<int32_t>(img, 0x54);
}

// The functions, by number (test_bridges.py's FUNCTIONS): 0 update, 1 render, 3 kill, 5 handleEvent,
// 6 getBlockAndVertexNumber, 7 handleWeaponHit, 8 killFireObject, 10 lightOnFire, 11 getAppearance, 12 the type's
// handleCollision, 13 its handleDestruction, 14 isRevealed, 17 setDamage, 21 getDamage, 26 init(), 27
// clearLineOfFire, 28 restoreLineOfFire, 29 isBuilding, 30 getScreenPos, 31 drawBars. Arguments: words (pointers as
// the port's); the answer in out. Returns 0 when it isn't a MiscTerrainObject or the number isn't known.
PROBE int32_t probe_mt_call(GameObject* o, int32_t fn, const uint64_t* a, uint64_t* out) {
  for (int k = 0; k < 9; k++) out[k] = 0;
  auto* m = dynamic_cast<MiscTerrainObject*>(o);
  if (m == nullptr) return 0;
  switch (fn) {
    case 0: out[0] = uint32_t(m->update()); return 1;
    case 1: m->render(); return 1;
    case 3: out[0] = uint32_t(m->kill()); return 1;
    case 5: {
      ObjectEvent event;
      event.type = int32_t(a[0]), event.value = int32_t(a[1]);
      out[0] = uint32_t(m->handleEvent(&event));
      return 1;
    }
    case 6: {
      int32_t block = int32_t(a[0]), vertex = int32_t(a[1]);
      m->getBlockAndVertexNumber(block, vertex);
      out[0] = uint32_t(block), out[1] = uint32_t(vertex);
      return 1;
    }
    case 7: {
      _WeaponShotInfo shot;
      shot.attacker = reinterpret_cast<GameObject*>(a[0]), shot.masterId = int32_t(a[1]), shot.damage = fl(a[2]);
      shot.hitLocation = int32_t(a[3]), shot.entryAngle = fl(a[4]);
      out[0] = uint32_t(m->handleWeaponHit(a[5] != 0 ? &shot : nullptr, int32_t(a[6])));
      return 1;
    }
    case 8: m->killFireObject(); return 1;
    case 10: m->lightOnFire(fl(a[0])); return 1;
    case 11: out[0] = reinterpret_cast<uint64_t>(m->getAppearance()); return 1;
    case 12:
      out[0] = uint32_t(m->objectType->handleCollision(m, reinterpret_cast<GameObject*>(a[0])));
      return 1;
    case 13: out[0] = uint32_t(m->objectType->handleDestruction(m, nullptr)); return 1;
    case 14: out[0] = uint32_t(m->isRevealed()); return 1;
    case 17: m->setDamage(fl(a[0])); return 1;
    case 21: out[0] = bits(m->getDamage()); return 1;
    case 26: m->init(); return 1;
    case 27: m->clearLineOfFire(); return 1;
    case 28: m->restoreLineOfFire(); return 1;
    case 29: out[0] = uint32_t(m->isBuilding()); return 1;
    case 30: {
      const vector_2d v = m->getScreenPos();
      out[0] = bits(v.x), out[1] = bits(v.y);
      return 1;
    }
    case 31: m->drawBars(vector_2d{fl(a[0]), fl(a[1])}); return 1;
    default: return 0;
  }
}

// A field of the object's type set, by its offset in the original's MiscTerrainObjectType: the five DmgLevels
// (+0x30 to +0x40), ForestFireFX (+0x58); ObjectType's explosion (+0x14).
PROBE int32_t probe_mt_type_field(GameObject* o, int32_t off, uint32_t w) {
  auto* m = dynamic_cast<MiscTerrainObject*>(o);
  if (m == nullptr) return 0;
  auto* t = static_cast<MiscTerrainObjectType*>(m->objectType);
  switch (off) {
    case 0x14: t->explosionObject = int32_t(w); return 1;
    case 0x30: t->wallDmgLevel = w; return 1;
    case 0x34: t->mediumWallDmgLevel = w; return 1;
    case 0x38: t->lightWallDmgLevel = w; return 1;
    case 0x3c: t->bridgeDmgLevel = w; return 1;
    case 0x40: t->forestDmgLevel = w; return 1;
    case 0x58: t->forestFireFX = w; return 1;
    default: return 0;
  }
}

// bridge.cpp's cellArray (9 words) and Terrain::forceRedraw: read into out (10 words), or set from in.
PROBE void probe_mt_globals(uint32_t* out) {
  for (int k = 0; k < 9; k++) out[k] = uint32_t(cellArray[k]);
  out[9] = uint32_t(Terrain::forceRedraw);
}
PROBE void probe_mt_set_globals(const uint32_t* in) {
  for (int k = 0; k < 9; k++) cellArray[k] = int32_t(in[k]);
  Terrain::forceRedraw = int32_t(in[9]);
}

