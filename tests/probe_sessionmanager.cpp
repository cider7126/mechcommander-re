#include <cstdint>
#include <cstring>
#include <deque>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "Lib/Heap.h"
#include "LinkUp/dpgroup.h"
#include "LinkUp/dpmessage.h"
#include "LinkUp/dpplayer.h"
#include "LinkUp/filetransfer.h"
#include "LinkUp/linkup.h"
#include "LinkUp/session.h"
#include "LinkUp/sessionmanager.h"
#include "mission/mission.h"

#define PROBE extern "C" __attribute__((visibility("default")))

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
