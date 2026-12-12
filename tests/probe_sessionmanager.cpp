#include <cstdint>
#include <cstring>
#include <vector>

#include "Lib/Heap.h"
#include "LinkUp/dpmessage.h"
#include "LinkUp/linkup.h"
#include "LinkUp/session.h"
#include "LinkUp/sessionmanager.h"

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
  int32_t Receive(uint32_t*, uint32_t*, uint32_t, void*, uint32_t*) override { return DPERR_NOMESSAGES; }
};
}  // namespace

PROBE void probe_sm_setup(int32_t createFails) {
  smCreateFails = createFails;
  sessionManagerHooks.createDirectPlay = []() -> IDirectPlay3* { return smCreateFails ? nullptr : new ProbeDp; };
  sessionManagerHooks.leaveSession = [](SessionManager*) { return smEvents.push_back(4), 0; };
  sessionManagerHooks.getSessions = [](SessionManager*) { return smEvents.push_back(5), 0; };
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
  const uint32_t words[] = {m->xbc,  m->xc0,  m->xc4,  m->xcc,  m->xd0,  m->xd8,  m->xe0,  m->autodial,
                            m->x110, m->x114, m->x118, m->x11c, m->x120, m->x124, m->x128, m->x12c,
                            m->x130, m->x134, m->x138, m->xb44, m->lastCounter, m->xb98};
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
