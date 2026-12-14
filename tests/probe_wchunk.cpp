// The probe's weapon chunks (MC1-56): _WeaponShotInfo, WeaponFireChunk and WeaponHitChunk run on images in the
// original's layout, the two debug dumps; the world they ask about stood in for as the test sets it. For
// tests/differential/test_wchunk.py.
#include <cstdint>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

#include "netplayer.h"
#include "Lib/Heap.h"
#include "Lib/writefolder.h"
#include "Object/cmponent.h"
#include "Object/gameobj.h"
#include "Object/mover.h"
#include "Object/objque.h"
#include "Object/team.h"
#include "Object/wchunk.h"
#include "network/multplyr.h"
#include "Terrain/terrain.h"
#include "abl/ablgen.h"
#include "main.h"

#if defined(_WIN32)
#define PROBE extern "C" __declspec(dllexport)
#else
#define PROBE extern "C" __attribute__((visibility("default")))
#endif

extern const char* ExceptionGameMsg;  // abl\ablxstd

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
float fl(uint32_t u) {
  float f;
  std::memcpy(&f, &u, 4);
  return f;
}

// What the test says of each object: its roster index, first weapon, name, and whether its weapons are missiles.
struct Info {
  int32_t rosterIndex = 0;
  int32_t firstWeapon = 0;
  std::string name;
  int32_t missileSeed = 0;  // Mover::isWeaponMissile(w): (w * 7 + seed) & 1; Turret's: seed & 1
};
std::unordered_map<const GameObject*, Info> infos;
std::vector<GameObject*> objects;
std::vector<GameObject*> roster;
int32_t wcMulti = 0, wcServer = 0, wcMovers = 0;
Team wcHome;
std::string asserts;       // the reports AssertTest showed, each line "<flags> <text>"
std::string dumpName;      // the debug file's name and text
std::string dumpText;
std::vector<int32_t> calls;  // the missile questions asked, in order: weapon (mover) or -1 (turret)

ObjectQueueNode* listNode = nullptr;
ObjectQueue objectQueue;

}  // namespace

// The world the chunks ask about, set fresh; asserts and Fatal report into a list and return (as "ignore").
PROBE void probe_wc_hooks(const char* writeFolder) {
  setWriteFolder(writeFolder);
  infos.clear();
  roster.clear();
  for (auto& r : testMultiPlayer().roster) r = nullptr;
  wcMulti = wcServer = wcMovers = 0;
  homeTeam = &wcHome;
  weaponChunkHooks = WeaponChunkHooks{};
  auto& h = weaponChunkHooks;
  setTestNetwork(0, 0);
  h.turretIsWeaponMissile = [](BigGameObject* t) {
    calls.push_back(-1);
    return infos[t].missileSeed & 1;
  };
  delete[] MasterComponentList;
  MasterComponentList = new MasterComponent[400];
  NumMasterComponents = 400;
  for (int32_t i = 0; i < 400; ++i) MasterComponentList[i].form = i % 3 == 0 ? 10 : i % 3 == 1 ? 9 : 5;
  delete listNode;
  listNode = new ObjectQueueNode("DEFAULT");
  objectQueue.head = objectQueue.tail = listNode;
  objectList = &objectQueue;
  for (auto& r : MoverRoster) r = nullptr;
  h.writeDebugFile = [](const char* name, const char* text) {
    dumpName = name;
    dumpText = text;
  };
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
  assertHooks.showDialog = [](const char*, uint32_t flags) {
    asserts += std::to_string(flags) + " " + (assertState.exceptionText ? assertState.exceptionText : "") + "\n";
    assertState.errorReturn = ERROR_RETURN_IGNORE;
  };
}

PROBE void probe_wc_world(int32_t multi, int32_t server, int32_t movers, int32_t homeId) {
  wcMulti = multi, wcServer = server, wcMovers = movers, wcHome.alignment = homeId;
  testMultiPlayer().numMovers = movers;
  setTestNetwork(multi, server);
}

// An object of a class with its part id, alignment and what the hooks say of it; in the world's list.
PROBE GameObject* probe_wc_object(int32_t objClass, int32_t partId, int32_t alignment, int32_t rosterIndex,
                                  int32_t firstWeapon, const char* name, int32_t missileSeed) {
  BigGameObject* o;
  if (objClass == 2 || objClass == 3 || objClass == 4 || objClass == 8) {
    auto* m = ::new Mover;
    m->numOther = uint8_t(firstWeapon), m->numWeapons = uint8_t(0x40 - firstWeapon);
    m->inventory = new MoverInventoryItem[0x40]();
    for (int32_t i = 0; i < 0x40; ++i) m->inventory[i].masterId = uint8_t(i * 7 + missileSeed);
    m->netRosterIndex = rosterIndex;
    m->ifaceName = ::strdup(name ? name : "");
    o = m;
  } else {
    o = ::new BigGameObject;
  }
  o->BigGameObject::init();
  o->objectClass = objClass;
  o->partId = partId;
  o->alignment = alignment;
  infos[o] = Info{rosterIndex, firstWeapon, name ? name : "", missileSeed};
  objects.push_back(o);
  return o;
}
// The object list: the objects (not movers) in order, and the movers by part id in MoverRoster.
PROBE void probe_wc_list(GameObject** list, int32_t n) {
  BaseObject* last = nullptr;
  listNode->head = nullptr;
  for (int32_t i = 0; i < n; ++i) {
    list[i]->queueNext = nullptr;
    if (last == nullptr)
      listNode->head = list[i];
    else
      last->queueNext = list[i];
    last = list[i];
  }
  listNode->tail = last;
}
PROBE void probe_wc_mover_roster(int32_t slot, GameObject* m) { MoverRoster[slot] = m; }
PROBE void probe_wc_roster(GameObject** movers, int32_t n) {
  roster.assign(movers, movers + n);
  for (int32_t i = 0; i < 24; ++i) testMultiPlayer().roster[i] = i < n ? movers[i] : nullptr;
}
PROBE void probe_wc_clear() {
  for (GameObject* o : objects) ::operator delete(static_cast<void*>(o));
  objects.clear();
  infos.clear();
  roster.clear();
  for (auto& r : testMultiPlayer().roster) r = nullptr;
}

// A shot's details on its 0x14-byte image (the attacker apart): op 0 init(attacker, masterId, damage, hitLocation,
// angle), 1 setDamage(f), 2 setEntryAngle(f). Floats as their bits.
PROBE void probe_wc_shot(int32_t op, uint8_t* img, GameObject* attacker, const uint32_t* a) {
  _WeaponShotInfo s;
  s.attacker = attacker;
  s.masterId = at<int32_t>(img, 4), s.damage = at<float>(img, 8), s.hitLocation = at<int32_t>(img, 0xc);
  s.entryAngle = at<float>(img, 0x10);
  if (op == 0) s.init(attacker, int32_t(a[0]), fl(a[1]), int32_t(a[2]), fl(a[3]));
  if (op == 1) s.setDamage(fl(a[0]));
  if (op == 2) s.setEntryAngle(fl(a[0]));
  put(img, 4, s.masterId), put(img, 8, s.damage), put(img, 0xc, s.hitLocation), put(img, 0x10, s.entryAngle);
}

namespace {
void fireIn(WeaponFireChunk& c, const uint8_t* img) {
  c.targetType = at<int8_t>(img, 0), c.targetId = at<int32_t>(img, 4);
  c.targetBlockOrTrainNumber = at<int32_t>(img, 8), c.targetVertexOrCarNumber = at<int32_t>(img, 0xc);
  c.targetItemNumber = at<int8_t>(img, 0x10);
  c.targetCellRC[0] = at<uint16_t>(img, 0x12), c.targetCellRC[1] = at<uint16_t>(img, 0x14);
  c.weaponIndex = at<uint8_t>(img, 0x16), c.hit = at<int32_t>(img, 0x18), c.entryAngle = at<int8_t>(img, 0x1c);
  c.numMissiles = at<int8_t>(img, 0x1d), c.numMissilesHit = at<int8_t>(img, 0x1e);
  c.numAntiMissiles = at<int8_t>(img, 0x1f), c.hitLocation = at<int8_t>(img, 0x20);
  c.data = at<uint32_t>(img, 0x24);
}
void fireOut(const WeaponFireChunk& c, uint8_t* img) {
  put(img, 0, c.targetType), put(img, 4, c.targetId), put(img, 8, c.targetBlockOrTrainNumber);
  put(img, 0xc, c.targetVertexOrCarNumber), put(img, 0x10, c.targetItemNumber);
  put(img, 0x12, c.targetCellRC[0]), put(img, 0x14, c.targetCellRC[1]), put(img, 0x16, c.weaponIndex);
  put(img, 0x18, c.hit), put(img, 0x1c, c.entryAngle), put(img, 0x1d, c.numMissiles);
  put(img, 0x1e, c.numMissilesHit), put(img, 0x1f, c.numAntiMissiles), put(img, 0x20, c.hitLocation);
  put(img, 0x24, c.data);
}
void hitIn(WeaponHitChunk& c, const uint8_t* img) {
  c.targetType = at<int8_t>(img, 0), c.targetId = at<int32_t>(img, 4);
  c.targetBlockOrTrainNumber = at<int32_t>(img, 8), c.targetVertexOrCarNumber = at<int32_t>(img, 0xc);
  c.targetItemNumber = at<int8_t>(img, 0x10), c.cause = at<int8_t>(img, 0x11), c.damage = at<float>(img, 0x14);
  c.hitLocation = at<int8_t>(img, 0x18), c.entryAngle = at<int8_t>(img, 0x19), c.refit = at<int32_t>(img, 0x1c);
  c.data = at<uint32_t>(img, 0x20);
}
void hitOut(const WeaponHitChunk& c, uint8_t* img) {
  put(img, 0, c.targetType), put(img, 4, c.targetId), put(img, 8, c.targetBlockOrTrainNumber);
  put(img, 0xc, c.targetVertexOrCarNumber), put(img, 0x10, c.targetItemNumber), put(img, 0x11, c.cause);
  put(img, 0x14, c.damage), put(img, 0x18, c.hitLocation), put(img, 0x19, c.entryAngle);
  put(img, 0x1c, c.refit), put(img, 0x20, c.data);
}
}  // namespace

// A fire chunk's function on its 0x28-byte image: 0 init, 1 buildMoverTarget(o, w, hit, angle, n, nHit, nAnti,
// hitLoc), 2 buildTerrainTarget(o, w, hit, n), 3 buildTrainTarget(o, w, hit, angle, n), 4
// buildCameraDroneTarget(o, w, hit, angle, n), 5 buildLocationTarget(x, y, z, w, hit, n), 6 pack(o), 7 unpack(o),
// 8 equalTo(other's image); the answer of equalTo, else 0.
PROBE int32_t probe_wc_fire(int32_t op, uint8_t* img, BigGameObject* o, const uint32_t* a, const uint8_t* other) {
  WeaponFireChunk c;
  fireIn(c, img);
  int32_t r = 0;
  const auto i = [&](int k) { return int32_t(a[k]); };
  switch (op) {
    case 0: c.init(); break;
    case 1: c.buildMoverTarget(o, i(0), i(1), fl(a[2]), i(3), i(4), i(5), i(6)); break;
    case 2: c.buildTerrainTarget(o, i(0), i(1), i(2)); break;
    case 3: c.buildTrainTarget(o, i(0), i(1), fl(a[2]), i(3)); break;
    case 4: c.buildCameraDroneTarget(o, i(0), i(1), fl(a[2]), i(3)); break;
    case 5: c.buildLocationTarget(vector_3d{fl(a[0]), fl(a[1]), fl(a[2])}, i(3), i(4), i(5)); break;
    case 6: c.pack(o); break;
    case 7: c.unpack(o); break;
    case 8: {
      WeaponFireChunk d;
      fireIn(d, other);
      r = c.equalTo(&d);
      break;
    }
  }
  fireOut(c, img);
  return r;
}

// A hit chunk's function on its 0x24-byte image: 1 buildMoverTarget(o, cause, damage, hitLoc, angle, refit), 2
// buildTerrainTarget(o, damage), 3 buildTrainTarget(o, damage, angle), 4 buildCameraDroneTarget(o, damage, angle),
// 5 build(o, the shot's image (its attacker none), refit), 6 pack, 7 unpack, 8 equalTo(other's image).
PROBE int32_t probe_wc_hit(int32_t op, uint8_t* img, BigGameObject* o, const uint32_t* a, uint8_t* other) {
  WeaponHitChunk c;
  hitIn(c, img);
  int32_t r = 0;
  const auto i = [&](int k) { return int32_t(a[k]); };
  switch (op) {
    case 1: c.buildMoverTarget(o, i(0), fl(a[1]), i(2), fl(a[3]), i(4)); break;
    case 2: c.buildTerrainTarget(o, fl(a[0])); break;
    case 3: c.buildTrainTarget(o, fl(a[0]), fl(a[1])); break;
    case 4: c.buildCameraDroneTarget(o, fl(a[0]), fl(a[1])); break;
    case 5: {
      _WeaponShotInfo s;
      s.masterId = at<int32_t>(other, 4), s.damage = at<float>(other, 8), s.hitLocation = at<int32_t>(other, 0xc);
      s.entryAngle = at<float>(other, 0x10);
      c.build(o, &s, i(0));
      put(other, 4, s.masterId);
      break;
    }
    case 6: c.pack(); break;
    case 7: c.unpack(); break;
    case 8: {
      WeaponHitChunk d;
      hitIn(d, other);
      r = c.equalTo(&d);
      break;
    }
  }
  hitOut(c, img);
  return r;
}

// The network game's hit queue (MultiPlayer::addWeaponHitChunk, MC1-108): 9 the chunk form (the chunk's 0x24-byte image
// in and out), 10 the target-and-shot form (the shot's image as op 5 takes it, its attacker none). `count` and `words`
// are the queue going in and coming out (0x400 words); the answer is how many are queued.
PROBE int32_t probe_wc_queue(int32_t op, int32_t* count, uint32_t* words, uint8_t* img, BigGameObject* target,
                             const uint8_t* shot, int32_t refit) {
  static MultiPlayer mp;
  mp.numWeaponHitChunks = *count;
  std::memcpy(mp.weaponHitChunks, words, sizeof mp.weaponHitChunks);
  int32_t r;
  if (op == 9) {
    WeaponHitChunk c;
    hitIn(c, img);
    r = mp.addWeaponHitChunk(&c);
    hitOut(c, img);
  } else {
    _WeaponShotInfo s;
    s.masterId = at<int32_t>(shot, 4), s.damage = at<float>(shot, 8), s.hitLocation = at<int32_t>(shot, 0xc);
    s.entryAngle = at<float>(shot, 0x10);
    r = mp.addWeaponHitChunk(target, &s, refit);
  }
  *count = mp.numWeaponHitChunks;
  std::memcpy(words, mp.weaponHitChunks, sizeof mp.weaponHitChunks);
  return r;
}

// The dumps: either image may be none.
PROBE void probe_wc_debug_fire(const uint8_t* img1, const uint8_t* img2, GameObject* attacker) {
  WeaponFireChunk c1, c2;
  if (img1) fireIn(c1, img1);
  if (img2) fireIn(c2, img2);
  DebugWeaponFireChunk(img1 ? &c1 : nullptr, img2 ? &c2 : nullptr, attacker);
}
// The status chunks' dump (DebugStatusChunk): a chunk's image is its original layout (fields at +4 to +0x28).
PROBE void probe_wc_debug_status(const uint8_t* img1, const uint8_t* img2, Mover* mover) {
  auto in = [](StatusChunk& c, const uint8_t* img) {
    c.field04 = at<int32_t>(img, 4), c.field08 = at<uint8_t>(img, 8), c.field0c = at<int32_t>(img, 0xc);
    c.field10 = at<int32_t>(img, 0x10), c.field14 = at<int32_t>(img, 0x14), c.field18 = at<uint8_t>(img, 0x18);
    c.field1a = at<int16_t>(img, 0x1a), c.field1c = at<int16_t>(img, 0x1c), c.field20 = at<int32_t>(img, 0x20);
    c.field24 = at<int32_t>(img, 0x24), c.field28 = at<int32_t>(img, 0x28);
  };
  StatusChunk c1, c2;
  if (img1) in(c1, img1);
  if (img2) in(c2, img2);
  DebugStatusChunk(mover, img1 ? &c1 : nullptr, img2 ? &c2 : nullptr);
}
PROBE void probe_wc_debug_hit(const uint8_t* img1, const uint8_t* img2) {
  WeaponHitChunk c1, c2;
  if (img1) hitIn(c1, img1);
  if (img2) hitIn(c2, img2);
  DebugWeaponHitChunk(img1 ? &c1 : nullptr, img2 ? &c2 : nullptr);
}

// What was reported since the last call (and cleared): the asserts, the dump's file and text, the missile
// questions; and whether ExceptionGameMsg is the dump's text.
PROBE int32_t probe_wc_take(char* assertsOut, char* nameOut, char* textOut, int32_t* callsOut, int32_t* numCalls) {
  std::strcpy(assertsOut, asserts.c_str());
  std::strcpy(nameOut, dumpName.c_str());
  std::strcpy(textOut, dumpText.c_str());
  *numCalls = int32_t(calls.size());
  for (size_t k = 0; k < calls.size() && k < 64; ++k) callsOut[k] = calls[k];
  asserts.clear(), dumpName.clear(), dumpText.clear(), calls.clear();
  return ExceptionGameMsg == ChunkDebugMsg;
}

// A chunk made by its own operator new and let go (the heap's block counted by the test).
PROBE uint32_t probe_wc_new_delete(int32_t which) {
  uint32_t block = 0;
  if (which == 0) {
    auto* c = new WeaponFireChunk;
    block = heapObjectAddress(systemHeap, c);
    delete c;
  } else {
    auto* c = new WeaponHitChunk;
    block = heapObjectAddress(systemHeap, c);
    delete c;
  }
  return block;
}
