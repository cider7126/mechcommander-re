// object\gameobj: a shot's details and the weapon fire and hit chunks (L:\mcx\Object\Gameobj.cpp, lines 123-1601).
// docs/objects.md, "Weapon chunks".
#include "Object/wchunk.h"
#include "network/multplyr.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "Lib/Heap.h"
#include "Lib/aError.h"
#include "Object/cmponent.h"
#include "Object/gameobj.h"
#include "Object/mover.h"
#include "Object/objque.h"
#include "Object/team.h"
#include "Terrain/terrain.h"
#include "abl/ablgen.h"
#include "ai/move.h"
#include "crt/fixed.h"
#include "crt/ftol.h"
#include "mission/scenario.h"

WeaponChunkHooks weaponChunkHooks;
extern const char* ExceptionGameMsg;  // 0x0080bb04 (abl\ablxstd)

namespace {
bool isMoverClass(int32_t c) { return c == 2 || c == 3 || c == 4 || c == 8; }

// An angle in degrees as the chunks send it: 0 front (-45 to 45), 2 left (-135 to -45), 3 right (45 to 135), else
// 1 back.
int8_t angleQuarter(float a) {
  if (-45.0f <= a && a <= 45.0f) return 0;
  if (-135.0f < a && a < -45.0f) return 2;
  if (45.0f < a && a < 135.0f) return 3;
  return 1;
}

// The angle snapped to its quarter's middle, as a network game's server sends it.
float snapAngle(float a) {
  if (-45.0f <= a && a <= 45.0f) return 0.0f;
  if (-135.0f < a && a < -45.0f) return -90.0f;
  if (45.0f < a && a < 135.0f) return 90.0f;
  return 180.0f;
}

// Damage in quarter points: ftol's 32 bits taken as unsigned (the original's fild of a qword with a zero top).
float quarterPoints(float damage) {
  return float(double(uint32_t(crt_ftol(double(damage) * 4.0))) * 0.25);
}

int32_t isServer() {
  return inNetworkGame() && isNetworkServer();
}
int32_t numMovers() { return networkRosterCount(); }
GameObject* findObjectFromPart(int32_t part) {
  return objectList != nullptr ? static_cast<GameObject*>(objectList->findObjectFromPart(part)) : nullptr;  // FIX (A)
}
// FIX (A): the original reads MPlayer's roster through null out of a network game; none found here.
GameObject* rosterMover(int32_t index) {
  return networkRosterMover(index);
}

// FIX (A): bounded by ChunkDebugMsg's size, where the original's strcat runs on.
void append(const char* text) {
  strncat(ChunkDebugMsg, text, sizeof(ChunkDebugMsg) - strlen(ChunkDebugMsg) - 1);
}

// The dumps' %f is VC6's (crtFixed): 17 significant digits.
// "target = ..." for a target found (a mover by name, else its class), as both dumps write it.
void appendTarget(GameObject* target) {
  char line[512];
  if (isMoverClass(target->objectClass)) {
    const char* name = static_cast<Mover*>(target)->ifaceName;
    snprintf(line, sizeof(line), "target = %s (%d)\n", name ? name : "(null)", target->partId);
  } else {
    snprintf(line, sizeof(line), "target = objClass %d (%d)\n", target->objectClass, target->partId);
  }
  append(line);
}

// A target point's cell as a world position: x from the column, y from the row, the ground's height.
// FIX (A): with no map, the ground at 0 (the original reads GameMap through null: 0x0066206e, 0x00662090).
void appendTargetPoint(int32_t row, int32_t col) {
  const float half = Terrain::metersMapSide * 0.5f;
  const float x = float((double(col) + 0.5) * double(MetersPerCell) - double(half));
  const float y = float((double(half) - double(row) * double(MetersPerCell)) - double(MetersPerCell) * 0.5);
  const float z = GameMap != nullptr ? GameMap->getTerrainElevation(vector_3d{x, y, 0.0f}) : 0.0f;
  char line[512];
  snprintf(line, sizeof(line), "target point = (%s, %s, %s)\n", crtFixed(x, 6).c_str(), crtFixed(y, 6).c_str(),
           crtFixed(z, 6).c_str());
  append(line);
}

// A fire chunk's fields, from "targetType" on. cellColumn: the column printed (see the second chunk's).
void appendFireFields(const WeaponFireChunk* c, uint16_t cellColumn) {
  char line[512];
  snprintf(line, sizeof(line), "targetType = %d\n", c->targetType), append(line);
  snprintf(line, sizeof(line), "targetId = %d\n", c->targetId), append(line);
  snprintf(line, sizeof(line), "targetBlockOrTrainNumber = %d\n", c->targetBlockOrTrainNumber), append(line);
  snprintf(line, sizeof(line), "targetVertexOrCarNumber = %d\n", c->targetVertexOrCarNumber), append(line);
  snprintf(line, sizeof(line), "targetItemNumber = %d\n", c->targetItemNumber), append(line);
  snprintf(line, sizeof(line), "targetCellRC = (%d, %d)\n", c->targetCellRC[0], cellColumn), append(line);
  snprintf(line, sizeof(line), "weaponIndex = %d\n", c->weaponIndex), append(line);
  snprintf(line, sizeof(line), "hit = %c\n", c->hit != 0 ? 'T' : 'N'), append(line);
  snprintf(line, sizeof(line), "entryAngle = %d\n", c->entryAngle), append(line);
  snprintf(line, sizeof(line), "numMissiles = %d\n", c->numMissiles), append(line);
  snprintf(line, sizeof(line), "numMissilesHit = %d\n", c->numMissilesHit), append(line);
  snprintf(line, sizeof(line), "numAntiMissiles = %d\n", c->numAntiMissiles), append(line);
  snprintf(line, sizeof(line), "hitLocation = %d\n", c->hitLocation), append(line);
  snprintf(line, sizeof(line), "data = %x\n", c->data), append(line);
}

// 0x661f7c to 0x66299a: a fire chunk's target line(s) and tile listing, for both chunks.
void appendFireTarget(const WeaponFireChunk* c, int32_t first) {
  GameObject* target = nullptr;
  if (c->targetType == 0) {
    target = rosterMover(c->targetId);
  } else if (c->targetType == 1 || c->targetType == 2) {
    target = findObjectFromPart(c->targetId);
  } else if (c->targetType == 3) {
    appendTargetPoint(c->targetCellRC[0], c->targetCellRC[1]);
    return;
  }
  if (target != nullptr) {
    appendTarget(target);
    return;
  }
  append("target = ???\n");
  if (c->targetType != 1) return;
  // The tile's terrain objects: the 8 parts from the first.
  char line[512];
  int32_t found = 0;
  for (int32_t i = 0; i < 8; ++i) {
    GameObject* o = findObjectFromPart(first + i);
    if (o == nullptr) continue;
    ++found;
    snprintf(line, sizeof(line), "    %d: objClass %d (%d)\n", i, o->objectClass, o->partId);
    append(line);
  }
  if (found > 0) {
    snprintf(line, sizeof(line), "    There are %d terrain objects in this tile.\n", found);
    append(line);
  }
}

// FIX (A): the file through a hook (into the write folder); the original makes it in the game's folder.
void writeDump(const char* name) {
  if (weaponChunkHooks.writeDebugFile) weaponChunkHooks.writeDebugFile(name, ChunkDebugMsg);
  ExceptionGameMsg = ChunkDebugMsg;
}

// A chunk's block: systemHeap's of the original's size, or with no systemHeap the C library's (block 0).
void* chunkNew(size_t size, uint32_t originalSize) {
  if (systemHeap != nullptr) return heapObjectNew(systemHeap, size, originalSize);
  auto* raw = static_cast<uint8_t*>(calloc(1, 16 + size));  // heapObjectNew's 16-byte header, block 0
  return raw == nullptr ? nullptr : raw + 16;
}
void chunkDelete(void* p) {
  if (p == nullptr) return;
  if (systemHeap != nullptr && heapObjectAddress(systemHeap, p) != 0) {
    heapObjectDelete(systemHeap, p);
    return;
  }
  free(static_cast<uint8_t*>(p) - 16);
}
}  // namespace

// StatusChunk's operators (0x00685460, 0x00685490) are the same two calls.
void* chunkBlockNew(size_t size, uint32_t originalSize) { return chunkNew(size, originalSize); }
void chunkBlockDelete(void* p) { chunkDelete(p); }

// MCX.EXE 2.99.7.2601 @ 0x00661be0 ?init@_WeaponShotInfo@@QAEXPAVGameObject@@JMJM@Z (_WeaponShotInfo::init)
// Out of a network game the damage is the difficulty's: the player's side's, or the enemy's for a mover or turret.
// In one, the server sends it in quarter points and the angle snapped to its quarter.
void _WeaponShotInfo::init(GameObject* newAttacker, int32_t newMasterId, float newDamage, int32_t newHitLocation,
                           float newEntryAngle) {
  attacker = newAttacker;
  const int32_t multiplayer = inNetworkGame();
  if (!multiplayer && newAttacker != nullptr) {
    const int32_t objClass = newAttacker->objectClass;
    const int32_t isPlayer = newAttacker->getAlignment() == homeTeam->alignment;
    if (isPlayer || objClass == 2 || objClass == 3 || objClass == 4 || objClass == 0x1e) {
      newDamage = applyDifficultyWeapon(newDamage, isPlayer ? 1 : 0);
    }
  }
  damage = newDamage;
  masterId = newMasterId;
  hitLocation = newHitLocation;
  entryAngle = newEntryAngle;
  Assert(newDamage >= 0.0f && newDamage <= 255.0f, uint32_t(crt_ftol(newDamage)),
         " WeaponShotInfo.init: damage out of range ");
  if (isServer()) {
    damage = quarterPoints(newDamage);
    entryAngle = snapAngle(newEntryAngle);
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00661d80 ?setDamage@_WeaponShotInfo@@QAEXM@Z (_WeaponShotInfo::setDamage)
void _WeaponShotInfo::setDamage(float newDamage) {
  damage = newDamage;
  if (isServer()) damage = quarterPoints(newDamage);
}

// MCX.EXE 2.99.7.2601 @ 0x00661dd0 ?setEntryAngle@_WeaponShotInfo@@QAEXM@Z (_WeaponShotInfo::setEntryAngle)
void _WeaponShotInfo::setEntryAngle(float angle) {
  entryAngle = angle;
  if (isServer()) entryAngle = snapAngle(angle);
}

// MCX.EXE 2.99.7.2601 @ 0x00661e80 ??2WeaponFireChunk@@SAPAXI@Z (WeaponFireChunk::operator new)
// FIX (A): systemHeap's block of the original's size (the C library's without one), the chunk beside it.
void* WeaponFireChunk::operator new(size_t size) noexcept { return chunkNew(size, 0x28); }

// MCX.EXE 2.99.7.2601 @ 0x00661eb0 ??3WeaponFireChunk@@SAXPAX@Z (WeaponFireChunk::operator delete)
void WeaponFireChunk::operator delete(void* p) noexcept { chunkDelete(p); }

// MCX.EXE 2.99.7.2601 @ 0x00661ee0 ?DebugWeaponFireChunk@@YAXPAVWeaponFireChunk@@0PAVGameObject@@@Z (DebugWeaponFireChunk)
// Two fire chunks (either may be none) and the attacker written out as text to wfchunk.dbg and handed to the
// exception handler. The second chunk's tile listing starts at its own id less the first chunk's item number (0x66276d),
// and its cell's column is the first chunk's: docs/objects.md, "Weapon chunks".
void DebugWeaponFireChunk(WeaponFireChunk* chunk1, WeaponFireChunk* chunk2, GameObject* attacker) {
  ChunkDebugMsg[0] = 0;
  char line[512];
  if (attacker == nullptr) {
    append("attacker = ???\n");
  } else {
    if (isMoverClass(attacker->objectClass)) {
      const char* name = static_cast<Mover*>(attacker)->ifaceName;
      snprintf(line, sizeof(line), "attacker = %s (%d)\n", name ? name : "(null)", attacker->partId);
    } else {
      snprintf(line, sizeof(line), "attacker = objClass %d (%d)\n", attacker->objectClass, attacker->partId);
    }
    append(line);
  }
  if (chunk1 != nullptr) {
    append("\nCHUNK1\n");
    appendFireTarget(chunk1, chunk1->targetId - chunk1->targetItemNumber);
    appendFireFields(chunk1, chunk1->targetCellRC[1]);
  }
  if (chunk2 != nullptr) {
    append("\nCHUNK2\n");
    // FIX (A): with no first chunk the original reads its item number and cell column through null; the second's own
    // here.
    appendFireTarget(chunk2, chunk2->targetId - int32_t(int8_t((chunk1 != nullptr ? chunk1 : chunk2)->targetItemNumber)));
    appendFireFields(chunk2, chunk1 != nullptr ? chunk1->targetCellRC[1] : chunk2->targetCellRC[1]);
  }
  writeDump("wfchunk.dbg");
}

namespace {
// A status chunk's target line(s) (DebugStatusChunk 0x006848a0): its kind 1 a roster mover, 2 and 3 an object by part,
// 4 a cell, 0 none. The second chunk's are read with the first's kind and id (0x684e9b, 0x685070), as the original
// does. kind and id name the target; (row, col) the cell; listKind and listFirst the tile listing of a target not found.
void appendStatusTarget(int32_t kind, int32_t id, int32_t row, int32_t col, int32_t noneKind, int32_t listKind,
                        int32_t listFirst) {
  GameObject* target = nullptr;
  if (kind == 1) {
    target = rosterMover(id);
  } else if (kind == 2 || kind == 3) {
    target = findObjectFromPart(id);
  } else if (kind == 4) {
    appendTargetPoint(row, col);
    return;
  }
  if (target != nullptr) {
    appendTarget(target);
    return;
  }
  if (noneKind == 0) {
    append("target = NONE\n");
    return;
  }
  append("target = ???\n");
  if (listKind != 2) return;
  char line[512];
  int32_t found = 0;
  for (int32_t i = 0; i < 8; ++i) {
    GameObject* o = findObjectFromPart(listFirst + i);
    if (o == nullptr) continue;
    ++found;
    snprintf(line, sizeof(line), "    %d: objClass %d (%d)\n", i, o->objectClass, o->partId);
    append(line);
  }
  if (found > 0) {
    snprintf(line, sizeof(line), "    There are %d terrain objects in this tile.\n", found);
    append(line);
  }
}

// 0x685137 to 0x6853af, both chunks.
void appendStatusFields(const StatusChunk* c) {
  char line[512];
  snprintf(line, sizeof(line), "bodyState = %d\n", c->field04), append(line);
  snprintf(line, sizeof(line), "targetType = %d\n", int32_t(int8_t(c->field08))), append(line);
  snprintf(line, sizeof(line), "targetId = %d\n", c->field0c), append(line);
  snprintf(line, sizeof(line), "targetBlockOrTrainNumber = %d\n", c->field10), append(line);
  snprintf(line, sizeof(line), "targetVertexOrCarNumber = %d\n", c->field14), append(line);
  snprintf(line, sizeof(line), "targetItemNumber = %d\n", int32_t(int8_t(c->field18))), append(line);
  snprintf(line, sizeof(line), "targetCellRC = (%d, %d)\n", int32_t(c->field1a), int32_t(c->field1c)), append(line);
  snprintf(line, sizeof(line), "ejectOrderGiven = %c\n", c->field20 != 0 ? 'T' : 'F'), append(line);
  snprintf(line, sizeof(line), "jumpOrder = %c\n", c->field24 != 0 ? 'T' : 'F'), append(line);
  snprintf(line, sizeof(line), "data = %x\n", c->field28), append(line);
}
}

// MCX.EXE 2.99.7.2601 @ 0x006848a0 ?DebugStatusChunk@@YAXPAVMover@@PAVStatusChunk@@1@Z (DebugStatusChunk)
// The mover and two status chunks (either chunk may be none) written out as text to stchunk.dbg and handed to the
// exception handler. The second chunk's target is found by the first's kind and id, and an unfound one's tile
// listing starts at the first's id less the second's item number: docs/objects.md, "Weapon chunks".
void DebugStatusChunk(Mover* mover, StatusChunk* chunk1, StatusChunk* chunk2) {
  ChunkDebugMsg[0] = 0;
  char line[512];
  if (mover == nullptr) {
    append("\nmover = ???\n");
  } else {
    snprintf(line, sizeof(line), "\nmover = %s (%d)\n", mover->ifaceName ? mover->ifaceName : "(null)", mover->partId);
    append(line);
  }
  if (chunk1 != nullptr) {
    append("\nCHUNK1\n");
    appendStatusTarget(int32_t(chunk1->field08), chunk1->field0c, chunk1->field1a, chunk1->field1c,
                       int32_t(chunk1->field08), int32_t(chunk1->field08),
                       chunk1->field0c - int32_t(int8_t(chunk1->field18)));
    appendStatusFields(chunk1);
  }
  if (chunk2 != nullptr) {
    append("\nCHUNK2\n");
    // FIX (A): with no first chunk the original reads its kind and id through null; the second's own here.
    const StatusChunk* first = chunk1 != nullptr ? chunk1 : chunk2;
    appendStatusTarget(int32_t(first->field08), chunk2->field0c, chunk2->field1a, chunk2->field1c,
                       int32_t(first->field08), int32_t(chunk2->field08),
                       first->field0c - int32_t(int8_t(chunk2->field18)));
    appendStatusFields(chunk2);
  }
  writeDump("stchunk.dbg");
}

// Called by StatusChunk::equalTo with no mover (0x68588b: its first argument is pushed 0).
void statusChunkDebug(StatusChunk* first, StatusChunk* second) { DebugStatusChunk(nullptr, first, second); }

// MCX.EXE 2.99.7.2601 @ 0x00662c80 ?OpenWeaponFireLog@@YAXXZ (OpenWeaponFireLog)
// Empty in the shipped game (its log compiled out). Never called; preserved.
void OpenWeaponFireLog() {}

// MCX.EXE 2.99.7.2601 @ 0x00662c90 ?LogWeaponFireChunk@@YAXPAVWeaponFireChunk@@PAVGameObject@@1@Z (LogWeaponFireChunk)
// Empty in the shipped game (its log compiled out).
void LogWeaponFireChunk(WeaponFireChunk*, GameObject*, GameObject*) {}

// MCX.EXE 2.99.7.2601 @ 0x00671960 ?init@WeaponFireChunk@@QAEXXZ (WeaponFireChunk::init)
void WeaponFireChunk::init() {
  hitLocation = -1;
  targetType = 0;
  targetId = 0;
  targetBlockOrTrainNumber = 0;
  targetVertexOrCarNumber = 0;
  targetItemNumber = 0;
  targetCellRC[0] = 0;
  targetCellRC[1] = 0;
  weaponIndex = 0;
  hit = 0;
  entryAngle = 0;
  numMissiles = 0;
  numMissilesHit = 0;
  numAntiMissiles = 0;
  data = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00662ca0 ?buildMoverTarget@WeaponFireChunk@@QAEXPAVBigGameObject@@JHMJJJJ@Z (WeaponFireChunk::buildMoverTarget)
// The target by its roster index; each field asserted to fit its bits.
void WeaponFireChunk::buildMoverTarget(BigGameObject* target, int32_t newWeaponIndex, int32_t newHit,
                                       float newEntryAngle, int32_t newNumMissiles, int32_t newNumMissilesHit,
                                       int32_t newNumAntiMissiles, int32_t newHitLocation) {
  const int32_t index = static_cast<Mover*>(target)->netRosterIndex;
  hit = newHit;
  targetType = 0;
  targetId = index;
  weaponIndex = uint8_t(newWeaponIndex);
  entryAngle = angleQuarter(newEntryAngle);
  numMissilesHit = int8_t(newNumMissilesHit);
  numMissiles = int8_t(newNumMissiles);
  numAntiMissiles = int8_t(newNumAntiMissiles);
  hitLocation = int8_t(newHitLocation);
  // FIX (A): with no network game the original reads its roster's size through null; the bound is 0 here.
  Assert(index >= 0 && index < numMovers(), uint32_t(index),
         " WeaponFireChunk.buildMoverTarget: bad targetId ");
  Assert(weaponIndex < 0x20, weaponIndex, " WeaponFireChunk.buildMoverTarget: bad weaponIndex ");
  Assert(numMissiles >= 0 && numMissiles <= 0xf, uint32_t(int32_t(numMissiles)),
         " WeaponFireChunk.buildMoverTarget: bad numMissiles ");
  Assert(numMissilesHit >= 0 && numMissilesHit <= 0xf, uint32_t(int32_t(numMissilesHit)),
         " WeaponFireChunk.buildMoverTarget: bad numMissilesHit ");
  Assert(numAntiMissiles >= 0 && numAntiMissiles <= 0xf, uint32_t(int32_t(numAntiMissiles)),
         " WeaponFireChunk.buildMoverTarget: bad numAntiMissiles ");
  Assert(hitLocation >= -1 && hitLocation <= 0xb, uint32_t(int32_t(hitLocation)),
         " WeaponFireChunk.buildMoverTarget: bad hitLocation ");
  data = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00662e60 ?buildTerrainTarget@WeaponFireChunk@@QAEXPAVBigGameObject@@JHJ@Z (WeaponFireChunk::buildTerrainTarget)
// A terrain object's part number (0x1000 on) as its block (3200 parts each), vertex (8 each) and item.
void WeaponFireChunk::buildTerrainTarget(BigGameObject* target, int32_t newWeaponIndex, int32_t newHit,
                                         int32_t newNumMissiles) {
  const int32_t part = target->partId;
  targetType = 1;
  targetId = part;
  targetBlockOrTrainNumber = (part - 0x1000) / 0xc80;
  const int32_t rest = (part - 0x1000) % 0xc80;
  targetVertexOrCarNumber = rest / 8;
  weaponIndex = uint8_t(newWeaponIndex);
  numMissiles = int8_t(newNumMissiles);
  numMissilesHit = int8_t(newNumMissiles);
  targetItemNumber = int8_t(rest - targetVertexOrCarNumber * 8);
  hit = newHit;
  Assert(part != -1, uint32_t(target->objectClass), " WeaponFireChunk.buildTerrainTarget: -1 partId ");
  data = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00662f00 ?buildTrainTarget@WeaponFireChunk@@QAEXPAVBigGameObject@@JHMJ@Z (WeaponFireChunk::buildTrainTarget)
// A train car's part number (0x7d000 on) as its train (100 parts each) and car.
void WeaponFireChunk::buildTrainTarget(BigGameObject* target, int32_t newWeaponIndex, int32_t newHit,
                                       float newEntryAngle, int32_t newNumMissiles) {
  const int32_t part = target->partId;
  targetType = 2;
  targetId = part;
  targetBlockOrTrainNumber = (part - 0x7d000) / 100;
  weaponIndex = uint8_t(newWeaponIndex);
  hit = newHit;
  targetVertexOrCarNumber = (part - 0x7d000) % 100;
  entryAngle = angleQuarter(newEntryAngle);
  numMissiles = int8_t(newNumMissiles);
  numMissilesHit = int8_t(newNumMissiles);
  data = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00663000 ?buildCameraDroneTarget@WeaponFireChunk@@QAEXPAVBigGameObject@@JHMJ@Z (WeaponFireChunk::buildCameraDroneTarget)
// A camera drone as train 0x80, its part number less 0x802c8 the car.
void WeaponFireChunk::buildCameraDroneTarget(BigGameObject* target, int32_t newWeaponIndex, int32_t newHit,
                                             float newEntryAngle, int32_t newNumMissiles) {
  const int32_t part = target->partId;
  weaponIndex = uint8_t(newWeaponIndex);
  targetId = part;
  targetVertexOrCarNumber = part - 0x802c8;
  hit = newHit;
  targetType = 2;
  targetBlockOrTrainNumber = 0x80;
  entryAngle = angleQuarter(newEntryAngle);
  numMissiles = int8_t(newNumMissiles);
  numMissilesHit = int8_t(newNumMissiles);
  data = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006630e0 ?buildLocationTarget@WeaponFireChunk@@QAEXVvector_3d@@JHJ@Z (WeaponFireChunk::buildLocationTarget)
// A point as its movement cell.
void WeaponFireChunk::buildLocationTarget(vector_3d location, int32_t newWeaponIndex, int32_t newHit,
                                          int32_t newNumMissiles) {
  targetType = 3;
  int32_t row = 0, col = 0;
  worldCoordToMapCell(location, row, col);
  targetCellRC[0] = uint16_t(row);
  hit = newHit;
  targetCellRC[1] = uint16_t(col);
  weaponIndex = uint8_t(newWeaponIndex);
  numMissiles = int8_t(newNumMissiles);
  numMissilesHit = int8_t(newNumMissiles);
  data = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00663140 ?pack@WeaponFireChunk@@QAEXPAVBigGameObject@@@Z (WeaponFireChunk::pack)
// From the low bits: the target type (2), the weapon (5), hit (1), then the target's fields and, when there are
// missiles, their counts. docs/objects.md, "Weapon chunks".
void WeaponFireChunk::pack(BigGameObject*) {
  data = 0;
  const int32_t type = targetType;
  if (type >= 0 && type <= 3) {
    uint32_t d = 0;
    int32_t missiles = numMissiles;
    switch (type) {
      case 0:
        d = uint32_t(hitLocation + 2) << 5 | uint32_t(int32_t(entryAngle)) << 9 | uint32_t(targetId);
        data = d;
        if (numMissiles > 0) {
          d = (d << 4) | uint32_t(int32_t(numMissiles));
          d = (d << 4) | uint32_t(int32_t(numMissilesHit));
          d = (d << 4) | uint32_t(int32_t(numAntiMissiles));
          data = d;
        }
        missiles = 0;
        break;
      case 1:
        d = ((uint32_t(targetBlockOrTrainNumber) << 9 | uint32_t(targetVertexOrCarNumber)) << 3) |
            uint32_t(int32_t(targetItemNumber));
        break;
      case 2:
        d = ((uint32_t(int32_t(entryAngle)) << 8 | uint32_t(targetBlockOrTrainNumber)) << 8) |
            uint32_t(targetVertexOrCarNumber);
        break;
      case 3:
        d = uint32_t(targetCellRC[0]) << 10 | uint32_t(targetCellRC[1]);
        break;
    }
    if (type != 0) {
      data = d;
      if (missiles > 0) data = (d << 4) | uint32_t(missiles);
    }
    data <<= 1;
  }
  if (hit != 0) data |= 1;
  data = ((uint32_t(weaponIndex) | data << 5) << 2) | uint32_t(type);
}

// MCX.EXE 2.99.7.2601 @ 0x00663230 ?unpack@WeaponFireChunk@@QAEXPAVBigGameObject@@@Z (WeaponFireChunk::unpack)
// The fields back from data; whether missile counts are there is the attacker's weapon's (a mover's or a turret's).
void WeaponFireChunk::unpack(BigGameObject* attacker) {
  uint32_t d = data;
  weaponIndex = uint8_t((d >> 2) & 0x1f);
  targetType = int8_t(d & 3);
  hit = int32_t((d >> 7) & 1);
  d >>= 8;
  int32_t missile = 0;
  const int32_t objClass = attacker->objectClass;
  if (isMoverClass(objClass)) {
    auto* mover = static_cast<Mover*>(attacker);
    missile = mover->isWeaponMissile(int32_t(mover->numOther) + int32_t(weaponIndex));
  } else if (objClass == 0x1e) {
    missile = weaponChunkHooks.turretIsWeaponMissile ? weaponChunkHooks.turretIsWeaponMissile(attacker) : 0;
  }
  switch (targetType) {
    case 0:
      if (missile) {
        numAntiMissiles = int8_t(d & 0xf);
        numMissilesHit = int8_t((d >> 4) & 0xf);
        numMissiles = int8_t((d >> 8) & 0xf);
        d >>= 12;
      }
      targetId = int32_t(d & 0x1f);
      hitLocation = int8_t(((d >> 5) & 0xf) - 2);
      entryAngle = int8_t((d >> 9) & 3);
      return;
    case 1: {
      if (missile) {
        numMissiles = int8_t(d & 0xf);
        numMissilesHit = int8_t(d & 0xf);
        d >>= 4;
      }
      targetItemNumber = int8_t(d & 7);
      const uint32_t block = (d >> 12) & 0xff;
      const uint32_t vertex = (d >> 3) & 0x1ff;
      targetBlockOrTrainNumber = int32_t(block);
      targetVertexOrCarNumber = int32_t(vertex);
      targetId = int32_t(targetItemNumber) + 0x1000 + int32_t((block * 400 + vertex) * 8);
      return;
    }
    case 2: {
      if (missile) {
        numMissiles = int8_t(d & 0xf);
        numMissilesHit = int8_t(d & 0xf);
        d >>= 4;
      }
      const uint32_t train = (d >> 8) & 0xff;
      targetVertexOrCarNumber = int32_t(d & 0xff);
      targetBlockOrTrainNumber = int32_t(train);
      entryAngle = int8_t((d >> 16) & 3);
      if (train != 0x80)
        targetId = targetVertexOrCarNumber + int32_t((train * 5 + 0x6400) * 0x14);
      else
        targetId = targetVertexOrCarNumber + 0x802c8;
      return;
    }
    case 3:
      if (missile) {
        numMissiles = int8_t(d & 0xf);
        numMissilesHit = int8_t(d & 0xf);
        d >>= 4;
      }
      targetCellRC[1] = uint16_t(d & 0x3ff);
      targetCellRC[0] = uint16_t((d >> 10) & 0x3ff);
      return;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00663400 ?equalTo@WeaponFireChunk@@QAEHPAV1@@Z (WeaponFireChunk::equalTo)
// 1 when the two say the same (the target, the cell, the weapon and the shot; not the block, vertex or item, which
// the target id holds); else both dumped and 0.
int32_t WeaponFireChunk::equalTo(WeaponFireChunk* chunk) {
  if (targetType != chunk->targetType || targetId != chunk->targetId ||
      targetCellRC[0] != chunk->targetCellRC[0] || targetCellRC[1] != chunk->targetCellRC[1] ||
      weaponIndex != chunk->weaponIndex || hit != chunk->hit || entryAngle != chunk->entryAngle ||
      numMissiles != chunk->numMissiles || numMissilesHit != chunk->numMissilesHit ||
      numAntiMissiles != chunk->numAntiMissiles || hitLocation != chunk->hitLocation) {
    DebugWeaponFireChunk(this, chunk, nullptr);
    return 0;
  }
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x00663550 ?DebugWeaponHitChunk@@YAXPAVWeaponHitChunk@@0@Z (DebugWeaponHitChunk)
// Two hit chunks (either may be none) written out as text to whchunk.dbg and handed to the exception handler.
void DebugWeaponHitChunk(WeaponHitChunk* chunk1, WeaponHitChunk* chunk2) {
  ChunkDebugMsg[0] = 0;
  WeaponHitChunk* chunks[2] = {chunk1, chunk2};
  for (int32_t k = 0; k < 2; ++k) {
    const WeaponHitChunk* c = chunks[k];
    if (c == nullptr) continue;
    append(k == 0 ? "\nCHUNK1\n" : "\nCHUNK2\n");
    GameObject* target = nullptr;
    if (c->targetType == 0) target = rosterMover(c->targetId);
    else if (c->targetType == 1 || c->targetType == 2) target = findObjectFromPart(c->targetId);
    if (target != nullptr) appendTarget(target);
    else if (c->targetType == 3) append(k == 0 ? "target point\n" : "target point");  // the second's has no line end
    else append("target = ???\n");
    char line[512];
    snprintf(line, sizeof(line), "targetType = %d\n", c->targetType), append(line);
    snprintf(line, sizeof(line), "targetId = %d\n", c->targetId), append(line);
    snprintf(line, sizeof(line), "targetBlockOrTrainNumber = %d\n", c->targetBlockOrTrainNumber), append(line);
    snprintf(line, sizeof(line), "targetVertexOrCarNumber = %d\n", c->targetVertexOrCarNumber), append(line);
    snprintf(line, sizeof(line), "targetItemNumber = %d\n", c->targetItemNumber), append(line);
    snprintf(line, sizeof(line), "cause = %d\n", c->cause), append(line);
    snprintf(line, sizeof(line), "damage = %s\n", crtFixed(c->damage, 6).c_str()), append(line);
    snprintf(line, sizeof(line), "hitLocation = %d\n", c->hitLocation), append(line);
    snprintf(line, sizeof(line), "entryAngle = %d\n", c->entryAngle), append(line);
    snprintf(line, sizeof(line), "refit = %s\n", c->refit != 0 ? "TRUE" : "FALSE"), append(line);
  }
  writeDump("whchunk.dbg");
}

// MCX.EXE 2.99.7.2601 @ 0x00663d50 ??2WeaponHitChunk@@SAPAXI@Z (WeaponHitChunk::operator new)
// FIX (A): systemHeap's block of the original's size (the C library's without one), the chunk beside it.
void* WeaponHitChunk::operator new(size_t size) noexcept { return chunkNew(size, 0x24); }

// MCX.EXE 2.99.7.2601 @ 0x00663d80 ??3WeaponHitChunk@@SAXPAX@Z (WeaponHitChunk::operator delete)
void WeaponHitChunk::operator delete(void* p) noexcept { chunkDelete(p); }

// MCX.EXE 2.99.7.2601 @ 0x00663db0 ?buildMoverTarget@WeaponHitChunk@@QAEXPAVBigGameObject@@JMJMH@Z (WeaponHitChunk::buildMoverTarget)
void WeaponHitChunk::buildMoverTarget(BigGameObject* target, int32_t newCause, float newDamage,
                                      int32_t newHitLocation, float newEntryAngle, int32_t newRefit) {
  targetType = 0;
  targetId = static_cast<Mover*>(target)->netRosterIndex;
  cause = int8_t(newCause);
  damage = newDamage;
  hitLocation = int8_t(newHitLocation);
  entryAngle = angleQuarter(newEntryAngle);
  refit = newRefit;
  data = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00663e80 ?buildTerrainTarget@WeaponHitChunk@@QAEXPAVBigGameObject@@M@Z (WeaponHitChunk::buildTerrainTarget)
void WeaponHitChunk::buildTerrainTarget(BigGameObject* target, float newDamage) {
  targetType = 1;
  data = 0;
  const int32_t part = target->partId;
  targetId = part;
  targetBlockOrTrainNumber = (part - 0x1000) / 0xc80;
  const int32_t rest = (part - 0x1000) % 0xc80;
  targetVertexOrCarNumber = rest / 8;
  targetItemNumber = int8_t(rest - targetVertexOrCarNumber * 8);
  damage = newDamage;
}

// MCX.EXE 2.99.7.2601 @ 0x00663ef0 ?buildTrainTarget@WeaponHitChunk@@QAEXPAVBigGameObject@@MM@Z (WeaponHitChunk::buildTrainTarget)
void WeaponHitChunk::buildTrainTarget(BigGameObject* target, float newDamage, float newEntryAngle) {
  const int32_t part = target->partId;
  targetType = 2;
  targetId = part;
  targetBlockOrTrainNumber = (part - 0x7d000) / 100;
  damage = newDamage;
  targetVertexOrCarNumber = (part - 0x7d000) % 100;
  entryAngle = angleQuarter(newEntryAngle);
  data = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00663fd0 ?buildCameraDroneTarget@WeaponHitChunk@@QAEXPAVBigGameObject@@MM@Z (WeaponHitChunk::buildCameraDroneTarget)
void WeaponHitChunk::buildCameraDroneTarget(BigGameObject* target, float newDamage, float newEntryAngle) {
  const int32_t part = target->partId;
  targetType = 2;
  targetId = part;
  targetVertexOrCarNumber = part - 0x802c8;
  targetBlockOrTrainNumber = 0x80;
  damage = newDamage;
  entryAngle = angleQuarter(newEntryAngle);
  data = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00664090 ?build@WeaponHitChunk@@QAEXPAVGameObject@@PAU_WeaponShotInfo@@H@Z (WeaponHitChunk::build)
// The hit on a target by its class: a mover's (the shot's weapon turned into its cause, in the shot itself: -4 for
// a missile, else 0), a terrain object's, a train car's, a camera drone's; any other class builds nothing.
void WeaponHitChunk::build(GameObject* target, _WeaponShotInfo* shotInfo, int32_t newRefit) {
  if (target == nullptr) Fatal(0, " WeaponHitChunk.build: NULL target ");
  const float shotDamage = shotInfo->damage;
  // Compared unrounded, and true when unordered (the x87's equal flag): a NaN damage passes.
  const double rounded = double(uint32_t(crt_ftol(double(shotDamage) * 4.0))) * 0.25;
  Assert(std::isnan(shotDamage) || double(shotDamage) == rounded, 0, " WeaponHitChunk.build: damage round error ");
  const int32_t objClass = target->objectClass;
  auto* big = static_cast<BigGameObject*>(target);
  if (isMoverClass(objClass)) {
    if (shotInfo->masterId > 0) {
      // FIX (A): no master list, or an id past it: no form.
      const int32_t form = MasterComponentList != nullptr && shotInfo->masterId < NumMasterComponents
                               ? MasterComponentList[shotInfo->masterId].form
                               : 0;
      shotInfo->masterId = form == 10 ? -4 : 0;
    }
    buildMoverTarget(big, shotInfo->masterId, shotDamage, shotInfo->hitLocation, shotInfo->entryAngle, newRefit);
    return;
  }
  switch (objClass) {
    case 0x10: case 0x15: case 0x18: case 0x1b: case 0x1e: case 0x1f:
      buildTerrainTarget(big, shotDamage);
      return;
    case 0x1c:
      buildCameraDroneTarget(big, shotDamage, shotInfo->entryAngle);
      return;
    case 0x1d:
      buildTrainTarget(big, shotDamage, shotInfo->entryAngle);
      return;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x006641e0 ?pack@WeaponHitChunk@@QAEXXZ (WeaponHitChunk::pack)
// From the low bits: the target type (2), the damage in quarter points (10), then the target's fields.
void WeaponHitChunk::pack() {
  const int32_t type = targetType;
  data = 0;
  if (type == 0) {
    if (refit != 0) data = 1;
    data = ((uint32_t(int32_t(entryAngle)) | data << 2) << 12 | uint32_t(targetId)) << 10 |
           uint32_t(hitLocation + 2) << 18 | uint32_t(cause + 7) << 15;
  } else if (type == 1) {
    data = (((uint32_t(targetBlockOrTrainNumber) << 9 | uint32_t(targetVertexOrCarNumber)) << 3) |
            uint32_t(int32_t(targetItemNumber))) << 10;
  } else if (type == 2) {
    data = ((uint32_t(int32_t(entryAngle)) << 8 | uint32_t(targetBlockOrTrainNumber)) << 8 |
            uint32_t(targetVertexOrCarNumber)) << 10;
  } else {
    Fatal(0, " Bad WeaponHitChunk Target Type ");
  }
  data = (uint32_t(crt_ftol(double(damage) * 4.0)) | data) << 2 | uint32_t(type);
}

// MCX.EXE 2.99.7.2601 @ 0x006642a0 ?unpack@WeaponHitChunk@@QAEXXZ (WeaponHitChunk::unpack)
void WeaponHitChunk::unpack() {
  const uint32_t d = data;
  targetType = int8_t(d & 3);
  damage = float(double((d >> 2) & 0x3ff) * 0.25);
  Assert(damage >= 0.0f && damage <= 255.0f, 0, " WeaponHitChunk.unpack: bad damage ");
  if (targetType == 0) {
    targetId = int32_t((d >> 12) & 0x1f);
    // FIX (A): with no network game the original reads its roster's size through null; the bound is 0 here.
    Assert(targetId < numMovers(), uint32_t(targetId), " WeaponHitChunk.unpack: bad targetId ");
    cause = int8_t(((d >> 17) & 7) - 7);
    Assert(cause >= -7 && cause <= 0, uint32_t(int32_t(cause)), " WeaponHitChunk.unpack: bad cause ");
    hitLocation = int8_t(((d >> 20) & 0xf) - 2);
    Assert(hitLocation >= -1 && hitLocation <= 0xb, uint32_t(int32_t(hitLocation)),
           " WeaponHitChunk.unpack: bad hitLocation ");
    entryAngle = int8_t((d >> 24) & 3);
    refit = int32_t((d >> 26) & 1);
    return;
  }
  if (targetType == 1) {
    targetItemNumber = int8_t((d >> 12) & 7);
    const uint32_t vertex = (d >> 15) & 0x1ff;
    targetBlockOrTrainNumber = int32_t(d >> 24);
    targetVertexOrCarNumber = int32_t(vertex);
    targetId = int32_t(targetItemNumber) + 0x1000 + int32_t(((d >> 24) * 400 + vertex) * 8);
    return;
  }
  if (targetType == 2) {
    const uint32_t train = (d >> 20) & 0xff;
    targetVertexOrCarNumber = int32_t((d >> 12) & 0xff);
    targetBlockOrTrainNumber = int32_t(train);
    entryAngle = int8_t((d >> 28) & 3);
    if (train != 0x80)
      targetId = targetVertexOrCarNumber + int32_t((train * 5 + 0x6400) * 0x14);
    else
      targetId = int32_t((d >> 12) & 0xff) + 0x802c8;
    return;
  }
  DebugWeaponHitChunk(this, nullptr);
  Fatal(0, " Bad WeaponHitChunk Target Type ");
}

// MCX.EXE 2.99.7.2601 @ 0x00664490 ?equalTo@WeaponHitChunk@@QAEHPAV1@@Z (WeaponHitChunk::equalTo)
// The damages compare as the x87 does (fcomp, test C3): a NaN on either side counts as equal.
int32_t WeaponHitChunk::equalTo(WeaponHitChunk* chunk) {
  if (targetType != chunk->targetType || targetId != chunk->targetId || cause != chunk->cause ||
      damage < chunk->damage || damage > chunk->damage || entryAngle != chunk->entryAngle || refit != chunk->refit ||
      hitLocation != chunk->hitLocation) {
    DebugWeaponHitChunk(this, chunk);
    return 0;
  }
  return 1;
}
