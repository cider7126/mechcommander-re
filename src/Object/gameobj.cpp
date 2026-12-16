// object\baseobj and object\gameobj: the base every object in the world is built from (the original's
// L:\mcx\Object\Baseobj.cpp, Gameobj.cpp and the inline functions of their headers). docs/objects.md, "The objects".
#include "Object/gameobj.h"

#include <cmath>
#include <cstdio>

#include "Camera/camera.h"
#include "Camera/camlist.h"
#include "Lib/File.h"
#include "Lib/Heap.h"
#include "Lib/aError.h"
#include "Object/object.h"
#include "Object/objtype.h"
#include "Object/mover.h"
#include "Object/objwtch.h"
#include "Terrain/terrain.h"
#include "ai/move.h"
#include "crt/acos.h"
#include "crt/ftol.h"
#include "fixes/fixes.h"
#include "gui/events.h"
#include "crt/x87trig.h"

void turnFrame(frame_of_ref& f, float s, float c) {
  const vector_3d oldI = f.i;
  f.i = f.i * c + f.j * s;
  f.j = f.j * c - oldI * s;
}
void turn45(frame_of_ref& f) {
  turnFrame(f, float(crtSin(0.7853981633955001)), float(crtCos(0.7853981633955001)));
}

GameObjectHooks gameObjectHooks;
float BlockCaptureRange = 0;
int32_t objCellArray[9] = {};
int32_t drawExtents = 0;
int32_t TargetMoveModifierTable[5][2] = {{6, 0}, {12, 1}, {18, 2}, {27, 3}, {999, 4}};
float MechClassWeights[5] = {0.0f, 35.0f, 55.0f, 75.0f, 100.0f};

// ---- BaseObject

void* BaseObject::operator new(size_t size, uint32_t originalSize) noexcept {
  void* p = heapObjectNew(objectCache, size, originalSize);
  if (p == nullptr) Fatal(0xeeeffeee, " Too many Objects in World ");
  return p;
}

void BaseObject::operator delete(void* p) noexcept { heapObjectDelete(objectCache, p); }
void BaseObject::operator delete(void* p, uint32_t) noexcept { heapObjectDelete(objectCache, p); }

uint32_t BaseObject::blockOf(const void* p) { return heapObjectAddress(objectCache, p); }

// MCX.EXE 2.99.7.2601 @ 0x0064e220 ?init@BaseObject@@UAEJPAVObjectType@@@Z (BaseObject::init)
// init() (slot 0x04) run again; 0.
int32_t BaseObject::init(ObjectType*) {
  init();
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0064e200 ?init@BaseObject@@UAEXXZ (BaseObject::init)
void BaseObject::init() {
  partId = -1;
  objectClass = 0;
  field08 = 0;
  queueNext = nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x00651a10 ?destroy@BaseObject@@UAEXXZ (BaseObject::destroy)
// Every watch on it let go (objectWatchers; FIX (A): none while there is no list).
void BaseObject::destroy() {
  if (objectWatchers != nullptr) objectWatchers->removeAnyWatches(this);
}

// MCX.EXE 2.99.7.2601 @ 0x0064e330 ??_GBaseObject@@UAEPAXI@Z (BaseObject's scalar deleting destructor)
// Each class's destructor calls its own destroy, then its base's runs (GameObject's and BigGameObject's the same).
BaseObject::~BaseObject() { BaseObject::destroy(); }

// MCX.EXE 2.99.7.2601 @ 0x0064e230 ?getObjectType@BaseObject@@UAEPAVObjectType@@XZ (BaseObject::getObjectType)
ObjectType* BaseObject::getObjectType() { return nullptr; }
// MCX.EXE 2.99.7.2601 @ 0x0064e240 ?kill@BaseObject@@UAEJXZ (BaseObject::kill)
int32_t BaseObject::kill() { return 0; }
// MCX.EXE 2.99.7.2601 @ 0x0064e250 ?update@BaseObject@@UAEJXZ (BaseObject::update)
int32_t BaseObject::update() { return 0; }
// MCX.EXE 2.99.7.2601 @ 0x0064e260 ?render@BaseObject@@UAEXXZ (BaseObject::render)
void BaseObject::render() {}
// MCX.EXE 2.99.7.2601 @ 0x0064e270 ?getAppearance@BaseObject@@UAEPAVAppearance@@XZ (BaseObject::getAppearance)
void* BaseObject::getAppearance() { return nullptr; }
// MCX.EXE 2.99.7.2601 @ 0x0064e280 ?handleEvent@BaseObject@@UAEJPAVObjectEvent@@@Z (BaseObject::handleEvent)
int32_t BaseObject::handleEvent(ObjectEvent*) { return 0; }
// MCX.EXE 2.99.7.2601 @ 0x0064e290 ?getPositionFromHS@BaseObject@@UAE?AVvector_3d@@K@Z (BaseObject::getPositionFromHS)
vector_3d BaseObject::getPositionFromHS(uint32_t) { return {0.0f, 0.0f, 0.0f}; }
// MCX.EXE 2.99.7.2601 @ 0x0064e2b0 ?underPlayerControl@BaseObject@@UAEHXZ (BaseObject::underPlayerControl)
int32_t BaseObject::underPlayerControl() { return 0; }
// MCX.EXE 2.99.7.2601 @ 0x0064e2c0 ?getGroupId@BaseObject@@UAEJXZ (BaseObject::getGroupId)
int32_t BaseObject::getGroupId() { return -1; }
// MCX.EXE 2.99.7.2601 @ 0x0064e2d0 ?getUseMe@BaseObject@@UAEHXZ (BaseObject::getUseMe)
int32_t BaseObject::getUseMe() { return 0; }
// MCX.EXE 2.99.7.2601 @ 0x0064e2e0 ?setAwake@BaseObject@@UAEXH@Z (BaseObject::setAwake)
void BaseObject::setAwake(int32_t) {}
// MCX.EXE 2.99.7.2601 @ 0x0064e2f0 ?setPartId@BaseObject@@UAEXJ@Z (BaseObject::setPartId)
void BaseObject::setPartId(int32_t id) { partId = id; }
// MCX.EXE 2.99.7.2601 @ 0x0064e300 ?handleStaticCollision@BaseObject@@UAEXXZ (BaseObject::handleStaticCollision)
void BaseObject::handleStaticCollision() {}
// MCX.EXE 2.99.7.2601 @ 0x0064e310 ?getBlockAndVertexNumber@BaseObject@@UAEXAAJ0@Z (BaseObject::getBlockAndVertexNumber)
void BaseObject::getBlockAndVertexNumber(int32_t& block, int32_t& vertex) {
  block = -1;
  vertex = -1;
}

// ---- GameObject

GameObject::GameObject() { objectClass = 9; }

// MCX.EXE 2.99.7.2601 @ 0x0064ea60 ??_GGameObject@@UAEPAXI@Z (GameObject's scalar deleting destructor)
GameObject::~GameObject() { GameObject::destroy(); }

// MCX.EXE 2.99.7.2601 @ 0x00664560 ?init@GameObject@@UAEJPAVObjectType@@@Z (GameObject::init)
int32_t GameObject::init(ObjectType* type) {
  objectClass = 9;
  objectType = type;
  alignment = type->alignment;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0064e360 ?init@GameObject@@UAEXXZ (GameObject::init)
void GameObject::init() {
  objectClass = 9;
  field08 = 0;
  queueNext = nullptr;
  partId = -1;
  objectType = nullptr;
  position = {0.0f, 0.0f, 0.0f};
  selected = 0;
  field2c = 0;
  field24 = 0;
  alignment = 0;
  status = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00665090 ?destroy@GameObject@@UAEXXZ (GameObject::destroy)
// Its type's user let go (ObjectTypeManager::remove; FIX (A): nothing without a manager).
void GameObject::destroy() {
  if (objectTypeManager != nullptr) objectTypeManager->remove(objectType);
}

// MCX.EXE 2.99.7.2601 @ 0x0064e3d0 ?getObjectType@GameObject@@UAEPAVObjectType@@XZ (GameObject::getObjectType)
ObjectType* GameObject::getObjectType() { return objectType; }
// MCX.EXE 2.99.7.2601 @ 0x0064e460 ?kill@GameObject@@UAEJXZ (GameObject::kill)
int32_t GameObject::kill() { return 0; }
// MCX.EXE 2.99.7.2601 @ 0x0064e3a0 ?update@GameObject@@UAEJXZ (GameObject::update)
int32_t GameObject::update() { return 0; }
// MCX.EXE 2.99.7.2601 @ 0x0064e3b0 ?render@GameObject@@UAEXXZ (GameObject::render)
void GameObject::render() {}
// MCX.EXE 2.99.7.2601 @ 0x0064e4a0 ?getPositionFromHS@GameObject@@UAE?AVvector_3d@@K@Z (GameObject::getPositionFromHS)
vector_3d GameObject::getPositionFromHS(uint32_t) { return position; }
// MCX.EXE 2.99.7.2601 @ 0x0064e840 ?getUseMe@GameObject@@UAEHXZ (GameObject::getUseMe)
int32_t GameObject::getUseMe() { return 0; }

// MCX.EXE 2.99.7.2601 @ 0x00664580 ?getBlockAndVertexNumber@GameObject@@UAEXAAJ0@Z (GameObject::getBlockAndVertexNumber)
// The terrain block and the vertex in it under the object. Its arithmetic assumes 128 meters a vertex (Assert); each
// floor goes through a short. The vertex number subtracts the block's column, not its first vertex's column
// (docs/objects.md, "getBlockAndVertexNumber").
void GameObject::getBlockAndVertexNumber(int32_t& block, int32_t& vertex) {
  Assert(Terrain::metersPerVertex == 128.0f, 0, " Optimizations now broken ");
  const int32_t col = (int32_t(int16_t(crt_ftol(std::floor(double(position.x))))) >> 7) + Terrain::verticesMapSide;
  const int32_t blockCol = int16_t(crt_ftol(std::floor(double(col) * double(Terrain::OneOververticesBlockSide))));  // 0x6645db: not rounded
  const int32_t row =
      Terrain::verticesMapSide - (int32_t(int16_t(crt_ftol(std::floor(double(position.y))))) >> 7) - 1;
  const int32_t blockRow = int16_t(crt_ftol(std::floor(double(row) * double(Terrain::OneOververticesBlockSide))));
  block = Terrain::blocksMapSide * blockRow + blockCol;
  vertex = (row - Terrain::verticesBlockSide * blockRow - blockCol) * Terrain::verticesBlockSide + col;
}

// MCX.EXE 2.99.7.2601 @ 0x0064e3e0 ?init@GameObject@@UAEJPAVFitIniFile@@@Z (GameObject::init)
int32_t GameObject::init(FitIniFile*) { return 0; }
// MCX.EXE 2.99.7.2601 @ 0x0064e3c0 ?onScreen@GameObject@@UAEHXZ (GameObject::onScreen)
int32_t GameObject::onScreen() { return 0; }
// MCX.EXE 2.99.7.2601 @ 0x0064e3f0 ?calcHitLocation@GameObject@@UAEJPAV1@JJJ@Z (GameObject::calcHitLocation)
int32_t GameObject::calcHitLocation(GameObject*, int32_t, int32_t, int32_t) { return -1; }
// MCX.EXE 2.99.7.2601 @ 0x0064e400 ?reduceAntiMissileAmmo@GameObject@@UAEXJ@Z (GameObject::reduceAntiMissileAmmo)
void GameObject::reduceAntiMissileAmmo(int32_t) {}
// MCX.EXE 2.99.7.2601 @ 0x0064e410 ?fireAntiMissileSystem@GameObject@@UAEJJAAJ@Z (GameObject::fireAntiMissileSystem)
int32_t GameObject::fireAntiMissileSystem(int32_t missiles, int32_t& shot) {
  shot = 0;
  return missiles;
}
// MCX.EXE 2.99.7.2601 @ 0x0064e430 ?handleWeaponHit@GameObject@@UAEJPAU_WeaponShotInfo@@H@Z (GameObject::handleWeaponHit)
int32_t GameObject::handleWeaponHit(_WeaponShotInfo*, int32_t) { return 0; }
// MCX.EXE 2.99.7.2601 @ 0x0064e440 ?setControl@GameObject@@UAEJKKJ@Z (GameObject::setControl)
int32_t GameObject::setControl(uint32_t, uint32_t, int32_t) { return 0; }
// MCX.EXE 2.99.7.2601 @ 0x0064e450 ?killFireObject@GameObject@@UAEXXZ (GameObject::killFireObject)
void GameObject::killFireObject() {}
// MCX.EXE 2.99.7.2601 @ 0x0064e470 ?getTeam@GameObject@@UAEPAVTeam@@XZ (GameObject::getTeam)
Team* GameObject::getTeam() { return nullptr; }
// MCX.EXE 2.99.7.2601 @ 0x0064e480 ?getPosition@GameObject@@UAE?AVvector_3d@@XZ (GameObject::getPosition)
vector_3d GameObject::getPosition() { return position; }

// MCX.EXE 2.99.7.2601 @ 0x00664a60 ?relativePosition@GameObject@@UAE?AVvector_3d@@MMK@Z (GameObject::relativePosition)
// The point `distance` meters from the object at `angle` (radians, 0 along -y), stepped back along the line in
// sixths of a vertex until the step's movement cell changes its line-of-fire bit (flags bit 1: walking from the far
// end toward the object while the bit is set; else from the object outward while it's clear). The last point
// before the change, on the ground. The steps' sums are floats, as the original's. docs/objects.md.
vector_3d GameObject::relativePosition(float angle, float distance, uint32_t flags) {
  const float x0 = position.x, y0 = position.y;
  const double reach = -(double(worldUnitsPerMeter) * double(distance));
  const float endX = float((crtSin(double(angle)) + 0.0) * reach) + x0;
  const float endY = float(float(crtCos(double(angle))) * reach) + y0;
  const uint32_t toward = flags & 2;
  vector_2d start, goal;  // walked from goal toward start
  if (toward) {
    start = {endX, endY}, goal = {x0, y0};
  } else {
    start = {x0, y0}, goal = {endX, endY};
  }
  float dirX = start.x - goal.x;
  float dirY = start.y - goal.y;
  const float length = float(std::sqrt(double(dirY) * dirY + double(dirX) * dirX));
  if (length < 0.0f || length > 0.0f) {  // 0x664b21: C3 skips it, a NaN too
    dirX = float(double(dirX) / length);
    dirY = float(double(dirY) / length);
  }
  const float step = float(double(float(double(Terrain::metersPerVertex) * double(0.33333334f))) * 0.5);
  const float stepX = float(double(dirX) * step);
  const float stepY = float(double(dirY) * step);
  const double stepLength = std::sqrt(double(stepY) * stepY + double(stepX) * stepX);
  if (!(stepLength < 0.0 || stepLength > 0.0)) return {x0, y0, 0.0f};  // 0x664b70: C3, a NaN too
  const float totalX = start.x - goal.x, totalY = start.y - goal.y;
  const float total = float(std::sqrt(double(totalY) * totalY + double(totalX) * totalX));
  vector_2d cur = goal, prev = goal;
  float walked = 0.0f;
  auto lineBit = [](vector_2d at) {
    int32_t tileRow, tileCol, cellRow, cellCol;
    GameMap->worldToMapPos({at.x, at.y, 0.0f}, tileRow, tileCol, cellRow, cellCol);
    const uint32_t bit = uint32_t(cellRow * 3 + cellCol) * 2;
    return (GameMap->cellAt(tileRow, tileCol).word0 & (0x4000u << (bit & 31))) >> ((bit + 0xe) & 31);
  };
  uint32_t set = lineBit(cur);
  while ((toward ? set != 0 : set == 0) && !(walked >= total)) {  // 0x664c68, 0x664d3b: C0
    prev = cur;
    cur = {float(double(stepX) + cur.x), float(double(stepY) + cur.y)};
    const double dx = double(cur.x) - goal.x, dy = double(cur.y) - goal.y;
    walked = float(std::sqrt(dy * dy + dx * dx));
    set = lineBit(cur);
  }
  const vector_3d at{prev.x, prev.y, 0.0f};
  return {prev.x, prev.y, GameMap->getTerrainElevation(at)};
}

// MCX.EXE 2.99.7.2601 @ 0x0064e4c0 ?setPosition@GameObject@@UAEXAAVvector_3d@@@Z (GameObject::setPosition)
void GameObject::setPosition(const vector_3d& newPosition) { position = newPosition; }
// MCX.EXE 2.99.7.2601 @ 0x0064e4e0 ?setTerrainPosition@GameObject@@UAEXAAVvector_2d@@0@Z (GameObject::setTerrainPosition)
void GameObject::setTerrainPosition(const vector_2d&, const vector_2d&) {}
// MCX.EXE 2.99.7.2601 @ 0x0064e4f0 ?isPotentialContact@GameObject@@UAEHXZ (GameObject::isPotentialContact)
int32_t GameObject::isPotentialContact() { return 0; }
// MCX.EXE 2.99.7.2601 @ 0x0064e500 ?setPotentialContact@GameObject@@UAEXJ@Z (GameObject::setPotentialContact)
void GameObject::setPotentialContact(int32_t) {}
// MCX.EXE 2.99.7.2601 @ 0x0064e510 ?getPotentialContact@GameObject@@UAEPAU_PotentialContact@@XZ (GameObject::getPotentialContact)
_PotentialContact* GameObject::getPotentialContact() { return nullptr; }
// MCX.EXE 2.99.7.2601 @ 0x0064e520 ?updateContactStatus@GameObject@@UAEXPAVTeam@@@Z (GameObject::updateContactStatus)
void GameObject::updateContactStatus(Team*) {}
// MCX.EXE 2.99.7.2601 @ 0x0064e530 ?incContactCount@GameObject@@UAEHJ@Z (GameObject::incContactCount)
int32_t GameObject::incContactCount(int32_t) { return 0; }
// MCX.EXE 2.99.7.2601 @ 0x0064e540 ?setContactTagged@GameObject@@UAEXJH@Z (GameObject::setContactTagged)
void GameObject::setContactTagged(int32_t, int32_t) {}
// MCX.EXE 2.99.7.2601 @ 0x0064e550 ?getContactTagged@GameObject@@UAEHJ@Z (GameObject::getContactTagged)
int32_t GameObject::getContactTagged(int32_t) { return 0; }
// MCX.EXE 2.99.7.2601 @ 0x0064e570 ?getContactType@GameObject@@UAEJJ@Z (GameObject::getContactType)
int32_t GameObject::getContactType(int32_t) { return 0; }
// MCX.EXE 2.99.7.2601 @ 0x0064e560 ?getContactType@GameObject@@UAEJJAAH@Z (GameObject::getContactType)
int32_t GameObject::getContactType(int32_t, int32_t&) { return 0; }
// MCX.EXE 2.99.7.2601 @ 0x0064e580 ?getVelocity@GameObject@@UAE?AVvector_3d@@XZ (GameObject::getVelocity)
vector_3d GameObject::getVelocity() { return {0.0f, 0.0f, 0.0f}; }
// MCX.EXE 2.99.7.2601 @ 0x0064e5a0 ?getScreenPos@GameObject@@UAE?AVvector_2d@@J@Z (GameObject::getScreenPos)
vector_2d GameObject::getScreenPos(int32_t) { return {0.0f, 0.0f}; }
// MCX.EXE 2.99.7.2601 @ 0x0064e5d0 ?setVelocity@GameObject@@UAEXAAVvector_3d@@@Z (GameObject::setVelocity)
void GameObject::setVelocity(const vector_3d&) {}
// MCX.EXE 2.99.7.2601 @ 0x0064e5e0 ?getFrame@GameObject@@UAE?AVframe_of_ref@@XZ (GameObject::getFrame)
frame_of_ref GameObject::getFrame() { return {UnitX, UnitY, UnitZ}; }
// MCX.EXE 2.99.7.2601 @ 0x0064e670 ?setFrame@GameObject@@UAEXAAVframe_of_ref@@@Z (GameObject::setFrame)
void GameObject::setFrame(const frame_of_ref&) {}
// MCX.EXE 2.99.7.2601 @ 0x0064e680 ?isCrippled@GameObject@@UAEHXZ (GameObject::isCrippled)
int32_t GameObject::isCrippled() { return 0; }
// MCX.EXE 2.99.7.2601 @ 0x0064e690 ?isDisabled@GameObject@@UAEHXZ (GameObject::isDisabled)
int32_t GameObject::isDisabled() { return status == 1 || status == 2; }
// MCX.EXE 2.99.7.2601 @ 0x0064e6b0 ?isDestroyed@GameObject@@UAEHXZ (GameObject::isDestroyed)
int32_t GameObject::isDestroyed() { return status == 2; }
// MCX.EXE 2.99.7.2601 @ 0x0064e6c0 ?getDamage@GameObject@@UAEMXZ (GameObject::getDamage)
float GameObject::getDamage() { return 0.0f; }
// MCX.EXE 2.99.7.2601 @ 0x0064e6d0 ?setDamage@GameObject@@UAEXM@Z (GameObject::setDamage)
void GameObject::setDamage(float) {}
// MCX.EXE 2.99.7.2601 @ 0x0064e6e0 ?setAlignment@GameObject@@UAEXJ@Z (GameObject::setAlignment)
void GameObject::setAlignment(int32_t newAlignment) { alignment = newAlignment; }
// MCX.EXE 2.99.7.2601 @ 0x0064e6f0 ?setCommanderId@GameObject@@UAEXJ@Z (GameObject::setCommanderId)
void GameObject::setCommanderId(int32_t) {}
// MCX.EXE 2.99.7.2601 @ 0x0064e700 ?getCommanderId@GameObject@@UAEJXZ (GameObject::getCommanderId)
int32_t GameObject::getCommanderId() { return -1; }
// MCX.EXE 2.99.7.2601 @ 0x0064e710 ?write@GameObject@@UAEJPAVFile@@@Z (GameObject::write)
int32_t GameObject::write(File*) { return 0; }

// MCX.EXE 2.99.7.2601 @ 0x00664e70 ?distanceFrom@GameObject@@UAEMAAVvector_3d@@@Z (GameObject::distanceFrom)
// On the ground (x and y only), in meters. The root is the x87's, not rounded before the scale.
float GameObject::distanceFrom(const vector_3d& goal) {
  const float dx = position.x - goal.x, dy = position.y - goal.y;
  return float(std::sqrt(double(dx) * dx + double(dy) * dy) * double(metersPerWorldUnit));
}

// The hooks' defaults. FIX (A): no map, no object map: 1 (clear) and nothing taken off (the original calls through 0).
void removeFromGameObjectMap(GameObject* object) {
  if (GameObjectMap != nullptr) GameObjectMap->removeObject(object);  // 0x006bb900
}
int32_t scenarioMapLineOfSight(vector_3d from, vector_3d to) {
  return GameMap != nullptr ? GameMap->lineOfSight(from, to) : 1;  // 0x006bac10
}
int32_t scenarioMapLineOfFire(vector_3d from, vector_3d to) {
  return GameMap != nullptr ? GameMap->lineOfFire(from, to) : 1;  // 0x006bae00
}

// MCX.EXE 2.99.7.2601 @ 0x00664f10 ?lineOfSight@GameObject@@UAEHPAV1@@Z (GameObject::lineOfSight)
// From 10 meters above this object to 10 meters above the target, both out of the way (setUseMe 0) meanwhile.
int32_t GameObject::lineOfSight(GameObject* target) {
  const double lift = double(worldUnitsPerMeter) * 10.0;  // 0x664f1c: not rounded
  const vector_3d from{position.x, position.y, float(lift + position.z)};
  const vector_3d there = target->getPosition();
  const vector_3d to{there.x, there.y, float(double(worldUnitsPerMeter) * 10.0 + there.z)};
  setUseMe(0);
  target->setUseMe(0);
  const int32_t clear = gameObjectHooks.mapLineOfSight ? gameObjectHooks.mapLineOfSight(from, to) : 1;
  setUseMe(1);
  target->setUseMe(1);
  return clear;
}

// MCX.EXE 2.99.7.2601 @ 0x00664ea0 ?lineOfSight@GameObject@@UAEHVvector_3d@@@Z (GameObject::lineOfSight)
// From the object's own position (not lifted) to the point.
int32_t GameObject::lineOfSight(vector_3d target) {
  const vector_3d from = position;
  setUseMe(0);
  const int32_t clear = gameObjectHooks.mapLineOfSight ? gameObjectHooks.mapLineOfSight(from, target) : 1;
  setUseMe(1);
  return clear;
}

// MCX.EXE 2.99.7.2601 @ 0x00664fd0 ?lineOfFire@GameObject@@UAEHPAV1@@Z (GameObject::lineOfFire)
int32_t GameObject::lineOfFire(GameObject* target) {
  const double lift = double(worldUnitsPerMeter) * 10.0;  // 0x664fdc: not rounded
  const vector_3d from{position.x, position.y, float(lift + position.z)};
  const vector_3d there = target->getPosition();
  const vector_3d to{there.x, there.y, float(double(worldUnitsPerMeter) * 10.0 + there.z)};
  setUseMe(0);
  target->setUseMe(0);
  const int32_t clear = gameObjectHooks.mapLineOfFire ? gameObjectHooks.mapLineOfFire(from, to) : 1;
  setUseMe(1);
  target->setUseMe(1);
  return clear;
}

// MCX.EXE 2.99.7.2601 @ 0x006647d0 ?relFacingTo@GameObject@@UAEMVvector_3d@@J@Z (GameObject::relFacingTo)
// The angle, in degrees, from the screen's up (the world's -y turned 45 degrees: not the object's own facing) to
// the goal, seen from the object on the ground; negative clockwise. The second argument goes unused.
// docs/objects.md, "relFacingTo".
float GameObject::relFacingTo(vector_3d goal, int32_t) {
  const float x0 = position.x, y0 = position.y;
  vector_3d i = UnitX, j = UnitY;
  const float s = float(crtSin(0.7853981633955001));
  const float c = float(crtCos(0.7853981633955001));
  const vector_3d oldI = i;
  i = i * c + j * s;
  j = j * c - oldI * s;
  const vector_3d up{-j.x, -j.y, -j.z};
  vector_3d d{goal.x - x0, goal.y - y0, 0.0f};
  const double length = std::sqrt(double(d.z) * d.z + double(d.y) * d.y + double(d.x) * d.x);
  if (length != 0.0 && !std::isnan(length)) {  // 0x66495b: unordered skips it
    d.x = float(d.x / length);
    d.y = float(d.y / length);
    d.z = float(d.z / length);
  }
  const double dot = double(d.z) * up.z + double(d.y) * up.y + double(d.x) * up.x;
  const float angle = float(crt_acos(dot) * 57.29578018188477);
  const float crossZ = float(double(d.y) * up.x - double(d.x) * up.y);
  return crossZ < 0.0f || std::isnan(crossZ) ? angle : -angle;  // 0x6649ba: unordered is below
}

// MCX.EXE 2.99.7.2601 @ 0x0064e720 ?relViewFacingTo@GameObject@@UAEMVvector_3d@@@Z (GameObject::relViewFacingTo)
// relFacingTo with its second argument -1 (a direct call, GameObject's own).
float GameObject::relViewFacingTo(vector_3d goal) { return GameObject::relFacingTo(goal, -1); }

// MCX.EXE 2.99.7.2601 @ 0x0064e750 ?openStatusWindow@GameObject@@UAEJJJJJ@Z (GameObject::openStatusWindow)
int32_t GameObject::openStatusWindow(int32_t, int32_t, int32_t, int32_t) { return 0; }
// MCX.EXE 2.99.7.2601 @ 0x0064e760 ?closeStatusWindow@GameObject@@UAEJXZ (GameObject::closeStatusWindow)
int32_t GameObject::closeStatusWindow() { return 0; }
// MCX.EXE 2.99.7.2601 @ 0x0064e770 ?getMoveState@GameObject@@UAEJXZ (GameObject::getMoveState)
int32_t GameObject::getMoveState() { return 0; }
// MCX.EXE 2.99.7.2601 @ 0x0064e780 ?setSelected@GameObject@@UAEXJ@Z (GameObject::setSelected)
void GameObject::setSelected(int32_t set) { selected = set; }
// MCX.EXE 2.99.7.2601 @ 0x0064e790 ?orderWithdraw@GameObject@@UAEXXZ (GameObject::orderWithdraw)
void GameObject::orderWithdraw() {}
// MCX.EXE 2.99.7.2601 @ 0x0064e7a0 ?isWithdrawing@GameObject@@UAEHXZ (GameObject::isWithdrawing)
int32_t GameObject::isWithdrawing() { return 0; }
// MCX.EXE 2.99.7.2601 @ 0x006654c0 ?getExtentRadius@GameObject@@UAEMXZ (GameObject::getExtentRadius)
float GameObject::getExtentRadius() { return objectType->extentRadius; }
// MCX.EXE 2.99.7.2601 @ 0x006654d0 ?setExtentRadius@GameObject@@UAEXM@Z (GameObject::setExtentRadius)
// The type's, so every object of the type takes it.
void GameObject::setExtentRadius(float radius) { objectType->extentRadius = radius; }
// MCX.EXE 2.99.7.2601 @ 0x0064e7b0 ?getPilot@GameObject@@UAEPAVMechWarrior@@XZ (GameObject::getPilot)
MechWarrior* GameObject::getPilot() { return nullptr; }
// MCX.EXE 2.99.7.2601 @ 0x0064e7c0 ?isBuilding@GameObject@@UAEHXZ (GameObject::isBuilding)
int32_t GameObject::isBuilding() { return 0; }
// MCX.EXE 2.99.7.2601 @ 0x0064e7d0 ?getMechClass@GameObject@@UAE?AW4MechClass@@XZ (GameObject::getMechClass)
MechClass GameObject::getMechClass() { return MECH_CLASS_NONE; }
// MCX.EXE 2.99.7.2601 @ 0x0064e7e0 ?inTransport@GameObject@@UAEHXZ (GameObject::inTransport)
int32_t GameObject::inTransport() { return 0; }
// MCX.EXE 2.99.7.2601 @ 0x0064e7f0 ?isCaptureable@GameObject@@UAEHXZ (GameObject::isCaptureable)
int32_t GameObject::isCaptureable() { return 0; }
// MCX.EXE 2.99.7.2601 @ 0x0064e800 ?isPrison@GameObject@@UAEHXZ (GameObject::isPrison)
int32_t GameObject::isPrison() { return 0; }
// MCX.EXE 2.99.7.2601 @ 0x0064e810 ?getAwake@GameObject@@UAEHXZ (GameObject::getAwake)
int32_t GameObject::getAwake() { return 1; }
// MCX.EXE 2.99.7.2601 @ 0x0064e820 ?getExists@GameObject@@UAEHXZ (GameObject::getExists)
int32_t GameObject::getExists() { return 1; }
// MCX.EXE 2.99.7.2601 @ 0x0064e830 ?getExistsAndAwake@GameObject@@UAEHXZ (GameObject::getExistsAndAwake)
int32_t GameObject::getExistsAndAwake() { return 1; }
// MCX.EXE 2.99.7.2601 @ 0x0064e850 ?setUseMe@GameObject@@UAEXH@Z (GameObject::setUseMe)
void GameObject::setUseMe(int32_t) {}
// MCX.EXE 2.99.7.2601 @ 0x0064e860 ?setExists@GameObject@@UAEXH@Z (GameObject::setExists)
void GameObject::setExists(int32_t) {}
// MCX.EXE 2.99.7.2601 @ 0x0064e870 ?setCaptured@GameObject@@UAEXXZ (GameObject::setCaptured)
void GameObject::setCaptured() {}
// MCX.EXE 2.99.7.2601 @ 0x0064e880 ?clearCaptured@GameObject@@UAEXXZ (GameObject::clearCaptured)
void GameObject::clearCaptured() {}
// MCX.EXE 2.99.7.2601 @ 0x0064e890 ?isCaptured@GameObject@@UAEHXZ (GameObject::isCaptured)
int32_t GameObject::isCaptured() { return 0; }
// MCX.EXE 2.99.7.2601 @ 0x0064e8a0 ?setTonnage@GameObject@@UAEXM@Z (GameObject::setTonnage)
void GameObject::setTonnage(float) {}
// MCX.EXE 2.99.7.2601 @ 0x0064e8b0 ?getTonnage@GameObject@@UAEMXZ (GameObject::getTonnage)
float GameObject::getTonnage() { return 0.0f; }
// MCX.EXE 2.99.7.2601 @ 0x0064e8c0 ?setHeat@GameObject@@UAEXM@Z (GameObject::setHeat)
void GameObject::setHeat(float) {}
// MCX.EXE 2.99.7.2601 @ 0x0064e8d0 ?getHeat@GameObject@@UAEMXZ (GameObject::getHeat)
float GameObject::getHeat() { return 0.0f; }
// MCX.EXE 2.99.7.2601 @ 0x0064e8e0 ?setCollisionFreeFrom@GameObject@@UAEXPAV1@@Z (GameObject::setCollisionFreeFrom)
void GameObject::setCollisionFreeFrom(GameObject*) {}
// MCX.EXE 2.99.7.2601 @ 0x0064e8f0 ?getCollisionFreeFrom@GameObject@@UAEPAV1@XZ (GameObject::getCollisionFreeFrom)
GameObject* GameObject::getCollisionFreeFrom() { return nullptr; }
// MCX.EXE 2.99.7.2601 @ 0x0064e900 ?setCollisionFreeTime@GameObject@@UAEXM@Z (GameObject::setCollisionFreeTime)
void GameObject::setCollisionFreeTime(float) {}
// MCX.EXE 2.99.7.2601 @ 0x0064e910 ?getCollisionFreeTime@GameObject@@UAEMXZ (GameObject::getCollisionFreeTime)
float GameObject::getCollisionFreeTime() { return 0.0f; }
// MCX.EXE 2.99.7.2601 @ 0x0064e920 ?setObjPosition@GameObject@@UAEXPAU_ObjectPosition@@@Z (GameObject::setObjPosition)
void GameObject::setObjPosition(_ObjectPosition*) {}
// MCX.EXE 2.99.7.2601 @ 0x0064e930 ?getObjPosition@GameObject@@UAEPAU_ObjectPosition@@XZ (GameObject::getObjPosition)
_ObjectPosition* GameObject::getObjPosition() { return nullptr; }
// MCX.EXE 2.99.7.2601 @ 0x0064e940 ?damageObject@GameObject@@UAEXM@Z (GameObject::damageObject)
void GameObject::damageObject(float) {}
// MCX.EXE 2.99.7.2601 @ 0x0064e950 ?getAlignment@GameObject@@UAEJXZ (GameObject::getAlignment)
int32_t GameObject::getAlignment() { return alignment; }
// MCX.EXE 2.99.7.2601 @ 0x0064e960 ?setExplDmg@GameObject@@UAEXM@Z (GameObject::setExplDmg)
void GameObject::setExplDmg(float) {}
// MCX.EXE 2.99.7.2601 @ 0x0064e970 ?setExplRad@GameObject@@UAEXM@Z (GameObject::setExplRad)
void GameObject::setExplRad(float) {}
// MCX.EXE 2.99.7.2601 @ 0x0064e980 ?getExplDmg@GameObject@@UAEMXZ (GameObject::getExplDmg)
float GameObject::getExplDmg() { return 0.0f; }
// MCX.EXE 2.99.7.2601 @ 0x0064e990 ?setSalvage@GameObject@@UAEXPAVSalvageItem@@@Z (GameObject::setSalvage)
void GameObject::setSalvage(SalvageItem*) {}
// MCX.EXE 2.99.7.2601 @ 0x0064e9a0 ?getSalvage@GameObject@@UAEPAVSalvageItem@@XZ (GameObject::getSalvage)
SalvageItem* GameObject::getSalvage() { return nullptr; }
// MCX.EXE 2.99.7.2601 @ 0x0064e9b0 ?getWindowsVisible@GameObject@@UAEJXZ (GameObject::getWindowsVisible)
int32_t GameObject::getWindowsVisible() { return 0; }
// MCX.EXE 2.99.7.2601 @ 0x0064e9c0 ?isRevealed@GameObject@@UAEHXZ (GameObject::isRevealed)
int32_t GameObject::isRevealed() { return 0; }

// MCX.EXE 2.99.7.2601 @ 0x00665550 ?getCaptureBlocker@GameObject@@UAEPAV1@J@Z (GameObject::getCaptureBlocker)
// The first mech or vehicle (classes 2, 3, 4, 8) of the other side within BlockCaptureRange of this object that
// has weapons (a mover's +0x119), isn't destroyed or disabled and is awake: alignment 1 looks through the Clan's list
// and skips Marines (isMarine); any other looks through the Inner Sphere's, Marines included.
GameObject* GameObject::getCaptureBlocker(int32_t forAlignment) {
  ObjectQueueNode* list = forAlignment == 1 ? clanMechList : innerSphereMechList;
  for (BaseObject* b = list->head; b != nullptr; b = b->queueNext) {
    auto* mover = static_cast<GameObject*>(b);
    const int32_t cls = mover->objectClass;
    if (cls != 2 && cls != 3 && cls != 4 && cls != 8) continue;
    if (forAlignment == 1 && mover->isMarine() != 0) continue;
    if (static_cast<Mover*>(mover)->numWeapons == 0) continue;  // +0x119
    const vector_3d there = mover->getPosition();
    if (distanceFrom(there) < BlockCaptureRange && mover->isDestroyed() == 0 && mover->isDisabled() == 0 &&
        mover->getAwake() != 0)
      return mover;
  }
  return nullptr;
}

namespace {
// The map tile under a position (worldToMapPos's), and its word. FIX (A): none outside the map's memory.
uint32_t* tileWordUnder(const vector_3d& at) {
  int32_t tileRow, tileCol, cellRow, cellCol;
  GameMap->worldToMapPos(at, tileRow, tileCol, cellRow, cellCol);
  const int64_t i = int64_t(GameMap->width) * tileRow + tileCol;
  if (GameMap->map == nullptr || i < 0 || i >= int64_t(GameMap->width) * GameMap->height) return nullptr;
  return &GameMap->map[i].word0;
}
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x006656c0 ?clearLineOfFire@GameObject@@UAEXXZ (GameObject::clearLineOfFire)
// The 9 movement cells' line-of-fire bits (15, 17, ... 31) of the tile under the object saved in objCellArray, then
// each set (so its own cells don't block a shot). restoreLineOfFire puts them back.
void GameObject::clearLineOfFire() {
  uint32_t* const at = tileWordUnder(position);
  if (at == nullptr) return;  // FIX (A)
  uint32_t& word = *at;
  for (int32_t k = 0; k < 9; ++k) {
    const uint32_t shift = uint32_t(2 * k);
    const uint32_t mask = 0x8000u << shift;
    objCellArray[k] = int32_t((word & mask) >> (shift + 0xf));
    word = (~mask & word) | (1u << (shift + 0xf));
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00665760 ?restoreLineOfFire@GameObject@@UAEXXZ (GameObject::restoreLineOfFire)
void GameObject::restoreLineOfFire() {
  uint32_t* const at = tileWordUnder(position);
  if (at == nullptr) return;  // FIX (A)
  uint32_t& word = *at;
  for (int32_t k = 0; k < 9; ++k) {
    const uint32_t shift = uint32_t(2 * k);
    word = (uint32_t(objCellArray[k]) << (shift + 0xf)) | (~(0x8000u << shift) & word);
  }
}

// MCX.EXE 2.99.7.2601 @ 0x0064e9d0 ?getCurCV@GameObject@@UAEJXZ (GameObject::getCurCV)
int32_t GameObject::getCurCV() { return 0; }
// MCX.EXE 2.99.7.2601 @ 0x0064e9e0 ?getMaxCV@GameObject@@UAEJXZ (GameObject::getMaxCV)
int32_t GameObject::getMaxCV() { return 0; }
// MCX.EXE 2.99.7.2601 @ 0x0064e9f0 ?setCurCV@GameObject@@UAEXJ@Z (GameObject::setCurCV)
void GameObject::setCurCV(int32_t) {}
// MCX.EXE 2.99.7.2601 @ 0x0064ea00 ?isMarine@GameObject@@UAEHXZ (GameObject::isMarine)
int32_t GameObject::isMarine() { return 0; }
// MCX.EXE 2.99.7.2601 @ 0x0064ea10 ?getRefitPoints@GameObject@@UAEMXZ (GameObject::getRefitPoints)
float GameObject::getRefitPoints() { return 0.0f; }
// MCX.EXE 2.99.7.2601 @ 0x0064ea20 ?burnRefitPoints@GameObject@@UAEHM@Z (GameObject::burnRefitPoints)
int32_t GameObject::burnRefitPoints(float) { return 0; }
// MCX.EXE 2.99.7.2601 @ 0x0064ea30 ?incrementAttackers@GameObject@@UAEXXZ (GameObject::incrementAttackers)
void GameObject::incrementAttackers() {}
// MCX.EXE 2.99.7.2601 @ 0x0064ea40 ?decrementAttackers@GameObject@@UAEXXZ (GameObject::decrementAttackers)
void GameObject::decrementAttackers() {}
// MCX.EXE 2.99.7.2601 @ 0x0064ea50 ?getNumAttackers@GameObject@@UAEJXZ (GameObject::getNumAttackers)
int32_t GameObject::getNumAttackers() { return 0; }

// ---- BigGameObject

// The original's constructor is inlined in each subclass's: BigGameObject::init's values.
BigGameObject::BigGameObject() { objectClass = 10; }

// MCX.EXE 2.99.7.2601 @ 0x0064ee70 ??_GBigGameObject@@UAEPAXI@Z (BigGameObject's scalar deleting destructor)
BigGameObject::~BigGameObject() { BigGameObject::destroy(); }

// MCX.EXE 2.99.7.2601 @ 0x00664670 ?init@BigGameObject@@UAEJPAVObjectType@@@Z (BigGameObject::init)
// Not GameObject's: the alignment stays.
int32_t BigGameObject::init(ObjectType* type) {
  objectClass = 10;
  objectType = type;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0064eaa0 ?init@BigGameObject@@UAEXXZ (BigGameObject::init)
void BigGameObject::init() {
  objectClass = 10;
  field08 = 0;
  queueNext = nullptr;
  partId = -1;
  objectType = nullptr;
  tonnage = 0;
  field7c = 0;
  position = {0.0f, 0.0f, 0.0f};
  objPosition = nullptr;
  team = nullptr;
  potentialContact = nullptr;
  collisionFreeFrom = nullptr;
  collisionFreeTime = 0;
  status = 0;
  damage = 0;
  flags = 5;
  alignment = 0;
  selected = 0;
  field2c = 0;
  screenPos = {0.0f, 0.0f};
  windowsVisible = 0;
  maxCV = 0;
  curCV = 0;
  field24 = 0;
  explDmg = 0;
  explRad = 0;
  salvage = nullptr;
  field78 = 0;
  numAttackers = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006650a0 ?destroy@BigGameObject@@UAEXXZ (BigGameObject::destroy)
// Its salvage let go, its contact and its place in the object map taken away.
void BigGameObject::destroy() {
  while (salvage != nullptr) {
    SalvageItem* next = salvage->next;
    delete salvage;
    salvage = next;
  }
  // FIX (A): no contact manager (only in tests; the original calls through address 0).
  if (potentialContact != nullptr && potentialContactManager != nullptr) potentialContactManager->remove(potentialContact);
  if (objPosition != nullptr && gameObjectHooks.removeFromObjectMap) gameObjectHooks.removeFromObjectMap(this);
}

// MCX.EXE 2.99.7.2601 @ 0x00664690 ?kill@BigGameObject@@UAEJXZ (BigGameObject::kill)
// Its type's explosion made where it is, moving as it moved; then the object it becomes when destroyed, where it is,
// as it moved and facing as it faced; each put on objectList. 0xbeaddead.
int32_t BigGameObject::kill() {
  // FIX (A): with no type the original read two uninitialized stack words as the types to make; none here.
  int32_t explosion = -1, destroyed = -1;
  if (ObjectType* type = getObjectType()) {
    explosion = type->explosionObject;
    destroyed = type->destroyedObject;
  }
  if (explosion != -1) {
    // FIX (A): a full heap's null object, which the original called through, is left alone.
    if (GameObject* made = createObject(explosion)) {
      made->setPosition(getPosition());
      made->setVelocity(getVelocity());
      addToFirstList(made);
    }
  }
  if (destroyed != -1) {
    if (GameObject* made = createObject(destroyed)) {
      made->setPosition(getPosition());
      made->setVelocity(getVelocity());
      made->setFrame(getFrame());
      addToFirstList(made);
    }
  }
  return int32_t(0xbeaddead);
}

// MCX.EXE 2.99.7.2601 @ 0x0064eb10 ?update@BigGameObject@@UAEJXZ (BigGameObject::update)
int32_t BigGameObject::update() { return 0; }
// MCX.EXE 2.99.7.2601 @ 0x0064eb20 ?render@BigGameObject@@UAEXXZ (BigGameObject::render)
void BigGameObject::render() {}
// MCX.EXE 2.99.7.2601 @ 0x0064edc0 ?getUseMe@BigGameObject@@UAEHXZ (BigGameObject::getUseMe)
int32_t BigGameObject::getUseMe() { return (flags & 4) >> 2; }
// MCX.EXE 2.99.7.2601 @ 0x0064ed50 ?setAwake@BigGameObject@@UAEXH@Z (BigGameObject::setAwake)
void BigGameObject::setAwake(int32_t awake) {
  flags &= 0xfe;
  if (awake != 0) flags |= 1;
}
// MCX.EXE 2.99.7.2601 @ 0x0064eb50 ?init@BigGameObject@@UAEJPAVFitIniFile@@@Z (BigGameObject::init)
int32_t BigGameObject::init(FitIniFile*) { return 0; }

// MCX.EXE 2.99.7.2601 @ 0x00665380 ?onScreen@BigGameObject@@UAEHXZ (BigGameObject::onScreen)
// Where camera 1 projects the object (as Camera::render's circle), kept in screenPos; 1, and the turn noted in
// windowsVisible, when it's inside the camera's view.
int32_t BigGameObject::onScreen() {
  Camera* camera = cameraList ? cameraList->findCameraFromIDNumber(1) : nullptr;
  if (camera == nullptr || camera->active == 0) return 0;
  const float zScale = camera->cameraScale == 1 ? 0.5f : 1.0f;
  const float scale = camera->cameraScale == 1 ? 0.5f : 1.0f;
  const float dx = float(double(position.x - camera->position.x) * scale);
  const float dy = float(double(position.y - camera->position.y) * scale);
  const float x = float(double(dx) * camera->projCos + double(dy) * camera->projCos + camera->halfWidth);
  screenPos.x = x;
  const float y = float(double(dx) * camera->projSin + camera->halfHeight - double(dy) * camera->projSin -
                        double(scale) * double(float(zScale * position.z - camera->position.z)));  // 0x665424
  screenPos.y = y;
  if (x >= 0.0f && y >= 0.0f && x <= camera->width && y <= camera->height) {
    windowsVisible = events.turn;
    return 1;
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0064ec10 ?getTeam@BigGameObject@@UAEPAVTeam@@XZ (BigGameObject::getTeam)
Team* BigGameObject::getTeam() { return team; }
// MCX.EXE 2.99.7.2601 @ 0x0064ebf0 ?isPotentialContact@BigGameObject@@UAEHXZ (BigGameObject::isPotentialContact)
int32_t BigGameObject::isPotentialContact() { return potentialContact != nullptr; }

// MCX.EXE 2.99.7.2601 @ 0x00665190 ?setPotentialContact@BigGameObject@@UAEXJ@Z (BigGameObject::setPotentialContact)
// A contact made for the object's side (1 for alignment -1, 0 for 1, else 2) at that level, or the one it has moved
// there; level 0 takes it away (remove is asked even when it has none).
void BigGameObject::setPotentialContact(int32_t level) {
  const uint32_t side = alignment == -1 ? 1u : (alignment != 1 ? 2u : 0u);
  if (level != 0) {
    // FIX (A): no contact manager (only in tests; the original calls through address 0): no contact.
    if (potentialContactManager == nullptr) return;
    if (potentialContact == nullptr) potentialContact = potentialContactManager->add(int32_t(side), this, int8_t(level));
    else potentialContactManager->move(potentialContact, int32_t(side), int8_t(level));
    return;
  }
  if (potentialContactManager != nullptr) potentialContactManager->remove(potentialContact);  // FIX (A) as above
  potentialContact = nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x0064ec00 ?getPotentialContact@BigGameObject@@UAEPAU_PotentialContact@@XZ (BigGameObject::getPotentialContact)
_PotentialContact* BigGameObject::getPotentialContact() { return potentialContact; }

// MCX.EXE 2.99.7.2601 @ 0x00665200 ?updateContactStatus@BigGameObject@@UAEXPAVTeam@@@Z (BigGameObject::updateContactStatus)
void BigGameObject::updateContactStatus(Team* forTeam) {
  if (potentialContact != nullptr) potentialContact->updateStatus(forTeam);
}

// MCX.EXE 2.99.7.2601 @ 0x00665260 ?setContactTagged@BigGameObject@@UAEXJH@Z (BigGameObject::setContactTagged)
void BigGameObject::setContactTagged(int32_t teamId, int32_t tagged) {
  Assert(teamId > -1, 0xffffffff, " Bad Team Id ");
  _PotentialContact* contact = potentialContact;
  Assert(contact != nullptr, 0xffffffff, " Is Not Potential Contact ");
  if (contact != nullptr) contact->tagged[teamId] = uint8_t(tagged);
}

// MCX.EXE 2.99.7.2601 @ 0x006652b0 ?getContactTagged@BigGameObject@@UAEHJ@Z (BigGameObject::getContactTagged)
int32_t BigGameObject::getContactTagged(int32_t teamId) {
  Assert(teamId > -1, 0xffffffff, " Bad Team Id ");
  return potentialContact != nullptr ? potentialContact->tagged[teamId] : 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00665340 ?getContactType@BigGameObject@@UAEJJ@Z (BigGameObject::getContactType)
int32_t BigGameObject::getContactType(int32_t teamId) {
  Assert(teamId > -1, 0xffffffff, " Bad Team Id ");
  return potentialContact != nullptr ? potentialContact->contactType[teamId] : 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006652f0 ?getContactType@BigGameObject@@UAEJJAAH@Z (BigGameObject::getContactType)
int32_t BigGameObject::getContactType(int32_t teamId, int32_t& tagged) {
  Assert(teamId > -1, 0xffffffff, " Bad Team Id ");
  if (potentialContact == nullptr) return 0;
  tagged = potentialContact->tagged[teamId];
  return potentialContact->contactType[teamId];
}

// MCX.EXE 2.99.7.2601 @ 0x0064eb30 ?getScreenPos@BigGameObject@@UAE?AVvector_2d@@J@Z (BigGameObject::getScreenPos)
vector_2d BigGameObject::getScreenPos(int32_t) { return screenPos; }
// MCX.EXE 2.99.7.2601 @ 0x0064ec50 ?getDamage@BigGameObject@@UAEMXZ (BigGameObject::getDamage)
float BigGameObject::getDamage() { return damage; }
// MCX.EXE 2.99.7.2601 @ 0x0064ec60 ?setDamage@BigGameObject@@UAEXM@Z (BigGameObject::setDamage)
void BigGameObject::setDamage(float newDamage) { damage = newDamage; }

// MCX.EXE 2.99.7.2601 @ 0x00665160 ?setAlignment@BigGameObject@@UAEXJ@Z (BigGameObject::setAlignment)
// A contact is made again for the new side, at its old level (setPotentialContact, through the vtable).
void BigGameObject::setAlignment(int32_t newAlignment) {
  alignment = newAlignment;
  if (potentialContact != nullptr) setPotentialContact(potentialContact->level);
}

// MCX.EXE 2.99.7.2601 @ 0x0064ed20 ?setCommanderId@BigGameObject@@UAEXJ@Z (BigGameObject::setCommanderId)
void BigGameObject::setCommanderId(int32_t) {}
// MCX.EXE 2.99.7.2601 @ 0x0064ed30 ?getCommanderId@BigGameObject@@UAEJXZ (BigGameObject::getCommanderId)
int32_t BigGameObject::getCommanderId() { return -1; }

// MCX.EXE 2.99.7.2601 @ 0x006650f0 ?write@BigGameObject@@UAEJPAVFile@@@Z (BigGameObject::write)
// The tonnage's bytes, the status, the damage truncated (crt_ftol), captured as a byte, the explosion's radius and
// damage's bytes.
int32_t BigGameObject::write(File* file) {
  file->write(reinterpret_cast<const uint8_t*>(&tonnage), 4);
  file->writeLong(status);
  file->writeLong(crt_ftol(damage));
  file->writeByte(isCaptured() != 0);
  file->write(reinterpret_cast<const uint8_t*>(&explRad), 4);
  file->write(reinterpret_cast<const uint8_t*>(&explDmg), 4);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0064ece0 ?isBuilding@BigGameObject@@UAEHXZ (BigGameObject::isBuilding)
int32_t BigGameObject::isBuilding() { return objectClass == 0x10 || objectClass == 0x1b; }

// MCX.EXE 2.99.7.2601 @ 0x006654e0 ?getMechClass@BigGameObject@@UAE?AW4MechClass@@XZ (BigGameObject::getMechClass)
// A mech's (class 2) by its tonnage against MechClassWeights: under 35 light, under 55 medium, under 75 heavy, else
// assault.
MechClass BigGameObject::getMechClass() {
  if (objectClass != 2) return MECH_CLASS_NONE;
  if (!(tonnage >= MechClassWeights[1])) return MECH_CLASS_LIGHT;  // 0x6654f2 (x87 C0)
  if (!(tonnage >= MechClassWeights[2])) return MECH_CLASS_MEDIUM;
  return !(tonnage >= MechClassWeights[3]) ? MECH_CLASS_HEAVY : MECH_CLASS_ASSAULT;
}

// MCX.EXE 2.99.7.2601 @ 0x0064ed00 ?inTransport@BigGameObject@@UAEHXZ (BigGameObject::inTransport)
int32_t BigGameObject::inTransport() { return 0; }
// MCX.EXE 2.99.7.2601 @ 0x0064ed10 ?isCaptureable@BigGameObject@@UAEHXZ (BigGameObject::isCaptureable)
int32_t BigGameObject::isCaptureable() { return 0; }
// MCX.EXE 2.99.7.2601 @ 0x0064ed40 ?isPrison@BigGameObject@@UAEHXZ (BigGameObject::isPrison)
int32_t BigGameObject::isPrison() { return 0; }
// MCX.EXE 2.99.7.2601 @ 0x0064ed70 ?getAwake@BigGameObject@@UAEHXZ (BigGameObject::getAwake)
int32_t BigGameObject::getAwake() { return flags & 1; }
// MCX.EXE 2.99.7.2601 @ 0x0064eda0 ?getExists@BigGameObject@@UAEHXZ (BigGameObject::getExists)
int32_t BigGameObject::getExists() { return (flags >> 1) & 1; }
// MCX.EXE 2.99.7.2601 @ 0x0064edb0 ?getExistsAndAwake@BigGameObject@@UAEHXZ (BigGameObject::getExistsAndAwake)
int32_t BigGameObject::getExistsAndAwake() { return (flags & 3) == 3; }
// MCX.EXE 2.99.7.2601 @ 0x0064edd0 ?setUseMe@BigGameObject@@UAEXH@Z (BigGameObject::setUseMe)
void BigGameObject::setUseMe(int32_t useMe) {
  flags &= 0xfb;
  if (useMe != 0) flags |= 4;
}
// MCX.EXE 2.99.7.2601 @ 0x0064ed80 ?setExists@BigGameObject@@UAEXH@Z (BigGameObject::setExists)
void BigGameObject::setExists(int32_t exists) {
  flags &= 0xfd;
  if (exists != 0) flags |= 2;
}
// MCX.EXE 2.99.7.2601 @ 0x0064ecb0 ?setCaptured@BigGameObject@@UAEXXZ (BigGameObject::setCaptured)
void BigGameObject::setCaptured() { flags |= 8; }
// MCX.EXE 2.99.7.2601 @ 0x0064ecc0 ?clearCaptured@BigGameObject@@UAEXXZ (BigGameObject::clearCaptured)
void BigGameObject::clearCaptured() { flags &= 0xf7; }
// MCX.EXE 2.99.7.2601 @ 0x0064ecd0 ?isCaptured@BigGameObject@@UAEHXZ (BigGameObject::isCaptured)
int32_t BigGameObject::isCaptured() { return (flags & 8) >> 3; }
// MCX.EXE 2.99.7.2601 @ 0x0064eb70 ?setTonnage@BigGameObject@@UAEXM@Z (BigGameObject::setTonnage)
void BigGameObject::setTonnage(float tons) { tonnage = tons; }
// MCX.EXE 2.99.7.2601 @ 0x0064eb80 ?getTonnage@BigGameObject@@UAEMXZ (BigGameObject::getTonnage)
float BigGameObject::getTonnage() { return tonnage; }
// MCX.EXE 2.99.7.2601 @ 0x0064eb90 ?setCollisionFreeFrom@BigGameObject@@UAEXPAVGameObject@@@Z (BigGameObject::setCollisionFreeFrom)
void BigGameObject::setCollisionFreeFrom(GameObject* object) { collisionFreeFrom = object; }
// MCX.EXE 2.99.7.2601 @ 0x0064eba0 ?getCollisionFreeFrom@BigGameObject@@UAEPAVGameObject@@XZ (BigGameObject::getCollisionFreeFrom)
GameObject* BigGameObject::getCollisionFreeFrom() { return collisionFreeFrom; }
// MCX.EXE 2.99.7.2601 @ 0x0064ebb0 ?setCollisionFreeTime@BigGameObject@@UAEXM@Z (BigGameObject::setCollisionFreeTime)
void BigGameObject::setCollisionFreeTime(float time) { collisionFreeTime = time; }
// MCX.EXE 2.99.7.2601 @ 0x0064ebc0 ?getCollisionFreeTime@BigGameObject@@UAEMXZ (BigGameObject::getCollisionFreeTime)
float BigGameObject::getCollisionFreeTime() { return collisionFreeTime; }
// MCX.EXE 2.99.7.2601 @ 0x0064ebd0 ?setObjPosition@BigGameObject@@UAEXPAU_ObjectPosition@@@Z (BigGameObject::setObjPosition)
void BigGameObject::setObjPosition(_ObjectPosition* newPosition) { objPosition = newPosition; }
// MCX.EXE 2.99.7.2601 @ 0x0064ebe0 ?getObjPosition@BigGameObject@@UAEPAU_ObjectPosition@@XZ (BigGameObject::getObjPosition)
_ObjectPosition* BigGameObject::getObjPosition() { return objPosition; }
// MCX.EXE 2.99.7.2601 @ 0x0064ec70 ?damageObject@BigGameObject@@UAEXM@Z (BigGameObject::damageObject)
void BigGameObject::damageObject(float dmg) { damage = dmg + damage; }
// MCX.EXE 2.99.7.2601 @ 0x0064ec80 ?setExplDmg@BigGameObject@@UAEXM@Z (BigGameObject::setExplDmg)
void BigGameObject::setExplDmg(float dmg) { explDmg = dmg; }
// MCX.EXE 2.99.7.2601 @ 0x0064ec90 ?setExplRad@BigGameObject@@UAEXM@Z (BigGameObject::setExplRad)
void BigGameObject::setExplRad(float rad) { explRad = rad; }
// MCX.EXE 2.99.7.2601 @ 0x0064eca0 ?getExplDmg@BigGameObject@@UAEMXZ (BigGameObject::getExplDmg)
float BigGameObject::getExplDmg() { return explDmg; }
// MCX.EXE 2.99.7.2601 @ 0x0064ec30 ?setSalvage@BigGameObject@@UAEXPAVSalvageItem@@@Z (BigGameObject::setSalvage)
void BigGameObject::setSalvage(SalvageItem* items) { salvage = items; }
// MCX.EXE 2.99.7.2601 @ 0x0064ec40 ?getSalvage@BigGameObject@@UAEPAVSalvageItem@@XZ (BigGameObject::getSalvage)
SalvageItem* BigGameObject::getSalvage() { return salvage; }
// MCX.EXE 2.99.7.2601 @ 0x0064eb60 ?getWindowsVisible@BigGameObject@@UAEJXZ (BigGameObject::getWindowsVisible)
int32_t BigGameObject::getWindowsVisible() { return windowsVisible; }
// MCX.EXE 2.99.7.2601 @ 0x0064edf0 ?getCurCV@BigGameObject@@UAEJXZ (BigGameObject::getCurCV)
int32_t BigGameObject::getCurCV() { return curCV; }
// MCX.EXE 2.99.7.2601 @ 0x0064ee00 ?getMaxCV@BigGameObject@@UAEJXZ (BigGameObject::getMaxCV)
int32_t BigGameObject::getMaxCV() { return maxCV; }
// MCX.EXE 2.99.7.2601 @ 0x0064ee10 ?setCurCV@BigGameObject@@UAEXJ@Z (BigGameObject::setCurCV)
void BigGameObject::setCurCV(int32_t cv) { curCV = cv; }
// MCX.EXE 2.99.7.2601 @ 0x0064ee20 ?incrementAttackers@BigGameObject@@UAEXXZ (BigGameObject::incrementAttackers)
void BigGameObject::incrementAttackers() { numAttackers++; }
// MCX.EXE 2.99.7.2601 @ 0x0064ee30 ?decrementAttackers@BigGameObject@@UAEXXZ (BigGameObject::decrementAttackers)
void BigGameObject::decrementAttackers() {
  const int32_t was = numAttackers;
  Assert(was > 0, 0, nullptr);
  numAttackers = was - 1;
}
// MCX.EXE 2.99.7.2601 @ 0x0064ee60 ?getNumAttackers@BigGameObject@@UAEJXZ (BigGameObject::getNumAttackers)
int32_t BigGameObject::getNumAttackers() { return numAttackers; }
// MCX.EXE 2.99.7.2601 @ 0x0064ec20 ?setTeam@BigGameObject@@UAEJPAVTeam@@@Z (BigGameObject::setTeam)
int32_t BigGameObject::setTeam(Team* newTeam) {
  team = newTeam;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00665220 ?getContactCount@BigGameObject@@UAEJJ@Z (BigGameObject::getContactCount)
int32_t BigGameObject::getContactCount(int32_t teamId) {
  Assert(teamId > -1, 0xffffffff, " Bad Team Id ");
  return potentialContact != nullptr ? potentialContact->contactCount[teamId] : 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00665530 ?getVitalInfo@BigGameObject@@UAEJPAX@Z (BigGameObject::getVitalInfo)
// Asks isCaptured when given somewhere to write, writes nothing; 0x19.
int32_t BigGameObject::getVitalInfo(void* info) {
  if (info != nullptr) isCaptured();
  return 0x19;
}

// ---- What several objects' functions do inline

void addToFirstList(GameObject* object) {
  if (objectList == nullptr) return;
  ObjectQueueNode* list = objectList->head;
  if (list == nullptr || object == nullptr) return;
  object->queueNext = nullptr;
  if (list->tail == nullptr) {
    list->tail = object;
    list->head = object;
  } else {
    list->tail->queueNext = object;
    list->tail = object;
  }
}

Camera* projectOnScreen(BigGameObject* object) {
  Camera* camera = cameraList ? cameraList->findCameraFromIDNumber(1) : nullptr;
  if (camera == nullptr || camera->active == 0) return nullptr;
  // FIX (A): with no terrain the original used two uninitialized stack vectors; 0 here.
  vector_2d at100{}, at50{};
  if (land != nullptr) land->projectTerrain(object->position, at100, at50);
  if (camera->cameraScale == 1) {
    object->screenPos.x = float(double(at50.x) - camera->screen50.x + camera->halfWidth);
    object->screenPos.y = float(double(at50.y) - camera->screen50.y + camera->halfHeight);
  } else {
    object->screenPos.x = float(double(at100.x) - camera->screen100.x + camera->halfWidth);
    object->screenPos.y = float(double(at100.y) - camera->screen100.y + camera->halfHeight);
  }
  return camera;
}

void checkBlockObjects(GameObject* object, int32_t block, void (*detect)(GameObject* object, GameObject* other)) {
  const int32_t start = block - Terrain::blocksMapSide - 1;
  const int32_t rows[3] = {start, start + Terrain::blocksMapSide, start + 2 * Terrain::blocksMapSide};
  checkBlockRows(object, rows, detect);
}

void checkBlockRows(GameObject* object, const int32_t rowStarts[3],
                    void (*detect)(GameObject* object, GameObject* other)) {
  for (int32_t row = 0; row < 3; row++) {
    int32_t current = rowStarts[row];
    for (int32_t col = 0; col < 3; col++, current++) {
      for (const char* format : {"TBlk%d", "RBlk%d"}) {
        char name[32];
        std::snprintf(name, sizeof name, format, current);
        ObjectQueueNode* list = objectList != nullptr ? objectList->findList(name) : nullptr;
        if (list == nullptr) continue;
        BaseObject* other = list->head;
        while (other != nullptr) {
          if (other->getObjectType() == nullptr) {
            // A list object with no type: the original never steps on, and the game hangs here. Play can't make
            // one (every block-list object comes from createObject, with its type). FIX (bug): step on.
            if (mcfix::bugFixes()) other = other->queueNext;
            continue;
          }
          const int32_t cls = other->objectClass;
          if (cls == 0x10 || cls == 0x15 || cls == 0x16 || cls == 0x18 || cls == 0x1b || cls == 0x1c) {
            int32_t b = -1, v = -1;
            other->getBlockAndVertexNumber(b, v);
          }
          if (detect != nullptr) detect(object, static_cast<GameObject*>(other));
          other = other->queueNext;
        }
      }
    }
  }
}
