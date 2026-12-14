// The original's L:\mcx\Object\Objtype.cpp. docs/objects.md.
#include "Object/objtype.h"

#include <cstring>

#include "Appear/apprtype.h"
#include "Lib/Cident.h"
#include "Lib/Heap.h"
#include "Vfx/canvas.h"
#include "Lib/Inifile.h"
#include "Lib/Packet.h"
#include "Lib/aError.h"
#include "Object/artlry.h"
#include "Object/bldng.h"
#include "Object/bridge.h"
#include "Object/bullet.h"
#include "Object/debris.h"
#include "Object/elemntl.h"
#include "Object/explode.h"
#include "Object/fire.h"
#include "Object/gate.h"
#include "Object/gvehicl.h"
#include "Object/jet.h"
#include "Object/laser.h"
#include "Object/light.h"
#include "Object/gameobj.h"
#include "Object/mech.h"
#include "Object/object.h"
#include "Object/prjlase.h"
#include "Object/smoke.h"
#include "Object/tbldng.h"
#include "Object/terrobj.h"
#include "Object/train.h"
#include "Object/tree.h"
#include "Object/turret.h"
#include "sprite/sprtmgr.h"

ObjectTypeHooks objectTypeHooks;
PacketFile* ObjectTypeManager::objectFile = nullptr;
UserHeap* ObjectTypeManager::objectTypeCache = nullptr;
ObjectTypeManager* objectTypeManager = nullptr;
char objectPath[80] = "data\\objects\\";
char shapesPath[80] = "data\\sprites\\";
uint32_t NextIdNumber = 0;

uint8_t* typeHeapMalloc(uint32_t size) {
  return static_cast<uint8_t*>(ObjectTypeManager::objectTypeCache->malloc(size));
}

void typeHeapFree(void* p) { ObjectTypeManager::objectTypeCache->free(p); }

GameObject* hookCreateInstance(ObjectType* type) {
  return objectTypeHooks.createInstance ? objectTypeHooks.createInstance(type) : nullptr;
}

int32_t hookCollision(ObjectType* type, GameObject* collidee, GameObject* collider) {
  return objectTypeHooks.handleCollision ? objectTypeHooks.handleCollision(type, collidee, collider) : 0;
}

int32_t hookDestruction(ObjectType* type, GameObject* collidee, GameObject* collider) {
  return objectTypeHooks.handleDestruction ? objectTypeHooks.handleDestruction(type, collidee, collider) : 0;
}

uint8_t unitAlignmentByte(uint8_t value) {
  static const uint8_t kBytes[2] = {1, 0xff};
  return value < 2 ? kBytes[value] : 0;  // FIX (A): past the two bytes, the original reads its caller's stack
}

char* copyUnitName(const char* name) {
  const size_t size = std::strlen(name) + 1;
  char* copy = static_cast<char*>(systemHeap->malloc(uint32_t(size)));
  std::memcpy(copy, name, size);
  return copy;
}

bool typeHeapRunning() {
  return ObjectTypeManager::objectTypeCache != nullptr && ObjectTypeManager::objectTypeCache->heapSize != 0;
}


void* ObjectType::operator new(size_t size, uint32_t originalSize) noexcept {
  return heapObjectNew(ObjectTypeManager::objectTypeCache, size, originalSize);
}

void ObjectType::operator delete(ObjectType* p, std::destroying_delete_t) {
  const bool unused = p->numUsers < 1;
  p->~ObjectType();
  if (unused) {
    heapObjectDelete(ObjectTypeManager::objectTypeCache, p);
  } else {
    heapObjectAbandon(p);
  }
}

void ObjectType::operator delete(void* p, uint32_t) noexcept {
  heapObjectDelete(ObjectTypeManager::objectTypeCache, p);
}

uint32_t ObjectType::blockOf(const void* p) { return heapObjectAddress(ObjectTypeManager::objectTypeCache, p); }

// MCX.EXE 2.99.7.2601 @ 0x0068f510 ?init@ObjectType@@UAEJPAVFile@@K@Z (ObjectType::init)
int32_t ObjectType::init(File*, uint32_t) { return 0; }

// MCX.EXE 2.99.7.2601 @ 0x0068f500 ?destroy@ObjectType@@UAEXXZ (ObjectType::destroy)
void ObjectType::destroy() {}

// MCX.EXE 2.99.7.2601 @ 0x0068f4b0 ?createInstance@ObjectType@@UAEPAVBaseObject@@XZ (ObjectType::createInstance)
GameObject* ObjectType::createInstance() { return hookCreateInstance(this); }

// MCX.EXE 2.99.7.2601 @ 0x0068f4b0 (ObjectType::createInstance's body, objectTypeHooks.createInstance's default)
GameObject* objectTypeCreateBaseObject(ObjectType* type) {
  auto* object = new (0x14) BaseObject;
  if (object == nullptr) return nullptr;  // FIX (A): docs/fixes.md (objectTypeCreateBaseObject)
  object->init(type);
  object->field08 = int32_t(NextIdNumber++);
  return reinterpret_cast<GameObject*>(object);
}

// MCX.EXE 2.99.7.2601 @ 0x0068f6a0 ?handleCollision@ObjectType@@UAEHPAVGameObject@@0@Z (ObjectType::handleCollision)
int32_t ObjectType::handleCollision(GameObject*, GameObject*) { return 1; }

// MCX.EXE 2.99.7.2601 @ 0x0068f6b0 ?handleDestruction@ObjectType@@UAEHPAVGameObject@@0@Z (ObjectType::handleDestruction)
int32_t ObjectType::handleDestruction(GameObject* collidee, GameObject*) {
  if (explosionObject != -1) {
    createExplosion(collidee->getPosition(), 0.0f, 0.0f);
  }
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x00690350 ?init@ObjectType@@QAEXXZ (ObjectType::init)
void ObjectType::init() {
  objectTypeClass = -1;
  destroyedObject = -1;
  explosionObject = -1;
  potentialContact = 0;
  appearanceType = 0;
  extentRadius = 0;
  keepMe = 0;
  iconNumber = -1;
}

// MCX.EXE 2.99.7.2601 @ 0x0068f520 ?init@ObjectType@@QAEJPAVFitIniFile@@@Z (ObjectType::init)
int32_t ObjectType::init(FitIniFile* objFile) {
  int32_t result = objFile->seekBlock("ObjectType");
  if (result != 0) return result;
  numUsers = 0;
  if ((result = objFile->readIdLong("Type", objectTypeClass)) != 0) return result;
  if ((result = objFile->readIdLong("Appearance", appearanceType)) != 0) return result;
  if ((result = objFile->readIdLong("ExplosionObject", explosionObject)) != 0) return result;
  if ((result = objFile->readIdLong("DestroyedObject", destroyedObject)) != 0) return result;
  if ((result = objFile->readIdFloat("ExtentRadius", extentRadius)) != 0) return result;
  if (objFile->readIdLong("KeepMe", keepMe) != 0) keepMe = 0;
  if (objFile->readIdLong("IconNumber", iconNumber) != 0) iconNumber = -1;
  if (objFile->readIdLong("Alignment", alignment) != 0) alignment = 0;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0068f610 ?createExplosion@ObjectType@@QAEXAAVvector_3d@@MM@Z (ObjectType::createExplosion)
void ObjectType::createExplosion(const vector_3d& position, float damage, float radius) {
  if (explosionObject == -1) return;
  GameObject* explosion = createObject(explosionObject);
  if (explosion == nullptr) return;
  explosion->setPosition(position);
  if (radius != 0.0f) {
    explosion->setExtentRadius(radius);
    explosion->setExplDmg(damage);
  }
  addToFirstList(explosion);
}


// MCX.EXE 2.99.7.2601 @ 0x0068f6f0 ?init@ObjectTypeManager@@QAEJPADJJ@Z (ObjectTypeManager::init)
int32_t ObjectTypeManager::init(const char* objectFileName, int32_t typeHeapSize, int32_t objectHeapSize) {
  FullPathFileName name;
  name.init(objectPath, objectFileName, ".pak");
  objectFile = new PacketFile;
  if (objectFile == nullptr) return int32_t(0xbeef0008);
  int32_t result = objectFile->open(name.fullName, READ, 50);
  if (result != 0) return result;
  objectTypeCache = new UserHeap;
  if (objectTypeCache == nullptr) return int32_t(0xbeef0009);
  result = objectTypeCache->init(uint32_t(typeHeapSize), "ObjectTypeHeap");
  if (result != 0) return result;
  objectCache = new UserHeap;
  if (objectCache == nullptr) return int32_t(0xbeef000a);
  result = objectCache->init(uint32_t(objectHeapSize), "ObjectHeap");
  if (result != 0) return result;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0068f850 ?destroy@ObjectTypeManager@@QAEXXZ (ObjectTypeManager::destroy)
void ObjectTypeManager::destroy() {
  if (objectFile != nullptr) objectFile->close();
  delete objectFile;
  objectFile = nullptr;
  if (objectTypeCache != nullptr && objectTypeCache->heap != nullptr)
    sprites::forgetTablesIn(objectTypeCache->heap, objectTypeCache->totalSize);
  delete objectTypeCache;
  objectTypeCache = nullptr;
  delete objectCache;
  objectCache = nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x0068f8d0 ?add@ObjectTypeManager@@QAEXPAVObjectType@@@Z (ObjectTypeManager::add)
void ObjectTypeManager::add(ObjectType* type) {
  auto* node = new ObjectTypeNode;
  node->objectType = type;
  AddToTail(node);
}

// MCX.EXE 2.99.7.2601 @ 0x0068f980 ?remove@ObjectTypeManager@@QAEXJ@Z (ObjectTypeManager::remove)
void ObjectTypeManager::remove(int32_t index) {
  Link* at = nullptr;
  int32_t more = Traverse(at);
  for (int32_t i = 0; more != 0 && i < index; i++) more = Traverse(at);
  if (at != nullptr) remove(static_cast<ObjectTypeNode*>(at));
}

// MCX.EXE 2.99.7.2601 @ 0x0068f9d0 ?remove@ObjectTypeManager@@QAEXPAVObjectType@@@Z (ObjectTypeManager::remove)
void ObjectTypeManager::remove(ObjectType* type) {
  Link* at = nullptr;
  int32_t more = Traverse(at);
  while (more != 0 && static_cast<ObjectTypeNode*>(at)->objectType != type) more = Traverse(at);
  if (at != nullptr) remove(static_cast<ObjectTypeNode*>(at));
}

// MCX.EXE 2.99.7.2601 @ 0x0068fa20 ?remove@ObjectTypeManager@@QAEXPAUObjectTypeNode@@@Z (ObjectTypeManager::remove)
void ObjectTypeManager::remove(ObjectTypeNode* node) {
  if (node == nullptr) return;
  ObjectType* type = node->objectType;
  type->numUsers--;
  if (type->numUsers < 1 && type->keepMe == 0) {
    delete type;
    Destroy(node, nullptr);
  }
}

// MCX.EXE 2.99.7.2601 @ 0x0068fa60 ?find@ObjectTypeManager@@QAEPAVObjectType@@J@Z (ObjectTypeManager::find)
ObjectType* ObjectTypeManager::find(int32_t typeNum) {
  Link* at = nullptr;
  for (int32_t more = Traverse(at); more != 0; more = Traverse(at)) {
    if (static_cast<ObjectTypeNode*>(at)->objectType->objTypeNum == typeNum) {
      return static_cast<ObjectTypeNode*>(at)->objectType;
    }
  }
  return nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x0068fab0 ?element@ObjectTypeManager@@QAEPAVObjectType@@J@Z (ObjectTypeManager::element)
ObjectType* ObjectTypeManager::element(int32_t index) {
  Link* at = nullptr;
  int32_t i = 0;
  for (int32_t more = Traverse(at); more != 0; more = Traverse(at), i++) {
    if (i == index) return static_cast<ObjectTypeNode*>(at)->objectType;
  }
  return nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x0068fb00 ?get@ObjectTypeManager@@QAEPAVBaseObject@@J@Z (ObjectTypeManager::get)
GameObject* ObjectTypeManager::get(int32_t typeNum) {
  ObjectType* type = find(typeNum);
  if (type == nullptr) type = load(typeNum, 0);
  if (type == nullptr) return nullptr;
  GameObject* object = type->createInstance();
  if (object == nullptr) return nullptr;
  type->numUsers++;
  return object;
}

namespace {
template <class T>
T* makeType(uint32_t originalSize) {
  return new (originalSize) T;
}
}

// MCX.EXE 2.99.7.2601 @ 0x0068fb50 ?load@ObjectTypeManager@@QAEPAVObjectType@@JH@Z (ObjectTypeManager::load)
ObjectType* ObjectTypeManager::load(int32_t typeNum, int32_t keep) {
  dynamicFrameTiming = 0;
  if (typeNum < 1 || find(typeNum) != nullptr || objectFile->seekPacket(typeNum) != 0) return nullptr;
  int32_t kind = -1;
  {
    FitIniFile fit;
    if (fit.open(objectFile, uint32_t(objectFile->getPacketSize()), 50) != 0) Fatal(0xbeef0006, nullptr);
    if (fit.seekBlock("ObjectClass") != 0) Fatal(0xbeef0006, nullptr);
    if (fit.readIdLong("ObjectTypeNum", kind) != 0) Fatal(0xbeef0006, nullptr);
    fit.close();
  }
  objectFile->seekPacket(typeNum);
  ObjectType* type = nullptr;
  switch (kind) {
    case 0: type = makeType<TreeType>(0x44); break;
    case 1: type = makeType<BuildingType>(0x7c); break;
    case 2: type = makeType<BattleMechType>(0xac); break;
    case 3: type = makeType<GroundVehicleType>(0x98); break;
    case 4: type = makeType<ExplosionType>(0x44); break;
    case 5: type = makeType<FireType>(0x6c); break;
    case 6: type = makeType<LaserType>(0x74); break;
    case 7: type = makeType<SmokeType>(0x6c); break;
    case 8: type = makeType<BulletType>(0x4c); break;
    case 9: type = makeType<DebrisType>(0x44); break;
    case 0xb: type = makeType<TerrainObjectType>(0x58); break;
    case 0xc: type = makeType<ArtilleryType>(0x94); break;
    case 0xe: type = makeType<ElementalType>(0x50); break;
    case 0xf: type = makeType<MiscTerrainObjectType>(0x60); break;
    case 0x10: type = makeType<JetType>(0x3c); break;
    case 0x11: type = makeType<ProjectileLaserType>(0x60); break;
    case 0x12: type = makeType<TreeBuildingType>(0x7c); break;
    case 0x13: type = makeType<CameraDroneType>(0x3c); break;
    case 0x14: type = makeType<TrainCarType>(0x50); break;
    case 0x15: type = makeType<TurretType>(0x80); break;
    case 0x16: type = makeType<GateType>(100); break;
    case 0x17: type = makeType<LightType>(0x38); break;
    case 0xd:
      // FIX (A): kind 13 has no class; the original takes the id itself for the type and writes through it (+0x24
      // when kept, then +0x4), outside any memory: it crashes. Nothing is made here (docs/fixes.md).
      return nullptr;
    case -1:
      Fatal(0xbeef0001, nullptr);
      return nullptr;  // FIX (A): past Fatal the original goes on as kind 13 does, and crashes
    default:
      Fatal(0xbeef0003, nullptr);
      return nullptr;  // FIX (A): as kind -1
  }
  // FIX (A): with the types' heap full, the original reads the vtable through a null type and crashes.
  if (type == nullptr) return nullptr;
  if (type->init(objectFile, uint32_t(objectFile->getPacketSize())) != 0) Fatal(0xbeef0006, nullptr);
  if (keep != 0) {
    type->keepMe = 1;
    appearanceTypeList->getAppearance(uint32_t(type->appearanceType), 0);
    load(type->explosionObject, 0);
  }
  type->objTypeNum = typeNum;
  add(type);
  return type;
}
