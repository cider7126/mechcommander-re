#pragma once
// object\objque: the lists the world keeps its objects in (the original's L:\mcx\Object\ObjQue.cpp and objque.h).
// docs/objects.md, "The object queue".
#include <cstdint>

#include "Lib/Cident.h"
#include "Lib/cvmath.h"

class BaseObject;
struct ObjectEvent;

class Camera* eventWindowCamera(class aObject* window);

struct ObjectQueueHooks {
  // The event window's camera (its vtable +0x100, the game's camera window's): its +0xe0 is the camera's scale.
  class Camera* (*eventCamera)(class aObject* window) = eventWindowCamera;  // stands for aObject vtable +0x100 in 0x0068ed00
  // A field of a class the port hasn't yet (a bridge's box at +0x94, a class 0x18 object's vertex +0x3c, block
  // +0x40 and kind +0x4c, a terrain object's ints at +0x8c): its 4 bytes. None: 0.
  int32_t (*classField)(BaseObject* object, int32_t offset) = nullptr;  // inline in 0x0068ed00 (ObjectQueueNode::findObjectFromEvent)
};
extern ObjectQueueHooks objectQueueHooks;

// What makeObjDataBlock writes for each object (11 bytes, packed): its type, its four ints from +0x8c, its damage.
#pragma pack(push, 1)
struct ObjData {
  int16_t objTypeNum;  // +0x00 -1 for none, and at the end
  int16_t field02;     // +0x02 the object's +0x8c
  int16_t field04;     // +0x04 +0x90
  int16_t field06;     // +0x06 +0x94
  int16_t field08;     // +0x08 +0x98
  int8_t damage;       // +0x0a
};
#pragma pack(pop)
static_assert(sizeof(ObjData) == 11, "ObjData is 11 bytes");

// 0x18 bytes.
struct ObjectQueueNode : public IDString {
  ObjectQueueNode* next = nullptr;  // +0x08 the next list in its ObjectQueue
  BaseObject* head = nullptr;       // +0x0c the first object (each next at its +0x10)
  BaseObject* tail = nullptr;       // +0x10
  int32_t blockNumber = -1;         // +0x14 the terrain block it holds, for blockInList

  // MCX.EXE 2.99.7.2601 @ 0x0068e220 ??0ObjectQueueNode@@QAE@PAD@Z (ObjectQueueNode::ObjectQueueNode)
  explicit ObjectQueueNode(const char* name);
  // MCX.EXE 2.99.7.2601 @ 0x0068e1f0 ?init@ObjectQueueNode@@QAEXPADJ@Z (ObjectQueueNode::init)
  void init(const char* name, int32_t block);
  // MCX.EXE 2.99.7.2601 @ 0x00674550 ?addNode@ObjectQueueNode@@QAEPAVBaseObject@@PAV2@@Z (ObjectQueueNode::addNode)
  BaseObject* addNode(BaseObject* object);
  // MCX.EXE 2.99.7.2601 @ 0x006c2ae0 ?Traverse@ObjectQueueNode@@QAEPAVBaseObject@@AAPAV2@@Z (ObjectQueueNode::Traverse)
  BaseObject* Traverse(BaseObject*& at);
  // MCX.EXE 2.99.7.2601 @ 0x00737b50 ?removeNode@ObjectQueueNode@@QAEXPAVBaseObject@@0@Z (ObjectQueueNode::removeNode)
  void removeNode(BaseObject* previous, BaseObject* object);
  void destroy();
  int32_t remove(BaseObject* object);
  void render();
  void update();
  BaseObject* findObjectFromEvent(ObjectEvent* event, int32_t mechsOnly);
  BaseObject* handleEvent(ObjectEvent* event);
  BaseObject* findObject(vector_3d position, float& distance);
  int32_t makeObjDataBlock(ObjData* data);
};

class ObjectQueue {
 public:
  ObjectQueueNode* head = nullptr;  // +0x00
  ObjectQueueNode* tail = nullptr;  // +0x04

  static int32_t objectsInList;  // 0x007e3714 the objects the last update walked

  // MCX.EXE 2.99.7.2601 @ 0x0068e260 ?addList@ObjectQueue@@QAEXPAUObjectQueueNode@@@Z (ObjectQueue::addList)
  void addList(ObjectQueueNode* list);
  // MCX.EXE 2.99.7.2601 @ 0x0068e290 ?findList@ObjectQueue@@QAEPAUObjectQueueNode@@PAD@Z (ObjectQueue::findList)
  ObjectQueueNode* findList(const char* name);
  // MCX.EXE 2.99.7.2601 @ 0x00737b90 ?traverse@ObjectQueue@@QAEPAVBaseObject@@AAPAV2@@Z (ObjectQueue::traverse)
  BaseObject* traverse(BaseObject*& at);
  void render();
  void update();
  BaseObject* findObjectFromEvent(ObjectEvent* event);
  BaseObject* handleEvent(ObjectEvent* event);
  BaseObject* handleEvent(uint32_t partId, ObjectEvent* event);
  BaseObject* findObject(vector_3d position);
  BaseObject* findObjectId(int32_t typeId);
  BaseObject* findObjectFromPart(int32_t partId);
  BaseObject* findObjectInGroup(BaseObject* after, int32_t group);
};

int32_t blockInList(int32_t block);
int32_t moverInList(int32_t block);
BaseObject* findObjectFromPos(float x, float y);

extern ObjectQueue* objectList;               // 0x007e3718 every object in the mission, block by block
extern ObjectQueueNode* clanMechList;         // 0x007e371c the Clan's mechs
extern ObjectQueueNode* innerSphereMechList;  // 0x007e3720 the Inner Sphere's
extern ObjectQueueNode* iconList;             // 0x007e3724 ICONS
extern ObjectQueueNode* weaponList;           // 0x007e3728 WEAPON
extern char DEFAULT_LIST_ID[8];   // 0x007928a4
extern char CLANMECH_LIST_ID[8];  // 0x007928ac
extern char ISMECH_LIST_ID[8];    // 0x007928b4
extern char ICON_LIST_ID[8];      // 0x007928bc
extern char WEAPON_LIST_ID[8];    // 0x007928c4
// The movers by part id less 0x200 (ids 0x200 to 0xfff): Mover.obj's, here until the movers are ported.
extern BaseObject* MoverRoster[0xe00];  // 0x007dfec0
extern int32_t updateObjects;         // 0x007a1c38 1
extern int32_t renderTerrainObjects;  // 0x007a1c3c 1
extern int32_t renderObjects;         // 0x007a1c40 1
extern int32_t updateTerrainObjects;  // 0x00809418 0
