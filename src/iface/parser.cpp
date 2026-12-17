#include "iface/parser.h"

#include <cmath>
#include <cstring>

#include "Lib/aError.h"
#include "Object/gameobj.h"
#include "Object/group.h"
#include "Object/mover.h"
#include "Object/objque.h"
#include "Sound/soundsys.h"
#include "crt/qsort.h"
#include "crt/x87cmp.h"
#include "gui/events.h"
#include "iface/iface.h"
#include "network/multplyr.h"

ParserHooks parserHooks;

namespace {
bool isMover(const BaseObject* object) {
  const int32_t cls = object->objectClass;
  return cls == 2 || cls == 3 || cls == 4 || cls == 8;
}

// 0x6d3ab0's entries
struct MoverDistance {
  GameObject* mover;
  float distance;
};
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x006d3530 ??0Parser@@QAE@XZ (Parser::Parser)
Parser::Parser() {
  path = nullptr;
  init();
}

// MCX.EXE 2.99.7.2601 @ 0x006d3580 ?init@Parser@@QAEXXZ (Parser::init)
void Parser::init() {
  ClearSubjects();
  ClearMovePath();
}

// MCX.EXE 2.99.7.2601 @ 0x006d35d0 ?AddSubject@Parser@@QAEJJH@Z (Parser::AddSubject)
int32_t Parser::AddSubject(int32_t partId, int32_t) {
  if (numSubjects > 0xb) return int32_t(0xbbbb0000u);
  for (int16_t i = 0; int32_t(i) < int32_t(numSubjects); i++)
    if ((i < 0xc ? subjects[i] : 0) == partId) return 0;
  subjects[numSubjects] = partId;
  numSubjects++;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006d3630 ?AddSubject@Parser@@QAEJPAVMoverGroup@@H@Z (Parser::AddSubject)
int32_t Parser::AddSubject(MoverGroup* group, int32_t) {
  if (3u < uint32_t(numGroups) + 1u) return int32_t(0xbbbb0000u);
  for (int16_t i = 0; int32_t(i) < int32_t(numGroups); i++)
    if (groups[i] == group) return 0;
  for (int32_t m = 0; m < group->numMovers; m++) {
    const int32_t partId = group->movers[m]->partId;
    for (int16_t i = 0; int32_t(i) < int32_t(numSubjects); i++) {
      if ((i < 0xc ? subjects[i] : 0) == partId) {
        RemoveSubject(partId);
        break;
      }
    }
  }
  groups[numGroups] = group;
  numGroups++;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006d3700 ?GetSubject@Parser@@QAEJF@Z (Parser::GetSubject)
int32_t Parser::GetSubject(int16_t index) {
  if (index > 0xb) return 0;
  return subjects[index];
}

// MCX.EXE 2.99.7.2601 @ 0x006d3720 ?IsSubject@Parser@@QAEHJ@Z (Parser::IsSubject)
int32_t Parser::IsSubject(int32_t partId) {
  for (int16_t i = 0; int32_t(i) < int32_t(numSubjects); i++)
    if ((i < 0xc ? subjects[i] : 0) == partId) return -1;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006d3770 ?IsSubject@Parser@@QAEHPAVMoverGroup@@@Z (Parser::IsSubject)
int32_t Parser::IsSubject(MoverGroup* group) {
  for (int16_t i = 0; int32_t(i) < int32_t(numGroups); i++)
    if (groups[i] == group) return -1;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006d37b0 ?RemoveSubject@Parser@@QAEXJ@Z (Parser::RemoveSubject)
void Parser::RemoveSubject(int32_t partId) {
  const int32_t count = numSubjects;
  int16_t i = 0;
  while (int32_t(i) < count && subjects[i] != partId) i++;
  if (int32_t(i) < count) {
    numSubjects--;
    for (; int32_t(i) < int32_t(numSubjects); i++) subjects[i] = subjects[i + 1];
    if (i < 0xc) subjects[i] = 0;
    return;
  }
  // 0x6d3827
  BaseObject* object = objectList->findObjectFromPart(partId);
  if (object == nullptr || !isMover(object)) return;
  MoverGroup* group = static_cast<Mover*>(object)->group;  // +0x188
  const int32_t groupCount = numGroups;
  int16_t g = 0;
  while (int32_t(g) < groupCount && groups[g] != group) g++;
  if (int32_t(g) >= groupCount) return;
  RemoveSubject(group);
  const int32_t members = group->numMovers;
  for (int16_t m = 0; int32_t(m) < members; m++) {
    GameObject* mover = group->movers[m];
    if (mover == nullptr || mover->partId == partId || numSubjects >= 0xc) continue;
    AddSubject(mover->partId, 1);
  }
}

// MCX.EXE 2.99.7.2601 @ 0x006d3960 ?RemoveSubject@Parser@@QAEXPAVMoverGroup@@@Z (Parser::RemoveSubject)
void Parser::RemoveSubject(MoverGroup* group) {
  const int32_t count = numGroups;
  int16_t i = 0;
  while (int32_t(i) < count && groups[i] != group) i++;
  if (int32_t(i) < count) numGroups--;
  for (; int32_t(i) < int32_t(numGroups); i++) groups[i] = groups[i + 1];
  if (i < 4) groups[i] = nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x006d39d0 ?ClearSubjects@Parser@@QAEXXZ (Parser::ClearSubjects)
void Parser::ClearSubjects() {
  for (int32_t& s : subjects) s = 0;
  numSubjects = 0;
  for (MoverGroup*& g : groups) g = nullptr;
  numGroups = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006d3a00 ?AddObjectLoc@Parser@@QAEHVvector_3d@@H@Z (Parser::AddObjectLoc)
int32_t Parser::AddObjectLoc(vector_3d point, int32_t run) {
  auto* node = new LocationNode;
  node->pos = point;
  node->runFlag = run;
  node->nextNode = nullptr;
  if (path == nullptr) {
    path = node;
    return -1;
  }
  LocationNode* last = path;
  while (last->nextNode != nullptr) last = last->nextNode;
  last->nextNode = node;
  return -1;
}

// MCX.EXE 2.99.7.2601 @ 0x006d3a70 ?CompareDistance@@YAHPBX0@Z (CompareDistance)
int CompareDistance(const void* a, const void* b) {
  const float da = static_cast<const MoverDistance*>(a)->distance;
  const float db = static_cast<const MoverDistance*>(b)->distance;
  if (x87Equal(da, db)) return 0;  // 0x6d3a85
  if (db < da) return 1;
  return -1;
}

// MCX.EXE 2.99.7.2601 @ 0x006d3ab0 ?SortMoverList@@YAXJPAPAVMover@@Vvector_3d@@@Z (SortMoverList)
void SortMoverList(int32_t count, GameObject** movers, vector_3d goal) {
  // FIX (A): docs/fixes.md (SortMoverList): an entry is 8 bytes in the original, a pointer's size more here.
  auto* list = static_cast<MoverDistance*>(::operator new(size_t(count) * sizeof(MoverDistance)));
  Assert(list != nullptr, 0, " Parser.SendTacOrder: NULL distance list ");
  for (int32_t i = 0; i < count; i++) {
    GameObject* mover = movers[i];
    if (mover == nullptr) {
      list[i].mover = nullptr;
      const uint32_t bits = 0x7f7fc99eu;
      std::memcpy(&list[i].distance, &bits, 4);
      continue;
    }
    list[i].mover = mover;
    const vector_3d at = mover->getPosition();  // vtable +0x6c
    // 0x6d3b02 (docs/iface.md, "SortMoverList")
    const double dx = double(at.x) - goal.x;
    const double dy = double(at.y) - goal.y;
    const float dz = at.z - goal.z;
    list[i].distance = float(std::sqrt(dy * dy + double(dz) * dz + dx * dx));
  }
  crt_qsort(list, size_t(count), sizeof(MoverDistance), CompareDistance);
  for (int32_t i = 0; i < count; i++)
    if (list[i].mover != nullptr) static_cast<Mover*>(list[i].mover)->field18c = i;
  ::operator delete(list);
}

// MCX.EXE 2.99.7.2601 @ 0x006d3b90 ?SendTacOrder@Parser@@QAEHVTacticalOrder@@H@Z (Parser::SendTacOrder)
int32_t Parser::SendTacOrder(TacticalOrder order, int32_t sort) {
  const uint16_t partCount = numSubjects;
  if (partCount == 0 && numGroups == 0) {
    order.destroy();
    return 0;
  }
  soundSystem->playDigitalSample(0xf, 1, nullptr, 0, 0);
  if (path != nullptr) order.initWayPath(path);
  vector_3d goal = order.wayPoints[0];
  ClearMovePath();
  vector_3d jumpGoals[72];  // ebp-0x3b8
  if (inNetworkGame() && !isNetworkServer()) {
    if (parserHooks.sendPlayerOrder)
      parserHooks.sendPlayerOrder(0, &order, sort, partCount, subjects, numGroups, groups, 0);
  } else {
    if (sort != 0) {
      GameObject* movers[12];  // ebp-0x58
      for (int32_t i = 0; i < partCount; i++)
        movers[i] = static_cast<GameObject*>(objectList->findObjectFromPart(subjects[i]));
      SortMoverList(partCount, movers, goal);
    }
    goal = order.getWayPoint(0);
    bool toTarget = false;
    if (order.code == 0x10) {
      if (order.attackKind == 1) {
        order.code = 5;
        order.fieldec = 0;
        order.fieldd8 = 0;
        if (order.target != nullptr) order.setWayPoint(0, order.target->getPosition());
        toTarget = true;
      }
    } else if (order.code == 5) {
      toTarget = true;
    }
    if (toTarget) {
      Assert(order.target != nullptr, 0, " JumpToObject is NULL ");
      order.code = 4;
      // FIX (A): docs/fixes.md (Parser::SendTacOrder): no target, no way point (the original calls through address 0).
      if (order.target != nullptr) order.setWayPoint(0, order.target->getPosition());
    }
    if (order.code == 4) {
      int32_t jumpers = partCount;
      for (int32_t g = 0; g < numGroups; g++) jumpers += groups[g]->numMovers;
      CalcJumpGoals(order.getWayPoint(0), jumpers, jumpGoals, order.getJumpTarget());
    }
    for (int32_t i = 0; i < partCount; i++) {
      auto* mover = static_cast<GameObject*>(objectList->findObjectFromPart(subjects[i]));
      if (mover == nullptr || mover == order.target) continue;
      if (sort != 0) order.field124 = static_cast<Mover*>(mover)->field18c;
      if (order.code == 4) order.setWayPoint(0, jumpGoals[i]);
      static_cast<Mover*>(mover)->handleTacticalOrder(order, 1, 0);  // vtable +0x1e8
    }
    order.setWayPoint(0, goal);
    int32_t next = partCount;
    for (int32_t g = 0; g < numGroups; g++) {
      MoverGroup* group = groups[g];
      if (group->numMovers == 1) {
        if (order.code == 4) order.setWayPoint(0, jumpGoals[next]);
        static_cast<Mover*>(group->getMover(0))->handleTacticalOrder(order, 1, 0);  // vtable +0x1e8
      } else {
        group->handleTacticalOrder(order, 1, order.code == 4 ? &jumpGoals[next] : nullptr, 0);  // vtable +0x34
      }
      next += group->numMovers;
    }
  }
  soundSystem->playDigitalSample(0x11, 1, nullptr, 0, 0);
  if (events.theInterface->field18 != 0) events.theInterface->order = 0;
  order.destroy();
  return -1;
}

// MCX.EXE 2.99.7.2601 @ 0x006d4000 ?PatrolUp@Parser@@QAEXXZ (Parser::PatrolUp)
void Parser::PatrolUp() {
  if (path == nullptr) return;
  TacticalOrder order;
  order.init();
  order.init(0, 7, 0);
  order.initWayPath(path);
  order.fieldec = 0;
  SendTacOrder(order, -1);
  ClearMovePath();
  order.destroy();
}

// MCX.EXE 2.99.7.2601 @ 0x006d4090 ?TraverseUp@Parser@@QAEXXZ (Parser::TraverseUp)
void Parser::TraverseUp() {
  if (path == nullptr) return;
  TacticalOrder order;
  order.init();
  order.init(0, 6, 0);
  order.initWayPath(path);
  order.fieldec = -1;
  SendTacOrder(order, -1);
  ClearMovePath();
  order.destroy();
}

// MCX.EXE 2.99.7.2601 @ 0x006d4120 ?ClearMovePath@Parser@@IAEXXZ (Parser::ClearMovePath)
void Parser::ClearMovePath() {
  while (path != nullptr) {
    LocationNode* next = path->nextNode;
    delete path;
    path = next;
  }
}
