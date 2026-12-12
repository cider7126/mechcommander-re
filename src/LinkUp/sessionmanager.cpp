#include "LinkUp/sessionmanager.h"

#include <cstring>

#include "Lib/Heap.h"
#include "Lib/aError.h"
#include "Lib/writefolder.h"
#include "LinkUp/dpmessage.h"
#include "LinkUp/dpobject.h"
#include "LinkUp/linkup.h"
#include "LinkUp/session.h"
#include "win32stub.h"

SessionManagerHooks sessionManagerHooks;
uint32_t sessionManagerMade = 0;          // 0x0080a680
SessionManager* sessionManager = nullptr;  // 0x0080a684
void* sessionManagerOwner = nullptr;      // 0x0080a688

// MCX.EXE 2.99.7.2601 @ 0x0074dd60 ?SessionManagerReceiveThread@@YGKPAX@Z (SessionManagerReceiveThread): never called; preserved.
uint32_t SessionManagerReceiveThread(void* manager) {
  auto* m = static_cast<SessionManager*>(manager);
  return sessionManagerHooks.receiveThread ? sessionManagerHooks.receiveThread(m) : 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0074dd70 ??2SessionManager@@SAPAXI@Z (SessionManager::operator new)
void* SessionManager::operator new(size_t size) { return linkUpHeap->malloc(uint32_t(size)); }

// MCX.EXE 2.99.7.2601 @ 0x0074dd90 ??3SessionManager@@SAXPAX@Z (SessionManager::operator delete)
void SessionManager::operator delete(void* block) { linkUpHeap->free(block); }

// MCX.EXE 2.99.7.2601 @ 0x0074ddb0 ??0SessionManager@@QAE@U_GUID@@@Z (SessionManager::SessionManager)
SessionManager::SessionManager(LinkUpGuid application) {
  Assert(sessionManagerMade == 0, 0, nullptr);
  TicksPerMS = 1000000;  // FIX (A): docs/fixes.md (linkUpCounter): QueryPerformanceFrequency 0x0077a0a0 (import).
  sessionManagerOwner = nullptr;
  sessionManagerMade = 1;
  sessionManager = this;
  xd8 = 0;
  xe0 = 0;
  xd0 = 0;
  directPlay = nullptr;
  x134 = 0;
  StartTime = linkUpMilliseconds();
  const int32_t result = CreateDirectPlayInterface();  // FIX (A): docs/fixes.md (SessionManager): no CoInitialize.
  Assert(result == 0, 0, "This application requires DirectX 5 or later.");
  thisAppGUID = application;
  xc0 = 0;
  xc4 = 0;
  xb4 = nullptr;
  xb8 = nullptr;
  xbc = 0;
  currentSession = nullptr;
  connectionType = -1;
  xcc = 0;
  x130 = 0;
  x138 = 0;
  xb44 = 0;
  auto* header = static_cast<uint8_t*>(::operator new(0xc));
  uint16_t kind = 0;
  kind |= 0x1000;
  for (int32_t i = 0; i < 6; ++i) header[i + 2] = 0;
  std::memset(header + 8, 0, 4);
  kind &= 0xfc00;
  kind |= 6;
  std::memcpy(header, &kind, 2);
  x_a8 = header;
  for (int32_t i = 0; i < 6; ++i) {
    playerIds[i] = -1;
    playerOrder[i] = i;
  }
  x110 = x114 = x118 = x11c = x120 = x124 = x128 = x12c = 0;
  playerIterator = new SessionListIterator{&players, players.head};
  verifyBuffer = static_cast<uint8_t*>(linkUpHeap->malloc(0xd800));
  for (int32_t i = 0; i < 6; ++i) verifyBuffers[i] = verifyBuffer + i * 0x2400;
  emptyQueue = new FIDPMsgList;
  systemMessages = new FIDPMsgList;
  applicationMessages = new FIDPMsgList;
  x50 = new FIDPMsgList;
  x54 = new FIDPMsgList;
  x58 = new FIDPMsgList;
  lastCounter = linkUpCounter();  // FIX (A): docs/fixes.md (SessionManager): no critical sections.
  xb98 = 2000;
  autodial = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0074e3f0 ??1SessionManager@@UAE@XZ (SessionManager::~SessionManager)
SessionManager::~SessionManager() {
  destroy();
  while (x7c.head) x7c.Del(x7c.head->data);
  while (filesToReceive.head) filesToReceive.Del(filesToReceive.head->data);
  while (filesToSend.head) filesToSend.Del(filesToSend.head->data);
  while (groups.head) groups.Del(groups.head->data);
  while (players.head) players.Del(players.head->data);
  while (sessions.head) sessions.Del(sessions.head->data);
  while (connections.head) connections.Del(connections.head->data);
}

// MCX.EXE 2.99.7.2601 @ 0x0074e670 ?destroy@SessionManager@@UAEXXZ (SessionManager::destroy)
void SessionManager::destroy() {
  delete emptyQueue;
  emptyQueue = nullptr;
  delete systemMessages;
  systemMessages = nullptr;
  delete applicationMessages;
  applicationMessages = nullptr;
  delete x50;
  x50 = nullptr;
  delete x54;
  x54 = nullptr;
  delete x58;
  x58 = nullptr;
  sessionManager = nullptr;
  sessionManagerOwner = nullptr;
  sessionManagerMade = 0;
  DestroyDirectPlayInterface();
  ::operator delete(x_a8);
  x_a8 = nullptr;
  delete playerIterator;
  playerIterator = nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x0074e900 ?CreateDirectPlayInterface@SessionManager@@IAEJXZ (SessionManager::CreateDirectPlayInterface)
int32_t SessionManager::CreateDirectPlayInterface() {
  int32_t result = 0;
  if (!directPlay) {
    // FIX (A): docs/fixes.md (SessionManager): CoCreateInstance 0x0077a324 (import).
    directPlay = sessionManagerHooks.createDirectPlay ? sessionManagerHooks.createDirectPlay() : nullptr;
    result = directPlay ? 0 : static_cast<int32_t>(0x80040154u);
  }
  if (result == 0) {
    EnumerateConnections();
    return 0;
  }
  if (result == static_cast<int32_t>(0x80040154u)) Assert(0, 0x80040154u, "DirectPlay Class not registered");
  else if (result == static_cast<int32_t>(0x80040110u))
    Assert(0, 0x80040110u, "DirectPlay Class cannot be created as an aggregate.");
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x0074e9a0 ?DestroyDirectPlayInterface@SessionManager@@QAEJXZ (SessionManager::DestroyDirectPlayInterface)
int32_t SessionManager::DestroyDirectPlayInterface() {
  int32_t result = 0;
  if (sessionManagerHooks.leaveSession) sessionManagerHooks.leaveSession(this);
  if (directPlay) {
    result = int32_t(directPlay->Release());
    directPlay = nullptr;
  }
  connectionType = -1;
  return result;
}

// MCX.EXE 2.99.7.2601 @ 0x0074ea00 ?AddMessageToEmptyQueue@SessionManager@@IAEXPAVFIDPMessage@@@Z (SessionManager::AddMessageToEmptyQueue)
void SessionManager::AddMessageToEmptyQueue(FIDPMessage* message) {
  message->Clear();
  emptyQueue->Add(message);
}

// MCX.EXE 2.99.7.2601 @ 0x0074ea40 ?GetMessageFromEmptyQueue@SessionManager@@IAEPAVFIDPMessage@@XZ (SessionManager::GetMessageFromEmptyQueue)
FIDPMessage* SessionManager::GetMessageFromEmptyQueue() {
  FIDPMessage* message = emptyQueue->Head();
  emptyQueue->TossHead();
  return message;
}

// MCX.EXE 2.99.7.2601 @ 0x0074ea80 ?EnumerateConnections@SessionManager@@IAEJXZ (SessionManager::EnumerateConnections)
int32_t SessionManager::EnumerateConnections() {
  Assert(directPlay != nullptr, 0, nullptr);
  FIDPNetworkProtocol::ClearList(connections);
  return directPlay->EnumConnections(&thisAppGUID, enumConnectionsCallback, this, 0);
}

// MCX.EXE 2.99.7.2601 @ 0x0074eaf0
int32_t enumConnectionsCallback(const LinkUpGuid* serviceProvider, void* connection, uint32_t size,
                                const DPNAME* name, uint32_t flags, void* context) {
  if (!context) return 0;
  auto* manager = static_cast<SessionManager*>(context);
  return SessionManager::AddConnection(manager, serviceProvider, connection, size, name, flags, manager);
}

// MCX.EXE 2.99.7.2601 @ 0x0074eb30 ?SetConnectionType@SessionManager@@AAEXPAVFIDPNetworkProtocol@@PBU_GUID@@@Z (SessionManager::SetConnectionType)
void SessionManager::SetConnectionType(FIDPNetworkProtocol* protocol, const LinkUpGuid* serviceProvider) {
  auto is = [&](const LinkUpGuid& g) { return std::memcmp(serviceProvider, &g, 0x10) == 0; };
  int32_t type = 0;
  if (is(DPSPGUID_TCPIP)) type = 1;
  else if (is(DPSPGUID_IPX)) type = 2;
  else if (is(DPSPGUID_MODEM)) type = 8;
  else if (is(DPSPGUID_SERIAL)) type = 4;
  else if (is(DPSPGUID_x784a38)) type = 0x10;
  if (!type) return;
  protocol->protocolType = type;
  connectionTypes |= uint32_t(type);
}

// MCX.EXE 2.99.7.2601 @ 0x0074ec80 ?AddConnection@SessionManager@@AAGHPBU_GUID@@PAXKPBUDPNAME@@K1@Z (SessionManager::AddConnection)
int32_t SessionManager::AddConnection(SessionManager* manager, const LinkUpGuid* serviceProvider, void* connection,
                                      uint32_t size, const DPNAME* name, uint32_t, SessionManager* context) {
  if (context != manager) {
    winstub::MessageBoxA(nullptr, "Wrong object receiving callback", nullptr, 0);
    return 0;
  }
  auto* protocol = new FIDPNetworkProtocol;
  protocol->SetShortName(name->lpszShortNameA);
  protocol->SetLongName(name->lpszLongNameA);
  protocol->SetConnectionBuffer(connection, int32_t(size));
  manager->SetConnectionType(protocol, serviceProvider);
  manager->connections.Add(protocol);
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x0074f630 ?SetHomeDirectory@SessionManager@@QAEXPAD@Z (SessionManager::SetHomeDirectory)
void SessionManager::SetHomeDirectory(const char* folder) {
  std::string written = inWriteFolder("");  // FIX (A): docs/fixes.md (SessionManager::SetHomeDirectory).
  if (!written.empty()) written.pop_back();
  std::strncpy(HomeDirectory, written.empty() ? folder : written.c_str(), 0x1ff);
}

// MCX.EXE 2.99.7.2601 @ 0x00750260 ?SetCurrentConnection@SessionManager@@QAEJH@Z (SessionManager::SetCurrentConnection)
int32_t SessionManager::SetCurrentConnection(int32_t type) {
  auto find = [&]() -> void* {
    connections.current = connections.head;
    for (FIDPNetworkProtocol* protocol = connections.ReadAndNext(); protocol; protocol = connections.ReadAndNext())
      if (protocol->protocolType == type) return protocol->connection;
    return nullptr;
  };
  void* buffer = find();
  Assert(buffer != nullptr, 0, nullptr);
  if (connectionType >= 0) {
    DestroyDirectPlayInterface();
    CreateDirectPlayInterface();
    buffer = find();  // FIX (bug): docs/fixes.md (SessionManager::SetCurrentConnection).
  }
  const int32_t result = directPlay->InitializeConnection(buffer, 0);
  if (type != 8 && result == 0 && sessionManagerHooks.getSessions) sessionManagerHooks.getSessions(this);
  connectionType = type;
  return result;
}

// MCX.EXE 2.99.7.2601 @ 0x00750490 ?ConnectTCP@SessionManager@@QAEXPAD@Z (SessionManager::ConnectTCP)
void SessionManager::ConnectTCP(const char* address) {
  if (connectionType == 1) {
    DestroyDirectPlayInterface();
    CreateDirectPlayInterface();
  }
  autodial = DisableDialupNetworking();
  DPCOMPOUNDADDRESSELEMENT elements[2];
  elements[0].guidDataType = DPAID_ServiceProvider;
  elements[0].dwDataSize = 0x10;
  elements[0].lpData = &DPSPGUID_TCPIP;
  elements[1].guidDataType = DPAID_INet;
  elements[1].dwDataSize = uint32_t(std::strlen(address) + 1);
  elements[1].lpData = address;
  if (InitializeConnection(elements, 2) == 0) connectionType = 1;
}

// MCX.EXE 2.99.7.2601 @ 0x00750790 ?InitializeConnection@SessionManager@@QAEJPAUDPCOMPOUNDADDRESSELEMENT@@H@Z (SessionManager::InitializeConnection)
int32_t SessionManager::InitializeConnection(const DPCOMPOUNDADDRESSELEMENT* elements, uint32_t count) {
  if (connectionType >= 0) {
    DestroyDirectPlayInterface();
    CreateDirectPlayInterface();
  }
  IDirectPlayLobby2* lobby = nullptr;
  int32_t result = CreateLobby(&lobby);
  ReportError(uint32_t(result));
  uint32_t size = 0;
  result = lobby->CreateCompoundAddress(elements, count, nullptr, &size);
  if (result != DPERR_BUFFERTOOSMALL) ReportError(uint32_t(result));
  void* address = linkUpHeap->malloc(size);
  result = lobby->CreateCompoundAddress(elements, count, address, &size);
  if (result == 0) result = directPlay->InitializeConnection(address, 0);
  if (address) linkUpHeap->free(address);
  if (lobby) lobby->Release();
  return result;
}

// MCX.EXE 2.99.7.2601 @ 0x00750b00 ?CreateLobby@SessionManager@@KAJPAPAX@Z (SessionManager::CreateLobby)
int32_t SessionManager::CreateLobby(IDirectPlayLobby2** lobby) {
  *lobby = new DirectPlayLobby2;  // FIX (A): docs/fixes.md (SessionManager): DirectPlayLobbyCreateA 0x00775818.
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x007503f0 ?DisableDialupNetworking@SessionManager@@KAKXZ (SessionManager::DisableDialupNetworking)
// FIX (A): docs/fixes.md (SessionManager::DisableDialupNetworking).
uint32_t SessionManager::DisableDialupNetworking() { return 0; }

// MCX.EXE 2.99.7.2601 @ 0x007514e0 ?GetConnections@SessionManager@@QAEPAV?$FLinkedList@VFIDPNetworkProtocol@@@@XZ (SessionManager::GetConnections)
FLinkedList<FIDPNetworkProtocol>* SessionManager::GetConnections() {
  connections.current = connections.head;
  return &connections;
}

// MCX.EXE 2.99.7.2601 @ 0x007546b0 ?GetGlobalPointer@SessionManager@@SAPAV1@PAX@Z (SessionManager::GetGlobalPointer)
SessionManager* SessionManager::GetGlobalPointer(void* owner) {
  if (!sessionManagerMade) return nullptr;
  sessionManagerOwner = owner;
  return sessionManager;
}

// MCX.EXE 2.99.7.2601 @ 0x007546d0 ?ReleaseGlobalPointer@SessionManager@@SAHPAX@Z (SessionManager::ReleaseGlobalPointer)
int32_t SessionManager::ReleaseGlobalPointer(void* owner) {
  const bool same = owner == sessionManagerOwner;
  if (same) sessionManagerOwner = nullptr;
  return same;
}

// MCX.EXE 2.99.7.2601 @ 0x007560a0 ?ReportError@SessionManager@@AAEHK@Z (SessionManager::ReportError)
// docs/multiplayer-port.md (ReportError).
int32_t SessionManager::ReportError(uint32_t error) { return error != 0; }
