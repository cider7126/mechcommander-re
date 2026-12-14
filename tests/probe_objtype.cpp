// The probe's object types (MC1-53): ObjectTypeManager made, loading and letting go of types, and each type's image
// in the original's layout for tests/differential/objtypes.py.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "Lib/Heap.h"
#include "Lib/ffile.h"
#include "Object/artlry.h"
#include "Object/bldng.h"
#include "Object/bridge.h"
#include "Object/bullet.h"
#include "Object/debris.h"
#include "Object/elemdyn.h"
#include "Object/elemntl.h"
#include "Object/explode.h"
#include "Object/fire.h"
#include "Object/gate.h"
#include "Object/gvehdyn.h"
#include "Object/gvehicl.h"
#include "Object/jet.h"
#include "Object/laser.h"
#include "Object/light.h"
#include "Object/mech.h"
#include "Object/mechdyn.h"
#include "Object/objtype.h"
#include "Object/prjlase.h"
#include "Object/smoke.h"
#include "Object/smokmgr.h"
#include "Object/tbldng.h"
#include "Object/terrobj.h"
#include "Object/train.h"
#include "Object/tree.h"
#include "Object/turret.h"
#include "Terrain/terrain.h"
#include "Terrain/terrtxm.h"
#include "sprite/sprtmgr.h"

#ifdef _WIN32
#define PROBE extern "C" __declspec(dllexport)
#else
#if defined(_WIN32)
#define PROBE extern "C" __declspec(dllexport)
#else
#define PROBE extern "C" __attribute__((visibility("default")))
#endif
#endif

namespace {
TerrainTiles* otTiles = nullptr;
UserHeap* otSmokeHeap = nullptr;  // the smoke manager's heap (its +0x1c) stood in for
void put32(uint8_t* out, uint32_t off, uint32_t v) { std::memcpy(out + off, &v, 4); }
uint32_t typeAddr(const void* p) { return p ? ObjectTypeManager::objectTypeCache->addressOf(p) : 0; }
uint32_t sysAddr(const void* p) { return p ? systemHeap->addressOf(p) : 0; }
uint32_t shapeRamAddr(const void* p) { return p ? spriteManager->shapeHeap->addressOf(p) : 0; }
}  // namespace

// The paths, a manager, and Terrain::terrainTiles standing in with its notDefaultTiles (the forest edges' name).
PROBE void probe_ot_setup(const char* objects, const char* shapes, int32_t notDefaultTiles) {
  std::snprintf(objectPath, sizeof objectPath, "%s", objects);
  std::snprintf(shapesPath, sizeof shapesPath, "%s", shapes);
  objectTypeManager = new ObjectTypeManager;
  if (otTiles == nullptr) otTiles = new TerrainTiles;
  otTiles->notDefaultTiles = notDefaultTiles;
  Terrain::terrainTiles = otTiles;
}
// One more FastFile slot (terrain.py's setup makes one): the table copied into a larger one.
PROBE void probe_ot_fastfile_slot() {
  auto** slots = static_cast<FastFile**>(std::calloc(size_t(maxFastFiles + 1), sizeof(FastFile*)));
  for (int32_t i = 0; i < maxFastFiles; i++) slots[i] = fastFiles[i];
  fastFiles = slots;
  maxFastFiles++;
}
// The smoke manager's heap SmokeType::init puts its shape in (nullptr: no smoke manager).
PROBE void probe_ot_smoke_heap(UserHeap* h) {
  static SmokeManager manager;
  otSmokeHeap = h;
  manager.sphereHeap = h;
  smokeManager = h ? &manager : nullptr;
}
PROBE int32_t probe_otm_init(const char* name, int32_t typeHeap, int32_t objectHeap) {
  return objectTypeManager->init(name, typeHeap, objectHeap);
}
PROBE ObjectType* probe_otm_load(int32_t id, int32_t keep) { return objectTypeManager->load(id, keep); }
PROBE void probe_otm_remove(ObjectType* t) { objectTypeManager->remove(t); }
PROBE void probe_otm_destroy() {
  delete objectTypeManager;
  objectTypeManager = nullptr;
  Terrain::terrainTiles = nullptr;
}
// objectFile's block in systemHeap, the types' heap and the objects' heap.
PROBE uint32_t probe_otm_file_block() { return heapObjectAddress(systemHeap, ObjectTypeManager::objectFile); }
PROBE UserHeap* probe_otm_type_heap() { return ObjectTypeManager::objectTypeCache; }
PROBE UserHeap* probe_otm_object_heap() { return objectCache; }
// The types in the list, in order, as blocks (up to n); returns the count.
PROBE int32_t probe_otm_list(uint32_t* out, int32_t n) {
  int32_t count = 0;
  for (Link* at = objectTypeManager->head; at != nullptr; at = at->next, count++) {
    if (count < n) out[count] = ObjectType::blockOf(static_cast<ObjectTypeNode*>(at)->objectType);
  }
  return count;
}
PROBE uint32_t probe_ot_block(ObjectType* t) { return t ? ObjectType::blockOf(t) : 0; }

// A dynamics' image (0x28 bytes, the original's layout less its vtable) and its block; returns its class.
PROBE int32_t probe_dyn_image(DynamicsType* d, uint8_t* out, uint32_t* block) {
  std::memset(out, 0, 0x28);
  *block = DynamicsType::blockOf(d);
  if (auto* v = dynamic_cast<MechDynamicsType*>(d)) {
    put32(out, 4, uint32_t(v->maxTorsoYawRate));
    put32(out, 8, uint32_t(v->maxMechYawRate));
    put32(out, 0xc, uint32_t(v->maxMechPivotRate));
    put32(out, 0x10, uint32_t(v->maxRightArmYawRate));
    put32(out, 0x14, uint32_t(v->maxLeftArmYawRate));
    std::memcpy(out + 0x18, &v->maxAccel, 4);
    std::memcpy(out + 0x1c, &v->maxVelocity, 4);
    put32(out, 0x20, uint32_t(v->maxTorsoYaw));
    put32(out, 0x24, uint32_t(v->maxArmYaw));
  } else if (auto* g = dynamic_cast<GroundVehicleDynamicsType*>(d)) {
    put32(out, 4, uint32_t(g->maxTurretYawRate));
    put32(out, 8, uint32_t(g->maxVehicleYawRate));
    put32(out, 0xc, uint32_t(g->maxVehiclePivotRate));
    std::memcpy(out + 0x10, &g->maxAccel, 4);
    std::memcpy(out + 0x14, &g->maxVelocity, 4);
    put32(out, 0x18, uint32_t(g->maxTurretYaw));
  } else if (auto* e = dynamic_cast<ElementalDynamicsType*>(d)) {
    put32(out, 4, uint32_t(e->maxElementalYawRate));
    std::memcpy(out + 8, &e->maxAccel, 4);
    std::memcpy(out + 0xc, &e->maxVelocity, 4);
  }
  return int32_t(d->getDynamicsTypeClass());
}

// Each field written marks its bytes in `mask` (the test compares those: the rest of a block is what the original
// left there, its last type's fields when a block is given again).
#define MARK(off, n) std::memset(mask + (off), 1, n)
#define V(off, m) (std::memcpy(out + (off), &v->m, sizeof v->m), MARK(off, sizeof v->m))
#define PT(off, m) (put32(out, off, typeAddr(v->m)), MARK(off, 4))
#define PS(off, m) (put32(out, off, sysAddr(v->m)), MARK(off, 4))
#define P32(off, value) (put32(out, off, value), MARK(off, 4))

// A type's image in the original's layout (`size` bytes, its fields; `mask` 1 on each field's bytes). Returns the
// load case its class is (-1: none of them); *dynamics the unit's dynamics, if any.
PROBE int32_t probe_ot_image(ObjectType* t, uint8_t* out, uint8_t* mask, uint32_t size, DynamicsType** dynamics) {
  std::memset(out, 0, size);
  std::memset(mask, 0, size);
  *dynamics = nullptr;
  {
    ObjectType* v = t;
    V(4, objTypeNum), V(8, numUsers), V(0xc, objectTypeClass), V(0x10, destroyedObject), V(0x14, explosionObject);
    V(0x18, potentialContact), V(0x1c, appearanceType), V(0x20, extentRadius), V(0x24, keepMe);
    V(0x28, iconNumber), V(0x2c, alignment);
  }
  if (auto* v = dynamic_cast<TreeType*>(t)) {
    V(0x30, dmgLevel), PT(0x34, normalShadow), PT(0x38, destroyedShadow), V(0x3c, explosionDamage);
    V(0x40, explosionRadius);
    return 0;
  }
  if (auto* v = dynamic_cast<BuildingType*>(t)) {
    V(0x30, dmgLevel), V(0x34, blownEffectId), V(0x38, normalEffectId), V(0x3c, damageEffectId);
    V(0x40, basePixelOffsetX), V(0x44, basePixelOffsetY), V(0x48, collisionOffsetX), V(0x4c, collisionOffsetY);
    V(0x50, sensorRange), V(0x54, teamId), V(0x58, tonnage), V(0x5c, explosionDamage), V(0x60, explosionRadius);
    V(0x64, timeToBurnDamage), V(0x68, burnDamagePerTime), V(0x6c, damageLvlForBurn), V(0x70, buildingName);
    V(0x74, battleRating), V(0x78, numMarines);
    return 1;
  }
  if (auto* v = dynamic_cast<BattleMechType*>(t)) {
    V(0x30, id), PS(0x34, name), V(0x38, alignment), V(0x39, chassis), V(0x3c, tonnageClass), V(0x40, endoSteel);
    V(0x44, internalStructureTonnage), V(0x48, internalStructure), V(0x50, field50);
    P32(0x58, DynamicsType::blockOf(v->dynamics));
    PT(0x5c, hotSpotTable), V(0x60, numHotSpotPackets), V(0x64, numWeapons), V(0x68, numOthers);
    PT(0x6c, numFramesPerHotSpot), PT(0x70, weapons), PT(0x74, hotSpots), PT(0x78, jumpData), PT(0x7c, outlines);
    V(0x80, footprintType), V(0x84, rightArmPiece), V(0x88, leftArmPiece), V(0x8c, destroyedPiece);
    V(0x90, crashAvoidSelf), V(0x94, crashAvoidPath), V(0x98, crashBlockSelf), V(0x9c, crashBlockPath);
    V(0xa0, crashYieldTime), V(0xa4, explosionDamage), V(0xa8, explosionRadius);
    *dynamics = v->dynamics;
    return 2;
  }
  if (auto* v = dynamic_cast<GroundVehicleType*>(t)) {
    V(0x30, id), PS(0x34, name), V(0x38, alignment), V(0x39, chassis), V(0x3c, tonnageClass), V(0x40, field40);
    V(0x44, field44), V(0x48, field48), V(0x4c, internalStructure), V(0x54, field54);
    P32(0x5c, DynamicsType::blockOf(v->dynamics));
    V(0x60, field60), V(0x64, crashAvoidSelf), V(0x68, crashAvoidPath), V(0x6c, crashBlockSelf);
    V(0x70, crashBlockPath), V(0x74, crashYieldTime), V(0x78, explosionDamage), V(0x7c, explosionRadius);
    V(0x80, refitPoints), V(0x84, ammoTruck), V(0x88, mineSweeper), V(0x8c, minesToLay);
    V(0x90, elementalCarrier), V(0x94, seats);
    *dynamics = v->dynamics;
    return 3;
  }
  if (auto* v = dynamic_cast<ExplosionType*>(t)) {
    V(0x30, dmgLevel), V(0x34, soundEffectId), V(0x38, lightObjectId), V(0x3c, explosionRadius);
    V(0x40, damageChunkSize);
    return 4;
  }
  if (auto* v = dynamic_cast<FireType*>(t)) {
    V(0x30, dmgLevel), V(0x34, soundEffectId), V(0x38, lightObjectId), V(0x3c, startLoopFrame);
    V(0x40, endLoopFrame), V(0x44, numLoops), V(0x48, maxExtentRadius), V(0x4c, timeToMaxExtent);
    V(0x50, totalFireShapes), PS(0x54, fireOffsetX), PS(0x58, fireOffsetY), PS(0x5c, fireDelay);
    PS(0x60, fireRandomOffsetX), PS(0x64, fireRandomOffsetY), PS(0x68, fireRandomDelay);
    return 5;
  }
  if (auto* v = dynamic_cast<LaserType*>(t)) {
    V(0x30, pixelWidth), V(0x31, numStages), PT(0x34, stageDuration), PT(0x38, stageCool), PT(0x3c, stageHot);
    V(0x40, dmgLevel), V(0x44, soundEffectId), V(0x48, hitEffect), V(0x4c, missEffect), PT(0x50, effectShape);
    V(0x54, numPPCFrames), V(0x58, lPPC), V(0x5c, tPPC), V(0x60, rPPC), V(0x64, bPPC), V(0x68, hitPPC);
    V(0x6c, lengthPPC), V(0x70, animPPC);
    return 6;
  }
  if (auto* v = dynamic_cast<SmokeType*>(t)) {
    V(0x30, zVelocity), V(0x34, smokePerSecond), V(0x38, slowDownPercent), V(0x3c, maxSmokeSpheres);
    P32(0x40, v->shape ? otSmokeHeap->addressOf(v->shape) : 0);
    V(0x44, duration), V(0x48, randomVelX), V(0x4c, randomVelY), V(0x50, randomVelZ), V(0x54, randomPosX);
    V(0x58, randomPosY), V(0x5c, randomPosZ), V(0x60, hasRotation);
    if (v->hasRotation) V(0x64, numRotations);
    V(0x68, frameRate);
    return 7;
  }
  if (auto* v = dynamic_cast<BulletType*>(t)) {
    V(0x30, soundEffectId), V(0x34, hitEffect), V(0x38, missEffect), V(0x3c, smokeObjectId);
    V(0x40, lightObjectId), V(0x44, velocity), V(0x48, closeDistance);
    return 8;
  }
  if (auto* v = dynamic_cast<DebrisType*>(t)) {
    V(0x30, armFallYaw), V(0x34, armFallYawRange), V(0x38, armFallVelMag), V(0x3c, armFallVelRange);
    V(0x40, armFallDecelRate);
    return 9;
  }
  if (auto* v = dynamic_cast<TerrainObjectType*>(t)) {
    V(0x30, dmgLevel), V(0x34, basePixelOffsetX), V(0x38, basePixelOffsetY), V(0x3c, collisionOffsetX);
    V(0x40, collisionOffsetY), V(0x44, setImpassable), V(0x48, xImpasse), V(0x4c, yImpasse);
    V(0x50, explosionDamage), V(0x54, explosionRadius);
    return 0xb;
  }
  if (auto* v = dynamic_cast<ArtilleryType*>(t)) {
    P32(0x30, shapeRamAddr(v->shape));
    V(0x34, frameCount), V(0x38, startFrame), V(0x3c, frameRate), V(0x40, nominalTimeToImpact);
    V(0x44, nominalTimeToLaunch), V(0x48, nominalDamage), V(0x4c, nominalMajorRange), V(0x50, nominalMajorHits);
    V(0x54, nominalMinorRange), V(0x58, nominalMinorHits), V(0x5c, nominalSensorTime), V(0x60, nominalSensorRange);
    V(0x64, fontScale), V(0x68, fontXOffset), V(0x6c, fontYOffset), V(0x70, fontColor);
    PS(0x78, explosionOffsetX), PS(0x7c, explosionOffsetY), PS(0x80, explosionDelay);
    if (v->nominalDamage != 0.0f) {
      V(0x74, numExplosions), V(0x84, explosionsPerExplosion), V(0x88, explosionRandomOffsetX);
      V(0x8c, explosionRandomOffsetY), V(0x90, minArtilleryHeadRange);
    }
    return 0xc;
  }
  if (auto* v = dynamic_cast<ElementalType*>(t)) {
    V(0x30, id), PS(0x34, name), V(0x38, alignment), V(0x39, maxHealth), V(0x3c, field3c);
    P32(0x44, DynamicsType::blockOf(v->dynamics));
    V(0x48, canJump), V(0x4c, field4c);
    *dynamics = v->dynamics;
    return 0xe;
  }
  if (auto* v = dynamic_cast<MiscTerrainObjectType*>(t)) {
    V(0x30, wallDmgLevel), V(0x34, mediumWallDmgLevel), V(0x38, lightWallDmgLevel), V(0x3c, bridgeDmgLevel);
    V(0x40, forestDmgLevel), V(0x44, blownEffectId), V(0x48, normalEffectId), V(0x4c, damageEffectId);
    V(0x50, wallFireFX), V(0x54, bridgeFireFX), V(0x58, forestFireFX), PT(0x5c, forestEdges);
    return 0xf;
  }
  if (auto* v = dynamic_cast<JetType*>(t)) {
    V(0x30, soundEffectId), V(0x34, smokeObjectId), V(0x38, field38);
    return 0x10;
  }
  if (auto* v = dynamic_cast<ProjectileLaserType*>(t)) {
    V(0x30, soundEffectId), V(0x34, hitEffect), V(0x38, missEffect), V(0x3c, smokeObjectId);
    V(0x40, lightObjectId), V(0x44, velocity), V(0x48, closeDistance), V(0x4c, fColor), V(0x50, eColor);
    V(0x54, projectileLength), V(0x58, bulgeLength), V(0x5c, bulgeWidth);
    return 0x11;
  }
  if (auto* v = dynamic_cast<TreeBuildingType*>(t)) {
    V(0x30, dmgLevel), V(0x34, blownEffectId), V(0x38, normalEffectId), V(0x3c, damageEffectId);
    PT(0x40, normalShadow), PT(0x44, destroyedShadow), V(0x48, sensorRange), V(0x4c, teamId), V(0x50, tonnage);
    V(0x54, explosionDamage), V(0x58, explosionRadius), V(0x5c, timeToBurnDamage), V(0x60, burnDamagePerTime);
    V(0x64, damageLvlForBurn), V(0x68, buildingName), V(0x6c, battleRating), V(0x70, numMarines);
    V(0x74, canRefit), V(0x78, mechBay);
    return 0x12;
  }
  if (auto* v = dynamic_cast<CameraDroneType*>(t)) {
    V(0x30, maxVelocity), V(0x34, maxDamage), V(0x38, brValue);
    return 0x13;
  }
  if (auto* v = dynamic_cast<TrainCarType*>(t)) {
    V(0x30, name), V(0x34, explosionChance), V(0x35, explosionDamage), V(0x36, velocityMultiplier);
    V(0x38, topSpeed), V(0x3c, acceleration), V(0x40, deceleration), V(0x44, damage), V(0x48, field48);
    V(0x4c, tonnageClass);
    return 0x14;
  }
  if (auto* v = dynamic_cast<TurretType*>(t)) {
    V(0x30, dmgLevel), V(0x34, dmgLevelClosed), V(0x38, blownEffectId), V(0x3c, normalEffectId);
    V(0x40, damageEffectId), V(0x44, tonnage), V(0x48, basePixelOffsetX), V(0x4c, basePixelOffsetY);
    V(0x50, explosionDamage), V(0x54, explosionRadius), V(0x58, littleExtent), V(0x5c, attackRadius);
    V(0x60, maxTurretYawRate), V(0x64, weaponType), V(0x68, pilotSkill), V(0x6c, buildingName);
    V(0x70, fireOffsetX), V(0x74, fireOffsetY), V(0x78, centerOffsetX), V(0x7c, centerOffsetY);
    return 0x15;
  }
  if (auto* v = dynamic_cast<GateType*>(t)) {
    V(0x30, dmgLevel), V(0x34, blownEffectId), V(0x38, normalEffectId), V(0x3c, damageEffectId), V(0x40, field40);
    V(0x44, basePixelOffsetX), V(0x48, basePixelOffsetY), V(0x4c, explosionDamage), V(0x50, explosionRadius);
    V(0x54, openRadius), V(0x58, littleExtent), V(0x5c, buildingName), V(0x60, blocksLineOfFire);
    return 0x16;
  }
  if (auto* v = dynamic_cast<LightType*>(t)) {
    V(0x30, oneShotFlag), V(0x34, altitudeOffset);
    return 0x17;
  }
  return -1;
}
