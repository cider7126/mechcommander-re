// The original's L:\mcx\Object\gate.cpp: gates and their type. docs/gates.md.
#include "Object/gate.h"

#include "Appear/apprtype.h"
#include "Camera/camera.h"
#include "Lib/Heap.h"
#include "Lib/Inifile.h"
#include "Object/bldng.h"
#include "Object/fire.h"
#include "Object/mover.h"
#include "Object/object.h"
#include "Object/objevnt.h"
#include "Object/terrobj.h"
#include "Object/wchunk.h"
#include "Sound/soundsys.h"
#include "ai/move.h"
#include "crt/ftol.h"
#include "gui/events.h"
#include "network/multplyr.h"
#include "sprite/puactor.h"


namespace {

int32_t multiplayer() { return inNetworkGame() ? 1 : 0; }
int32_t multiplayerServer() { return isNetworkServer() ? 1 : 0; }

int32_t gateKind(int32_t typeNum) {
  switch (typeNum) {
    case 0x284: case 0x287: case 0x2b2: case 0x2b3: case 0x403: case 0x405: return 1;
    case 0x285: case 0x286: case 0x2b4: case 0x2b5: case 0x404: case 0x406: return 2;
    default: return 0;
  }
}

// FIX (A): no map, or a vertex off it: none; the original read and wrote past the map's cells.
MapTile* gateTile(int32_t block, int32_t vertex) {
  if (GameMap == nullptr || GameMap->map == nullptr) return nullptr;
  const int32_t row = vertexRow(block, vertex), col = vertexCol(block, vertex);
  if (row < 0 || row >= GameMap->height || col < 0 || col >= GameMap->width) return nullptr;
  return &GameMap->map[GameMap->width * row + col];
}

void setGateTile(MapTile* tile, uint32_t overlay, uint32_t seeAcross, uint32_t passable) {
  if (tile == nullptr) return;
  tile->word1 = (tile->word1 & ~0x7fu) | overlay;
  for (int32_t shift = 0; shift < 0x12; shift += 2) {
    tile->word0 = (seeAcross << (shift + 0xf)) | (~(0x8000u << shift) & tile->word0);
    tile->word0 = (~(0x4000u << shift) & tile->word0) | (passable << (shift + 0xe));
  }
}

}


// MCX.EXE 2.99.7.2601 @ 0x00667020 ?init@Gate@@UAEJPAVObjectType@@@Z (Gate::init)
int32_t Gate::init(ObjectType* type) {
  int32_t result = GameObject::init(type);
  if (result != 0) return result;
  justCreated = 1;
  AppearanceType* appType =
      appearanceTypeList != nullptr ? appearanceTypeList->getAppearance(uint32_t(type->appearanceType), 0) : nullptr;
  if (appType == nullptr) return int32_t(0xdcdc0007);
  appearance = new PUAppearance;
  if (appearance == nullptr) return int32_t(0xfffd0001);
  if ((appType->appearanceNum & 0xff000000u) != 0x9000000u) return int32_t(0xfffd000a);
  result = appearance->init(appType, this);
  if (result != 0) return result;
  auto* own = static_cast<GateType*>(objectType);
  objectClass = 0x1f;
  destroyed = 0;
  alignment = -1;
  if (own->openRadius != 0.0f) own->extentRadius = own->openRadius;
  if (own->extentRadius > 0.0f) field24 = 1;
  explDmg = own->explosionDamage;
  explRad = own->explosionRadius;
  name = buildingNameCopy(own->buildingName);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00666fe0 ?destroy@Gate@@UAEXXZ (Gate::destroy)
void Gate::destroy() {
  delete appearance;
  appearance = nullptr;
  systemHeapFree(name);
  name = nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x006658f0 ?setTerrainPosition@Gate@@UAEXAAVvector_2d@@0@Z (Gate::setTerrainPosition)
void Gate::setTerrainPosition(const vector_2d& offset, const vector_2d& place) {
  pixelOffsetX = crt_ftol(offset.x);
  pixelOffsetY = crt_ftol(offset.y);
  auto* type = static_cast<GateType*>(objectType);
  if (type->basePixelOffsetX != 0 || type->basePixelOffsetY != 0) {
    pixelOffsetX = type->basePixelOffsetX;
    pixelOffsetY = type->basePixelOffsetY;
  }
  vertexNumber = crt_ftol(place.x);
  blockNumber = crt_ftol(place.y);
}

// MCX.EXE 2.99.7.2601 @ 0x00665d00 ?isVisible@Gate@@QAEHPAVCamera@@@Z (Gate::isVisible)
int32_t Gate::isVisible(Camera* camera) {
  if (camera == nullptr || camera->active == 0) return 0;
  int32_t visible = camera->vertexProject(blockNumber, vertexNumber, screenPos);
  if (appearance != nullptr) visible = appearance->recalcBounds(camera);
  if (visible == 0) return 0;
  windowsVisible = events.turn;
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x00665d70 ?update@Gate@@UAEJXZ (Gate::update)
int32_t Gate::update() {
  if (justCreated != 0) {
    justCreated = 0;
    placeOnVertex(position, blockNumber, vertexNumber, float(pixelOffsetX), double(pixelOffsetY));
    mapVertex(blockNumber, vertexNumber, tileCol, tileRow, tileX, tileY, tileElevation, " tbldg MapTile Out of Bounds ");
    if (appearance != nullptr) {  // FIX (A): no appearance: the original wrote through 0
      appearance->field08 = 1;
      appearance->update();
      appearance->recalcBounds(eye);
    }
  }
  if (destroyed == 0) {
    openGate();
    offender = nullptr;
  }
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x00666060 ?blowAnyOffendingObject@Gate@@QAEXXZ (Gate::blowAnyOffendingObject)
void Gate::blowAnyOffendingObject() {
  if (multiplayer() && !multiplayerServer()) return;
  if (offender == nullptr) return;
  const vector_3d them = offender->getPosition();
  const vector_3d me = getPosition();
  const float dx = me.x - them.x;
  const float dy = me.y - them.y;
  GameObject* unit = offender;
  const double reach = double(static_cast<GateType*>(objectType)->littleExtent) + unit->getObjectType()->extentRadius;
  if (!(double(dy) * dy + double(dx) * dx < reach * reach)) return;
  _WeaponShotInfo shot;
  shot.init(nullptr, -3, 250.0f, 0, 0.0f);
  for (int32_t i = 0; i < 10; ++i) {
    shot.hitLocation = unit->calcHitLocation(nullptr, -1, 4, 0);
    unit->handleWeaponHit(&shot, multiplayer());
  }
  const int32_t level = int32_t(static_cast<GateType*>(objectType)->dmgLevel) + 5;
  shot.init(nullptr, -3, float(level), 0, 0.0f);
  handleWeaponHit(&shot, multiplayer());
}

// MCX.EXE 2.99.7.2601 @ 0x00666180 ?openGate@Gate@@QAEXXZ (Gate::openGate)
void Gate::openGate() {
  if (destroyed != 0) return;
  const int32_t was = closed != 0 ? 1 : 0, wasOpen = open;
  int32_t mode = 0;
  bool canBlow = true;
  if (lockedClosed == 0 && events.forceGatesClosed == 0) {
    if (lockedOpen == 0 && alignment != 0) {
      mode = wantOpen;
    } else {
      mode = 1;
      canBlow = false;
    }
  }
  // FIX (A): no appearance: no state (left as it was); the original called through 0.
  const int32_t state = appearance != nullptr ? appearance->setCombatMode(mode) : -1;
  if (state == 2) {
    open = 1, opening = 0, closing = 0, closed = 0;
  } else if (state == 1) {
    if (was != 0 && soundSystem != nullptr)  // FIX (A): no sound system
      soundSystem->playDigitalSample(0x2a, 1, this, 0, 0);
    opening = 1, open = 0, closing = 0, closed = 0;
  } else if (state == 3) {
    if (wasOpen != 0 && soundSystem != nullptr) soundSystem->playDigitalSample(0x2d, 1, this, 0, 0);
    closing = 1, open = 0, opening = 0, closed = 0;
  } else if (state == 0) {
    closed = 1, open = 0, opening = 0, closing = 0;
    if (canBlow) blowAnyOffendingObject();
  }
  const int32_t kind = gateKind(getObjectType()->objTypeNum);
  if (kind != 0) {
    MapTile* tile = gateTile(blockNumber, vertexNumber);
    if (open != 0) {
      const bool sided = alignment != 1 && alignment != 0;
      setGateTile(tile, kind == 1 ? (sided ? 0x45 : 0x49) : (sided ? 0x43 : 0x47), 1, 1);
    } else {
      const uint32_t overlay = kind == 1 ? (alignment == 1 ? 0x4a : 0x46) : (alignment == 1 ? 0x48 : 0x44);
      setGateTile(tile, overlay, static_cast<GateType*>(objectType)->blocksLineOfFire == 0 ? 1 : 0,
                  lockedClosed == 0 ? 1 : 0);
    }
  }
  wantOpen = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00666ac0 ?handleEvent@Gate@@UAEJPAVObjectEvent@@@Z (Gate::handleEvent)
// An interface event (type 0): 0x1c and 0x1d select it and let go, 0x1e and 0x1f set and clear field2c.
int32_t Gate::handleEvent(ObjectEvent* event) {
  if (event->type != 0) return 0;
  switch (event->value) {
    case 0x1c: selected = 1; break;
    case 0x1d: selected = 0; break;
    case 0x1e: field2c = 1; break;
    case 0x1f: field2c = 0; break;
    default: break;
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00666b20 ?lightOnFire@Gate@@QAEXM@Z (Gate::lightOnFire)
void Gate::lightOnFire(float time) {
  const int32_t effect = int32_t(static_cast<GateType*>(objectType)->blownEffectId);
  if (effect == -1) {
    _WeaponShotInfo shot;
    shot.init(nullptr, -1, 1.0f, 0, 0.0f);
    if (!multiplayer())
      handleWeaponHit(&shot, 0);
    else if (multiplayerServer())
      handleWeaponHit(&shot, 1);
    return;
  }
  if (fire == nullptr) makeBuildingFire(this, effect, fire, onFire, 0);
  if (fire != nullptr) {
    if (Fire* f = asFire(fire)) f->addTimeLeftToBurn(time);
    onFire = 1;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00666c10 ?isRevealed@Gate@@UAEHXZ (Gate::isRevealed)
int32_t Gate::isRevealed() {
  return seenCorners(vertexRow(blockNumber, vertexNumber), vertexCol(blockNumber, vertexNumber)) != 0 ? 1 : 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00666cf0 ?render@Gate@@UAEXXZ (Gate::render)
// Its appearance played on; on screen, hazed by its seen corners (the haze put in the appearance's +0x64, which its
void Gate::render() {
  if (justCreated != 0) return;
  if (appearance != nullptr) {
    appearance->field08 = isVisible(eye);
    appearance->update();
  }
  if (windowsVisible != events.turn) return;
  const int32_t corners = seenCorners(vertexRow(blockNumber, vertexNumber), vertexCol(blockNumber, vertexNumber));
  uint8_t* haze = cornerHaze(corners);
  if (appearance == nullptr) return;  // FIX (A): no appearance: the original wrote through 0
  appearance->hazeTable = haze;
  if (corners != 0) appearance->render(0);
  if (drawExtents == 0 || eye == nullptr) return;  // FIX (A): no camera
  float radius = objectType->extentRadius;
  if (eye->cameraScale == 1) radius = float(radius * 0.5f);
  drawExtentEllipse(position, vector_2d{radius, radius});
}

// MCX.EXE 2.99.7.2601 @ 0x00667240 ?handleWeaponHit@Gate@@UAEJPAU_WeaponShotInfo@@H@Z (Gate::handleWeaponHit)
int32_t Gate::handleWeaponHit(_WeaponShotInfo* shot, int32_t addMultiplayChunk) {
  if (shot == nullptr) return 0;
  if (addMultiplayChunk != 0) sendWeaponHitChunk(this, shot, 0);
  const float total = float(double(getDamage()) + shot->damage);
  setDamage(total);
  if (!(float(int32_t(static_cast<GateType*>(objectType)->dmgLevel)) > total)) destroyGate(0);  // 0x667288
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006672b0 ?destroyGate@Gate@@QAEXH@Z (Gate::destroyGate)
void Gate::destroyGate(int32_t quiet) {
  destroyed = 1;
  dying = 1;
  if (appearance != nullptr) {
    appearance->field08 = onScreen();
    appearance->update();
    appearance->setDestroyed();  // FIX (A): no appearance: the original called setDestroyed on 0
  }
  if (quiet == 0) {
    const int32_t kind = gateKind(getObjectType()->objTypeNum);
    if (kind != 0) {
      const uint32_t overlay = kind == 1 ? (alignment == 1 ? 0x49 : 0x45) : (alignment == 1 ? 0x47 : 0x43);
      setGateTile(gateTile(blockNumber, vertexNumber), overlay, 1, 1);
    }
  }
  open = 1, opening = 0, closing = 0, closed = 0;
  lockedOpen = 1;
  dying = 0;
  field24 = 0;
  status = 2;
  if (onFire != 0 || quiet != 0) return;
  auto* type = static_cast<GateType*>(objectType);
  if (int32_t(type->blownEffectId) == -1) {
    if (fire != nullptr)
      if (Fire* f = asFire(fire)) f->addTimeLeftToBurn(2.0f);
  } else {
    makeBuildingFire(this, int32_t(type->blownEffectId), fire, onFire, 1);
  }
  objectType->createExplosion(position, explDmg, explRad);
}


// MCX.EXE 2.99.7.2601 @ 0x006657f0 ?createInstance@GateType@@UAEPAVBaseObject@@XZ (GateType::createInstance)
GameObject* GateType::createInstance() {
  auto* object = new (0x100) Gate;
  if (object == nullptr) return nullptr;
  object->BaseObject::init();
  object->GameObject::init();
  object->BigGameObject::init();
  object->justCreated = 1;
  object->wantOpen = 1;
  object->closed = 1;
  object->appearance = nullptr;
  object->vertexNumber = 0;
  object->blockNumber = 0;
  object->field9c = 0;
  object->fieldA0 = 500000;
  object->onFire = 0;
  object->fire = nullptr;
  object->fieldD0 = 0;
  object->destroyed = 0;
  object->lockedOpen = 0;
  object->lockedClosed = 0;
  object->open = 0;
  object->opening = 0;
  object->closing = 0;
  object->dying = 0;
  object->name = nullptr;
  object->offender = nullptr;
  if (object->init(this) != 0) return nullptr;
  object->field08 = int32_t(NextIdNumber++);
  return object;
}

// MCX.EXE 2.99.7.2601 @ 0x00665be0 ?handleCollision@GateType@@UAEHPAVGameObject@@0@Z (GateType::handleCollision)
int32_t GateType::handleCollision(GameObject* collidee, GameObject* collider) {
  const int32_t cls = collider->objectClass;
  if (cls < 2 || cls > 4) return 1;
  auto* gate = dynamic_cast<Gate*>(collidee);
  if (gate == nullptr) return 1;  // FIX (A): a collidee that isn't a gate: the original wrote a gate's fields into it
  const vector_3d c = collider->getPosition();
  const vector_3d g = gate->getPosition();
  const double dx = double(g.x) - c.x, dy = double(g.y) - c.y;
  const float distance = float(dy * dy + dx * dx);
  const int32_t gateSide = gate->getAlignment();
  if ((collider->getAlignment() == gateSide || gate->getAlignment() == 0) && collider->isDisabled() == 0 &&
      collider->isDestroyed() == 0 && !(double(distance) >= double(openRadius) * openRadius))
    gate->wantOpen = 1;
  if (!(distance >= 1.2e8f) && collider->isDisabled() == 0 && collider->isDestroyed() == 0) {
    // The collider's own isJumping (vtable +0x344): Mover's, a mech's or an elemental's.
    auto* mover = dynamic_cast<Mover*>(collider);  // FIX (A): a unit's class on an object that isn't a mover
    if ((mover != nullptr ? mover->isJumping(nullptr) : 0) == 0) gate->offender = collider;
  }
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x00665a10 ?init@GateType@@UAEJPAVFile@@K@Z (GateType::init)
int32_t GateType::init(File* objFile, uint32_t fileSize) {
  FitIniFile fit;
  int32_t result = fit.open(objFile, fileSize, 50);
  if (result != 0) return result;
  if ((result = fit.seekBlock("GateData")) != 0) return result;
  if ((result = fit.readIdULong("DmgLevel", dmgLevel)) != 0) return result;
  fit.readIdULong("BlownEffectId", blownEffectId);
  fit.readIdULong("NormalEffectId", normalEffectId);
  fit.readIdULong("DamageEffectId", damageEffectId);
  if (fit.readIdLong("BasePixelOffsetX", basePixelOffsetX) != 0) basePixelOffsetX = 0;
  if (fit.readIdLong("BasePixelOffsetY", basePixelOffsetY) != 0) basePixelOffsetY = 0;
  if (fit.readIdFloat("ExplosionRadius", explosionRadius) != 0) explosionRadius = 0.0f;
  if (fit.readIdFloat("ExplosionDamage", explosionDamage) != 0) explosionDamage = 0.0f;
  if ((result = fit.readIdFloat("OpenRadius", openRadius)) != 0) return result;
  if (fit.readIdFloat("LittleExtent", littleExtent) != 0) littleExtent = 20.0f;
  if (fit.readIdLong("BuildingName", buildingName) != 0) buildingName = 165;
  if (fit.readIdBoolean("BlocksLineOfFire", blocksLineOfFire) != 0) blocksLineOfFire = 0;
  return ObjectType::init(&fit);
}
