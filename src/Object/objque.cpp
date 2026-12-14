// object\objque: the lists the world keeps its objects in (L:\mcx\Object\ObjQue.cpp and objque.h's inline
// functions). docs/objects.md, "The object queue".
#include "Object/objque.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "Appear/appear.h"
#include "Appear/apprtype.h"
#include "Camera/camera.h"
#include "Engine/celement.h"
#include "Object/bldng.h"
#include "Object/gameobj.h"
#include "Object/objevnt.h"
#include "Object/objtype.h"
#include "Object/team.h"
#include "Terrain/terrain.h"
#include "crt/ftol.h"
#include "gui/aobject.h"
#include "gui/events.h"
#include "sprite/sprtmgr.h"

ObjectQueueHooks objectQueueHooks;
int32_t ObjectQueue::objectsInList = 0;
ObjectQueue* objectList = nullptr;
ObjectQueueNode* clanMechList = nullptr;
ObjectQueueNode* innerSphereMechList = nullptr;
ObjectQueueNode* iconList = nullptr;
ObjectQueueNode* weaponList = nullptr;
char DEFAULT_LIST_ID[8] = "DEFAULT";
char CLANMECH_LIST_ID[8] = "CLANMEC";
char ISMECH_LIST_ID[8] = "ISMECH";
char ICON_LIST_ID[8] = "ICONS";
char WEAPON_LIST_ID[8] = "WEAPON";
BaseObject* MoverRoster[0xe00] = {};
int32_t updateObjects = 1;
int32_t renderTerrainObjects = 1;
int32_t renderObjects = 1;
int32_t updateTerrainObjects = 0;

namespace {
bool lessOrNan(double a, double b) { return !(a >= b); }
bool lessEqualOrNan(double a, double b) { return !(a > b); }
bool isBlockList(const ObjectQueueNode* node) {
  return std::strstr(node->id, "TBlk") != nullptr || std::strstr(node->id, "RBlk") != nullptr;
}
// A building's 32-bit field by its offset (bldng.h); FIX (A): the fields of classes not ported yet, through the hook
int32_t field(BaseObject* object, int32_t offset) {
  if (const void* at = buildingField(object, offset)) {
    int32_t v;
    std::memcpy(&v, at, 4);  // (only the int fields are read here: a building's +0x8c to +0x98)
    return v;
  }
  return objectQueueHooks.classField ? objectQueueHooks.classField(object, offset) : 0;
}
float fieldFloat(BaseObject* object, int32_t offset) {
  const int32_t bits = field(object, offset);
  float f;
  std::memcpy(&f, &bits, 4);
  return f;
}
BaseObject* nextIn(const ObjectQueueNode* node, BaseObject* at) { return at == nullptr ? node->head : at->queueNext; }
}


// MCX.EXE 2.99.7.2601 @ 0x0068e220 ??0ObjectQueueNode@@QAE@PAD@Z (ObjectQueueNode::ObjectQueueNode)
ObjectQueueNode::ObjectQueueNode(const char* name) {
  std::strncpy(id, name, 7);
  id[7] = 0;
  next = nullptr;
  tail = nullptr;
  head = nullptr;
  blockNumber = -1;
}

// MCX.EXE 2.99.7.2601 @ 0x0068e1f0 ?init@ObjectQueueNode@@QAEXPADJ@Z (ObjectQueueNode::init)
void ObjectQueueNode::init(const char* name, int32_t block) {
  std::strncpy(id, name, 7);
  blockNumber = block;
  id[7] = 0;
  next = nullptr;
  tail = nullptr;
  head = nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x00674550 ?addNode@ObjectQueueNode@@QAEPAVBaseObject@@PAV2@@Z (ObjectQueueNode::addNode)
BaseObject* ObjectQueueNode::addNode(BaseObject* object) {
  if (object == nullptr) return object;
  object->queueNext = nullptr;
  if (tail == nullptr) {
    tail = object;
    head = object;
    return object;
  }
  tail->queueNext = object;
  tail = object;
  return object;
}

// MCX.EXE 2.99.7.2601 @ 0x006c2ae0 ?Traverse@ObjectQueueNode@@QAEPAVBaseObject@@AAPAV2@@Z (ObjectQueueNode::Traverse)
BaseObject* ObjectQueueNode::Traverse(BaseObject*& at) {
  at = at == nullptr ? head : at->queueNext;
  return at;
}

// MCX.EXE 2.99.7.2601 @ 0x00737b50 ?removeNode@ObjectQueueNode@@QAEXPAVBaseObject@@0@Z (ObjectQueueNode::removeNode)
void ObjectQueueNode::removeNode(BaseObject* previous, BaseObject* object) {
  if (head == object) head = object->queueNext;
  if (tail == object) tail = previous;
  if (previous != nullptr) previous->queueNext = object->queueNext;
  object->queueNext = nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x0068ea90 ?destroy@ObjectQueueNode@@QAEXXZ (ObjectQueueNode::destroy)
void ObjectQueueNode::destroy() {
  BaseObject* object = head;
  while (object != nullptr) {
    BaseObject* following = object->queueNext;
    delete object;
    object = following;
  }
  tail = nullptr;
  head = nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x0068ead0 ?remove@ObjectQueueNode@@QAEHPAVBaseObject@@@Z (ObjectQueueNode::remove)
int32_t ObjectQueueNode::remove(BaseObject* object) {
  BaseObject* previous = nullptr;
  BaseObject* at = head;
  while (at != object) {
    if (at == nullptr) return 0;
    previous = at;
    at = at->queueNext;
  }
  if (at == nullptr) return 0;
  if (head == at) head = at->queueNext;
  if (tail == at) tail = previous;
  if (previous != nullptr) previous->queueNext = at->queueNext;
  at->queueNext = nullptr;
  delete at;
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x0068eb40 ?render@ObjectQueueNode@@QAEXXZ (ObjectQueueNode::render)
void ObjectQueueNode::render() {
  const bool block = isBlockList(this);
  if (!(block && renderTerrainObjects != 0)) {
    if (block || renderObjects == 0) return;
  }
  // FIX (A): the original breaks into the debugger (int 3) on a "TBlk" name not at its start (none is made so):
  if (std::strstr(id, "TBlk") != nullptr && std::strstr(id, "TBlk") != id) std::abort();
  if (blockInList(blockNumber) == 0) return;
  BaseObject* at = nullptr;
  while ((at = nextIn(this, at)) != nullptr) {
    at->render();
    if (gRestartRender != 0) return;
    if (MaxObjectsDrawn != 0) return;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x0068ec10 ?update@ObjectQueueNode@@QAEXXZ (ObjectQueueNode::update)
void ObjectQueueNode::update() {
  const bool block = isBlockList(this);
  if (!((block && updateTerrainObjects != 0) || (!block && updateObjects != 0))) return;
  if (blockInList(blockNumber) == 0) return;
  BaseObject* previous = nullptr;
  BaseObject* at = nullptr;
  while (true) {
    previous = at;
    at = nextIn(this, previous);
    if (at == nullptr) return;
    ObjectQueue::objectsInList++;
    if (at->update() == 0 && at->getObjectType() != nullptr) {
      if (head == at) head = at->queueNext;
      if (tail == at) tail = previous;
      if (previous != nullptr) previous->queueNext = at->queueNext;
      at->queueNext = nullptr;
      delete at;
      at = previous;
    }
  }
}

// MCX.EXE 2.99.7.2601 @ 0x0068ed00 ?findObjectFromEvent@ObjectQueueNode@@QAEPAVBaseObject@@PAVObjectEvent@@H@Z
// +0x94
BaseObject* ObjectQueueNode::findObjectFromEvent(ObjectEvent* event, int32_t skipDead) {
  if (blockInList(blockNumber) == 0) return nullptr;
  aObject* window = event->eventObject;
  BaseObject* at = nullptr;
  while ((at = nextIn(this, at)) != nullptr) {
    auto* object = static_cast<GameObject*>(at);
    auto* appearance = static_cast<Appearance*>(at->getAppearance());
    if (appearance != nullptr && appearance->field08 != 0) {
      if (object->getWindowsVisible() <= events.turn - 3) continue;
      Camera* camera = objectQueueHooks.eventCamera ? objectQueueHooks.eventCamera(window) : nullptr;
      appearance->recalcBounds(camera);
      const float mx = float(double(float(event->event.x)) - double(window->globalX()));
      const float my = float(double(float(event->event.y)) - double(window->globalY()));
      bool hit;
      AppearanceType* type = appearance->getAppearanceType() != nullptr ? appearance->getAppearanceType() : nullptr;
      if (type != nullptr && (type->upperLeftX != 0 || type->upperLeftY != 0 || type->lowerRightX != 0 ||
                              type->lowerRightY != 0)) {
        const int32_t shift = eye->cameraScale == 1 ? 1 : 0;
        const int32_t left = appearance->getAppearanceType()->upperLeftX >> shift;
        const int32_t top = appearance->getAppearanceType()->upperLeftY >> shift;
        const int32_t right = appearance->getAppearanceType()->lowerRightX >> shift;
        const int32_t bottom = appearance->getAppearanceType()->lowerRightY >> shift;
        hit = lessEqualOrNan(double(left) + appearance->getScreenPos(nullptr).x, mx) &&
              !lessOrNan(double(right) + appearance->getScreenPos(nullptr).x, mx) &&
              lessEqualOrNan(double(top) + appearance->getScreenPos(nullptr).y, my) &&
              !lessOrNan(double(bottom) + appearance->getScreenPos(nullptr).y, my);
      } else {
        hit = !lessOrNan(mx, appearance->upperLeftX) && lessEqualOrNan(mx, appearance->lowerRightX) &&
              !lessOrNan(my, appearance->upperLeftY) && lessEqualOrNan(my, appearance->lowerRightY);
      }
      if (!hit) continue;
      if ((object->isDisabled() == 0 && object->isDestroyed() == 0) || skipDead == 0) return at;
      continue;
    }
    if (at->objectClass == 0x14) {
      const float mx = float(double(float(event->event.x)) - double(window->globalX()));
      const float my = float(double(float(event->event.y)) - double(window->globalY()));
      // FIX (A): a bridge's box (its four floats at +0x94) is a later story's class: through the hook.
      const float b[4] = {fieldFloat(at, 0x94), fieldFloat(at, 0x98), fieldFloat(at, 0x9c), fieldFloat(at, 0xa0)};
      if (!lessOrNan(mx, b[0]) && lessEqualOrNan(mx, b[2]) && !lessOrNan(my, b[1]) && lessEqualOrNan(my, b[3]))
        return at;
    } else if (at->objectClass == 0x18) {
      Camera* camera = objectQueueHooks.eventCamera ? objectQueueHooks.eventCamera(window) : nullptr;
      if (camera == nullptr) continue;
      const float mx = float(double(float(event->event.x)) - double(window->globalX()));
      const float my = float(double(float(event->event.y)) - double(window->globalY()));
      int32_t block = field(at, 0x40);
      int32_t vertex = field(at, 0x3c);
      if (block < 0) block = 0;
      if (block >= Terrain::totalBlocks) block = Terrain::totalBlocks - 1;
      if (vertex < 0) vertex = 0;
      if (vertex >= Terrain::totalVertices) vertex = Terrain::totalVertices - 1;
      const int32_t v = Terrain::blockOffsets[block] + vertex;
      const int32_t sx = Terrain::screenPosX[v];
      if (sx == 0x11111111) continue;
      const double scale = camera->cameraScale == 1 ? 0.5 : 1.0;
      const double half = field(at, 0x4c) == 5 ? 50.0 : 30.0;
      const float cy = float(scale * 70.0 + double(Terrain::screenPosY[v]));
      const double left = double(float(sx)) - scale * half;
      const float top = float(double(cy) - scale * half);
      const float right = float(scale * half + double(float(sx)));
      const float bottom = float(scale * half + double(cy));
      if (!lessOrNan(mx, left) && lessEqualOrNan(mx, right) && !lessOrNan(my, top) && lessEqualOrNan(my, bottom))
        return at;
    }
  }
  return nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x0068f2b0 ?handleEvent@ObjectQueueNode@@QAEPAVBaseObject@@PAVObjectEvent@@@Z
BaseObject* ObjectQueueNode::handleEvent(ObjectEvent* event) {
  BaseObject* object = findObjectFromEvent(event, 0);
  if (object != nullptr) object->handleEvent(event);
  return object;
}

// MCX.EXE 2.99.7.2601 @ 0x0068f2e0 ?findObject@ObjectQueueNode@@QAEPAVBaseObject@@Vvector_3d@@AAM@Z
BaseObject* ObjectQueueNode::findObject(vector_3d position, float& distance) {
  BaseObject* nearest = nullptr;
  BaseObject* at = nullptr;
  while ((at = nextIn(this, at)) != nullptr) {
    if (at->objectClass <= 0) continue;
    auto* object = static_cast<GameObject*>(at);
    if (object->inTransport() != 0) continue;
    const float d = object->distanceFrom(position);
    ObjectType* type = at->getObjectType();
    const float radius = type != nullptr ? type->extentRadius : 0.0f;
    if (!lessOrNan(d, radius)) continue;
    if (!lessOrNan(d, distance)) continue;
    distance = d;
    nearest = at;
  }
  return nearest;
}

// MCX.EXE 2.99.7.2601 @ 0x0068f380 ?makeObjDataBlock@ObjectQueueNode@@QAEJPAUObjData@@@Z
// Each object's ObjData (an object with no type, or not of class 0x10, an empty one), then an empty one to end;
// the data cleared to -1 first (0x898 bytes). How many objects.
int32_t ObjectQueueNode::makeObjDataBlock(ObjData* data) {
  std::memset(data, 0xff, 0x898);
  auto* out = reinterpret_cast<uint8_t*>(data);
  auto empty = [](uint8_t* d) {
    const int16_t none = -1, zero = 0;
    std::memcpy(d, &none, 2);
    std::memcpy(d + 8, &zero, 2);
    std::memcpy(d + 6, &zero, 2);
    std::memcpy(d + 4, &zero, 2);
    std::memcpy(d + 2, &zero, 2);
    d[10] = 0;
  };
  int32_t count = 0;
  BaseObject* at = nullptr;
  while ((at = nextIn(this, at)) != nullptr) {
    ++count;
    ObjectType* type = at->getObjectType();
    if (type == nullptr || at->objectClass != 0x10) {
      empty(out);
    } else {
      const int16_t typeNum = int16_t(type->objTypeNum);
      const int16_t f8c = int16_t(field(at, 0x8c)), f90 = int16_t(field(at, 0x90));
      const int16_t f94 = int16_t(field(at, 0x94)), f98 = int16_t(field(at, 0x98));
      std::memcpy(out + 2, &f8c, 2);
      std::memcpy(out, &typeNum, 2);
      std::memcpy(out + 4, &f90, 2);
      std::memcpy(out + 8, &f98, 2);
      std::memcpy(out + 6, &f94, 2);
      out[10] = uint8_t(crt_ftol(double(static_cast<GameObject*>(at)->getDamage())));
    }
    out += 11;
  }
  empty(out);
  return count;
}


// MCX.EXE 2.99.7.2601 @ 0x0068e260 ?addList@ObjectQueue@@QAEXPAUObjectQueueNode@@@Z (ObjectQueue::addList)
void ObjectQueue::addList(ObjectQueueNode* list) {
  if (list == nullptr) return;
  list->next = nullptr;
  if (tail == nullptr) {
    tail = list;
    head = list;
    return;
  }
  tail->next = list;
  tail = list;
}

// MCX.EXE 2.99.7.2601 @ 0x0068e290 ?findList@ObjectQueue@@QAEPAUObjectQueueNode@@PAD@Z (ObjectQueue::findList)
ObjectQueueNode* ObjectQueue::findList(const char* name) {
  for (ObjectQueueNode* node = head; node != nullptr; node = node->next)
    if (*node == name) return node;
  return nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x00737b90 ?traverse@ObjectQueue@@QAEPAVBaseObject@@AAPAV2@@Z (ObjectQueue::traverse)
BaseObject* ObjectQueue::traverse(BaseObject*& at) {
  BaseObject* current = at;
  BaseObject* found = nullptr;
  if (current == nullptr || (found = current->queueNext) == nullptr) {
    ObjectQueueNode* node = head;
    if (current != nullptr) {
      if (node == nullptr) {
        at = found;
        return found;
      }
      while (true) {
        BaseObject* last = node->tail;
        node = node->next;
        if (last == current) break;
        if (node == nullptr) {
          at = found;
          return found;
        }
      }
    }
    for (; node != nullptr && (found = node->head) == nullptr; node = node->next) {
    }
  }
  at = found;
  return found;
}

// MCX.EXE 2.99.7.2601 @ 0x0068e520 ?render@ObjectQueue@@QAEXXZ (ObjectQueue::render)
void ObjectQueue::render() {
  for (ObjectQueueNode* node = head; node != nullptr; node = node->next) {
    if (node->head != nullptr) node->render();
    if (gRestartRender != 0) return;
    if (MaxObjectsDrawn != 0) return;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x0068e550 ?update@ObjectQueue@@QAEXXZ (ObjectQueue::update)
void ObjectQueue::update() {
  objectsInList = 0;
  for (ObjectQueueNode* node = head; node != nullptr; node = node->next)
    if (node->head != nullptr) node->update();
}

// MCX.EXE 2.99.7.2601 @ 0x0068e580 ?findObjectFromEvent@ObjectQueue@@QAEPAVBaseObject@@PAVObjectEvent@@@Z
BaseObject* ObjectQueue::findObjectFromEvent(ObjectEvent* event) {
  ObjectQueueNode* node = head;
  BaseObject* found = homeTeam->alignment == -1 ? innerSphereMechList->findObjectFromEvent(event, 1)
                                          : clanMechList->findObjectFromEvent(event, 1);
  if (found != nullptr) return found;
  found = node->findObjectFromEvent(event, 1);
  for (; found == nullptr && node != nullptr; node = node->next)
    if (node->head != nullptr) found = node->findObjectFromEvent(event, 0);
  return found;
}

// MCX.EXE 2.99.7.2601 @ 0x0068e5f0 ?handleEvent@ObjectQueue@@QAEPAVBaseObject@@PAVObjectEvent@@@Z
BaseObject* ObjectQueue::handleEvent(ObjectEvent* event) {
  BaseObject* found = nullptr;
  for (ObjectQueueNode* node = head; node != nullptr; node = node->next) {
    if (node->head != nullptr) found = node->handleEvent(event);
    if (found != nullptr) return found;
  }
  return found;
}

// MCX.EXE 2.99.7.2601 @ 0x0068e620 ?handleEvent@ObjectQueue@@QAEPAVBaseObject@@KPAVObjectEvent@@@Z
BaseObject* ObjectQueue::handleEvent(uint32_t partId, ObjectEvent* event) {
  BaseObject* object = findObjectFromPart(int32_t(partId));
  if (object == nullptr) return nullptr;
  object->handleEvent(event);
  return object;
}

// MCX.EXE 2.99.7.2601 @ 0x0068e650 ?findObject@ObjectQueue@@QAEPAVBaseObject@@Vvector_3d@@@Z
BaseObject* ObjectQueue::findObject(vector_3d position) {
  BaseObject* nearest = nullptr;
  float best = 100000.0f;
  for (ObjectQueueNode* node = head; node != nullptr; node = node->next) {
    if (node->head == nullptr) continue;
    float distance = 100000.0f;
    BaseObject* found = node->findObject(position, distance);
    if (found != nullptr && lessOrNan(distance, best)) {
      best = distance;
      nearest = found;
    }
  }
  return nearest;
}

// MCX.EXE 2.99.7.2601 @ 0x0068e6c0 ?findObjectId@ObjectQueue@@QAEPAVBaseObject@@J@Z (ObjectQueue::findObjectId)
BaseObject* ObjectQueue::findObjectId(int32_t typeId) {
  for (ObjectQueueNode* node = head; node != nullptr; node = node->next) {
    if (node->head == nullptr) continue;
    BaseObject* at = nullptr;
    while ((at = nextIn(node, at)) != nullptr) {
      ObjectType* type = at->getObjectType();
      if (type != nullptr && type->objTypeNum == typeId) return at;
    }
  }
  return nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x0068e720 ?findObjectFromPart@ObjectQueue@@QAEPAVBaseObject@@J@Z
// An object by its part id: none below 0x200, a mover by MoverRoster below 0x1000, else in its block's "TBlk"
BaseObject* ObjectQueue::findObjectFromPart(int32_t partId) {
  if (partId == 0 || partId < 0x200) return nullptr;
  if (partId < 0x1000) return MoverRoster[partId - 0x200];
  const int32_t block = (partId - 0x1000) / 3200;
  char name[12];
  ObjectQueueNode* first = head;
  auto search = [&](const char* format) -> BaseObject* {
    std::snprintf(name, sizeof name, format, block);
    for (ObjectQueueNode* node = first; node != nullptr; node = node->next) {
      if (*node == name) {
        for (BaseObject* at = node->head; at != nullptr; at = at->queueNext)
          if (at->partId == partId) return at;
        return nullptr;
      }
    }
    return nullptr;
  };
  if (BaseObject* found = search("TBlk%d")) return found;
  if (BaseObject* found = search("RBlk%d")) return found;
  if (first == nullptr) return nullptr;
  for (BaseObject* at = first->head; at != nullptr; at = at->queueNext)
    if (at->partId == partId) return at;
  return nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x0068e890 ?findObjectInGroup@ObjectQueue@@QAEPAVBaseObject@@PAV2@J@Z
BaseObject* ObjectQueue::findObjectInGroup(BaseObject* after, int32_t group) {
  if (group == 0) return nullptr;
  auto walk = [&](ObjectQueueNode* list, auto matches) -> BaseObject* {
    BaseObject* at = after == nullptr ? list->head : after->queueNext;
    while (at != nullptr && !matches(at)) at = at->queueNext;
    return at;
  };
  if (group == 500) return walk(innerSphereMechList, [](BaseObject* o) { return o->underPlayerControl() != 0; });
  if (group == 501) return after != nullptr ? after->queueNext : clanMechList->head;
  if (group == 502) return walk(innerSphereMechList, [](BaseObject* o) { return o->underPlayerControl() == 0; });
  int32_t first;
  ObjectQueueNode* list;
  if (group >= 1 && group < 0x21) {
    first = 1, list = innerSphereMechList;
  } else if (group >= 0x149 && group < 0x169) {
    first = 0x149, list = innerSphereMechList;
  } else if (group >= 0xa5 && group < 0xc5) {
    first = 0xa5, list = clanMechList;
  } else {
    return nullptr;
  }
  const int32_t wanted = group - first;
  return walk(list, [wanted](BaseObject* o) { return o->getGroupId() == wanted; });
}

// MCX.EXE 2.99.7.2601 @ 0x0068e4c0 ?blockInList@@YAHJ@Z (blockInList)
// Whether the block is on usedBlockList (the blocks on screen), up to its -1 end or its 0x144th entry.
int32_t blockInList(int32_t block) {
  for (int32_t i = 0; i < 0x144; ++i) {
    if (usedBlockList[i] == block) return 1;
    if (usedBlockList[i] == -1) return 0;
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0068e4f0 ?moverInList@@YAHJ@Z (moverInList)
int32_t moverInList(int32_t block) {
  for (int32_t i = 0; i < 0x144; ++i) {
    if (moverBlockList[i] == block) return 1;
    if (moverBlockList[i] == -1) return 0;
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0068ea80 ?findObjectFromPos@@YAPAVBaseObject@@MM@Z (findObjectFromPos)
BaseObject* findObjectFromPos(float, float) { return nullptr; }

// MCX.EXE 2.99.7.2601 @ 0x0068ed00 (ObjectQueueNode::findObjectFromEvent: the event window's vtable +0x100)
Camera* eventWindowCamera(aObject* window) { return window->GetCamera(); }
