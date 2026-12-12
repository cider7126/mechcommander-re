#pragma once
// L:\mcx\iface\parser.cpp; docs/iface.md, "The selection and the parser".
#include <cstddef>
#include <cstdint>

#include "Object/warrior.h"

class GameObject;
class MoverGroup;
struct LocationNode;

// Parser (0x50 bytes, ::operator new).
class Parser {
 public:
  // MCX.EXE 2.99.7.2601 @ 0x006d3530 ??0Parser@@QAE@XZ (Parser::Parser)
  Parser();
  // MCX.EXE 2.99.7.2601 @ 0x006d3580 ?init@Parser@@QAEXXZ (Parser::init)
  void init();
  // MCX.EXE 2.99.7.2601 @ 0x006d35d0 ?AddSubject@Parser@@QAEJJH@Z (Parser::AddSubject)
  int32_t AddSubject(int32_t partId, int32_t add);
  // MCX.EXE 2.99.7.2601 @ 0x006d3630 ?AddSubject@Parser@@QAEJPAVMoverGroup@@H@Z (Parser::AddSubject)
  int32_t AddSubject(MoverGroup* group, int32_t add);
  // MCX.EXE 2.99.7.2601 @ 0x006d3700 ?GetSubject@Parser@@QAEJF@Z (Parser::GetSubject)
  int32_t GetSubject(int16_t index);
  // MCX.EXE 2.99.7.2601 @ 0x006d3720 ?IsSubject@Parser@@QAEHJ@Z (Parser::IsSubject)
  int32_t IsSubject(int32_t partId);
  // MCX.EXE 2.99.7.2601 @ 0x006d3770 ?IsSubject@Parser@@QAEHPAVMoverGroup@@@Z (Parser::IsSubject)
  int32_t IsSubject(MoverGroup* group);
  // MCX.EXE 2.99.7.2601 @ 0x006d37b0 ?RemoveSubject@Parser@@QAEXJ@Z (Parser::RemoveSubject)
  void RemoveSubject(int32_t partId);
  // MCX.EXE 2.99.7.2601 @ 0x006d3960 ?RemoveSubject@Parser@@QAEXPAVMoverGroup@@@Z (Parser::RemoveSubject)
  void RemoveSubject(MoverGroup* group);
  // MCX.EXE 2.99.7.2601 @ 0x006d39d0 ?ClearSubjects@Parser@@QAEXXZ (Parser::ClearSubjects)
  void ClearSubjects();
  // MCX.EXE 2.99.7.2601 @ 0x006d3a00 ?AddObjectLoc@Parser@@QAEHVvector_3d@@H@Z (Parser::AddObjectLoc)
  int32_t AddObjectLoc(vector_3d point, int32_t run);
  // MCX.EXE 2.99.7.2601 @ 0x006d3b90 ?SendTacOrder@Parser@@QAEHVTacticalOrder@@H@Z (Parser::SendTacOrder)
  int32_t SendTacOrder(TacticalOrder order, int32_t sort);
  // MCX.EXE 2.99.7.2601 @ 0x006d4000 ?PatrolUp@Parser@@QAEXXZ (Parser::PatrolUp)
  void PatrolUp();
  // MCX.EXE 2.99.7.2601 @ 0x006d4090 ?TraverseUp@Parser@@QAEXXZ (Parser::TraverseUp)
  void TraverseUp();
  // MCX.EXE 2.99.7.2601 @ 0x006d4120 ?ClearMovePath@Parser@@IAEXXZ (Parser::ClearMovePath)
  void ClearMovePath();

  int32_t subjects[12] = {};       // +0x00 part ids
  MoverGroup* groups[4] = {};      // +0x30
  uint16_t numSubjects = 0;        // +0x48
  uint16_t numGroups = 0;          // +0x4a
  LocationNode* path = nullptr;    // +0x4c the way points picked
};

// MCX.EXE 2.99.7.2601 @ 0x006d3a70 ?CompareDistance@@YAHPBX0@Z (CompareDistance)
int CompareDistance(const void* a, const void* b);
// MCX.EXE 2.99.7.2601 @ 0x006d3ab0 ?SortMoverList@@YAXJPAPAVMover@@Vvector_3d@@@Z (SortMoverList)
void SortMoverList(int32_t count, GameObject** movers, vector_3d goal);

void networkSendPlayerOrder(uint32_t from, TacticalOrder* order, int32_t sort, int32_t numParts, int32_t* parts,
                            int32_t numGroups, MoverGroup** groups, int32_t jump);
void networkSendPlayerMoverGroup(int32_t group, int32_t count, GameObject** movers, int32_t point);
// MPlayer's (0x007a9e2c) calls from the parser and setUnit. Unset, nothing is sent.
struct ParserHooks {
  // test seam: MultiPlayer::sendPlayerOrder 0x00607220 (MC1-277)
  void (*sendPlayerOrder)(uint32_t from, TacticalOrder* order, int32_t sort, int32_t numParts, int32_t* parts,
                          int32_t numGroups, MoverGroup** groups, int32_t flag) = networkSendPlayerOrder;
  // test seam: MultiPlayer::sendPlayerMoverGroup 0x00607550 (MC1-277), MPlayer +0xc its first argument
  void (*sendPlayerMoverGroup)(int32_t group, int32_t count, GameObject** movers, int32_t point) =
      networkSendPlayerMoverGroup;
};
extern ParserHooks parserHooks;
