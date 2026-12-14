#pragma once
// object\objtype: an object's type, read from the object file (data\objects\object2.pak), and the table of the types
// read so far (the original's L:\mcx\Object\Objtype.cpp). docs/objects.md.
#include <cstddef>
#include <cstdint>
#include <new>

#include "Lib/LList.h"
#include "Lib/cvmath.h"

class File;
class FitIniFile;
class GameObject;
class ObjectType;
class PacketFile;
class UserHeap;

GameObject* objectTypeCreateBaseObject(ObjectType* type);

struct ObjectTypeHooks {
  // A type's createInstance (vtable +0xc): the object made from it (its class's new and init).
  GameObject* (*createInstance)(ObjectType* type) = objectTypeCreateBaseObject;  // stands for ObjectType vtable +0xc
  // A type's handleCollision and handleDestruction (+0x10, +0x14) where they reach objects: 0 when unset.
  int32_t (*handleCollision)(ObjectType* type, GameObject* collidee, GameObject* collider) = nullptr;  // stands for ObjectType vtable +0x10
  int32_t (*handleDestruction)(ObjectType* type, GameObject* collidee, GameObject* collider) = nullptr;  // stands for ObjectType vtable +0x14
};
extern ObjectTypeHooks objectTypeHooks;

class ObjectType {
 public:
  int32_t objTypeNum = 0;         // +0x04 its packet in the object file
  int32_t numUsers = 0;           // +0x08 the objects made from it (ObjectTypeManager::get)
  int32_t objectTypeClass = -1;   // +0x0c the FIT's Type
  int32_t destroyedObject = -1;   // +0x10 the type it turns into when destroyed
  int32_t explosionObject = -1;   // +0x14 the type of its explosion
  int32_t potentialContact = 0;   // +0x18 a building's PotentialContact == 1
  int32_t appearanceType = 0;     // +0x1c its appearance's number (appearanceTypeList)
  float extentRadius = 0;         // +0x20
  int32_t keepMe = 0;             // +0x24 never let go while not 0
  int32_t iconNumber = -1;        // +0x28
  int32_t alignment = 0;          // +0x2c the FIT's Alignment (set by init(FitIniFile*) only)

  // MCX.EXE 2.99.7.2601 @ 0x0068f470 ??2ObjectType@@SAPAXI@Z (ObjectType::operator new)
  static void* operator new(size_t size, uint32_t originalSize) noexcept;
  // MCX.EXE 2.99.7.2601 @ 0x0068f490 ??3ObjectType@@SAXPAX@Z (ObjectType::operator delete)
  static void operator delete(ObjectType* p, std::destroying_delete_t);
  static void operator delete(void* p, uint32_t originalSize) noexcept;
  static uint32_t blockOf(const void* p);

  ObjectType() = default;
  virtual int32_t init(File* objFile, uint32_t fileSize);
  // MCX.EXE 2.99.7.2601 @ 0x00690370 ??_EObjectType@@UAEPAXI@Z (ObjectType::`vector deleting destructor')
  virtual ~ObjectType() { ObjectType::destroy(); }
  virtual void destroy();
  virtual GameObject* createInstance();
  virtual int32_t handleCollision(GameObject* collidee, GameObject* collider);
  virtual int32_t handleDestruction(GameObject* collidee, GameObject* collider);

  void init();
  int32_t init(FitIniFile* objFile);
  void createExplosion(const vector_3d& position, float damage, float radius);
  int32_t getObjectTypeClass() const { return objectTypeClass; }
};

// A link in the table: the type at +0x8.
struct ObjectTypeNode : Link {
  ObjectType* objectType = nullptr;  // +0x8
};

class ObjectTypeManager : public LinkedList {
 public:
  static PacketFile* objectFile;      // 0x007e3730 the object file, open while the table is
  static UserHeap* objectTypeCache;  // 0x007e3734 the types' heap
  // ObjectTypeManager::objectCache (0x007e3738) is Lib/Heap.h's objectCache.

  // MCX.EXE 2.99.7.2601 @ 0x0068e180 ??_EObjectTypeManager@@UAEPAXI@Z (ObjectTypeManager::`vector deleting destructor')
  virtual ~ObjectTypeManager() {
    destroy();
    Kill();
  }
  int32_t init(const char* objectFileName, int32_t typeHeapSize, int32_t objectHeapSize);
  void destroy();
  void add(ObjectType* type);
  void remove(int32_t index);
  void remove(ObjectType* type);
  void remove(ObjectTypeNode* node);
  ObjectType* find(int32_t typeNum);
  ObjectType* element(int32_t index);
  GameObject* get(int32_t typeNum);
  ObjectType* load(int32_t typeNum, int32_t keep);
};

extern ObjectTypeManager* objectTypeManager;  // 0x007e373c
extern char objectPath[80];                   // 0x007942ec system.cfg's objectPath ("data\objects\")
extern char shapesPath[80];                   // 0x007944cc system.cfg's shapesPath ("data\sprites\")
extern uint32_t NextIdNumber;                 // 0x007928dc the next object's id

GameObject* hookCreateInstance(ObjectType* type);
int32_t hookCollision(ObjectType* type, GameObject* collidee, GameObject* collider);
int32_t hookDestruction(ObjectType* type, GameObject* collidee, GameObject* collider);

// FIX (A), 0 (docs/fixes.md). The disc's units use 0 and 1 only.
uint8_t unitAlignmentByte(uint8_t value);
char* copyUnitName(const char* name);

uint8_t* typeHeapMalloc(uint32_t size);
void typeHeapFree(void* p);
// objectTypeCache made and running (its heapSize, +0x28, not 0), as DynamicsType::operator new and others test it.
bool typeHeapRunning();
