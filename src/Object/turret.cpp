// L:\mcx\Object\turret.cpp: TurretType::createInstance 0x0069d960, Turret 0x0069da60 to 0x006a15c0.
#include "Object/turret.h"

#include <cmath>
#include <cstring>
#include <cstdlib>

#include "Appear/apprtype.h"
#include "Camera/camera.h"
#include "Engine/bitflag.h"
#include "Engine/ceglist.h"
#include "Engine/elements.h"
#include "Lib/Heap.h"
#include "Lib/Inifile.h"
#include "Lib/aError.h"
#include "Object/artlry.h"
#include "Object/bldng.h"
#include "Object/cmponent.h"
#include "Object/elemntl.h"
#include "Object/fire.h"
#include "Object/objevnt.h"
#include "Object/object.h"
#include "Object/objque.h"
#include "Object/smoke.h"
#include "Object/team.h"
#include "Object/terrobj.h"
#include "Object/warrior.h"
#include "Sound/soundsys.h"
#include "Terrain/terrain.h"
#include "Vfx/vfx.h"
#include "abl/ablgame.h"
#include "ai/move.h"
#include "Object/wchunk.h"
#include "crt/ftol.h"
#include "crt/x87cmp.h"
#include "gui/asystem.h"
#include "gui/events.h"
#include "main.h"
#include "mission/scenario.h"
#include "network/multplyr.h"
#include "sprite/gvactor.h"
#include "sprite/puactor.h"
#include "crt/x87trig.h"


// MCX.EXE 2.99.7.2601 @ 0x0069d960 ?createInstance@TurretType@@UAEPAVBaseObject@@XZ (TurretType::createInstance)
GameObject* TurretType::createInstance() {
  auto* object = new (0x168) Turret;
  if (object == nullptr) return nullptr;
  std::memcpy(&object->fieldF0, objectCache->at(BaseObject::blockOf(object)) + 0xf0, 4);  // +0xf0 not written: docs/turrets.md
  object->BaseObject::init();
  object->GameObject::init();
  object->BigGameObject::init();
  if (object->init(this) != 0) return nullptr;
  object->field08 = int32_t(NextIdNumber++);
  return object;
}

// MCX.EXE 2.99.7.2601 @ 0x0069de70 ?handleCollision@TurretType@@UAEHPAVGameObject@@0@Z (TurretType::handleCollision)
int32_t TurretType::handleCollision(GameObject* collidee, GameObject* collider) {
  if (objectTypeHooks.handleCollision != nullptr) return hookCollision(this, collidee, collider);
  if (inNetworkGame() && !isNetworkServer()) return 1;  // MPlayer +0x2e8
  Turret* turret = static_cast<Turret*>(collidee);
  auto distance = [turret](GameObject* other) {  // 0x0069dec1
    const vector_3d them = other->getPosition();
    const vector_3d me = turret->getPosition();
    const double dx = double(me.x) - double(them.x), dy = double(me.y) - double(them.y);
    return dx * dx + dy * dy;
  };
  float best = 10000000.0f;  // 0x4b189680
  if (turret->target != nullptr) best = float(distance(turret->target));  // +0x104
  const int32_t mine = turret->getAlignment();
  const int32_t sides = std::abs(collider->getAlignment() - mine);
  if (!((turret->field118 != 0 && sides > 0) || sides > 1)) return 1;  // +0x118
  const int32_t cls = collider->objectClass;
  if (cls >= 2 && cls <= 4) {  // 0x0069df8d
    if (collider->isDisabled() != 0 || collider->isDestroyed() != 0) return 1;
  } else if (cls == 0x1c) {  // 0x0069df2d
    if (collider->isDestroyed() != 0) return 1;
  } else {
    return 1;
  }
  if (!(distance(collider) >= double(best))) turret->target = collider;  // (C0: less or NaN, 0x0069df72)
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x0069db80 ?init@TurretType@@UAEJPAVFile@@K@Z (TurretType::init)
int32_t TurretType::init(File* objFile, uint32_t fileSize) {
  FitIniFile fit;
  int32_t result = fit.open(objFile, fileSize, 50);
  if (result != 0) return result;
  if ((result = fit.seekBlock("TurretData")) != 0) return result;
  if ((result = fit.readIdULong("DmgLevel", dmgLevel)) != 0) return result;
  const int32_t closed = fit.readIdULong("DmgLevelClosed", dmgLevelClosed);
  if (closed != 0) dmgLevelClosed = dmgLevel;
  fit.readIdULong("BlownEffectId", blownEffectId);
  if (closed != 0) blownEffectId = uint32_t(-1);
  fit.readIdULong("NormalEffectId", normalEffectId);
  if (closed != 0) normalEffectId = uint32_t(-1);
  fit.readIdULong("DamageEffectId", damageEffectId);
  if (closed != 0) damageEffectId = uint32_t(-1);
  if (fit.readIdLong("BasePixelOffsetX", basePixelOffsetX) != 0) basePixelOffsetX = 0;
  if (fit.readIdLong("BasePixelOffsetY", basePixelOffsetY) != 0) basePixelOffsetY = 0;
  if (fit.readIdFloat("ExplosionRadius", explosionRadius) != 0) explosionRadius = 0.0f;
  if (fit.readIdFloat("ExplosionDamage", explosionDamage) != 0) explosionDamage = 0.0f;
  if (fit.readIdFloat("Tonnage", tonnage) != 0) tonnage = 20.0f;
  if ((result = fit.readIdFloat("AttackRadius", attackRadius)) != 0) return result;
  if ((result = fit.readIdFloat("MaxTurretYawRate", maxTurretYawRate)) != 0) return result;
  if ((result = fit.readIdLong("WeaponType", weaponType)) != 0) return result;
  if ((result = fit.readIdLong("PilotSkill", pilotSkill)) != 0) return result;
  if (fit.readIdFloat("LittleExtent", littleExtent) != 0) littleExtent = 20.0f;
  if (fit.readIdLong("BuildingName", buildingName) != 0) buildingName = 164;
  if (fit.readIdLong("FireOffsetX", fireOffsetX) != 0) fireOffsetX = 0;
  if (fit.readIdLong("FireOffsetY", fireOffsetY) != 0) fireOffsetY = 0;
  if (fit.readIdLong("CenterOffsetX", centerOffsetX) != 0) centerOffsetX = 0;
  if (fit.readIdLong("CenterOffsetY", centerOffsetY) != 0) centerOffsetY = 0;
  return ObjectType::init(&fit);
}

// MCX.EXE 2.99.7.2601 @ 0x006a1300 ?init@Turret@@UAEJPAVObjectType@@@Z (Turret::init)
int32_t Turret::init(ObjectType* type) {
  int32_t result = GameObject::init(type);
  if (result != 0) return result;
  justCreated = 1;
  AppearanceType* appType =
      appearanceTypeList != nullptr ? appearanceTypeList->getAppearance(uint32_t(type->appearanceType), 0) : nullptr;
  if (appType == nullptr) return int32_t(0xdcdc0007);  // FIX (A): no appearance type list (0x6a1324)
  const uint32_t appearanceClass = uint32_t(type->appearanceType) & 0xff000000;
  if (appearanceClass == 0x5000000) {
    auto* actor = new GVAppearance;
    appearance = actor;
    if (actor == nullptr) return int32_t(0xfffd0001);
    if ((appType->appearanceNum & 0xff000000) != 0x5000000) return int32_t(0xfffd000a);
    if ((result = actor->init(appType, this)) != 0) return result;
    fieldE4 = 1;
    groundAppearance = 1;
  } else if (appearanceClass == 0x9000000) {
    auto* actor = new PUAppearance;
    appearance = actor;
    if (actor == nullptr) return int32_t(0xfffd0001);
    if ((appType->appearanceNum & 0xff000000) != 0x9000000) return int32_t(0xfffd000a);
    if ((result = actor->init(appType, this)) != 0) return result;
    fieldE4 = 0;
    groundAppearance = 0;
  } else {
    return int32_t(0xfffd000a);
  }
  auto* own = static_cast<TurretType*>(objectType);
  objectClass = 0x1e;
  destroyed = 0;
  fieldEc = 1;
  if (!x87Equal(double(own->attackRadius), 0.0)) own->extentRadius = own->attackRadius;
  alignment = -1;
  readyTime = 0;
  if (own->extentRadius > 0.0f) field24 = 1;
  setPotentialContact(2);
  tonnage = own->tonnage;
  explDmg = own->explosionDamage;
  explRad = own->explosionRadius;
  name = buildingNameCopy(own->buildingName);
  fieldDc = 0;
  field118 = 0;
  smoke = nullptr;
  target = nullptr;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006a1290 ?destroy@Turret@@UAEXXZ (Turret::destroy)
void Turret::destroy() {
  delete appearance;
  appearance = nullptr;
  if (fire != nullptr) {
    fire->setPotentialContact(0);
    static_cast<Fire*>(fire)->owner = nullptr;
    delete fire;
    fire = nullptr;
  }
  systemHeapFree(name);
  name = nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x0069da80 ?setTerrainPosition@Turret@@UAEXAAVvector_2d@@0@Z (Turret::setTerrainPosition)
void Turret::setTerrainPosition(const vector_2d& offset, const vector_2d& place) {
  pixelOffsetX = crt_ftol(offset.x);
  pixelOffsetY = crt_ftol(offset.y);
  vertexNumber = crt_ftol(place.x);
  blockNumber = crt_ftol(place.y);
}

// MCX.EXE 2.99.7.2601 @ 0x006a09a0 ?setAlignment@Turret@@UAEXJ@Z (Turret::setAlignment)
void Turret::setAlignment(int32_t newAlignment) {
  BigGameObject::setAlignment(newAlignment);
  target = nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x006a09c0 ?handleEvent@Turret@@UAEJPAVObjectEvent@@@Z (Turret::handleEvent)
int32_t Turret::handleEvent(ObjectEvent* event) {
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

// MCX.EXE 2.99.7.2601 @ 0x0069e010 ?isVisible@Turret@@QAEHPAVCamera@@@Z (Turret::isVisible)
int32_t Turret::isVisible(Camera* camera) {
  if (camera == nullptr || camera->active == 0) return 0;
  int32_t visible = camera->vertexProject(blockNumber, vertexNumber, screenPos);
  if (appearance != nullptr) visible = appearance->recalcBounds(camera);
  if (visible == 0) return 0;
  windowsVisible = events.turn;
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x006a0b10 ?isRevealed@Turret@@UAEHXZ (Turret::isRevealed)
int32_t Turret::isRevealed() {
  return seenCorners(vertexRow(blockNumber, vertexNumber), vertexCol(blockNumber, vertexNumber)) != 0 ? 1 : 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006a0bf0 ?enemyRevealed@Turret@@QAEHXZ (Turret::enemyRevealed)
int32_t Turret::enemyRevealed() {
  // FIX (A): no home team (0x6a0bf6) or no visibility map: none seen.
  ByteFlag* bits =
      homeTeam != nullptr && homeTeam->alignment == -1 ? Terrain::terrainVisibleBits : Terrain::ClanVisibleBits;
  if (bits == nullptr) return 0;
  const int32_t row = vertexRow(blockNumber, vertexNumber), col = vertexCol(blockNumber, vertexNumber);
  if (bits->getFlag(uint32_t(row), uint32_t(col)) != 0) return 1;
  if (bits->getFlag(uint32_t(row + 1), uint32_t(col)) != 0) return 1;
  if (bits->getFlag(uint32_t(row + 1), uint32_t(col + 1)) != 0) return 1;
  return bits->getFlag(uint32_t(row), uint32_t(col + 1)) != 0 ? 1 : 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006a0a20 ?lightOnFire@Turret@@QAEXM@Z (Turret::lightOnFire)
void Turret::lightOnFire(float time) {
  const int32_t effect = int32_t(static_cast<TurretType*>(objectType)->blownEffectId);
  if (effect == -1) {
    _WeaponShotInfo shot;
    shot.init(0, -1, 1.0f, 0, 0);
    if (inNetworkGame()) {
      if (isNetworkServer()) handleWeaponHit(&shot, 1);
    } else {
      handleWeaponHit(&shot, 0);
    }
    return;
  }
  if (fire == nullptr) makeBuildingFire(this, effect, fire, onFire, 0);
  if (Fire* f = fire != nullptr ? asFire(fire) : nullptr) {
    f->addTimeLeftToBurn(time);
    onFire = 1;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x0069edc0 ?getPositionFromHS@Turret@@UAE?AVvector_3d@@K@Z (Turret::getPositionFromHS)
vector_3d Turret::getPositionFromHS(uint32_t hotSpot) {
  float x = position.x, y = position.y, z = position.z;
  auto* own = static_cast<TurretType*>(objectType);
  if (own->fireOffsetX != 0 || own->fireOffsetY != 0 || own->centerOffsetX != 0 || own->centerOffsetY != 0) {
    float sinPart = 0.0f;
    double cosPart = 0.0, up = 0.0;
    if (int32_t(hotSpot) != -1) {
      const float offset = float(own->fireOffsetX);
      up = double(own->fireOffsetY);
      const double angle = (double(facing) + 45.0) * 0.017453292519943295;
      sinPart = float(crtSin(angle) * double(offset));
      cosPart = crtCos(angle) * double(offset);
    }
    x = float((double(x) + double(own->centerOffsetX)) + double(sinPart));
    y = float(double(y) - (double(own->centerOffsetY) + cosPart));
    z = float(double(z) + up);
  }
  return vector_3d{x, y, z};
}

// MCX.EXE 2.99.7.2601 @ 0x0069e080 ?update@Turret@@UAEJXZ (Turret::update)
int32_t Turret::update() {
  if (justCreated != 0) {
    justCreated = 0;
    placeOnVertex(position, blockNumber, vertexNumber, float(pixelOffsetX), double(pixelOffsetY));
    mapVertex(blockNumber, vertexNumber, tileCol, tileRow, tileX, tileY, tileElevation, " tbldg MapTile Out of Bounds ");
    if (appearance != nullptr) {  // FIX (A): no appearance (0x69e303)
      appearance->field08 = 1;
      appearance->update();
      appearance->recalcBounds(eye);
    }
  }
  if (destroyed != 0) {
    field24 = 0;
    return 1;
  }
  auto* net = static_cast<MultiPlayer*>(events.MPlayer);
  if ((net == nullptr || net->isServer != 0) && target != nullptr) {
    const vector_3d at = target->getPosition();
    const float dx = at.x - position.x;
    const float dy = at.y - position.y;
    const float reach = getExtentRadius();
    if (target->isDisabled() != 0 || target->isDestroyed() != 0 ||
        !(double(reach) * double(reach) >= double(dy) * double(dy) + double(dx) * double(dx)))
      target = nullptr;
  }
  awake = getAwake();
  const bool unseen = (alignment == 1 && sawIS == 0) || (alignment == -1 && sawClan == 0);
  if (events.turn > 1 && awake != 0 && unseen) {
    vector_3d facingOut = {0, 0, 0};
    const float sight = events.scenario != nullptr ? events.scenario->sightRange : 0.0f;  // FIX (A): no scenario
    if (alignment == 1) {
      if (land != nullptr) land->markSeen(position, facingOut, 360.0f, sight, 1);  // FIX (A): no terrain
      sawIS = 1;
    } else {
      if (land != nullptr) land->markSeen(position, facingOut, 360.0f, sight, 2);
      sawClan = 1;
    }
  }
  auto* pu = groundAppearance == 0 ? static_cast<PUAppearance*>(appearance) : nullptr;
  if (awake != 0) {
    if (target != nullptr) {
      const float rel = float(double(relFacingTo(target->getPosition(), -1)) + double(facing));
      // 0x69e4e4 to 0x69e54b: a turn outside -2..2 is taken whole (the clamp at 0x69e532 picks the same value).
      double turn = 0.0;
      if (rel < -2.0f || !(rel <= 2.0f)) turn = double(-rel);
      facing = float(turn + double(facing));
      int32_t mode = 0;
      if (pu != nullptr) mode = pu->setCombatMode(1);
      if (fieldE4 == 0) fieldE4 = pu != nullptr ? (mode == 2 ? 1 : 0) : 1;
    } else {
      int32_t mode = 0;
      if (pu != nullptr) mode = pu->setCombatMode(0);
      if (fieldE4 != 0) fieldE4 = pu != nullptr ? (mode == 2 ? 1 : 0) : 0;
    }
  } else if (pu != nullptr) {
    // 0x69e660 to 0x69e67b: a turret not awake closes; ecx at 0x69e5ec is setCombatMode's last (0 only in state 3, frame 0).
    const int32_t mode = pu->setCombatMode(0);
    if (mode == 2)
      fieldE4 = 1;
    else if (!(mode == 3 && pu->currentFrame == 0))
      fieldE4 = 0;
  }
  if (destroyed == 0 && target != nullptr && isWeaponReady() != 0 && awake != 0 &&
      (net == nullptr || net->isServer != 0))
    fireWeapon(target);
  if (numFireChunks[1] > 0) updateWeaponFireChunks(1);
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x006a15c0 ?handleWeaponHit@Turret@@UAEJPAU_WeaponShotInfo@@H@Z (Turret::handleWeaponHit)
int32_t Turret::handleWeaponHit(_WeaponShotInfo* shot, int32_t addMultiplayChunk) {
  if (shot == nullptr) return 0;
  if (addMultiplayChunk != 0) sendWeaponHitChunk(this, shot, 0);
  const float total = float(double(getDamage()) + shot->damage);
  setDamage(total);
  auto* own = static_cast<TurretType*>(objectType);
  if (double(int32_t(own->dmgLevel)) > double(total)) return 0;
  destroyed = 1;
  if (appearance != nullptr) {  // FIX (A): no appearance (0x6a1634)
    if (groundAppearance != 0)
      static_cast<GVAppearance*>(appearance)->setTypeId(2);
    else
      static_cast<PUAppearance*>(appearance)->setDestroyed();
    appearance->field08 = onScreen();
    appearance->update();
  }
  if (smoke != nullptr) {
    Smoke* puffs = smoke;
    puffs->setOwner(this);
    puffs->setOwnerPosition(position);
    puffs->update();
    const double left = double(smokeTime) - double(shell.frameLength);
    smokeTime = float(left);
    if (!(left > -30.0)) {  // 0x6a16a5: unrounded
      delete puffs;
      smoke = nullptr;
    }
  }
  field24 = 0;
  status = 2;
  if (onFire == 0) {
    const int32_t effect = int32_t(own->blownEffectId);
    if (effect != -1) {
      if (GameObject* made = createObject(effect)) {
        made->setPosition(position);
        if (made->objectClass == 6) {
          fire = made;
          made->setPotentialContact(3);
          static_cast<Fire*>(made)->owner = this;
          made->setTonnage(40.0f);
          onFire = 1;
        } else {
          addToFirstList(made);
        }
      }
    } else if (fire != nullptr) {
      static_cast<Fire*>(fire)->addTimeLeftToBurn(2.0f);
    }
    objectType->createExplosion(position, explDmg, explRad);
  }
  return 0;
}

// 0x006a0d0c to 0x006a0f86 (Turret::render)
static void drawTurretBlip(Turret* turret) {
  if (homeTeam == nullptr || turret->getContactType(homeTeam->id) != 2) return;  // FIX (A): no home team
  if (events.scenario == nullptr || ElementList == nullptr) return;  // FIX (A): scenario or element list null
  uint8_t* shape;
  const char* blip;
  if (turret->getTonnage() > 50.0f) {
    shape = events.scenario->sensorShapes[0], blip = "tblip1";
  } else if (turret->getTonnage() > 35.0f) {
    shape = events.scenario->sensorShapes[2], blip = "tblip2";
  } else {
    shape = events.scenario->sensorShapes[4], blip = "tblip3";
  }
  if (shape == nullptr) return;
  if (turret->field78 >= VFX_shape_count(shape)) {
    if (soundSystem != nullptr && useSound != 0) soundSystem->playDigitalSample(0x14, 1, turret, 0, 1);
    turret->field78 = 0;
  }
  ElementList->openGroup(-100000, 1);
  auto* element = new VFXElement(shape, turret->screenPos.x, turret->screenPos.y, turret->field78, 0, nullptr, 0, 0);
  std::strcpy(element->name, blip);
  ElementList->add(element);
  turret->field78++;
}

// MCX.EXE 2.99.7.2601 @ 0x006a0cd0 ?render@Turret@@UAEXXZ (Turret::render)
void Turret::render() {
  if (justCreated != 0) return;
  if (appearance != nullptr) {
    appearance->field08 = isVisible(eye);
    appearance->update();
  }
  drawTurretBlip(this);
  if (windowsVisible != events.turn) return;
  const int32_t corners = seenCorners(vertexRow(blockNumber, vertexNumber), vertexCol(blockNumber, vertexNumber));
  uint8_t* haze = cornerHaze(corners);
  // FIX (A): no appearance (0x6a1107): the original wrote through 0.
  if (appearance == nullptr) return;
  if (groundAppearance != 0)
    static_cast<GVAppearance*>(appearance)->hazeTable = haze;
  else
    static_cast<PUAppearance*>(appearance)->hazeTable = haze;
  const bool special = corners != 0 && groundAppearance == 0 && objectType->objTypeNum == 0x2f2;
  if ((corners != 0 && groundAppearance != 0) || (corners == 4 && groundAppearance == 0) || special) {
    appearance->render(0);
    if (fire != nullptr) fire->render();
  }
  if (drawExtents == 0 || eye == nullptr) return;  // FIX (A): no camera
  float radius = objectType->extentRadius;
  if (eye->cameraScale == 1) radius = float(double(radius) * 0.5);
  drawExtentEllipse(position, vector_2d{radius, radius});
}

namespace {
const char* const badTurretChunk = " Turret.fireWeapon: Bad WeaponFireChunk (save wfchunk.dbg file now) ";  // 0x793120

// The weapon's master part. FIX (A): none when the type's weapon is outside the table (the original reads past it).
const MasterComponent* weaponMaster(Turret* turret) {
  auto* type = static_cast<TurretType*>(turret->objectType);
  if (type == nullptr || MasterComponentList == nullptr || type->weaponType < 0 || type->weaponType >= NumMasterComponents)
    return nullptr;
  return &MasterComponentList[type->weaponType];
}

bool isMoverTarget(int32_t objectClass) {
  return objectClass == 2 || objectClass == 3 || objectClass == 4 || objectClass == 8;
}

// The pilot of a mover target hears of the shot (0x69ef9d, 0x6a04a9): FIX (A): a mover without a pilot tells nobody.
MechWarrior* targetPilotOf(Turret* turret, GameObject* target) {
  if (target == nullptr || !isMoverTarget(target->objectClass)) return nullptr;
  MechWarrior* pilot = target->getPilot();
  if (pilot != nullptr) pilot->updateAttackerStatus(uint32_t(turret->partId), events.scenarioTime);
  return pilot;
}
}  // namespace

int32_t turretIsWeaponMissile(BigGameObject* attacker) {
  auto* turret = dynamic_cast<Turret*>(attacker);
  return turret != nullptr ? turret->isWeaponMissile() : 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0069e680 ?isWeaponReady@Turret@@QAEHXZ (Turret::isWeaponReady)
int32_t Turret::isWeaponReady() {
  if (readyTime > events.scenarioTime) return 0;  // 0x69e686: C0 or C3 clear
  return fieldE4 != 0 && fieldF0 != 0 ? 1 : 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0069e6b0 ?isWeaponMissile@Turret@@QAEHXZ (Turret::isWeaponMissile)
// FIX (A): no master part for the type's weapon: not a missile.
int32_t Turret::isWeaponMissile() {
  const MasterComponent* master = weaponMaster(this);
  return master != nullptr && master->form == 9 ? 1 : 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0069e6e0 ?isWeaponStreak@Turret@@QAEHXZ (Turret::isWeaponStreak)
// FIX (A): no master part for the type's weapon: not a streak.
int32_t Turret::isWeaponStreak() {
  const MasterComponent* master = weaponMaster(this);
  return master != nullptr ? master->weapon.flags & 1 : 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0069e700 ?calcAttackChance@Turret@@QAEMPAVGameObject@@PAJ@Z (Turret::calcAttackChance)
// FIX (A): no target: the point is the origin (the original reads the stack); no master part: -1.
float Turret::calcAttackChance(GameObject* target, int32_t* rangeClass) {
  vector_3d there{};
  if (target != nullptr) there = target->getPosition();  // 0x69e719
  const MasterComponent* master = weaponMaster(this);
  const float base = objectType != nullptr ? float(static_cast<TurretType*>(objectType)->pilotSkill) : 0.0f;  // 0x69e734
  const float distance = distanceFrom(there);                                  // 0x69e73e
  if (rangeClass != nullptr) {
    if (!(distance > WeaponRange[0]))
      *rangeClass = 0;  // 0x69e75e: C0 or C3
    else if (!(distance > WeaponRange[1]))
      *rangeClass = 1;
    else
      *rangeClass = 2;
  }
  if (master == nullptr) return -1.0f;
  float bonus;
  if (!x87Below(master->weapon.range[0], distance))
    bonus = WeaponFireModifiers[14];  // 0x69e7a7
  else if (!x87Below(master->weapon.range[1], distance))
    bonus = WeaponFireModifiers[11];  // 0x69e7bc
  else if (!x87Below(master->weapon.range[2], distance))
    bonus = WeaponFireModifiers[12];  // 0x69e7d1
  else if (!x87Below(master->weapon.range[3], distance))
    bonus = WeaponFireModifiers[13];  // 0x69e7e6
  else
    return -1.0f;  // 0x69e842
  const float chance = float(double(bonus) + double(base));  // 0x69e7ec
  if (target == nullptr) return chance;
  const vector_3d v = target->getVelocity();  // 0x69e800
  const double speed = double(v.y) * double(v.y) + double(v.x) * double(v.x);
  if (x87Equal(speed, 0.0)) return float(double(chance) + 50.0);  // 0x69e815
  return chance;
}

// MCX.EXE 2.99.7.2601 @ 0x0069e850 ?lineOfFire@Turret@@UAEHPAVGameObject@@@Z (Turret::lineOfFire)
// FIX (A): no target or map: no line; a side with no visibility map (the original takes the tile column as its address).
int32_t Turret::lineOfFire(GameObject* target) {
  if (target == nullptr || GameMap == nullptr) return 0;
  const vector_3d there = target->getPosition();
  int32_t tileRow, tileCol, cellRow, cellCol;
  GameMap->worldToMapPos(there, tileRow, tileCol, cellRow, cellCol);  // 0x69e88d
  ByteFlag* seenBits = nullptr;
  if (alignment == 1)
    seenBits = Terrain::terrainVisibleBits;  // 0x69e89a
  else if (alignment == -1)
    seenBits = Terrain::ClanVisibleBits;  // 0x69e8a2
  int32_t seen = 0;
  if (seenBits != nullptr) {
    if (seenBits->getFlag(uint32_t(tileRow), uint32_t(tileCol)) != 0) seen = 1;  // 0x69e8bc
    if (seenBits->getFlag(uint32_t(tileRow), uint32_t(tileCol + 1)) != 0) seen++;
    if (seenBits->getFlag(uint32_t(tileRow + 1), uint32_t(tileCol + 1)) != 0) seen++;
    if (seenBits->getFlag(uint32_t(tileRow + 1), uint32_t(tileCol)) != 0) seen++;
  }
  vector_3d from = position;
  const int32_t clear = GameMap->lineOfFire(from, target->getPosition());  // 0x69e941
  if (seen != 0) {
    const float distance = distanceFrom(target->getPosition());  // 0x69e95d
    if (x87Below(double(distance), double(MaxVisualRadius)) && clear != 0) return 1;  // 0x69e969
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0069e990 ?recordWeaponFireTime@Turret@@QAEXXZ (Turret::recordWeaponFireTime)
void Turret::recordWeaponFireTime() { fireTime = events.scenarioTime; }

// MCX.EXE 2.99.7.2601 @ 0x0069e9a0 ?startWeaponRecycle@Turret@@QAEXXZ (Turret::startWeaponRecycle)
// FIX (A): no master part for the type's weapon: no recycle.
void Turret::startWeaponRecycle() {
  const MasterComponent* master = weaponMaster(this);
  if (master != nullptr) readyTime = float(double(master->weapon.recycleTime) + double(events.scenarioTime));
}

// MCX.EXE 2.99.7.2601 @ 0x0069e9d0 ?clearWeaponFireChunks@Turret@@QAEJJ@Z (Turret::clearWeaponFireChunks)
// FIX (A): a list other than the two: none.
int32_t Turret::clearWeaponFireChunks(int32_t which) {
  if (which < 0 || which > 1) return 0;
  const int32_t count = numFireChunks[which];
  numFireChunks[which] = 0;
  return count;
}

// MCX.EXE 2.99.7.2601 @ 0x0069e9f0 ?addWeaponFireChunk@Turret@@QAEJJPAVWeaponFireChunk@@@Z (Turret::addWeaponFireChunk)
// FIX (A): a list other than the two: none; the word is stored only inside the two lists (+0x128 to +0x167).
int32_t Turret::addWeaponFireChunk(int32_t which, WeaponFireChunk* chunk) {
  if (which < 0 || which > 1) return 0;
  if (numFireChunks[which] == 0x80) Fatal(0, " Turret::addWeaponFireChunk--Too many weaponfire chunks ", nullptr);  // 0x69ea06
  chunk->pack(this);  // 0x69ea1f
  const int32_t slot = numFireChunks[which] + 8 * which;
  if (slot >= 0 && slot < 16) fireChunks[slot] = chunk->data;  // 0x69ea31
  return ++numFireChunks[which];
}

// MCX.EXE 2.99.7.2601 @ 0x0069ea50 ?addWeaponFireChunks@Turret@@QAEJJPAKJ@Z (Turret::addWeaponFireChunks)
// FIX (A): a list other than the two: none; words stored only inside the two lists.
int32_t Turret::addWeaponFireChunks(int32_t which, uint32_t* words, int32_t count) {
  if (which < 0 || which > 1) return 0;
  if (numFireChunks[which] + count >= 0x80) Fatal(0, " Turret::addWeaponFireChunks--Too many weaponfire chunks ", nullptr);  // 0x69ea72
  for (int32_t i = 0; i < count; ++i) {
    const uint32_t word = words[i];
    WeaponFireChunk chunk;
    chunk.hitLocation = -1;
    const int32_t slot = numFireChunks[which] + 8 * which;
    if (slot >= 0 && slot < 16) fireChunks[slot] = word;  // 0x69eaaf
    numFireChunks[which]++;
    chunk.data = word;
    chunk.unpack(this);  // 0x69eaf2
  }
  return numFireChunks[which];
}

// MCX.EXE 2.99.7.2601 @ 0x0069eb20 ?grabWeaponFireChunks@Turret@@QAEJJPAK@Z (Turret::grabWeaponFireChunks)
// FIX (A): a list other than the two: none; only words inside the two lists are copied.
int32_t Turret::grabWeaponFireChunks(int32_t which, uint32_t* words) {
  if (which < 0 || which > 1) return 0;
  const int32_t count = numFireChunks[which];
  for (int32_t i = 0; i < count; ++i) {  // 0x69eb42
    const int32_t slot = 8 * which + i;
    if (slot < 16) words[i] = fireChunks[slot];
  }
  return count;
}

// MCX.EXE 2.99.7.2601 @ 0x0069eb50 ?updateWeaponFireChunks@Turret@@UAEJJ@Z (Turret::updateWeaponFireChunks)
// FIX (A): a list other than the two: none; a word outside the two lists is 0; no objectList: no target.
int32_t Turret::updateWeaponFireChunks(int32_t which) {
  static const float entryAngles[4] = {0.0f, 180.0f, -90.0f, 90.0f};  // 0x00792ec4
  if (which < 0 || which > 1) return 0;
  if (numFireChunks[which] < 1) {  // 0x69eb6b
    numFireChunks[which] = 0;
    return 0;
  }
  for (int32_t i = 0; i < numFireChunks[which]; ++i) {  // 0x69ed8d
    const int32_t slot = 8 * which + i;
    WeaponFireChunk chunk;
    chunk.hitLocation = -1;
    chunk.data = slot < 16 ? fireChunks[slot] : 0;  // 0x69eb89
    chunk.unpack(this);  // 0x69ebb8
    GameObject* target = nullptr;
    switch (chunk.targetType) {
      case 0:
        target = networkRosterMover(chunk.targetId);  // 0x69ebcd
        if (target == nullptr) {
          DebugWeaponFireChunk(&chunk, nullptr, this);
          Assert(0, 0, " Turret.updateWeaponFireChunks: NULL Mover Target (save wfchunk.dbg file) ", nullptr);
        }
        break;
      case 1:
        target = objectList != nullptr ? static_cast<GameObject*>(objectList->findObjectFromPart(chunk.targetId)) : nullptr;
        if (target == nullptr) {
          DebugWeaponFireChunk(&chunk, nullptr, this);
          Assert(0, 0, " Turret.updateWeaponFireChunks: NULL Terrain Target (save wfchunk.dbg file) ", nullptr);
        }
        break;
      case 2:
        target = objectList != nullptr ? static_cast<GameObject*>(objectList->findObjectFromPart(chunk.targetId)) : nullptr;
        if (target == nullptr) {
          DebugWeaponFireChunk(&chunk, nullptr, this);
          Assert(0, 0, " Turret.updateWeaponFireChunks: NULL Special Target (save wfchunk.dbg file) ", nullptr);
        }
        break;
      case 3: {
        const double half = double(Terrain::metersMapSide) * 0.5;
        vector_3d at{};
        at.x = float((double(chunk.targetCellRC[1]) + 0.5) * double(MetersPerCell) - half);  // 0x69ed19
        at.y = float((half - double(chunk.targetCellRC[0]) * double(MetersPerCell)) - double(MetersPerCell) * 0.5);
        handleWeaponFire(0, nullptr, &at, chunk.hit, 0.0f, 0, 0, 0, 0);  // 0x69ed63
        continue;
      }
      default:
        Fatal(0, " Mover.updateWeaponFireChunk: bad targetType ", nullptr);  // 0x69ed6b
        continue;
    }
    handleWeaponFire(0, target, nullptr, chunk.hit, entryAngles[chunk.entryAngle & 3], chunk.numMissiles,
                     chunk.numMissilesHit, chunk.numAntiMissiles, chunk.hitLocation);  // 0x69ec19
  }
  numFireChunks[which] = 0;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0069ee80 ?fireWeapon@Turret@@QAEXPAVGameObject@@@Z (Turret::fireWeapon)
// FIX (A): no master part for the type's weapon: no shot; the target's pilot, lists and scenario the end reads are
// guarded (the original calls and writes through 0).
void Turret::fireWeapon(GameObject* target) {
  if (target == nullptr) return;  // 0x69ee93
  if (target->objectClass == 0x1c &&
      double(static_cast<CameraDrone*>(target)->startTime) + 2.0 > double(events.scenarioTime))
    return;  // 0x69ee9e
  const MasterComponent* master = weaponMaster(this);
  if (master == nullptr) return;
  const int32_t weaponType = static_cast<TurretType*>(objectType)->weaponType;
  if (master->weapon.missileType != 1 && master->weapon.missileType != 2 && master->weapon.missileType != 3) {  // 0x69eed6
    if (lineOfFire(target) == 0) return;  // 0x69eef8
  }
  const float facing = target->relFacingTo(position, -1);  // 0x69ef20
  const int32_t streak = master->weapon.flags & 1;         // 0x69ef3e
  int32_t rangeClass;
  const int32_t chance = crt_ftol(calcAttackChance(target, &rangeClass));  // 0x69ef52
  if (chance == -1) return;                                                // 0x69ef62
  const int32_t roll = RandomNumber(100);                                  // 0x69ef75
  MechWarrior* targetPilot = targetPilotOf(this, target);                  // 0x69ef9d
  startWeaponRecycle();                                                    // 0x69efc1
  const bool server = inNetworkGame() && isNetworkServer();
  if (roll < chance) {  // 0x69efce
    recordWeaponFireTime();
    GameObject* fx = nullptr;
    _WeaponShotInfo shot;
    int32_t bodyPart = 0;
    if (master->form == 9) {  // 0x69efee
      const int32_t numMissiles = master->weapon.numMissiles;
      int32_t missiles = numMissiles;
      if (streak == 0) {
        missiles = crt_ftol(double(numMissiles) * 0.5 + 0.5);  // 0x69f019
        if (missiles < 1) missiles = 1;
        if (missiles > numMissiles) missiles = numMissiles;
      }
      int32_t shotDown = 0;
      const int32_t count = target->fireAntiMissileSystem(missiles, shotDown);  // 0x69f058
      if (shotDown > 0) target->reduceAntiMissileAmmo(shotDown);                // 0x69f06a
      if (count > 0) {                                                          // 0x69f092
        fx = makeFireFx(*master);                                               // 0x69f0a9
        const int32_t hitLocation = target->calcHitLocation(this, weaponType, 0, 1);  // 0x69f0d4
        if (target->objectClass == 2) bodyPart = bodyPartOf(target, hitLocation);
        Assert(hitLocation != -2, 0, " Turret.FireWeapon: Bad Hit Location ");  // 0x69f10a
        shot.init(this, weaponType, float(double(master->weapon.damage) * double(count)), hitLocation, facing);  // 0x69f13d
        if (server) {
          WeaponFireChunk chunk;
          chunk.init();
          buildFireTarget(chunk, target, nullptr, 0, facing, missiles, count, shotDown, hitLocation);
          checkFireChunk(this, chunk, badTurretChunk);  // 0x69f2a8
          addWeaponFireChunk(0, &chunk);                // 0x69f2ca
          LogWeaponFireChunk(&chunk, this, target);     // 0x69f2d8
        }
        addBulletShot(fx, shot);
        connectWeaponFx(fx, this, target, bodyPart, shot);  // 0x69f2e0 to 0x69f40a
        listWeaponFx(fx);                                   // 0x69faea
      }
    } else {
      const int32_t hitLocation = target->calcHitLocation(this, weaponType, 0, 1);  // 0x69f424
      Assert(hitLocation != -2, 0, " Turret.FireWeapon: Bad Hit Location 2 ");        // 0x69f43a
      shot.init(this, weaponType, master->weapon.damage, hitLocation, facing);        // 0x69f46a
      if (server) {
        WeaponFireChunk chunk;
        chunk.init();
        buildFireTarget(chunk, target, nullptr, 0, facing, 0, 0, 0, hitLocation);
        checkFireChunk(this, chunk, badTurretChunk);  // 0x69f5c2
        addWeaponFireChunk(0, &chunk);                // 0x69f5e4
        LogWeaponFireChunk(&chunk, this, target);     // 0x69f5f2
      }
      fx = makeFireFx(*master);  // 0x69f625
      if (target->objectClass == 2) bodyPart = bodyPartOf(target, hitLocation);  // 0x69f651
      addBulletShot(fx, shot);
      connectWeaponFx(fx, this, target, bodyPart, shot);  // 0x69f668 to 0x69f78a
      listWeaponFx(fx);                                   // 0x69faea
    }
  } else if (streak == 0) {  // 0x69f78a
    recordWeaponFireTime();
    _WeaponShotInfo shot;
    if (master->form == 9) {  // 0x69f7b3
      const int32_t numMissiles = master->weapon.numMissiles;
      int32_t count = crt_ftol(double(numMissiles) * 0.5 + 0.5);  // 0x69f7d1
      if (count < 1) count = 1;
      if (count > numMissiles) count = numMissiles;
      if (count > 0) {                                      // 0x69f7f7
        GameObject* fx = makeFireFx(*master);               // 0x69f833
        shot.init(this, weaponType, float(double(master->weapon.damage) * double(count)), -1, facing);  // 0x69f877
        addBulletShot(fx, shot);
        const vector_3d at = missPoint(target, nullptr, true);  // 0x69f8d5 to 0x69f966
        if (server) {
          WeaponFireChunk chunk;
          chunk.init();
          chunk.buildLocationTarget(at, 0, 0, count);  // 0x69f9c9
          checkFireChunk(this, chunk, badTurretChunk);  // 0x69fa4d
          addWeaponFireChunk(0, &chunk);                // 0x69fa6c
          LogWeaponFireChunk(&chunk, this, target);     // 0x69fa77
        }
        connectMissedFx(fx, this, at, &shot);  // 0x69fa8a to 0x69fadc
        listWeaponFx(fx);                      // 0x69fdf9
      }
    } else {
      shot.init(this, weaponType, master->weapon.damage, -1, facing);  // 0x69fb37
      GameObject* fx = makeFireFx(*master);                              // 0x69fb67
      if (server) {
        WeaponFireChunk chunk;
        chunk.init();
        chunk.buildLocationTarget(vector_3d{25.0f, 25.0f, 0.0f}, 0, 0, 0);  // 0x69fbf8
        checkFireChunk(this, chunk, badTurretChunk);                         // 0x69fc7c
        addWeaponFireChunk(0, &chunk);                                       // 0x69fc9b
        LogWeaponFireChunk(&chunk, this, target);                            // 0x69fca6
      }
      const vector_3d at = missPoint(target, nullptr, false);  // 0x69fcae to 0x69fd43
      addBulletShot(fx, shot);
      connectMissedFx(fx, this, at, &shot);  // 0x69fd4c to 0x69fdf4
      listWeaponFx(fx);                      // 0x69fdf9
    }
  }
  if (targetPilot != nullptr) targetPilot->triggerAlarm(0, uint32_t(partId));  // 0x69fe1e
  vector_3d up{0.0f, 1.0f, 0.0f};
  markShotSeen(this, up, true);  // 0x69fe36 to 0x69ff1d
}

// MCX.EXE 2.99.7.2601 @ 0x0069ff30 ?handleWeaponFire@Turret@@QAEJJPAVGameObject@@PAVvector_3d@@HMJJJJ@Z (Turret::handleWeaponFire)
// FIX (A): no master part for the type's weapon: no effect; a hit with neither a target nor a point makes no effect;
// a missed shot with neither takes the origin; no pilot hears nothing.
int32_t Turret::handleWeaponFire(int32_t, GameObject* target, vector_3d* targetPoint, int hit, float entryAngle,
                                 int32_t numMissiles, int32_t numMissilesHit, int32_t numAntiMissiles,
                                 int32_t hitLocation) {
  const MasterComponent* master = weaponMaster(this);
  if (master == nullptr) return 0;
  const int32_t weaponType = static_cast<TurretType*>(objectType)->weaponType;
  const int32_t streak = master->weapon.flags & 1;  // 0x69ff57
  startWeaponRecycle();                              // 0x69ff60
  if (hit != 0) {                                    // 0x69ff6b
    GameObject* fx = nullptr;
    _WeaponShotInfo shot;
    int32_t bodyPart = 0;
    if (master->form == 9) {  // 0x69ff78
      if (numAntiMissiles > 0 && target != nullptr) target->reduceAntiMissileAmmo(numAntiMissiles);  // 0x69ff8d
      if (numMissilesHit > 0) {                                                                       // 0x69ffa8
        fx = makeFireFx(*master);                                                                     // 0x69ffbf
        Assert(hitLocation != -2, 0, " Turret.handleWeaponFire: Bad Hit Location ");                  // 0x69fff2
        if (target != nullptr && target->objectClass == 2) bodyPart = bodyPartOf(target, hitLocation);  // 0x69fffd
        shot.init(this, weaponType, float(double(master->weapon.damage) * double(numMissilesHit)), hitLocation, entryAngle);  // 0x6a003f
      }
    } else {
      shot.init(this, weaponType, master->weapon.damage, hitLocation, entryAngle);  // 0x6a0235
      fx = makeFireFx(*master);                                                        // 0x6a0257
      if (target != nullptr && target->objectClass == 2) bodyPart = bodyPartOf(target, hitLocation);  // 0x6a0287
    }
    if (fx != nullptr) {
      if (target != nullptr) {
        addBulletShot(fx, shot);
        connectWeaponFx(fx, this, target, bodyPart, shot);  // 0x6a0044 to 0x6a0215
        listWeaponFx(fx);
      } else if (targetPoint != nullptr) {  // FIX (A): no point
        addBulletShot(fx, shot);
        connectMissedFx(fx, this, *targetPoint, &shot);  // 0x6a0191 to 0x6a0215
        listWeaponFx(fx);
      }
    }
  } else if (streak == 0) {  // 0x6a0513
    if (master->form == 9) {  // 0x6a0525
      if (numMissilesHit > 0) {  // 0x6a0530
        GameObject* fx = makeFireFx(*master);  // 0x6a054e
        _WeaponShotInfo shot;
        shot.init(this, weaponType, float(double(master->weapon.damage) * double(numMissiles)), -1, entryAngle);  // 0x6a058b
        addBulletShot(fx, shot);
        const vector_3d at = missPoint(target, targetPoint, false);  // 0x6a05db to 0x6a0695
        connectMissedFx(fx, this, at, &shot);                        // 0x6a0698 to 0x6a089f
        listWeaponFx(fx);                                            // 0x6a08a7
      }
    } else {
      _WeaponShotInfo shot;
      shot.init(this, weaponType, master->weapon.damage, -1, entryAngle);  // 0x6a0706
      GameObject* fx = makeFireFx(*master);                                  // 0x6a0728
      const vector_3d at = missPoint(target, targetPoint, false);            // 0x6a0746 to 0x6a0800
      addBulletShot(fx, shot);
      connectMissedFx(fx, this, at, &shot);  // 0x6a0803 to 0x6a08a2
      listWeaponFx(fx);                      // 0x6a08a7
    }
  }
  if (target != nullptr && isMoverTarget(target->objectClass)) {  // 0x6a048b
    MechWarrior* pilot = target->getPilot();
    if (pilot != nullptr) {
      pilot->updateAttackerStatus(uint32_t(partId), events.scenarioTime);  // 0x6a04c0
      pilot->triggerAlarm(0, uint32_t(partId));                            // 0x6a04ca
    }
  }
  vector_3d up{0.0f, 1.0f, 0.0f};
  markShotSeen(this, up, false);  // 0x6a04cf to 0x6a098a
  return 0;
}
