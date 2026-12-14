#include <cstdint>
#include <cstdio>
#include <cstring>
#include <deque>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "Lib/Heap.h"
#include "LinkUp/dpgroup.h"
#include "LinkUp/dpmessage.h"
#include "LinkUp/dpobject.h"
#include "LinkUp/dpplayer.h"
#include "LinkUp/filetransfer.h"
#include "LinkUp/linkup.h"
#include "LinkUp/session.h"
#include "LinkUp/sessionmanager.h"
#include "Lib/Inifile.h"
#include "Object/artlry.h"
#include "Object/comndr.h"
#include "Object/gameobj.h"
#include "Object/group.h"
#include "Object/mover.h"
#include "Object/team.h"
#include "Object/turret.h"
#include "Object/wchunk.h"
#include "Terrain/terrain.h"
#include "ai/move.h"
#include "Object/warrior.h"
#include "abl/abldbug.h"
#include "abl/ablgen.h"
#include "gui/asystem.h"
#include "gui/events.h"
#include "logistics/loggen.h"
#include "logistics/logistics.h"
#include "main.h"
#include "mission/mission.h"
#include "mission/scenario.h"
#include "network/multplyr.h"

#if defined(_WIN32)
#define PROBE extern "C" __declspec(dllexport)
#else
#define PROBE extern "C" __attribute__((visibility("default")))
#endif

namespace {
std::vector<int32_t> smEvents;
std::vector<uint8_t> smConnection;
int32_t smInitResult = 0;
int32_t smCreateFails = 0;

struct ProbeDp : IDirectPlay3 {
  uint32_t Release() override {
    smEvents.push_back(2);
    delete this;
    return 0;
  }
  int32_t EnumConnections(const LinkUpGuid*, DPENUMCONNECTIONSCALLBACK, void*, uint32_t) override {
    smEvents.push_back(1);
    return 0;
  }
  int32_t InitializeConnection(const void* connection, uint32_t) override {
    smEvents.push_back(3);
    const auto* p = static_cast<const uint8_t*>(connection);
    uint32_t count;
    std::memcpy(&count, p, 4);
    size_t n = 4;
    for (uint32_t i = 0; i < count; ++i) {
      uint32_t size;
      std::memcpy(&size, p + n + 16, 4);
      n += 20 + size;
    }
    smConnection.assign(p, p + n);
    return smInitResult;
  }
  int32_t EnumSessions(const DPSESSIONDESC2*, uint32_t, DPENUMSESSIONSCALLBACK2, void*, uint32_t) override {
    smEvents.push_back(5);
    return 0;
  }
  int32_t Receive(uint32_t*, uint32_t*, uint32_t, void*, uint32_t*) override { return DPERR_NOMESSAGES; }
};
}  // namespace

PROBE void probe_sm_setup(int32_t createFails) {
  smCreateFails = createFails;
  sessionManagerHooks.createDirectPlay = []() -> IDirectPlay3* { return smCreateFails ? nullptr : new ProbeDp; };
}
PROBE int32_t probe_sm_events(int32_t* out, int32_t cap) {
  const int32_t n = int32_t(smEvents.size());
  for (int32_t i = 0; i < n && i < cap; ++i) out[i] = smEvents[i];
  smEvents.clear();
  return n;
}
PROBE int32_t probe_sm_connection(uint8_t* out) {
  std::memcpy(out, smConnection.data(), smConnection.size());
  return int32_t(smConnection.size());
}
PROBE void probe_sm_init_result(int32_t result) { smInitResult = result; }
PROBE SessionManager* probe_sm_new(const uint8_t* guid) {
  LinkUpGuid g;
  std::memcpy(&g, guid, 16);
  return new SessionManager(g);
}
PROBE void probe_sm_delete(SessionManager* m) { delete m; }
PROBE int32_t probe_sm_state(SessionManager* m, uint32_t* out) {
  int32_t n = 0;
  auto msgs = [&](FIDPMsgList* l) {
    out[n++] = l ? 1 : 0;
    out[n++] = l ? uint32_t(l->count) : 0;
  };
  out[n++] = uint32_t(m->connections.count);
  out[n++] = uint32_t(m->sessions.count);
  out[n++] = uint32_t(m->players.count);
  out[n++] = uint32_t(m->groups.count);
  msgs(m->emptyQueue), msgs(m->systemMessages), msgs(m->applicationMessages), msgs(m->x50), msgs(m->x54),
      msgs(m->x58);
  out[n++] = uint32_t(m->filesToSend.count);
  out[n++] = uint32_t(m->filesToReceive.count);
  out[n++] = uint32_t(m->x7c.count);
  out[n++] = m->playerIterator ? (m->playerIterator->list == &m->players ? 1 : 2) : 0;
  out[n++] = m->playerIterator && m->playerIterator->at ? 1 : 0;
  for (int32_t i = 0; i < 6; ++i) out[n++] = uint32_t(m->playerIds[i]);
  for (int32_t i = 0; i < 12; ++i) out[n++] = m->x_a8 ? m->x_a8[i] : 0xffff;
  out[n++] = m->currentSession ? 1 : 0;
  out[n++] = uint32_t(m->connectionType);
  out[n++] = m->xb4 ? 1 : 0;
  out[n++] = m->xb8 ? 1 : 0;
  const uint32_t words[] = {m->xbc,  m->localId,  m->serverId,  m->xcc,  m->xd0,  m->xd8,  m->xe0,  m->autodial,
                            m->applicationCallback ? 1u : 0u, uint32_t(m->applicationContext), m->systemCallback ? 1u : 0u, uint32_t(m->systemContext), m->x120, m->x124, m->fileCallback ? 1u : 0u, uint32_t(m->fileContext),
                            m->isServer, m->x134, m->x138, m->xb44, m->lastCounter, m->xb98};
  for (uint32_t w : words) out[n++] = w;
  out[n++] = m->directPlay ? 1 : 0;
  out[n++] = m->verifyBuffer ? 1 : 0;
  for (int32_t i = 0; i < 6; ++i) out[n++] = uint32_t(m->verifyBuffers[i] - m->verifyBuffer);
  for (int32_t i = 0; i < 6; ++i) out[n++] = uint32_t(m->playerOrder[i]);
  return n;
}
PROBE void probe_sm_globals(SessionManager* m, uint32_t* out) {
  out[0] = sessionManagerMade;
  out[1] = sessionManager ? (sessionManager == m ? 1 : 2) : 0;
  out[2] = uint32_t(reinterpret_cast<uintptr_t>(sessionManagerOwner));
  out[3] = TicksPerMS;
  std::memcpy(out + 4, &thisAppGUID, 16);
}
PROBE int32_t probe_sm_connection_type(SessionManager* m, const uint8_t* guid, int32_t* types) {
  FIDPNetworkProtocol protocol;
  LinkUpGuid g;
  std::memcpy(&g, guid, 16);
  m->SetConnectionType(&protocol, &g);
  *types = int32_t(m->connectionTypes);
  return protocol.protocolType;
}
PROBE int32_t probe_sm_add_connection(SessionManager* m, const uint8_t* guid, const uint8_t* connection,
                                      uint32_t size, const char* shortName, const char* longName, int32_t context) {
  LinkUpGuid g;
  std::memcpy(&g, guid, 16);
  DPNAME name;
  name.lpszShortNameA = shortName;
  name.lpszLongNameA = longName;
  SessionManager* other = reinterpret_cast<SessionManager*>(uintptr_t(0x1000));
  void* ctx = context == 0 ? nullptr : context == 1 ? static_cast<void*>(m) : static_cast<void*>(other);
  if (context == 2) return SessionManager::AddConnection(m, &g, const_cast<uint8_t*>(connection), size, &name, 0,
                                                         other);
  return enumConnectionsCallback(&g, const_cast<uint8_t*>(connection), size, &name, 0, ctx);
}
PROBE int32_t probe_sm_connections(SessionManager* m, int32_t* out, char* names) {
  int32_t n = 0;
  FLinkedList<FIDPNetworkProtocol>* list = m->GetConnections();
  for (FIDPNetworkProtocol* p = list->ReadAndNext(); p; p = list->ReadAndNext()) {
    out[n++] = p->protocolType;
    std::memcpy(names + (n - 1) * 0x140, p->shortName, 0x140);
  }
  return n;
}
PROBE const uint8_t* probe_sm_connection_buffer(SessionManager* m, int32_t index) {
  FLink<FIDPNetworkProtocol>* at = m->connections.head;
  for (int32_t i = 0; i < index && at; ++i) at = at->next;
  return at ? static_cast<const uint8_t*>(at->data->connection) : nullptr;
}
PROBE void probe_sm_clear_connections(SessionManager* m) { FIDPNetworkProtocol::ClearList(m->connections); }
PROBE uint32_t probe_sm_global(uint32_t owner) {
  SessionManager* m = SessionManager::GetGlobalPointer(reinterpret_cast<void*>(uintptr_t(owner)));
  return m ? (m == sessionManager ? 1 : 2) : 0;
}
PROBE int32_t probe_sm_release(uint32_t owner) {
  return SessionManager::ReleaseGlobalPointer(reinterpret_cast<void*>(uintptr_t(owner)));
}
PROBE int32_t probe_sm_report(SessionManager* m, uint32_t code) { return m->ReportError(code); }
PROBE void probe_sm_queue_add(SessionManager* m, FIDPMessage* message) { m->AddMessageToEmptyQueue(message); }
PROBE FIDPMessage* probe_sm_queue_get(SessionManager* m) { return m->GetMessageFromEmptyQueue(); }
PROBE int32_t probe_sm_set_current(SessionManager* m, int32_t type) { return m->SetCurrentConnection(type); }
PROBE void probe_sm_connect_tcp(SessionManager* m, const char* address) { m->ConnectTCP(address); }
PROBE void probe_sm_set_type(SessionManager* m, int32_t type) { m->connectionType = type; }
PROBE void probe_sm_zero_types(SessionManager* m) { m->connectionTypes = 0; }
PROBE void probe_sm_hooks_clear() { sessionManagerHooks = {}; }

// MC1-273 (N6): the DirectPlay calls and the hooks logged as the test logs the original's, the results it gives.
namespace {
std::vector<uint32_t> smLog;
int32_t smDpResult = 0;
uint32_t smNextId = 0;
uint32_t smEnumId = 0;
int32_t smSendResult = 0;
uint32_t smMs = 0;
std::deque<std::pair<uint32_t, std::vector<uint8_t>>> smInbox;
std::string smEnumName;
uint32_t smGroupStep = 0;  // (MC1-275: each group made its own id)
std::vector<std::pair<std::vector<uint32_t>, std::string>> smFoundSessions;
std::vector<std::pair<uint32_t, std::string>> smEnumOthers;  // (MC1-272: reported before smEnumId)
int32_t smQueryResult = 0;            // (MC1-272: QueryInterface)
std::vector<uint8_t> smAddress;       // (MC1-272: GetPlayerAddress)
void logText(const char* text) {
  for (const char* c = text ? text : ""; *c; ++c) smLog.push_back(uint8_t(*c));
  smLog.push_back(0xffffffff);
}
void logBytes(const void* data, uint32_t size) {
  const auto* b = static_cast<const uint8_t*>(data);
  for (uint32_t i = 0; i < size; ++i) smLog.push_back(b[i]);
  smLog.push_back(0xffffffff);
}
void logGuid(const LinkUpGuid* guid) {
  if (!guid) return smLog.push_back(0xfffffffe);
  logBytes(guid, 16);
}
struct ProbeDp6 : IDirectPlay3 {
  uint32_t Release() override {
    smEvents.push_back(2);
    delete this;
    return 0;
  }
  int32_t EnumConnections(const LinkUpGuid*, DPENUMCONNECTIONSCALLBACK, void*, uint32_t) override {
    smEvents.push_back(1);
    return 0;
  }
  // As ProbeDp's (MC1-275: connectIPX and connectInternet).
  int32_t InitializeConnection(const void* connection, uint32_t flags) override {
    return ProbeDp().InitializeConnection(connection, flags);
  }
  // The test's inbox (probe_sm7_inbox), as the original's Receive stand-in gives it.
  int32_t Receive(uint32_t* from, uint32_t*, uint32_t, void* data, uint32_t* size) override {
    if (smInbox.empty()) return DPERR_NOMESSAGES;
    auto& [sender, bytes] = smInbox.front();
    *from = sender;
    const uint32_t room = *size;
    *size = uint32_t(bytes.size());
    if (room < bytes.size()) return DPERR_BUFFERTOOSMALL;
    std::memcpy(data, bytes.data(), bytes.size());
    smInbox.pop_front();
    return DP_OK;
  }
  int32_t Send(uint32_t from, uint32_t to, uint32_t flags, const void* data, uint32_t size) override {
    smLog.insert(smLog.end(), {0x68, from, to, flags, size});
    logBytes(data, size);
    return smSendResult;
  }
  int32_t AddPlayerToGroup(uint32_t group, uint32_t player) override {
    smLog.insert(smLog.end(), {0x0c, group, player});
    return smDpResult;
  }
  int32_t Close() override {
    smLog.push_back(0x10);
    return smDpResult;
  }
  int32_t CreateGroup(uint32_t* id, const DPNAME* name, const void* data, uint32_t size, uint32_t flags) override {
    smLog.insert(smLog.end(), {0x14, name->dwSize, name->dwFlags, data ? 1u : 0u, size, flags});
    logText(name->lpszShortNameA);
    smLog.push_back(name->lpszLongNameA ? 1 : 0);
    *id = smNextId;
    smNextId += smGroupStep;
    return smDpResult;
  }
  int32_t CreatePlayer(uint32_t* id, const DPNAME* name, void*, const void* data, uint32_t size,
                       uint32_t flags) override {
    smLog.insert(smLog.end(), {0x18, name->dwSize, name->dwFlags, data ? 1u : 0u, size, flags});
    logText(name->lpszShortNameA);
    smLog.push_back(name->lpszLongNameA ? 1 : 0);
    *id = smNextId;
    return smDpResult;
  }
  int32_t DeletePlayerFromGroup(uint32_t group, uint32_t player) override {
    smLog.insert(smLog.end(), {0x1c, group, player});
    return smDpResult;
  }
  int32_t EnumGroups(const LinkUpGuid* guid, DPENUMPLAYERSCALLBACK2 callback, void* context, uint32_t flags) override {
    smLog.insert(smLog.end(), {0x2c, callback == EnumGroupsCallback ? 2u : callback == EnumPlayersCallback ? 1u : 0u,
                               context != nullptr ? 1u : 0u, flags});
    logGuid(guid);
    return smDpResult;
  }
  int32_t EnumPlayers(const LinkUpGuid* guid, DPENUMPLAYERSCALLBACK2 callback, void* context,
                      uint32_t flags) override {
    smLog.insert(smLog.end(), {0x30, callback == EnumGroupsCallback ? 2u : callback == EnumPlayersCallback ? 1u : 0u,
                               context != nullptr ? 1u : 0u, flags});
    logGuid(guid);
    if (smEnumId && callback == EnumPlayersCallback) {
      DPNAME name;
      name.dwSize = 0x10;
      for (auto& [id, other] : smEnumOthers) {  // (MC1-272)
        name.lpszShortNameA = other.c_str();
        callback(id, 1, &name, 0, context);
      }
      name.lpszShortNameA = smEnumName.c_str();
      return callback(smEnumId, 1, &name, 0, context);
    }
    return smDpResult;
  }
  int32_t EnumSessions(const DPSESSIONDESC2* desc, uint32_t timeout, DPENUMSESSIONSCALLBACK2 callback, void* context,
                       uint32_t flags) override {
    smEvents.push_back(5);
    smLog.insert(smLog.end(), {0x34, desc->dwSize, desc->dwFlags, timeout, callback == enumSessionsCallback ? 1u : 0u,
                               context != nullptr ? 1u : 0u, flags});
    logGuid(&desc->guidInstance);
    logGuid(&desc->guidApplication);
    // the sessions found (probe_mp_enum_sessions, MC1-275), each through the callback
    for (auto& [words, name] : smFoundSessions) {
      DPSESSIONDESC2 found;
      found.dwSize = words[0], found.dwFlags = words[1];
      std::memcpy(&found.guidInstance, &words[2], 16);
      std::memcpy(&found.guidApplication, &words[6], 16);
      found.dwMaxPlayers = words[10], found.dwCurrentPlayers = words[11];
      found.lpszSessionNameA = name.c_str();
      found.lpszPasswordA = nullptr;
      found.dwUser1 = words[16], found.dwUser2 = words[17], found.dwUser3 = words[18], found.dwUser4 = words[19];
      uint32_t wait = 0;
      callback(&found, &wait, 0, context);
    }
    return smDpResult;
  }
  int32_t Open(const DPSESSIONDESC2* desc, uint32_t flags) override {
    smLog.insert(smLog.end(), {0x60, flags, desc->dwFlags, desc->dwMaxPlayers});
    logGuid(&desc->guidInstance);
    return smDpResult;
  }
  int32_t SetGroupData(uint32_t group, const void* data, uint32_t size, uint32_t flags) override {
    smLog.insert(smLog.end(), {0x6c, group, size, flags});
    logBytes(data, size);
    return smDpResult;
  }
  int32_t SetSessionDesc(const DPSESSIONDESC2* desc, uint32_t flags) override {
    smLog.insert(smLog.end(), {0x7c, desc->dwFlags, flags});
    return smDpResult;
  }
  int32_t QueryInterface(const LinkUpGuid* iid, IDirectPlay3** out) override {
    smLog.insert(smLog.end(), {0x00, iid && *iid == IID_IDirectPlay3A ? 1u : 0u});
    *out = smQueryResult == 0 ? new ProbeDp6 : nullptr;
    return smQueryResult;
  }
  int32_t GetPlayerAddress(uint32_t id, void* data, uint32_t* size) override {
    smLog.insert(smLog.end(), {0x48, id, data ? 1u : 0u});
    if (!data) {
      *size = uint32_t(smAddress.size());
      return DPERR_BUFFERTOOSMALL;
    }
    smLog.push_back(*size);
    std::memcpy(data, smAddress.data(), smAddress.size());
    return DP_OK;
  }
};

template <class T>
int32_t indexIn(FLinkedList<T>& list, const T* item) {
  if (!item) return -1;
  int32_t i = 0;
  for (FLink<T>* at = list.head; at; at = at->next, ++i)
    if (at->data == item) return i;
  return -2;
}
template <class T>
T* atIndex(FLinkedList<T>& list, int32_t index) {
  FLink<T>* at = list.head;
  for (int32_t i = 0; i < index && at; ++i) at = at->next;
  return at ? at->data : nullptr;
}
int32_t linkIndex(FLink<FIDPPlayer>* head, FLink<FIDPPlayer>* link) {
  if (!link) return -1;
  int32_t i = 0;
  for (FLink<FIDPPlayer>* at = head; at; at = at->next, ++i)
    if (at == link) return i;
  return -2;
}
void systemCallbackLog(FIDPMessage* message, uintptr_t context) {
  uint32_t type;
  std::memcpy(&type, message->buffer, 4);
  smLog.insert(smLog.end(), {0x118, type, uint32_t(context)});
}
}  // namespace

PROBE void probe_sm6_setup() {
  sessionManagerHooks.createDirectPlay = []() -> IDirectPlay3* { return new ProbeDp6; };
  linkUpHooks.milliseconds = [] { return smMs; };
  sessionManagerHooks.disableCallerID = [] { smLog.push_back(0x74d560); };
  sessionManagerHooks.reEnableCallerID = [] { smLog.push_back(0x74d6d0); };
  sessionManagerHooks.enableDialupNetworking = [](uint32_t autodial) {
    smLog.insert(smLog.end(), {0x750390, autodial});
    return int32_t(0);
  };
}
// A fresh LinkUp heap: each CreatePlayer keeps its 900 messages' buffers in it (the queue's destructor frees only
// the links), and each manager its verifyBuffer.
PROBE void probe_sm6_fresh_heap() {
  DestroyLinkUpHeap();
  InitLinkUpHeap();
}
PROBE void probe_sm6_enum_player(uint32_t id, const char* name) {
  smEnumId = id;
  smEnumName = name ? name : "";
}
PROBE int32_t probe_sm6_log(uint32_t* out, int32_t cap) {
  const int32_t n = int32_t(smLog.size());
  for (int32_t i = 0; i < n && i < cap; ++i) out[i] = smLog[i];
  smLog.clear();
  return n;
}
PROBE void probe_sm6_dp(int32_t result, uint32_t nextId) {
  smDpResult = result;
  smNextId = nextId;
}
// newPlayerNumbers[6], sessionLocked, DisabledCallerID, removingPlayer, launchedFromLobby: read (set 0) or set (1).
PROBE void probe_sm6_globals(int32_t set, uint32_t* words) {
  if (set) {
    std::memcpy(newPlayerNumbers, words, 24);
    sessionLocked = int32_t(words[6]);
    DisabledCallerID = int32_t(words[7]);
    removingPlayer = int32_t(words[8]);
    launchedFromLobby = int32_t(words[9]);
    return;
  }
  std::memcpy(words, newPlayerNumbers, 24);
  words[6] = uint32_t(sessionLocked);
  words[7] = uint32_t(DisabledCallerID);
  words[8] = uint32_t(removingPlayer);
  words[9] = uint32_t(launchedFromLobby);
}
// What the test compares of a manager after each step (test_sessionmanager.py n6_state).
PROBE int32_t probe_sm6_state(SessionManager* m, uint32_t* out) {
  int32_t n = 0;
  auto put = [&](uint32_t v) { out[n++] = v; };
  auto text = [&](const char* s, int32_t cap) {
    int32_t k = 0;
    for (; k < cap && s[k]; ++k) put(uint8_t(s[k]));
    put(0xffffffff);
  };
  put(uint32_t(m->players.count));
  for (FLink<FIDPPlayer>* at = m->players.head; at; at = at->next) {
    FIDPPlayer* p = at->data;
    for (uint32_t v : {p->id, p->flags, uint32_t(p->playerNumber), p->x5e4, p->x5ec, p->lastLatency,
                       uint32_t(p->sendCount), uint32_t(p->nextToProcess), uint32_t(p->verifyList.count),
                       uint32_t(p->groups.count)})
      put(v);
    for (FLink<uint32_t>* g = p->groups.head; g; g = g->next) put(*g->data);
    text(p->shortName, 0x7f);
  }
  put(uint32_t(linkIndex(m->players.head, m->players.current)));
  put(uint32_t(m->groups.count));
  for (FLink<FIDPGroup>* at = m->groups.head; at; at = at->next) {
    FIDPGroup* g = at->data;
    for (uint32_t v : {g->id, g->x8, g->flags, g->dataSize, g->data ? 1u : 0u, uint32_t(g->players.count)}) put(v);
    for (FLink<uint32_t>* p = g->players.head; p; p = p->next) put(*p->data);
    if (g->data) for (uint32_t i = 0; i < g->dataSize; ++i) put(static_cast<uint8_t*>(g->data)[i]);
    text(g->shortName, 0x40);
  }
  put(uint32_t(m->sessions.count));
  for (FLink<FIDPSession>* at = m->sessions.head; at; at = at->next) {
    const FIDPSession* s = at->data;
    uint32_t words[20];
    std::memcpy(words, &s->desc, 8);
    std::memcpy(words + 2, &s->desc.guidInstance, 16);
    std::memcpy(words + 6, &s->desc.guidApplication, 16);
    words[10] = s->desc.dwMaxPlayers;
    words[11] = s->desc.dwCurrentPlayers;
    words[12] = s->desc.lpszSessionNameA == s->name ? 1 : s->desc.lpszSessionNameA ? 2 : 0;
    words[13] = s->desc.lpszPasswordA == s->password ? 1 : s->desc.lpszPasswordA ? 2 : 0;
    words[14] = s->desc.dwReserved1, words[15] = s->desc.dwReserved2, words[16] = s->desc.dwUser1;
    words[17] = s->desc.dwUser2, words[18] = s->desc.dwUser3, words[19] = s->desc.dwUser4;
    for (uint32_t w : words) put(w);
    text(s->name, 0x40);
  }
  put(uint32_t(indexIn(m->sessions, m->currentSession)));
  put(uint32_t(m->x7c.count));
  put(uint32_t(indexIn(m->players, static_cast<const FIDPPlayer*>(m->localPlayer))));
  for (uint32_t v : {m->localId, m->serverId, m->isServer, m->x134, m->x138, m->xbc, m->autodial,
                     uint32_t(m->connectionType), m->xe8, m->directPlay ? 1u : 0u,
                     uint32_t(m->emptyQueue ? m->emptyQueue->count : -1),
                     uint32_t(m->systemMessages ? m->systemMessages->count : -1)})
    put(v);
  for (int32_t v : m->playerIds) put(uint32_t(v));
  for (int32_t i = 0; i < 12; ++i) put(m->x_a8 ? m->x_a8[i] : 0xffff);
  for (int32_t v : m->playerOrder) put(uint32_t(v));
  return n;
}
PROBE void probe_sm6_set(SessionManager* m, int32_t field, uint32_t value) {
  switch (field) {
    case 0: m->connectionType = int32_t(value); break;
    case 1: m->isServer = value; break;
    case 2: m->x138 = value; break;
    case 3: m->autodial = value; break;
    case 4: m->xe8 = value; break;
    case 5: m->localId = value; break;
    case 6: m->systemCallback = value ? systemCallbackLog : nullptr, m->systemContext = value; break;
    default: m->playerOrder[field - 10] = int32_t(value); break;
  }
}
// Player `index`'s field: 0 x5ec, 1 x5e4, 2 playerNumber, 3 lastLatency, 4 sendCount, 5 nextToProcess.
PROBE void probe_sm6_player_set(SessionManager* m, int32_t index, int32_t field, uint32_t value) {
  FIDPPlayer* p = atIndex(m->players, index);
  switch (field) {
    case 0: p->x5ec = value; break;
    case 1: p->x5e4 = value; break;
    case 2: p->playerNumber = int32_t(value); break;
    case 3: p->lastLatency = value; break;
    case 4: p->sendCount = uint8_t(value); break;
    default: p->nextToProcess = uint8_t(value); break;
  }
}
PROBE void probe_sm6_player_verify(SessionManager* m, int32_t index, FIDPMessage* message) {
  atIndex(m->players, index)->AddToVerifyList(message);
}
PROBE void probe_sm6_system_add(SessionManager* m, FIDPMessage* message) { m->systemMessages->Add(message); }
// A DPMSG_CREATEPLAYERORGROUP in the port's layout (FIX (A): its names' pointers), into the message's buffer.
PROBE void probe_sm6_create_message(FIDPMessage* message, uint32_t playerType, uint32_t id, uint32_t parent,
                                    uint32_t flags, const char* shortName, const char* longName) {
  static std::vector<std::string> names;
  names.emplace_back(shortName ? shortName : "");
  names.emplace_back(longName ? longName : "");
  DPMSG_CREATEPLAYERORGROUP made;
  made.dwType = 3;
  made.dwPlayerType = playerType;
  made.dpId = id;
  made.dpnName.dwSize = 0x10;
  made.dpnName.lpszShortNameA = shortName ? names[names.size() - 2].c_str() : nullptr;
  made.dpnName.lpszLongNameA = longName ? names.back().c_str() : nullptr;
  made.dpIdParent = parent;
  made.dwFlags = flags;
  message->SetMessageBuffer(&made, sizeof made);
}

// The N6 calls by number (test_sessionmanager.py N6_OPS); pointers out as indexes in their lists.
PROBE int32_t probe_sm6_call(SessionManager* m, int32_t op, uint32_t a, uint32_t b, uint32_t c, uint32_t d,
                             const char* text, const uint8_t* bytes, char* out) {
  DPNAME name;
  name.dwSize = 0x10;
  name.lpszShortNameA = text;
  name.lpszLongNameA = nullptr;
  LinkUpGuid guid;
  if (bytes) std::memcpy(&guid, bytes, 16);
  switch (op) {
    case 0: return EnumPlayersCallback(a, b, &name, c, d ? m : nullptr);
    case 1: return EnumGroupsCallback(a, b, &name, c, d ? m : nullptr);
    case 2: {  // a DPSESSIONDESC2 of 20 words (bytes), its name text; through the callback (d 1) or AddSession
      DPSESSIONDESC2 desc;
      uint32_t w[20];
      std::memcpy(w, bytes, 80);
      desc.dwSize = w[0], desc.dwFlags = w[1];
      std::memcpy(&desc.guidInstance, w + 2, 16);
      std::memcpy(&desc.guidApplication, w + 6, 16);
      desc.dwMaxPlayers = w[10], desc.dwCurrentPlayers = w[11];
      desc.lpszSessionNameA = text;
      desc.lpszPasswordA = nullptr;
      desc.dwUser1 = w[16], desc.dwUser2 = w[17], desc.dwUser3 = w[18], desc.dwUser4 = w[19];
      uint32_t timeout = 0;
      if (d == 1) return enumSessionsCallback(&desc, &timeout, a, c ? m : nullptr);
      return SessionManager::AddSession(m, &desc, &timeout, a, reinterpret_cast<void*>(uintptr_t(0x1000)));
    }
    case 3: return indexIn(m->players, m->GetPlayer(a));
    case 4: return indexIn(m->groups, m->GetGroup(a));
    case 5: return indexIn(m->players, m->GetPlayerNumber(int32_t(a)));
    case 6: return indexIn(m->sessions, m->FindMatchingSession(&guid));
    case 7: return m->ReadyToChooseServer();
    case 8: return m->GetAverageBandwidth(nullptr);
    case 9: return m->CreatePlayer(text);
    case 10: {  // a copy of session a (or a new one: the bytes' 20 words) hosted
      FIDPSession* s = atIndex(m->sessions, int32_t(a));
      return m->HostSession(*s, text);
    }
    case 11: return m->JoinSession(&guid, text);
    case 12: m->SendSystemInformation(); return 0;
    case 13: {
      uint8_t message[12] = {};
      std::memcpy(message + 8, &b, 4);
      m->ProcessSystemInfoMessage(message, a);
      return 0;
    }
    case 14: return m->LockSession();
    case 15: return m->LeaveSession();
    case 16: {
      uint32_t id = 0;
      m->CreateGroup(&id, text, b ? bytes : nullptr, b, c);
      return int32_t(id);
    }
    case 17: return m->AddPlayerToGroup(a, b);
    case 18: return m->RemovePlayerFromGroup(a, b);
    case 19: m->SetGroupData(a, b ? bytes : nullptr, b, c); return 0;
    case 20: return m->RemovePlayerWithID(a);
    case 21: m->ClearSessionList(); return 0;
    case 22: {
      FLinkedList<FIDPSession>* l = m->GetSessions();
      return l ? (l == &m->sessions ? 1 : 2) : 0;
    }
    case 23: return m->GetPlayers(int32_t(a) < 0 ? nullptr : atIndex(m->sessions, int32_t(a))) == &m->players;
    case 24: m->EnumeratePlayers(int32_t(a) < 0 ? nullptr : atIndex(m->sessions, int32_t(a))); return 0;
    case 25: return m->GetGroups(int32_t(a) < 0 ? nullptr : atIndex(m->sessions, int32_t(a))) == &m->groups;
    case 26: return m->ProcessSystemMessages();
    case 27: m->StartGame(); return 0;
    case 28: m->SwitchServers(); return 0;
    case 29: m->GivePlayerAnID(atIndex(m->players, int32_t(a))); return 0;
    case 30: m->AddPlayerOrGroup(a, b, c, &name, d); return 0;
    case 31: m->PlayerOrGroupLeaving(a, b); return 0;
    case 32: m->DeletePlayerOrGroup(a, b); return 0;
    case 33: out[0] = 0; m->GetProfileData(out); return 0;
    case 34: return m->GetStats(out);
    case 35: OutputSessionManagerStats(); return 0;
    case 36: return m->RemovePlayerFromGame(atIndex(m->players, int32_t(a)));
    default: return -999;
  }
}

// ---- MC1-274 (N7): the guaranteed layer (tests/differential/test_session_messages.py)
namespace {
void applicationCallbackLog(FIDPMessage* message, uintptr_t context) {
  smLog.insert(smLog.end(), {0x110, message->fromId, message->dataSize, uint32_t(context)});
  logBytes(message->buffer, message->dataSize);
}
void fileCallbackLog(const char* fileName, uintptr_t context) {
  smLog.insert(smLog.end(), {0x128, uint32_t(context)});
  logText(fileName);
}
void fileDoneLog(const char* fileName, uintptr_t context) {
  smLog.insert(smLog.end(), {0x24, uint32_t(context)});
  logText(fileName);
}
void putMessage(const std::function<void(uint32_t)>& put, const FIDPMessage* m) {
  for (uint32_t v : {m->dataSize, m->playerId, m->fromId, m->sendTime, m->firstSendTime, m->resendCount,
                     m->inVerifyList})
    put(v);
  const uint32_t n = m->dataSize < m->bufferSize ? m->dataSize : m->bufferSize;
  for (uint32_t i = 0; i < n; ++i) put(m->buffer[i]);
  put(0xffffffff);
}
}  // namespace

PROBE void probe_sm7_send_result(int32_t result) { smSendResult = result; }
PROBE void probe_sm7_ms(uint32_t ms) { smMs = ms; }
PROBE void probe_sm7_inbox(uint32_t from, const uint8_t* bytes, uint32_t size) {
  smInbox.emplace_back(from, std::vector<uint8_t>(bytes, bytes + size));
}
PROBE int32_t probe_sm7_inbox_left() { return int32_t(smInbox.size()); }
PROBE void probe_sm7_inbox_clear() { smInbox.clear(); }
PROBE void probe_sm7_msg_from(FIDPMessage* message, uint32_t from) { message->fromId = from; }
PROBE void probe_sm7_msg_to(FIDPMessage* message, uint32_t to) { message->playerId = to; }
PROBE void probe_sm7_zero_allocs(int32_t on) { heapZeroAllocations = on != 0; }
PROBE void probe_sm7_verify_bytes(SessionManager* m, uint8_t* out) { std::memcpy(out, m->verifyBuffer, 0xd800); }
// field 0 the application callback (context value, 0 none), 1 the file callback, 2 xb98, 3 lastCounter, 4 xb44,
// 5 serverId.
PROBE void probe_sm7_set(SessionManager* m, int32_t field, uint32_t value) {
  switch (field) {
    case 0: m->applicationCallback = value ? applicationCallbackLog : nullptr, m->applicationContext = value; break;
    case 1: m->fileCallback = value ? fileCallbackLog : nullptr, m->fileContext = value; break;
    case 2: m->xb98 = value; break;
    case 3: m->lastCounter = value; break;
    case 4: m->xb44 = value; break;
    default: m->serverId = value; break;
  }
}
// Player `index`'s field: 0 x5e0, 1 x5e8, 2 latencies[0..4] (value: index << 24 | latency), 3 nextIncoming.
PROBE void probe_sm7_player_set(SessionManager* m, int32_t index, int32_t field, uint32_t value) {
  FIDPPlayer* p = atIndex(m->players, index);
  switch (field) {
    case 0: p->x5e0 = value; break;
    case 1: p->x5e8 = value; break;
    case 2: p->latencies[value >> 24] = int32_t(value & 0xffffff); break;
    default: p->nextIncoming = uint8_t(value); break;
  }
}
PROBE void probe_sm7_list_add(SessionManager* m, int32_t list, FIDPMessage* message) {
  FIDPMsgList* lists[] = {m->applicationMessages, m->x50, m->x54, m->x58, m->emptyQueue};
  if (list == 4) m->AddMessageToEmptyQueue(message);
  else lists[list]->Add(message);
}
// What test_session_messages.py n7_state reads of the original.
PROBE int32_t probe_sm7_state(SessionManager* m, uint32_t* out) {
  int32_t n = 0;
  std::function<void(uint32_t)> put = [&](uint32_t v) { out[n++] = v; };
  auto text = [&](const char* s) {
    for (const char* c = s ? s : ""; *c; ++c) put(uint8_t(*c));
    put(0xffffffff);
  };
  for (FLink<FIDPPlayer>* at = m->players.head; at; at = at->next) {
    FIDPPlayer* p = at->data;
    put(uint32_t(p->verifyList.count));
    for (FLink<FIDPMessage>* v = p->verifyList.head; v; v = v->next) putMessage(put, v->data);
    for (uint32_t v : {uint32_t(p->latencyIndex), uint32_t(p->latencies[0]), uint32_t(p->latencies[1]),
                       uint32_t(p->latencies[2]), uint32_t(p->latencies[3]), uint32_t(p->latencies[4]),
                       uint32_t(p->averageLatency), uint32_t(p->nextToProcess), uint32_t(p->nextIncoming),
                       uint32_t(p->incomingCount), p->x5e0, p->x5e8})
      put(v);
    for (uint32_t i = 0; i < 0x100; ++i)
      if (p->incoming[i]) put(i), putMessage(put, p->incoming[i]);
    put(0xffffffff);
  }
  for (uint8_t* b : m->verifyBuffers) {
    const uint32_t size = 3 + uint32_t(b[2]) * 6;
    for (uint32_t i = 0; i < size; ++i) put(b[i]);
    put(0xffffffff);
  }
  for (FIDPMsgList* list : {m->applicationMessages, m->x50, m->x54, m->x58}) {
    put(uint32_t(list->count));
    for (FIDPMsgLink* at = list->head; at; at = at->next) putMessage(put, at->message);
  }
  for (FLinkedList<FileTransferInfo>* list : {&m->filesToSend, &m->filesToReceive}) {
    put(uint32_t(list->count));
    for (FLink<FileTransferInfo>* at = list->head; at; at = at->next) {
      FileTransferInfo* f = at->data;
      put(f->transferId), put(f->fileSize), put(f->done ? 1 : 0);
      text(f->fileName);
      text(f->directory);
    }
  }
  for (uint32_t v : {m->xb44, m->lastCounter, m->xb98, uint32_t(inReceiveThread), uint32_t(m->emptyQueue->count)})
    put(v);
  return n;
}
// The N7 calls by number (test_session_messages.py); `bytes` (0x200) in and out for the sends' messages.
PROBE int32_t probe_sm7_call(SessionManager* m, int32_t op, uint32_t a, uint32_t b, uint32_t c, FIDPMessage* message,
                             const char* text, const char* text2, uint8_t* bytes) {
  auto player = [&](uint32_t i) { return int32_t(i) < 0 ? nullptr : atIndex(m->players, int32_t(i)); };
  switch (op) {
    case 0: return m->SendVerifies();
    case 1: m->ProcessMessages(); return 0;
    case 2: m->ProcessGuaranteedMessages(); return 0;
    case 3: return m->ProcessApplicationMessages();
    case 4: return m->ReceiveThread();
    case 5: m->RTProcessApplicationMessage(message); return 0;
    case 6: m->RTHandleNewGuaranteedMessage(message, player(a)); return 0;
    case 7: return int32_t(m->RTGetIDFromPlayerNumber(int32_t(a)));
    case 8: return indexIn(m->players, m->RTGetPlayer(a));
    case 9: m->UpdatePlayerGuaranteedMessages(player(a), b); return 0;
    case 10: m->UpdateGuaranteedMessages(); return 0;
    case 11: m->UpdateFilesToSend(); return 0;
    case 12: {  // a: 0 the players, else that group's
      if (a == 0) {
        m->SetupMessageSendCounts(bytes, &m->players);
        return 0;
      }
      FLinkedList<FIDPPlayer> list;
      m->GetPlayerListForGroup(a, &list);
      m->SetupMessageSendCounts(bytes, &list);
      while (list.head) list.Del(list.head->data);
      return 0;
    }
    case 13: return m->SendPing();
    case 14: m->SendPlayersInGroupMessages(a); return 0;
    case 15: m->SendPreIDGuaranteedMessages(); return 0;
    case 16: m->SendMessageToGroupGuaranteed(a, bytes, b); return 0;
    case 17: {  // the list's players as indexes, into bytes
      FLinkedList<FIDPPlayer> list;
      m->GetPlayerListForGroup(a, &list);
      int32_t k = 0;
      for (FLink<FIDPPlayer>* at = list.head; at; at = at->next) bytes[k++] = uint8_t(indexIn(m->players, at->data));
      while (list.head) list.Del(list.head->data);
      return k;
    }
    case 18: return int32_t(m->TallyLatencies());
    case 19: m->ProcessLatencyMessage(bytes, a); return 0;
    case 20: m->SendLatencyInfo(); return 0;
    case 21: m->SendMessageToPlayerGuaranteed(a, bytes, b, int32_t(c)); return 0;
    case 22: m->SendMessageToServerGuaranteed(bytes, b); return 0;
    case 23: m->BroadcastMessage(bytes, b); return 0;
    case 24: m->SendMessageToServer(bytes, b); return 0;
    case 25: return m->SendMessageA(a, bytes, b);
    case 26: return m->BroadcastFile(text, text2, c ? fileDoneLog : nullptr);
    case 27: m->SendMessageFromInfo(message); return 0;
    case 28: m->HandleApplicationMessage(message); return 0;
    case 29: m->HandlePingUpdate(message); return 0;
    case 30: {  // ShiftPointerArray on ten words (bytes), from a, last b
      void* words[10];
      for (int32_t i = 0; i < 10; ++i) {
        uint32_t w;
        std::memcpy(&w, bytes + 4 * i, 4);
        words[i] = reinterpret_cast<void*>(uintptr_t(w));
      }
      ShiftPointerArray(words, int32_t(a), int32_t(b));
      for (int32_t i = 0; i < 10; ++i) {
        const uint32_t w = uint32_t(reinterpret_cast<uintptr_t>(words[i]));
        std::memcpy(bytes + 4 * i, &w, 4);
      }
      return 0;
    }
    case 31: {
      const int32_t x = int32_t(a), y = int32_t(b);
      return comparePlayerLatencies(&x, &y);
    }
    default: return -999;
  }
}

// ---- MC1-275 (N8): MultiPlayer (tests/differential/test_multiplayer.py)
namespace {
uint32_t mpLobbyResult = 0;
Mission mpMission;
Scenario* mpScenario = nullptr;
int32_t mpLogistics = 0;  // (globalLogPtr's stand-in: only its presence is read)
aObject* mpScreens[4] = {};
template <uint32_t Code>
void mpHandler(uint32_t from, const void* body) {
  uint32_t word;
  std::memcpy(&word, body, 4);
  smLog.insert(smLog.end(), {Code, from, word});
}
aObject* mpScreen(uint32_t index) { return index >= 1 && index <= 3 ? mpScreens[index] : nullptr; }
uint32_t mpScreenIndex(aObject* screen) {
  for (uint32_t i = 1; i <= 3; ++i)
    if (screen == mpScreens[i]) return i;
  return screen ? 9 : 0;
}
// The original's offsets of MultiPlayer's words the test sets and compares (test_multiplayer.py WORDS).
uint32_t* mpWord(MultiPlayer* p, uint32_t offset) {
  switch (offset) {
    case 0x0c: return &p->allPlayerGroup;
    case 0x10: return &p->innerSphereGroup;
    case 0x14: return &p->clanGroup;
    case 0x18: return reinterpret_cast<uint32_t*>(&p->teamTarget);
    case 0x1c: return &p->enemyGroup;
    case 0x20: return &p->serverId;
    case 0x24: return &p->hostId;
    case 0x28: return reinterpret_cast<uint32_t*>(&p->numLocalMovers);
    case 0x2c: return reinterpret_cast<uint32_t*>(&p->numMovers);
    case 0x30: return reinterpret_cast<uint32_t*>(&p->numTurrets);
    case 0x2e4: return reinterpret_cast<uint32_t*>(&p->sendingToSelf);
    case 0x2e8: return reinterpret_cast<uint32_t*>(&p->isServer);
    case 0x2ec: return reinterpret_cast<uint32_t*>(&p->isHost);
    case 0x2f0: return reinterpret_cast<uint32_t*>(&p->hostLeft);
    case 0x2f4: return reinterpret_cast<uint32_t*>(&p->localPlayer);
    case 0x2f8: return reinterpret_cast<uint32_t*>(&p->localTeam);
    case 0x3cc: return reinterpret_cast<uint32_t*>(&p->inMission);
    case 0x3d0: return reinterpret_cast<uint32_t*>(&p->held);
    case 0x3d4: return &p->result;
    case 0x414: return reinterpret_cast<uint32_t*>(&p->nextMoverUpdate);
    case 0x418: return reinterpret_cast<uint32_t*>(&p->moverUpdateFrequency);
    case 0x420: return reinterpret_cast<uint32_t*>(&p->nextTurretUpdate);
    case 0x424: return reinterpret_cast<uint32_t*>(&p->turretUpdateFrequency);
    case 0x42c: return &p->x42c;
    case 0x430: return reinterpret_cast<uint32_t*>(&p->nextWorldStateUpdate);
    case 0x434: return reinterpret_cast<uint32_t*>(&p->worldStateUpdateFrequency);
    case 0x438: return reinterpret_cast<uint32_t*>(&p->numWeaponHitChunks);
    case 0x143c: return reinterpret_cast<uint32_t*>(&p->numWorldStateChunks);
    default: break;
  }
  if (offset >= 0x39c && offset < 0x3b4) return reinterpret_cast<uint32_t*>(&p->checkedIn[(offset - 0x39c) / 4]);
  if (offset >= 0x3b4 && offset < 0x3cc) return reinterpret_cast<uint32_t*>(&p->sessionCheckedIn[(offset - 0x3b4) / 4]);
  if (offset >= 0x3d8 && offset < 0x408) return &p->playerGroups[(offset - 0x3d8) / 8][(offset - 0x3d8) / 4 % 2];
  return nullptr;
}
}  // namespace

PROBE void probe_mp_setup() {
  if (systemHeap == nullptr) {
    systemHeap = new UserHeap;
    systemHeap->init(0x400000, "SystemHeap");
  }
  for (auto& screen : mpScreens) screen = static_cast<aObject*>(::operator new(sizeof(aObject)));
  MultiPlayerHooks& h = multiPlayerHooks;
  h = {};
  h.handleAppPlayerCheckIn = mpHandler<0x601ea0>;
  h.handleAppChat = [](FIDPMessage* m, void* data) {
    smLog.insert(smLog.end(), {0x601df0, m->fromId, data ? 1u : 0u});
  };
  h.sendChat = [](MultiPlayer*, uint32_t to, const char* text) {
    smLog.insert(smLog.end(), {0x606690, to});
    logText(text);
  };
  h.sendPlayerSetup = [](MultiPlayer*, uint32_t to, uint32_t server, uint32_t is, uint32_t clan, int32_t a,
                         int32_t b) {
    smLog.insert(smLog.end(), {0x6068b0, to, server, is, clan, uint32_t(a), uint32_t(b)});
  };
  h.sendStartScenario = [](MultiPlayer* p, uint32_t* ids, const char* text) {
    smLog.insert(smLog.end(), {0x606f70, ids == reinterpret_cast<uint32_t*>(p->checkedIn) ? 1u : 0u});
    logText(text);
  };
  h.handleAppPlayerSetup = mpHandler<0x601f90>;
  h.handleAppPlayerCheckInReceipt = mpHandler<0x6020f0>;
  h.handleAppStartPlanning = mpHandler<0x602190>;
  h.handleAppStartScenario = mpHandler<0x6023b0>;
  h.handleAppEndScenario = mpHandler<0x602590>;
  h.handleAppPlayerOrder = mpHandler<0x6025b0>;
  h.handleAppPlayerMoverGroup = mpHandler<0x603040>;
  h.handleAppPlayerArtillery = mpHandler<0x6031a0>;
  h.handleAppMoverUpdate = mpHandler<0x603270>;
  h.handleAppTurretUpdate = mpHandler<0x603440>;
  h.handleAppMoverWeaponFireUpdate = mpHandler<0x603590>;
  h.handleAppTurretWeaponFireUpdate = mpHandler<0x603650>;
  h.handleAppMoverCriticalHitUpdate = mpHandler<0x603730>;
  h.handleAppWeaponHitUpdate = mpHandler<0x6038a0>;
  h.handleAppWorldStateUpdate = mpHandler<0x603b20>;
  h.handleAppPlayerUpdate = mpHandler<0x603f80>;
  h.handleAppReadyForBattle = mpHandler<0x6021b0>;
  h.handleAppFileInquiry = mpHandler<0x604070>;
  h.handleAppFileReport = mpHandler<0x604160>;
  h.handleAppLoadMission = mpHandler<0x6041c0>;
  h.handleAppStart = mpHandler<0x604200>;
  h.handleAppJoinTeam = mpHandler<0x602260>;
  h.handleAppSwitchScreen = mpHandler<0x602380>;
  h.handleAppRPUpdate = mpHandler<0x6022b0>;
  h.handleAppTechbaseChange = mpHandler<0x602330>;
  h.handleDeployForceMessage = mpHandler<0x6fdbd0>;
  h.handleRemoveForceMessage = mpHandler<0x6fde30>;
  h.handlePrepareScenarioMessage = [] { smLog.push_back(0x6fe670); };
  h.handleLostPlayer = [](uint32_t id, int32_t teammate) {
    smLog.insert(smLog.end(), {0x6fe570, id, uint32_t(teammate)});
  };
  h.someoneCheckedIn = [] { smLog.push_back(0x70ef90); };
  h.cancelBool = [](int32_t) {};
  logScreenHooks.destroyMultiplayer = [] { smLog.push_back(0x6f0b60); };
  sessionManagerHooks.setupLobbyConnection = [](SessionManager*, void (*status)(), void (*done)()) {
    smLog.insert(smLog.end(), {0x750c00, status == ShowConnectStatus ? 1u : status ? 2u : 0u,
                               done == DestroyConnectStatusWindow ? 1u : done ? 2u : 0u});
    return mpLobbyResult;
  };
}
PROBE void probe_mp_lobby_result(uint32_t result) { mpLobbyResult = result; }
PROBE MultiPlayer* probe_mp_new(SessionManager* m) {
  auto* p = new MultiPlayer;
  p->sessionManager = m;
  events.MPlayer = p;
  return p;
}
PROBE void probe_mp_delete(MultiPlayer* p) {
  delete p;
  events.MPlayer = nullptr;
}
PROBE SessionManager* probe_mp_manager(MultiPlayer* p) { return static_cast<SessionManager*>(p->sessionManager); }
PROBE void probe_mp_set_manager(MultiPlayer* p, SessionManager* m) { p->sessionManager = m; }
PROBE void probe_mp_set(MultiPlayer* p, uint32_t offset, uint32_t value) {
  if (offset == 0x41c) p->moverUpdateNumber = uint16_t(value);
  else if (offset == 0x428) p->turretUpdateNumber = uint16_t(value);
  else if (offset >= 0x64 && offset < 0xc4) p->roster[(offset - 0x64) / 4] = nullptr;
  else if (uint32_t* w = mpWord(p, offset)) *w = value;
}
PROBE void probe_mp_names(MultiPlayer* p, const char* session, const char* player) {
  std::memcpy(p->sessionName, session, 0x50);
  std::memcpy(p->playerName, player, 0x50);
}
// The words test_multiplayer.py mp_state reads from the original, in its order.
PROBE int32_t probe_mp_state(MultiPlayer* p, uint32_t* out, const uint32_t* offsets, int32_t count) {
  int32_t n = 0;
  out[n++] = p->sessionManager ? 1 : 0;
  out[n++] = p->messageBuffer ? 1 : 0;
  for (int32_t i = 0; i < count; ++i) {
    const uint32_t offset = offsets[i];
    if (offset == 0x41c) out[n++] = p->moverUpdateNumber;
    else if (offset == 0x428) out[n++] = p->turretUpdateNumber;
    else out[n++] = *mpWord(p, offset);
  }
  for (GameObject* g : p->roster) out[n++] = g ? 1 : 0;
  for (int32_t i = 0; i < 6; ++i)
    for (GameObject* g : p->commanders[i]) out[n++] = g ? 1 : 0;
  for (const char* text : {p->sessionName, p->playerName}) {
    for (int32_t i = 0; i < 0x50 && text[i]; ++i) out[n++] = uint8_t(text[i]);
    out[n++] = 0xffffffff;
  }
  out[n++] = p->chatCallback == multiPlayerHooks.handleAppChat && p->chatCallback ? 1 : p->chatCallback ? 2 : 0;
  return n;
}
// The globals: NumLANPlayers, isMPlayerGame, BadSessionCounter, scenarioPrepared, LastConnectionType, whackTimer,
// EventsToMissionResultsScreen, a startup pak file, globalLogPtr, the current, session, main and file screens (0 none,
// 1 to 3), screenState, missionNumber, the mission (0 none), its over, the scenario's noise (-1 none), the three
// broadcast frequencies' bits; read (set 0) or set (1).
PROBE void probe_mp_world(int32_t set, uint32_t* w) {
  if (set) {
    NumLANPlayers = int32_t(w[0]), isMPlayerGame = int32_t(w[1]), BadSessionCounter = int32_t(w[2]);
    scenarioPrepared = int32_t(w[3]), LastConnectionType = w[4], whackTimer = int32_t(w[5]);
    events.EventsToMissionResultsScreen = int32_t(w[6]);
    shell.startupPakFile = w[7] ? const_cast<char*>("startup.pak") : nullptr;
    globalLogPtr = w[8] ? &mpLogistics : nullptr;
    logFields.currentScreen = mpScreen(w[9]), logFields.sessionScreen = mpScreen(w[10]);
    logFields.mainScreen = mpScreen(w[11]), logFields.fileScreenA = mpScreen(w[12]);
    logFields.screenState = int32_t(w[13]), logFields.missionNumber = int32_t(w[14]);
    events.mission = w[15] ? &mpMission : nullptr;
    mpMission.over = int32_t(w[16]);
    if (int32_t(w[17]) < 0) {
      events.scenario = nullptr;
    } else {
      if (mpScenario == nullptr) mpScenario = new Scenario;
      mpScenario->noise = int32_t(w[17]);
      events.scenario = mpScenario;
    }
    std::memcpy(MultiplayBroadcastFrequencies, w + 18, 12);
    return;
  }
  w[0] = uint32_t(NumLANPlayers), w[1] = uint32_t(isMPlayerGame), w[2] = uint32_t(BadSessionCounter);
  w[3] = uint32_t(scenarioPrepared), w[4] = LastConnectionType, w[5] = uint32_t(whackTimer);
  w[6] = uint32_t(events.EventsToMissionResultsScreen), w[7] = shell.startupPakFile ? 1 : 0;
  w[8] = globalLogPtr ? 1 : 0;
  w[9] = mpScreenIndex(logFields.currentScreen), w[10] = mpScreenIndex(logFields.sessionScreen);
  w[11] = mpScreenIndex(logFields.mainScreen), w[12] = mpScreenIndex(logFields.fileScreenA);
  w[13] = uint32_t(logFields.screenState), w[14] = uint32_t(logFields.missionNumber);
  w[15] = events.mission ? 1 : 0, w[16] = uint32_t(mpMission.over);
  w[17] = events.scenario ? uint32_t(events.scenario->noise) : 0xffffffff;
  std::memcpy(w + 18, MultiplayBroadcastFrequencies, 12);
}
PROBE int32_t probe_mp_callbacks(SessionManager* m) {
  return (m->applicationCallback == MultiPlayerApplicationCallback ? 1 : 0) |
         (m->systemCallback == MultiPlayerSystemCallback ? 2 : 0) |
         (m->fileCallback == MultiPlayerFileReceivedCallback ? 4 : 0) |
         (m->applicationContext == 0 && m->systemContext == 0 && m->fileContext == 0 ? 8 : 0);
}

// The N8 calls by number (test_multiplayer.py); text and text2 null for the session's own names.
PROBE int32_t probe_mp_call(MultiPlayer* p, int32_t op, uint32_t a, uint32_t b, const char* text, const char* text2,
                            FIDPMessage* message, const uint8_t* bytes) {
  switch (op) {
    case 0: p->init(); return 0;
    case 1: return p->init(0x7d000, 0x100, 0x64);
    case 2: p->initUpdateFrequencies(); return 0;
    case 3: {  // init(FitIniFile*) on file text's [Multiplayer] block
      FitIniFile file;
      if (file.open(text, READ, 50) != 0 || file.seekBlock("Multiplayer") != 0) return -999;
      const int32_t result = p->init(&file);
      file.close();
      return result;
    }
    case 4: return p->numPlayers();
    case 5: return int32_t(p->setupLobbyGame());
    case 6: return p->connectIPX();
    case 7: return p->connectInternet(text);
    case 8: return p->createSession(text, text2, int32_t(a));
    case 9: return p->joinSession(text, text2);
    case 10: return p->sendToHost(const_cast<uint8_t*>(bytes), int32_t(a), int32_t(b));
    case 11: p->setServer(a); return 0;
    case 12: return p->playersInSession();
    case 13:
    case 14: {  // the team's group id (0: none)
      FLinkedList<uint32_t>* team = op == 13 ? p->playersOnHomeTeam() : p->playersOnEnemyTeam();
      if (team == nullptr) return 0;
      for (FLink<FIDPGroup>* at = probe_mp_manager(p)->groups.head; at; at = at->next)
        if (&at->data->players == team) return int32_t(at->data->id);
      return -1;
    }
    case 15: return p->isMyTeammate(a);
    case 16: return p->allPlayersCheckedIn();
    case 17: p->switchServers(); return 0;
    case 18: p->playerLeftGame(a); return 0;
    case 19: p->leaveSession(); return 0;
    case 20: p->resetForNewGame(); return 0;
    case 21: p->initStartupParameters(); return 0;
    case 22: p->destroy(); return 0;
    case 23: handleSysCreatePlayer(bytes); return 0;
    case 24: handleSysAddPlayerToGroup(bytes); return 0;
    case 25: handleAppNewServer(a, bytes); return 0;
    case 26: handleLocalPlayerRemoved(a, bytes); return 0;
    case 27: MultiPlayerSystemCallback(message, 0); return 0;
    case 28: MultiPlayerApplicationCallback(message, 0); return 0;
    case 29: LostConnectionDialogExit(); return 0;
    case 30: MultiPlayerFileSentCallback(text, 0); MultiPlayerFileReceivedCallback(text, 0); return 0;
    default: return -999;
  }
}
PROBE void probe_mp_unmake() { sessionManagerMade = 0; }
PROBE void probe_mp_enum_sessions(const uint32_t* words, const char* name) {
  if (!words) return smFoundSessions.clear();
  smFoundSessions.emplace_back(std::vector<uint32_t>(words, words + 20), name);
}
PROBE void probe_mp_group_step(uint32_t step) { smGroupStep = step; }

// --- N5 (MC1-272): the lobby, the modems, the serial port, the caller id and the availability checks
namespace {
struct LobbySettings {
  int32_t first = 0, second = 0, set = 0, connect = 0;
  uint32_t flags = 0;
  uint32_t words[20] = {};
  LinkUpGuid serviceProvider;
  std::string session, player;
} smLobby;
struct StoredConnection {
  DPLCONNECTION connection;
  DPSESSIONDESC2 desc;
  DPNAME name;
  char session[0x80];
  char player[0x80];
};
struct ProbeLobby : DirectPlayLobby2 {
  int32_t Connect(uint32_t flags, IDirectPlay3** out, void*) override {
    smLog.insert(smLog.end(), {0x100c, flags});
    *out = smLobby.connect == 0 ? new ProbeDp6 : nullptr;
    return smLobby.connect;
  }
  int32_t EnumAddress(DPENUMADDRESSCALLBACK callback, const void* address, uint32_t size, void* context) override {
    smLog.insert(smLog.end(), {0x1014, callback == ModemCallback ? 1u : 0u, size,
                               context == SessionManager::GetGlobalPointer(nullptr) ? 1u : 0u});
    logBytes(address, size);
    return DP_OK;
  }
  int32_t GetConnectionSettings(uint32_t flags, void* data, uint32_t* size) override {
    smLog.insert(smLog.end(), {0x1020, flags, data ? 1u : 0u});
    if (!data) {
      *size = sizeof(StoredConnection);
      return smLobby.first;
    }
    smLog.push_back(*size == sizeof(StoredConnection) ? 1u : 0u);
    auto* s = static_cast<StoredConnection*>(data);
    std::memset(static_cast<void*>(s), 0, sizeof *s);
    const uint32_t* w = smLobby.words;
    s->desc.dwSize = w[0], s->desc.dwFlags = w[1];
    std::memcpy(&s->desc.guidInstance, w + 2, 16);
    std::memcpy(&s->desc.guidApplication, w + 6, 16);
    s->desc.dwMaxPlayers = w[10], s->desc.dwCurrentPlayers = w[11];
    std::snprintf(s->session, sizeof s->session, "%s", smLobby.session.c_str());
    s->desc.lpszSessionNameA = s->session;
    s->desc.dwUser1 = w[16], s->desc.dwUser2 = w[17], s->desc.dwUser3 = w[18], s->desc.dwUser4 = w[19];
    std::snprintf(s->player, sizeof s->player, "%s", smLobby.player.c_str());
    s->name.dwSize = 0x10;
    s->name.lpszShortNameA = s->player;
    s->connection.dwSize = 0x28;
    s->connection.dwFlags = smLobby.flags;
    s->connection.lpSessionDesc = &s->desc;
    s->connection.lpPlayerName = &s->name;
    s->connection.guidSP = smLobby.serviceProvider;
    return smLobby.second;
  }
  int32_t SetConnectionSettings(uint32_t flags, uint32_t player, DPLCONNECTION* c) override {
    smLog.insert(smLog.end(), {0x1030, flags, player, c->dwFlags, c->lpSessionDesc->dwFlags,
                               c->lpSessionDesc->dwMaxPlayers});
    return smLobby.set;
  }
};
void smStatus() { smLog.push_back(0x51); }
void smDone() { smLog.push_back(0x52); }
}  // namespace

PROBE void probe_sm5_setup() {
  sessionManagerHooks.disableCallerID = DisableCallerID;
  sessionManagerHooks.reEnableCallerID = ReEnableCallerID;
  sessionManagerHooks.enableDialupNetworking = sessionEnableDialupNetworking;
  sessionManagerHooks.wasLaunchedFromLobby = sessionWasLaunchedFromLobby;
  sessionManagerHooks.setupLobbyConnection = sessionSetupLobbyConnection;
  sessionManagerHooks.createLobby = []() -> IDirectPlayLobby2* { return new ProbeLobby; };
}
PROBE void probe_sm5_enum_others(const uint32_t* ids, const char* names, int32_t count) {
  smEnumOthers.clear();
  for (int32_t i = 0; i < count; ++i, names += std::strlen(names) + 1) smEnumOthers.emplace_back(ids[i], names);
}
PROBE void probe_sm5_dp(int32_t query, const uint8_t* address, uint32_t size) {
  smQueryResult = query;
  smAddress.assign(address, address + size);
}
// results: first and second GetConnectionSettings, SetConnectionSettings, Connect; the connection's flags; the
// session's 20 words, its service provider, its name and the player's
PROBE void probe_sm5_lobby(const int32_t* results, uint32_t flags, const uint32_t* words, const uint8_t* sp,
                           const char* session, const char* player) {
  smLobby.first = results[0], smLobby.second = results[1], smLobby.set = results[2], smLobby.connect = results[3];
  smLobby.flags = flags;
  std::memcpy(smLobby.words, words, sizeof smLobby.words);
  std::memcpy(&smLobby.serviceProvider, sp, 16);
  smLobby.session = session;
  smLobby.player = player;
}
PROBE int32_t probe_sm5_call(SessionManager* m, int32_t op, uint32_t a, uint32_t b, uint32_t c, uint32_t d, uint32_t e,
                             const char* text, const char* text2, const uint8_t* bytes, char* out) {
  switch (op) {
    case 0: m->ConnectIPX(); return 0;
    case 1: return SessionManager::EnableDialupNetworking(a);
    case 2: return m->ConnectModem(text, text2);
    case 3: return m->ConnectComPort(a, b, c, d, e);
    case 4: {
      LinkUpGuid guid;
      std::memcpy(&guid, bytes, 16);
      return ModemCallback(&guid, a, text, b ? m : nullptr);
    }
    case 5: return m->FindModems();
    case 6: {
      const char* name = m->GetModemName(int32_t(a));
      if (name) std::snprintf(out, 0x100, "%s", name);
      return name ? 1 : 0;
    }
    case 7: return m->WasLaunchedFromLobby();
    case 8: return int32_t(m->SetupLobbyConnection(a ? smStatus : nullptr, b ? smDone : nullptr));
    case 9: return m->Dial();
    case 10: m->CancelDialing(); return 0;
    case 11: return m->isTCPAvailable();
    case 12: return m->isIPXAvailable();
    case 13: return m->isModemAvailable();
    case 14: DisableCallerID(); return 0;
    case 15: ReEnableCallerID(); return 0;
    case 16: m->AddModemName(text, a); return 0;
    case 18: smConnection.clear(); return 0;
    case 17:  // (after SetupLobbyConnection's more than six: no DirectPlay)
      if (!m->directPlay) m->directPlay = new ProbeDp6;
      return 0;
    default: return -999;
  }
}
// the modem names (10 of 0x100), the count, the checks' six words, oldVersionOfMPlayer, DisabledCallerID and
// CallerIDChanged
PROBE void probe_sm5_state(SessionManager* m, uint8_t* names, uint32_t* words) {
  std::memcpy(names, m->modemNames, sizeof m->modemNames);
  words[0] = uint32_t(m->modemCount);
  const uint32_t six[6] = {m->xd0, m->xd4, m->xd8, m->xdc, m->xe0, m->xe4};
  std::memcpy(words + 1, six, sizeof six);
  words[7] = uint32_t(oldVersionOfMPlayer);
  words[8] = uint32_t(DisabledCallerID);
  for (int32_t i = 0; i < 6; ++i) words[9 + i] = uint32_t(CallerIDChanged[i]);
  words[15] = m->connectionTypes;
}
PROBE void probe_sm5_set(SessionManager* m, const uint32_t* words) {
  m->modemCount = int32_t(words[0]);
  m->xd0 = words[1], m->xd4 = words[2], m->xd8 = words[3], m->xdc = words[4], m->xe0 = words[5], m->xe4 = words[6];
  oldVersionOfMPlayer = int32_t(words[7]);
  DisabledCallerID = int32_t(words[8]);
  for (int32_t i = 0; i < 6; ++i) CallerIDChanged[i] = int32_t(words[9 + i]);
}

// --- N9 (MC1-276): the pre-game messages (tests/differential/test_multiplayer_pregame.py)
namespace {
class MpMover : public BigGameObject {
 public:
  MechWarrior* pilot = nullptr;
  MechWarrior* getPilot() override { return pilot; }
};
MpMover* mpMovers[24] = {};
Debugger mpDebugger{};
aObject* const mpLights = reinterpret_cast<aObject*>(&mpDebugger);  // (only compared)
void mpPrint(char* s) {
  smLog.push_back(0x61f9f0);
  logText(s);
}
}  // namespace
// N9's own code on (probe_mp_setup's stand-ins for it undone); what it calls of M2b and M3 logged as the original's.
PROBE void probe_mp9_setup() {
  MultiPlayerHooks& h = multiPlayerHooks;
  const MultiPlayerHooks d;
  h.handleAppPlayerCheckIn = d.handleAppPlayerCheckIn, h.handleAppChat = d.handleAppChat, h.sendChat = d.sendChat;
  h.sendPlayerSetup = d.sendPlayerSetup, h.sendStartScenario = d.sendStartScenario;
  h.handleAppPlayerSetup = d.handleAppPlayerSetup, h.handleAppPlayerCheckInReceipt = d.handleAppPlayerCheckInReceipt;
  h.handleAppStartPlanning = d.handleAppStartPlanning, h.handleAppStartScenario = d.handleAppStartScenario;
  h.handleAppEndScenario = d.handleAppEndScenario, h.handleAppPlayerUpdate = d.handleAppPlayerUpdate;
  h.handleAppReadyForBattle = d.handleAppReadyForBattle, h.handleAppFileInquiry = d.handleAppFileInquiry;
  h.handleAppFileReport = d.handleAppFileReport, h.handleAppLoadMission = d.handleAppLoadMission;
  h.handleAppStart = d.handleAppStart, h.handleAppJoinTeam = d.handleAppJoinTeam;
  h.handleAppSwitchScreen = d.handleAppSwitchScreen, h.handleAppRPUpdate = d.handleAppRPUpdate;
  h.handleAppTechbaseChange = d.handleAppTechbaseChange;
  h.setPlayerStatus = [](aObject* lights, uint32_t id, int32_t status) {
    smLog.insert(smLog.end(), {0x700330, lights == mpLights ? 1u : 2u, id, uint32_t(status)});
  };
  h.assignPlayer = [](aObject* screen, uint32_t id, int32_t team, int32_t slot, int32_t local) {
    smLog.insert(smLog.end(), {0x70e6b0, mpScreenIndex(screen), id, uint32_t(team), uint32_t(slot), uint32_t(local)});
  };
  h.setTeam1RP = [](aObject* screen, int32_t points) {
    smLog.insert(smLog.end(), {0x70ec40, mpScreenIndex(screen), uint32_t(points)});
  };
  h.setTeam2RP = [](aObject* screen, int32_t points) {
    smLog.insert(smLog.end(), {0x70ec80, mpScreenIndex(screen), uint32_t(points)});
  };
  h.sessionScreenSlot40 = [](aObject* screen) { smLog.insert(smLog.end(), {0x40, mpScreenIndex(screen)}); };
  h.setTeamTechBase = [](aObject* screen, int32_t team, int32_t techBase) {
    smLog.insert(smLog.end(), {0x70fec0, mpScreenIndex(screen), uint32_t(team), uint32_t(techBase)});
  };
  h.fileReport = [](aObject* screen, uint32_t id, int32_t haveIt) {
    smLog.insert(smLog.end(), {0x70f040, mpScreenIndex(screen), id, uint32_t(haveIt)});
  };
  h.loadMission = [](aObject* screen, const char* name) {
    smLog.insert(smLog.end(), {0x70f290, mpScreenIndex(screen)});
    logText(name);
  };
  h.initializeMultiplayer = [] { smLog.insert(smLog.end(), {0x6f05a0, 1}); };
  h.removeTimer = [](aObject* object, int16_t id) {
    smLog.insert(smLog.end(), {0x6155f0, 1, mpScreenIndex(object), uint32_t(uint16_t(id))});
  };
  h.playBettySample = [](uint32_t sample) {
    smLog.insert(smLog.end(), {0x73a5d0, 1, sample});
    return 0;
  };
  h.setUpSessionScreen = [] {
    smLog.insert(smLog.end(), {0x6f4390, 1});
    return 0;
  };
  h.loadCampaign = [](const char* name, const char* ext, int32_t fromStart, int32_t keepPilots) {
    smLog.insert(smLog.end(), {0x6f4de0, 1});
    logText(name);
    logText(ext);
    smLog.insert(smLog.end(), {uint32_t(fromStart), uint32_t(keepPilots)});
    return 0;
  };
  h.setUpBriefingScreen = [](int32_t slide) {
    smLog.insert(smLog.end(), {0x6f3dc0, 1, uint32_t(slide)});
    return 0;
  };
  mpDebugger.init(mpPrint, 0);
}
// The lights at Logistics +0x04 (0 none), the ABL debugger (0 none), the scenario time.
PROBE void probe_mp9_world(int32_t lights, int32_t debug, float time, float nextUpdate) {
  logFields.networkWindow = lights ? mpLights : nullptr;
  debugger = debug ? &mpDebugger : nullptr;
  events.scenarioTime = time;
  nextPlayerUpdate = nextUpdate;
}
PROBE float probe_mp9_next_update() { return nextPlayerUpdate; }
// The roster's mover i: none (-1), or one whose pilot is none (-1) or ejected 0 or 1; its pilot's flag read back.
PROBE int32_t probe_mp9_mover(MultiPlayer* p, int32_t i, int32_t pilot) {
  if (pilot == -2) {
    MpMover* m = mpMovers[i];
    return m && p->roster[i] == m && m->pilot ? m->pilot->ejects : -1;
  }
  if (pilot < -1) return 0;
  if (mpMovers[i] == nullptr) {
    mpMovers[i] = ::new MpMover;
    mpMovers[i]->pilot = ::new MechWarrior;
  }
  if (pilot == -1 && i >= 0) {
    p->roster[i] = nullptr;
    return 0;
  }
  p->roster[i] = mpMovers[i];
  mpMovers[i]->pilot->ejects = pilot;
  return 0;
}
// The N9 calls by number (test_multiplayer_pregame.py); a and b the words, text the name, bytes the message.
PROBE int32_t probe_mp9_call(MultiPlayer* p, int32_t op, uint32_t a, uint32_t b, const char* text, FIDPMessage* message,
                             const uint8_t* bytes, const uint32_t* ids) {
  switch (op) {
    case 0: return p->sendChat(a, text);
    case 1: return p->sendPlayerSetup(a, b, ids[0], ids[1], ids[2], ids[3]);
    case 2: return p->sendPlayerCheckInReceipt(int32_t(a));
    case 3: return p->sendStartPlanning();
    case 4: return p->sendReadyForBattle();
    case 5: return p->sendPrepareScenario();
    case 6: return p->sendStartScenario(ids, text);
    case 7: return p->sendEndScenario(a, int32_t(b));
    case 8: return p->sendFile(text, reinterpret_cast<const char*>(bytes));
    case 9: return p->sendFileInquiry(text);
    case 10: return p->updateServer();
    case 11: handleAppChat(message, nullptr); return 0;
    case 12: return int32_t(getCheckSum(text));
    case 13: return p->sendPlayerCheckIn();
    case 14: TestMsgCallback(message, 0); return 0;
    default: break;
  }
  static constexpr NetHandler handlers[] = {
      handleAppPlayerCheckIn, handleAppPlayerSetup, handleAppPlayerCheckInReceipt, handleAppStartPlanning,
      handleAppReadyForBattle, handleAppJoinTeam, handleAppRPUpdate, handleAppTechbaseChange, handleAppSwitchScreen,
      handleAppStartScenario, handleAppEndScenario, handleAppPlayerUpdate, handleAppFileInquiry, handleAppFileReport,
      handleAppLoadMission, handleAppStart};
  if (op >= 20 && op < 20 + int32_t(sizeof handlers / sizeof handlers[0])) {
    handlers[op - 20](a, bytes);
    return 0;
  }
  return -999;
}
// The message buffer's first bytes (the original's heap gives it other leftovers).
PROBE void probe_mp9_fill(MultiPlayer* p, const uint8_t* bytes, uint32_t size) {
  if (p->messageBuffer) std::memcpy(p->messageBuffer, bytes, size);
}

// --- N10 (MC1-277): the orders and the units' states (tests/differential/test_multiplayer_orders.py)
namespace {
uint32_t mp10Bits(float f) {
  uint32_t u;
  std::memcpy(&u, &f, 4);
  return u;
}
float mp10Float(uint32_t u) {
  float f;
  std::memcpy(&f, &u, 4);
  return f;
}
uint32_t mp10Label(const void* object);
void mp10Summary(const TacticalOrder& o) {
  smLog.insert(smLog.end(), {uint32_t(o.code), uint32_t(o.origin), uint32_t(o.unitOrder), mp10Bits(o.wayPoints[0].x),
                             mp10Bits(o.wayPoints[0].y), mp10Bits(o.wayPoints[0].z), o.fieldd8, uint32_t(o.fieldec),
                             uint32_t(o.field124), uint32_t(o.field12c), o.field129, uint32_t(o.field130),
                             uint32_t(o.field134), mp10Label(o.target)});
}
class Mp10Mover : public Mover {
 public:
  int32_t index = 0;
  MechWarrior* pilot = nullptr;
  bool hasPilot = true;
  vector_3d position{};
  uint32_t moveData = 0, statusData = 0;
  MechWarrior* getPilot() override { return hasPilot ? pilot : nullptr; }
  vector_3d getPosition() override { return position; }
  int32_t isWeaponMissile(int32_t) override { return 0; }
  int32_t handleTacticalOrder(TacticalOrder order, int32_t priority, int32_t pack) override {
    smLog.insert(smLog.end(), {0x1e8, uint32_t(100 + index)});
    mp10Summary(order);
    smLog.insert(smLog.end(), {uint32_t(priority), uint32_t(pack)});
    return 0;
  }
  int32_t buildMoveChunk() override {
    smLog.insert(smLog.end(), {0x260, uint32_t(100 + index)});
    moveChunk.data = moveData;
    return 0;
  }
  int32_t buildStatusChunk() override {
    smLog.insert(smLog.end(), {0x254, uint32_t(100 + index)});
    statusChunk.field28 = int32_t(statusData);
    return 0;
  }
  int32_t handleMoveChunk(uint32_t word) override {
    smLog.insert(smLog.end(), {0x264, uint32_t(100 + index), word});
    return 0;
  }
  int32_t handleStatusChunk(int32_t diff, uint32_t word) override {
    smLog.insert(smLog.end(), {0x258, uint32_t(100 + index), uint32_t(diff), word});
    return 0;
  }
  int32_t handleWeaponHit(_WeaponShotInfo* shot, int32_t flag) override;
};
class Mp10Turret : public Turret {
 public:
  Mp10Turret() { objectClass = 0; }  // (WeaponFireChunk::unpack asks no weapon of it)
  int32_t awakeFlag = 0;
  int32_t getAwake() override { return awakeFlag; }
};
Mp10Mover* mp10Movers[24] = {};
Mp10Turret* mp10Turrets[16] = {};
class Mp10Thing : public MpMover {
 public:
  int32_t handleWeaponHit(_WeaponShotInfo* shot, int32_t flag) override;
};
Mp10Thing* mp10Things[4] = {};
bool mp11Things = false;  // (N11: findObjectFromPart answers the things too)
MoverGroup mp10Groups[6][4];
Commander mp10Commanders[6];
float mp10Elevation = 0.0f;
uint32_t mp10Label(const void* object) {
  if (object == nullptr) return 0;
  for (int32_t i = 0; i < 24; ++i) {
    if (object == mp10Movers[i]) return uint32_t(100 + i);
    if (object == mp10Movers[i]->pilot) return uint32_t(500 + i);
  }
  for (int32_t j = 0; j < 16; ++j)
    if (object == mp10Turrets[j]) return uint32_t(200 + j);
  for (int32_t k = 0; k < 4; ++k)
    if (object == mp10Things[k]) return uint32_t(300 + k);
  for (int32_t c = 0; c < 6; ++c) {
    for (int32_t g = 0; g < 4; ++g)
      if (object == &mp10Groups[c][g]) return uint32_t(400 + c * 4 + g);
    if (object == &mp10Commanders[c]) return uint32_t(600 + c);
  }
  return 999;
}
GameObject* mp10Object(uint32_t label) {
  if (label >= 100 && label < 124) return mp10Movers[label - 100];
  if (label >= 200 && label < 216) return mp10Turrets[label - 200];
  if (label >= 300 && label < 304) return mp10Things[label - 300];
  return nullptr;
}
}  // namespace

PROBE void probe_mp10_setup() {
  MultiPlayerHooks& h = multiPlayerHooks;
  const MultiPlayerHooks d;
  h.handleAppPlayerOrder = d.handleAppPlayerOrder, h.handleAppPlayerMoverGroup = d.handleAppPlayerMoverGroup;
  h.handleAppPlayerArtillery = d.handleAppPlayerArtillery, h.handleAppMoverUpdate = d.handleAppMoverUpdate;
  h.handleAppTurretUpdate = d.handleAppTurretUpdate, h.handleAppMoverWeaponFireUpdate = d.handleAppMoverWeaponFireUpdate;
  h.handleAppTurretWeaponFireUpdate = d.handleAppTurretWeaponFireUpdate;
  h.handleAppMoverCriticalHitUpdate = d.handleAppMoverCriticalHitUpdate;
  h.sendWorldStateUpdate = [](MultiPlayer*, uint32_t to) {
    smLog.insert(smLog.end(), {0x608270, to});
    return 0;
  };
  h.sendWeaponHitUpdate = [](MultiPlayer*, uint32_t to) {
    smLog.insert(smLog.end(), {0x608160, to});
    return 0;
  };
  h.terrainElevation = [](vector_3d& at) {
    smLog.insert(smLog.end(), {0x73c340, mp10Bits(at.x), mp10Bits(at.y)});
    return mp10Elevation;
  };
  h.calcJumpGoals = [](vector_3d goal, int32_t count, vector_3d* goals, GameObject* ignore) {
    smLog.insert(smLog.end(), {0x667a60, mp10Bits(goal.x), mp10Bits(goal.y), mp10Bits(goal.z), uint32_t(count),
                               mp10Label(ignore)});
    for (int32_t i = 0; i < count; ++i) goals[i] = vector_3d{float(i + 1), float(2 * i), float(-i)};
    return count;
  };
  h.groupHandleTacticalOrder = [](MoverGroup* group, TacticalOrder order, int32_t priority, vector_3d* goals,
                                  int32_t pack) {
    smLog.insert(smLog.end(), {0x667f40, mp10Label(group)});
    mp10Summary(order);
    smLog.insert(smLog.end(), {uint32_t(priority)});
    if (goals != nullptr)
      smLog.insert(smLog.end(), {mp10Bits(goals->x), mp10Bits(goals->y), mp10Bits(goals->z)});
    else
      smLog.push_back(0xffffffff);
    smLog.push_back(uint32_t(pack));
    return 0;
  };
  h.callArtillery = [](int32_t commander, int32_t kind, vector_3d at, int32_t time, int32_t last) {
    smLog.insert(smLog.end(), {0x64dda0, uint32_t(commander), uint32_t(kind), mp10Bits(at.x), mp10Bits(at.y),
                               mp10Bits(at.z), uint32_t(time), uint32_t(last)});
  };
  h.setGroup = [](Commander* commander, int32_t group, int32_t count, GameObject** movers, int32_t point) {
    smLog.insert(smLog.end(), {0x658470, mp10Label(commander), uint32_t(group), uint32_t(count)});
    for (int32_t i = 0; i < count; ++i) smLog.push_back(mp10Label(movers[i]));
    smLog.push_back(uint32_t(point));
    return 0;
  };
  h.findObjectFromPart = [](int32_t part) -> BaseObject* {
    for (Mp10Mover* m : mp10Movers)
      if (m->partId == part) return m;
    if (mp11Things)
      for (Mp10Thing* t : mp10Things)
        if (t->partId == part) return t;
    return nullptr;
  };
  for (int32_t i = 0; i < 24; ++i) {
    if (mp10Movers[i] == nullptr) {
      mp10Movers[i] = ::new Mp10Mover;
      mp10Movers[i]->pilot = ::new MechWarrior;
    }
    mp10Movers[i]->index = i;
  }
  for (int32_t j = 0; j < 16; ++j) {
    if (mp10Turrets[j] == nullptr) mp10Turrets[j] = ::new Mp10Turret;
    mp10Turrets[j]->partId = 0x80250 + j;
  }
  for (Mp10Thing*& t : mp10Things)
    if (t == nullptr) t = ::new Mp10Thing;
}
// The map's two globals (worldCoordToMapCell and back), the terrain's answer, the scenario time.
PROBE void probe_mp10_globals(float sideHalf, float perCell, float elevation, float time) {
  MetersMapSideDivTwo = sideHalf;
  Terrain::metersPerVertexDivMAPCELL_DIM = perCell;
  mp10Elevation = elevation;
  events.scenarioTime = time;
}
// Mover i's words (test_multiplayer_orders.py's MOVER_WORDS): set from in, read into out.
PROBE void probe_mp10_mover(int32_t i, const uint32_t* in, uint32_t* out) {
  Mp10Mover* m = mp10Movers[i];
  MechWarrior* w = m->pilot;
  if (in != nullptr) {
    m->localMoverId = int32_t(in[0]), m->netRosterIndex = int32_t(in[1]), m->field18c = int32_t(in[2]);
    m->position = vector_3d{mp10Float(in[3]), mp10Float(in[4]), mp10Float(in[5])};
    m->moveData = in[6], m->statusData = in[7], m->objectClass = int32_t(in[8]), m->partId = int32_t(in[9]);
    for (int32_t k = 0; k < 2; ++k) {
      m->numWeaponFireChunks[k] = int32_t(in[10 + k]);
      m->numCriticalHitChunks[k] = int32_t(in[12 + k]);
      m->numRadioChunks[k] = int32_t(in[14 + k]);
    }
    m->hasPilot = in[16] != 0;
    w->curTacOrder.id = in[17], w->fieldd88 = int32_t(in[18]), w->fieldd8c = int32_t(in[19]);
    w->fieldd80[0] = uint8_t(in[20]), w->fieldd7c = int32_t(in[21]);
    std::memcpy(m->weaponFireChunks, in + 22, sizeof m->weaponFireChunks);
    std::memcpy(m->criticalHitChunks, in + 278, sizeof m->criticalHitChunks);
    std::memcpy(m->radioChunks, in + 342, sizeof m->radioChunks);
    w->queuedOrders = &TacOrderQueue[16 * i];
    for (int32_t q = 0; q < 16; ++q) {
      QueuedTacOrder& e = w->queuedOrders[q];
      const uint32_t* x = in + 346 + 6 * q;
      e.orderId = x[0], e.firstWayPoint = vector_3d{mp10Float(x[1]), mp10Float(x[2]), mp10Float(x[3])};
      e.packed[0] = int32_t(x[4]), e.packed[1] = int32_t(x[5]);
    }
    m->moveChunk.data = in[442], m->statusChunk.field28 = int32_t(in[443]);
  }
  if (out != nullptr) {
    out[0] = uint32_t(m->localMoverId), out[1] = uint32_t(m->netRosterIndex), out[2] = uint32_t(m->field18c);
    out[3] = mp10Bits(m->position.x), out[4] = mp10Bits(m->position.y), out[5] = mp10Bits(m->position.z);
    out[6] = m->moveData, out[7] = m->statusData, out[8] = uint32_t(m->objectClass), out[9] = uint32_t(m->partId);
    for (int32_t k = 0; k < 2; ++k) {
      out[10 + k] = uint32_t(m->numWeaponFireChunks[k]);
      out[12 + k] = uint32_t(m->numCriticalHitChunks[k]);
      out[14 + k] = uint32_t(m->numRadioChunks[k]);
    }
    out[16] = m->hasPilot;
    out[17] = w->curTacOrder.id, out[18] = uint32_t(w->fieldd88), out[19] = uint32_t(w->fieldd8c);
    out[20] = w->fieldd80[0], out[21] = uint32_t(w->fieldd7c);
    std::memcpy(out + 22, m->weaponFireChunks, sizeof m->weaponFireChunks);
    std::memcpy(out + 278, m->criticalHitChunks, sizeof m->criticalHitChunks);
    std::memcpy(out + 342, m->radioChunks, sizeof m->radioChunks);
    for (int32_t q = 0; q < 16; ++q) {
      const QueuedTacOrder& e = TacOrderQueue[16 * i + q];
      uint32_t* x = out + 346 + 6 * q;
      x[0] = e.orderId, x[1] = mp10Bits(e.firstWayPoint.x), x[2] = mp10Bits(e.firstWayPoint.y);
      x[3] = mp10Bits(e.firstWayPoint.z), x[4] = uint32_t(e.packed[0]), x[5] = uint32_t(e.packed[1]);
    }
    out[442] = m->moveChunk.data, out[443] = uint32_t(m->statusChunk.field28);
  }
}
// Turret j's words: awake, roster index, target (a label), the fire chunks' counts and words.
PROBE void probe_mp10_turret(int32_t j, const uint32_t* in, uint32_t* out) {
  Mp10Turret* t = mp10Turrets[j];
  if (in != nullptr) {
    t->awakeFlag = int32_t(in[0]), t->rosterIndex = int32_t(in[1]), t->target = mp10Object(in[2]);
    t->numFireChunks[0] = int32_t(in[3]), t->numFireChunks[1] = int32_t(in[4]);
    std::memcpy(t->fireChunks, in + 5, sizeof t->fireChunks);
  }
  if (out != nullptr) {
    out[0] = uint32_t(t->awakeFlag), out[1] = uint32_t(t->rosterIndex), out[2] = mp10Label(t->target);
    out[3] = uint32_t(t->numFireChunks[0]), out[4] = uint32_t(t->numFireChunks[1]);
    std::memcpy(out + 5, t->fireChunks, sizeof t->fireChunks);
  }
}
// A thing (not a mover) k: its class and part id.
PROBE void probe_mp10_thing(int32_t k, int32_t objectClass, int32_t partId) {
  mp10Things[k]->objectClass = objectClass, mp10Things[k]->partId = partId;
}
// MultiPlayer's rosters by label: the movers (24), the commanders' rows 0 to 5 (72), the turrets (64), the local
// movers (12), then the three counts.
PROBE void probe_mp10_roster(MultiPlayer* p, const uint32_t* in, uint32_t* out) {
  if (in != nullptr) {
    for (int32_t i = 0; i < 24; ++i) p->roster[i] = mp10Object(in[i]);
    for (int32_t i = 0; i < 72; ++i) p->commanders[i / 12][i % 12] = mp10Object(in[24 + i]);
    for (int32_t i = 0; i < 64; ++i) p->turretRoster[i] = static_cast<Turret*>(mp10Object(in[96 + i]));
    for (int32_t i = 0; i < 12; ++i) p->localMovers[i] = static_cast<Mover*>(mp10Object(in[160 + i]));
    p->numMovers = int32_t(in[172]), p->numTurrets = int32_t(in[173]), p->numLocalMovers = int32_t(in[174]);
  }
  if (out != nullptr) {
    for (int32_t i = 0; i < 24; ++i) out[i] = mp10Label(p->roster[i]);
    for (int32_t i = 0; i < 72; ++i) out[24 + i] = mp10Label(p->commanders[i / 12][i % 12]);
    for (int32_t i = 0; i < 64; ++i) out[96 + i] = mp10Label(p->turretRoster[i]);
    for (int32_t i = 0; i < 12; ++i) out[160 + i] = mp10Label(p->localMovers[i]);
    out[172] = uint32_t(p->numMovers), out[173] = uint32_t(p->numTurrets), out[174] = uint32_t(p->numLocalMovers);
  }
}
// Commander c (present or not in CommanderTable) and its groups 0 to 3: present, id, count, 12 movers, point.
PROBE void probe_mp10_commander(int32_t c, int32_t present, const uint32_t* groups) {
  CommanderTable[c] = present ? &mp10Commanders[c] : nullptr;
  Commander& k = mp10Commanders[c];
  for (int32_t g = 0; g < 4; ++g) {
    const uint32_t* x = groups + 16 * g;
    MoverGroup& group = mp10Groups[c][g];
    k.groups[g] = x[0] ? &group : nullptr;
    group.id = int32_t(x[1]), group.numMovers = int32_t(x[2]);
    for (int32_t i = 0; i < 12; ++i) group.movers[i] = mp10Object(x[3 + i]);
    group.point = mp10Object(x[15]);
  }
}
// The N10 calls by number (test_multiplayer_orders.py); out gets sendPlayerOrder's order's three words after.
PROBE int32_t probe_mp10_call(MultiPlayer* p, int32_t op, const uint32_t* a, const uint8_t* bytes, uint32_t* out) {
  auto mover = [](uint32_t label) { return static_cast<Mover*>(mp10Object(label)); };
  switch (op) {
    case 0: p->addToLocalMovers(mover(a[0])); return 0;
    case 1: p->addToMoverRoster(mover(a[0])); return 0;
    case 2: p->addToPlayerMoverRoster(int32_t(a[0]), mover(a[1])); return 0;
    case 3: return p->processReceiveList();
    case 4: {
      TacticalOrder order;
      order.init();
      const uint32_t* w = a + 8;
      order.code = int32_t(w[0]), order.origin = int32_t(w[1]), order.unitOrder = int32_t(w[2]);
      order.wayPoints[0] = vector_3d{mp10Float(w[3]), mp10Float(w[4]), mp10Float(w[5])};
      order.target = mp10Object(w[6]), order.fieldd8 = uint8_t(w[7]), order.fieldec = int32_t(w[8]);
      order.fieldf0 = int32_t(w[9]), order.fielde8 = int32_t(w[10]), order.field10c = int32_t(w[11]);
      order.field108 = int32_t(w[12]), order.attackRange = int32_t(w[13]), order.attackKind = int32_t(w[14]);
      order.fieldf8 = int32_t(w[15]), order.field104 = int32_t(w[16]), order.field12c = int32_t(w[17]);
      order.field129 = uint8_t(w[18]), order.field124 = int32_t(w[19]);
      int32_t parts[12];
      for (int32_t i = 0; i < 12; ++i) parts[i] = int32_t(a[28 + i]);
      MoverGroup* groups[4];
      for (int32_t g = 0; g < 4; ++g) groups[g] = a[40 + g] >= 400 ? &mp10Groups[(a[40 + g] - 400) / 4][(a[40 + g] - 400) % 4] : nullptr;
      const int32_t r = p->sendPlayerOrder(a[0], &order, int32_t(a[1]), int32_t(a[2]), parts, int32_t(a[3]), groups,
                                           int32_t(a[4]));
      out[0] = uint32_t(order.field12c), out[1] = uint32_t(order.field130), out[2] = uint32_t(order.field134);
      return r;
    }
    case 5: {
      GameObject* movers[12];
      for (int32_t i = 0; i < 12; ++i) movers[i] = mp10Object(a[8 + i]);
      return p->sendPlayerMoverGroup(a[0], int32_t(a[1]), int32_t(a[2]), movers, int32_t(a[3]));
    }
    case 6:
      return p->sendPlayerArtillery(a[0], int32_t(a[1]), vector_3d{mp10Float(a[2]), mp10Float(a[3]), mp10Float(a[4])},
                                    int32_t(a[5]));
    case 7: return p->sendMoverUpdate(a[0]);
    case 8: return p->sendTurretUpdate(a[0]);
    case 9: return p->sendMoverWeaponFireUpdate(a[0]);
    case 10: return p->sendTurretWeaponFireUpdate(a[0]);
    case 11: return p->sendMoverCriticalHitUpdate(a[0]);
    case 12: return p->updateClients();
    case 13: return compareTacOrderId(int32_t(a[0]), int32_t(a[1]));
    default: break;
  }
  static constexpr NetHandler handlers[] = {handleAppPlayerOrder,           handleAppPlayerMoverGroup,
                                            handleAppPlayerArtillery,       handleAppMoverUpdate,
                                            handleAppTurretUpdate,          handleAppMoverWeaponFireUpdate,
                                            handleAppTurretWeaponFireUpdate, handleAppMoverCriticalHitUpdate};
  if (op >= 20 && op < 28) {
    handlers[op - 20](a[0], bytes);
    return 0;
  }
  return -999;
}
// ---- N11 (MC1-278): the hits and the world's state (test_multiplayer_world.py)
void mp11Shot(uint32_t self, const _WeaponShotInfo* shot, int32_t flag) {
  smLog.insert(smLog.end(), {0x5c, self, mp10Label(shot->attacker), uint32_t(shot->masterId), mp10Bits(shot->damage),
                             uint32_t(shot->hitLocation), mp10Bits(shot->entryAngle), uint32_t(flag)});
}
int32_t Mp10Mover::handleWeaponHit(_WeaponShotInfo* shot, int32_t flag) {
  mp11Shot(uint32_t(100 + index), shot, flag);
  return 0;
}
int32_t Mp10Thing::handleWeaponHit(_WeaponShotInfo* shot, int32_t flag) {
  mp11Shot(mp10Label(this), shot, flag);
  return 0;
}
ScenarioMap mp11Map;
alignas(8) uint8_t mp11Teams[2][16];
PROBE void probe_mp11_setup() {
  MultiPlayerHooks& h = multiPlayerHooks;
  const MultiPlayerHooks d;
  h.sendWorldStateUpdate = d.sendWorldStateUpdate, h.sendWeaponHitUpdate = d.sendWeaponHitUpdate;
  h.handleAppWeaponHitUpdate = d.handleAppWeaponHitUpdate, h.handleAppWorldStateUpdate = d.handleAppWorldStateUpdate;
  h.createExplosion = [](int32_t kind, vector_3d& at, float damage, float radius) {
    smLog.insert(smLog.end(), {0x660430, uint32_t(kind), mp10Bits(at.x), mp10Bits(at.y), mp10Bits(at.z),
                               mp10Bits(damage), mp10Bits(radius)});
  };
  h.lightOnFire = [](GameObject* object, float seconds) {
    static const std::pair<int32_t, uint32_t> calls[] = {{0x10, 0x652500}, {0x15, 0x69d1a0}, {0x18, 0x654d30},
                                                         {0x1b, 0x695d20}};
    for (const auto& [cls, at] : calls)
      if (object->objectClass == cls) smLog.insert(smLog.end(), {at, mp10Label(object), mp10Bits(seconds)});
  };
  h.handleMultiplayMessage = [](int32_t code, int32_t param) {
    smLog.insert(smLog.end(), {0x738100, uint32_t(code), uint32_t(param)});
  };
  h.radioMessage = [](MechWarrior* pilot, int32_t message, int32_t send) {
    smLog.insert(smLog.end(), {0x6a2280, mp10Label(pilot), uint32_t(message), uint32_t(send)});
  };
  h.doRefit = [](Mover* mover, float points, float& used, int32_t ammoOnly) {
    smLog.insert(smLog.end(), {0x6c7a40, mp10Label(mover), mp10Bits(points), mp10Bits(used), uint32_t(ammoOnly)});
    return 0;
  };
  mp11Things = true;
  homeTeam = reinterpret_cast<Team*>(mp11Teams[0]);
  GameMap = &mp11Map;
}
PROBE void probe_mp11_unhook() {
  mp11Things = false;
  GameMap = nullptr;
  homeTeam = nullptr;
  delete[] mp11Map.map;
  mp11Map.map = nullptr;
}
// The map (height by width tiles, word1 0), the mines' explosion and splash, the units per meter, the script
// messages' count.
PROBE void probe_mp11_globals(int32_t height, int32_t width, int32_t explosion, float damage, float range,
                              float perMeter, int32_t scriptMessages) {
  if (mp11Map.height != height || mp11Map.width != width || mp11Map.map == nullptr) {
    delete[] mp11Map.map;
    mp11Map.map = new MapTile[size_t(height) * size_t(width)]();
    mp11Map.height = height, mp11Map.width = width;
  }
  MineExplosion = explosion, MineSplashDamage = damage, MineSplashRange = range, worldUnitsPerMeter = perMeter;
  NumMissionScriptMessages = scriptMessages;
}
PROBE uint32_t probe_mp11_cell(int32_t index) { return mp11Map.map[index].word1; }
// Mover i's pilot: on the home team or not; its seven kill tallies into out.
PROBE void probe_mp11_pilot(int32_t i, int32_t home, uint32_t* out) {
  MechWarrior* w = mp10Movers[i]->pilot;
  if (home >= 0) w->team = reinterpret_cast<Team*>(mp11Teams[home != 0 ? 0 : 1]);
  if (out != nullptr)
    for (int32_t k = 0; k < 7; ++k) out[k] = uint32_t(w->killCount(k));
}
PROBE void probe_mp11_thing_type(int32_t k, int32_t typed) {
  mp10Things[k]->objectType = typed != 0 ? reinterpret_cast<ObjectType*>(mp11Teams[1]) : nullptr;
}
// The two chunk lists (in: set them; out: read them): the hits' count and 0x400 words, the world's count and 0x400
// words, the ten tallies.
PROBE void probe_mp11_lists(MultiPlayer* p, const uint32_t* in, uint32_t* out) {
  if (in != nullptr) {
    p->numWeaponHitChunks = int32_t(in[0]);
    std::memcpy(p->weaponHitChunks, in + 1, sizeof p->weaponHitChunks);
    p->numWorldStateChunks = int32_t(in[0x401]);
    std::memcpy(p->worldStateChunks, in + 0x402, sizeof p->worldStateChunks);
    std::memcpy(WorldStateChunkTally, in + 0x802, sizeof WorldStateChunkTally);
  }
  if (out != nullptr) {
    out[0] = uint32_t(p->numWeaponHitChunks);
    std::memcpy(out + 1, p->weaponHitChunks, sizeof p->weaponHitChunks);
    out[0x401] = uint32_t(p->numWorldStateChunks);
    std::memcpy(out + 0x402, p->worldStateChunks, sizeof p->worldStateChunks);
    std::memcpy(out + 0x802, WorldStateChunkTally, sizeof WorldStateChunkTally);
    out[0x80c] = uint32_t(NumMissionScriptMessages);
  }
}
PROBE int32_t probe_mp11_call(MultiPlayer* p, int32_t op, const uint32_t* a, const uint8_t* bytes, uint32_t* out) {
  switch (op) {
    case 0: return p->addMissionScriptMessageChunk(int32_t(a[0]), int32_t(a[1]));
    case 1:
      return p->addArtilleryChunk(int32_t(a[0]), int32_t(a[1]), vector_3d{mp10Float(a[2]), mp10Float(a[3]),
                                                                          mp10Float(a[4])}, int32_t(a[5]));
    case 2: return p->addMineChunk(int32_t(a[0]), int32_t(a[1]), int32_t(a[2]), int32_t(a[3]), int32_t(a[4]));
    case 3: return p->addLightOnFireChunk(mp10Object(a[0]), int32_t(a[1]));
    case 4: return p->addPilotKillStat(static_cast<Mover*>(mp10Object(a[0])), int32_t(a[1]));
    case 5: return p->grabWorldStateChunks(out);
    case 6: p->grabWeaponHitChunks(out, int32_t(a[0])); return 0;
    case 7: return p->sendWeaponHitUpdate(a[0]);
    case 8: return p->sendWorldStateUpdate(a[0]);
    case 9: handleAppWeaponHitUpdate(a[0], bytes); return 0;
    case 10: handleAppWorldStateUpdate(a[0], bytes); return 0;
    case 11: return p->updateClients();
    default: return -999;
  }
}
// MultiPlayer's three update times (+0x414, +0x420, +0x430) and two numbers (+0x41c, +0x428) are probe_mp_state's.
