#pragma once
// The SessionManager the tests put at MPlayer +0x4: made once in LinkUp's heap on a DirectPlay that answers nothing,
// its connection TCP, its empty queue filled, its players given as tests/differential/netsession.py gives the
// original's.
#include <cstdint>
#include <cstdio>
#include <initializer_list>

#include "LinkUp/dpgroup.h"
#include "LinkUp/dpmessage.h"
#include "LinkUp/dpplayer.h"
#include "LinkUp/linkup.h"
#include "LinkUp/session.h"
#include "LinkUp/sessionmanager.h"

struct TestDirectPlay : IDirectPlay3 {
  int32_t Receive(uint32_t*, uint32_t*, uint32_t, void*, uint32_t*) override { return DPERR_NOMESSAGES; }
};

inline SessionManager& testSessionManager() {
  static SessionManager* manager = [] {
    if (linkUpHeap == nullptr) InitLinkUpHeap();
    const SessionManagerHooks saved = sessionManagerHooks;
    sessionManagerHooks.createDirectPlay = []() -> IDirectPlay3* { return new TestDirectPlay; };
    auto* made = new SessionManager(LinkUpGuid{});
    made->connectionType = 1;  // TCP, as after SetCurrentConnection
    for (int32_t i = 0; i < 100; ++i) made->emptyQueue->Add(new FIDPMessage(0, 0x200));  // as a session's start
    sessionManagerHooks = saved;
    return made;
  }();
  return *manager;
}

inline SessionManager& testSessionClear() {
  SessionManager& m = testSessionManager();
  while (m.players.head) {
    FIDPPlayer* p = m.players.head->data;
    m.players.Del(p);
    delete p;
  }
  m.localPlayer = nullptr;
  return m;
}

inline FIDPPlayer* testSessionAdd(uint32_t id, int32_t number, const char* name, bool local = false) {
  SessionManager& m = testSessionManager();
  DPNAME dp;
  dp.lpszShortNameA = name;
  uint32_t pid = id;
  auto* p = new FIDPPlayer(pid, &dp, 0);
  p->playerNumber = number;
  m.players.Add(p);
  if (local) m.localPlayer = p;
  return p;
}

// The manager's one group: id, with count players (ids 1 to count); 0 leaves no group.
inline void testSessionGroup(uint32_t id, int32_t count) {
  SessionManager& m = testSessionManager();
  while (m.groups.head) {
    FIDPGroup* g = m.groups.head->data;
    m.groups.Del(g);
    delete g;
  }
  if (id == 0) return;
  auto* group = new FIDPGroup;
  group->id = id;
  for (int32_t i = 0; i < count; ++i) {
    uint32_t pid = uint32_t(i + 1);
    group->AddPlayer(pid);
  }
  m.groups.Add(group);
}

// Players "P<id>" numbered id % 6, and the local one.
inline SessionManager& testSessionPlayers(std::initializer_list<uint32_t> ids, uint32_t local) {
  SessionManager& m = testSessionClear();
  for (uint32_t id : ids) {
    char name[16];
    std::snprintf(name, sizeof name, "P%u", id);
    testSessionAdd(id, int32_t(id % 6), name, id == local);
  }
  return m;
}
