#include "LinkUp/sessionmanager.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "Lib/Heap.h"
#include "Lib/aError.h"
#include "Lib/writefolder.h"
#include "crt/qsort.h"
#include "crt/strcmpi.h"
#include "LinkUp/dpgroup.h"
#include "LinkUp/dpmessage.h"
#include "LinkUp/dpobject.h"
#include "LinkUp/linkup.h"
#include "LinkUp/dpplayer.h"
#include "LinkUp/filetransfer.h"
#include "LinkUp/session.h"
#include "gui/asystem.h"
#include "mission/mission.h"
#include "win32stub.h"

SessionManagerHooks sessionManagerHooks;
int32_t CallerIDChanged[6] = {};          // 0x0080a618
int32_t oldVersionOfMPlayer = 0;          // 0x007a3d7c

namespace {
IDirectPlayLobby2* newLobby() {
  return sessionManagerHooks.createLobby ? sessionManagerHooks.createLobby() : new DirectPlayLobby2;
}
}

int32_t sessionEnableDialupNetworking(uint32_t autodial) { return SessionManager::EnableDialupNetworking(autodial); }
int32_t sessionWasLaunchedFromLobby(SessionManager* manager) { return manager->WasLaunchedFromLobby(); }
uint32_t sessionSetupLobbyConnection(SessionManager* manager, void (*status)(), void (*done)()) {
  return manager->SetupLobbyConnection(status, done);
}
uint32_t sessionManagerMade = 0;          // 0x0080a680
SessionManager* sessionManager = nullptr;  // 0x0080a684
void* sessionManagerOwner = nullptr;      // 0x0080a688
uint32_t newPlayerNumbers[6] = {};         // 0x0080a660
int32_t sessionLocked = 0;                 // 0x0080a694
int32_t DisabledCallerID = 0;              // 0x0080a698
int32_t removingPlayer = 0;                // 0x0080a69c
int32_t inReceiveThread = 0;               // 0x0080a67c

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
  TicksPerMS = 1000;  // FIX (A): docs/fixes.md (linkUpCounter): QueryPerformanceFrequency 0x0077a0a0 (import).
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
  localId = 0;
  serverId = 0;
  xb4 = nullptr;
  xb8 = nullptr;
  xbc = 0;
  currentSession = nullptr;
  connectionType = -1;
  xcc = 0;
  isServer = 0;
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
  applicationCallback = nullptr;
  applicationContext = 0;
  systemCallback = nullptr;
  systemContext = 0;
  x120 = x124 = 0;
  fileCallback = nullptr;
  fileContext = 0;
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
  LeaveSession();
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
  // FIX (A): docs/fixes.md (SessionManager::SetCurrentConnection).
  const int32_t result = buffer != nullptr ? directPlay->InitializeConnection(buffer, 0) : int32_t(DPERR_INVALIDPARAMS);
  if (type != 8 && result == 0) GetSessions();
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
  *lobby = newLobby();  // FIX (A): docs/fixes.md (SessionManager): DirectPlayLobbyCreateA 0x00775818.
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

// MCX.EXE 2.99.7.2601 @ 0x0074e3c0 ??_GSessionManager@@UAEPAXI@Z (SessionManager::`scalar deleting destructor'): the virtual destructor with operator delete.

// MCX.EXE 2.99.7.2601 @ 0x0074dd00 ?EnumPlayersCallback@@YGHKKPBUDPNAME@@KPAX@Z (EnumPlayersCallback)
int32_t EnumPlayersCallback(uint32_t id, uint32_t playerType, const DPNAME* name, uint32_t flags, void* context) {
  return SessionManager::NewPlayerEnumeration(static_cast<SessionManager*>(context), id, playerType, name, flags);
}

// MCX.EXE 2.99.7.2601 @ 0x0074dd30 ?EnumGroupsCallback@@YGHKKPBUDPNAME@@KPAX@Z (EnumGroupsCallback)
int32_t EnumGroupsCallback(uint32_t id, uint32_t, const DPNAME* name, uint32_t flags, void* context) {
  SessionManager::NewGroupEnumeration(static_cast<SessionManager*>(context), id, name, flags);
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x0074edc0 ?AddSession@SessionManager@@AAGHPBUDPSESSIONDESC2@@PAKKPAX@Z (SessionManager::AddSession)
int32_t SessionManager::AddSession(SessionManager* manager, const DPSESSIONDESC2* desc, uint32_t*, uint32_t,
                                   void* context) {
  if (context != manager) {
    winstub::MessageBoxA(nullptr, "Wrong object receiving EnumSessions callback", nullptr, 0);
    return 0;
  }
  Assert(desc != nullptr, 0, nullptr);
  if (manager->currentSession &&
      std::memcmp(&manager->currentSession->desc.guidInstance, &desc->guidInstance, 0x10) == 0)
    return 1;
  manager->sessions.Add(new FIDPSession(*desc));
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x00751800
int32_t enumSessionsCallback(const DPSESSIONDESC2* desc, uint32_t* timeout, uint32_t flags, void* context) {
  if (!context) return 0;
  if (flags & 1) return 0;
  auto* manager = static_cast<SessionManager*>(context);
  return SessionManager::AddSession(manager, desc, timeout, flags, context);
}

// MCX.EXE 2.99.7.2601 @ 0x0074ef30 ?NewPlayerEnumeration@SessionManager@@AAGHKKPBUDPNAME@@K@Z (SessionManager::NewPlayerEnumeration)
int32_t SessionManager::NewPlayerEnumeration(SessionManager* manager, uint32_t id, uint32_t, const DPNAME* name,
                                             uint32_t flags) {
  auto* player = new FIDPPlayer(id, name, flags);
  Assert(player != nullptr, 0, "Player is null");
  if (manager->GetPlayer(id)) return 1;  // FIX (A): docs/fixes.md (SessionManager): EnterCriticalSection +0xf8.
  manager->players.Add(player);
  if (player->id == manager->localId) {
    manager->localPlayer = player;
    if (manager->isServer) manager->localPlayer->playerNumber = 0;
  } else if (launchedFromLobby == 0) {
    if (manager->isServer == 0 && manager->x138 != 0) manager->GivePlayerAnID(player);
  } else {
    for (int32_t i = 0; i < 6; ++i) {
      if (newPlayerNumbers[i] == id) {
        player->playerNumber = i;
        player->x5e4 = 1;
      }
    }
  }
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x0074f130 ?NewGroupEnumeration@SessionManager@@AAGHKPBUDPNAME@@K@Z (SessionManager::NewGroupEnumeration)
int32_t SessionManager::NewGroupEnumeration(SessionManager* manager, uint32_t id, const DPNAME* name, uint32_t flags) {
  manager->groups.Add(new FIDPGroup(id, 0, name, flags));
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x0074f220 ?GetGroup@SessionManager@@QAEPAVFIDPGroup@@K@Z (SessionManager::GetGroup)
FIDPGroup* SessionManager::GetGroup(uint32_t id) {
  groups.current = groups.head;
  for (int32_t i = 0; i < groups.count; ++i) {
    FIDPGroup* group = groups.ReadAndNext();
    if (group->id == id) return group;
  }
  return nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x0074f2c0 ?GetPlayer@SessionManager@@QAEPAVFIDPPlayer@@K@Z (SessionManager::GetPlayer)
FIDPPlayer* SessionManager::GetPlayer(uint32_t id) {
  FLink<FIDPPlayer>* link = players.head;
  for (int32_t i = 0; i < 6; ++i)
    if (uint32_t(playerIds[i]) == id) return nullptr;
  FIDPPlayer* player = link ? link->data : nullptr;
  while (player) {
    if (player->id == id) return player;
    Assert(link != nullptr, 0, nullptr);
    link = link->next;
    player = link ? link->data : nullptr;
  }
  return nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x0074f390 ?CreatePlayer@SessionManager@@IAEJPAD@Z (SessionManager::CreatePlayer)
int32_t SessionManager::CreatePlayer(const char* name) {
  sessionLocked = 0;
  for (int32_t i = 0; i < 6; ++i) newPlayerNumbers[i] = 0;
  DPNAME playerName;
  playerName.dwSize = 0x10;
  playerName.lpszShortNameA = name;
  playerName.lpszLongNameA = nullptr;
  Assert(xb4 == nullptr, 0, "Player event already initialized");
  Assert(xb8 == nullptr, 0, " kill event already initialized");
  // FIX (A): docs/fixes.md (SessionManager::CreatePlayer): CreateEventA 0x0077a104 (import).
  const int32_t result = directPlay->CreatePlayer(&localId, &playerName, xb4, nullptr, 0, 0);
  if (result == 0) {
    emptyQueue->Head();
    for (int32_t i = 0; i < 900; ++i) {
      if (linkUpHeap->totalCoreLeft() < 0x40000) break;  // FIX (A): docs/fixes.md (SessionManager::CreatePlayer).
      emptyQueue->Add(new FIDPMessage(localId, 0x200));
    }
    if (isServer) {
      serverId = localId;
      std::memcpy(x_a8 + 8, &localId, 4);
      x138 = 1;
    }
    EnumeratePlayers(nullptr);
    GetGroups(nullptr);
    if (autodial) {
      if (sessionManagerHooks.enableDialupNetworking) sessionManagerHooks.enableDialupNetworking(autodial);
      autodial = 0;
    }
  } else {
    xb4 = nullptr;
    xb8 = nullptr;
    localId = 0;
  }
  return result;
}

// MCX.EXE 2.99.7.2601 @ 0x0074f660 ?HostSession@SessionManager@@QAEJAAVFIDPSession@@PAD@Z (SessionManager::HostSession)
int32_t SessionManager::HostSession(FIDPSession& session, const char* name) {
  Assert(directPlay != nullptr, 0, "Can't host session.  No DirectPlayObject");
  isServer = 1;
  if (connectionType == 8 && sessionManagerHooks.disableCallerID) sessionManagerHooks.disableCallerID();
  if (directPlay->Open(&session.desc, 0x82) != 0) return -1;
  auto* hosted = new FIDPSession(session);
  sessions.Add(hosted);
  currentSession = hosted;
  if (CreatePlayer(name) != 0) return -2;
  SendSystemInformation();
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0074f800 ?FindMatchingSession@SessionManager@@QAEPAVFIDPSession@@PAU_GUID@@@Z (SessionManager::FindMatchingSession)
FIDPSession* SessionManager::FindMatchingSession(const LinkUpGuid* instance) {
  sessions.current = sessions.head;
  for (FIDPSession* session = sessions.ReadAndNext(); session; session = sessions.ReadAndNext())
    if (std::memcmp(&session->desc.guidInstance, instance, 0x10) == 0) return session;
  return nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x0074f8a0 ?JoinSession@SessionManager@@QAEJPAU_GUID@@PAD@Z (SessionManager::JoinSession)
int32_t SessionManager::JoinSession(const LinkUpGuid* instance, const char* name) {
  Assert(directPlay != nullptr, 0, nullptr);
  FIDPSession* session = FindMatchingSession(instance);
  if (!session) return -1;
  currentSession = session;
  int32_t result = directPlay->Open(&session->desc, 0x81);
  if (result == 0 && (result = CreatePlayer(name)) == 0) SendSystemInformation();
  return result;
}

// MCX.EXE 2.99.7.2601 @ 0x0074f950 ?SendSystemInformation@SessionManager@@IAEXXZ (SessionManager::SendSystemInformation)
void SessionManager::SendSystemInformation() {
  uint8_t message[0xc] = {};
  for (int32_t i = 0; i < 6; ++i) message[2 + i] = 0;
  const uint16_t kind = 0x100b;
  std::memcpy(message, &kind, 2);
  const uint32_t totalPhys = memoryTotalPhys;  // FIX (A): docs/fixes.md (memoryStatus): GlobalMemoryStatus 0x0077a098 (import).
  std::memcpy(message + 8, &totalPhys, 4);
  if (isServer == 0) {
    SendMessageToServerGuaranteed(message, 0xc);
  } else {
    localPlayer->x5ec = totalPhys;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x0074fa50 ?ReadyToChooseServer@SessionManager@@QAEHXZ (SessionManager::ReadyToChooseServer)
int32_t SessionManager::ReadyToChooseServer() { return localPlayer ? int32_t(xe8) : 0; }

// MCX.EXE 2.99.7.2601 @ 0x0074fa80 ?ProcessSystemInfoMessage@SessionManager@@IAEXPAVFISystemInfoMessage@@K@Z (SessionManager::ProcessSystemInfoMessage)
void SessionManager::ProcessSystemInfoMessage(const uint8_t* message, uint32_t from) {
  FIDPPlayer* player = GetPlayer(from);
  if (player) std::memcpy(&player->x5ec, message + 8, 4);
}

// MCX.EXE 2.99.7.2601 @ 0x0074fac0 ?LockSession@SessionManager@@QAEHXZ (SessionManager::LockSession)
int32_t SessionManager::LockSession() {
  if (!currentSession) return 0;
  if (isServer == 0) return 0;
  currentSession->desc.dwFlags |= 1;
  ReportError(uint32_t(directPlay->SetSessionDesc(&currentSession->desc, 0)));
  sessionLocked = 1;
  x134 = 1;
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x0074fb50 ?LeaveSession@SessionManager@@QAEHXZ (SessionManager::LeaveSession)
int32_t SessionManager::LeaveSession() {
  if (connectionType == 1 && autodial) {
    if (sessionManagerHooks.enableDialupNetworking) sessionManagerHooks.enableDialupNetworking(autodial);
    autodial = 0;
  }
  if (DisabledCallerID) {
    if (sessionManagerHooks.reEnableCallerID) sessionManagerHooks.reEnableCallerID();
    DisabledCallerID = 0;
  }
  if (!currentSession) return 0;
  if (!localPlayer) return 0;
  xbc = 0;
  xb8 = nullptr;  // FIX (A): docs/fixes.md (SessionManager::CreatePlayer): CloseHandle 0x0077a0a4 (import).
  xb4 = nullptr;
  localId = 0;
  isServer = 0;
  serverId = 0;
  x138 = 0;
  currentSession = nullptr;
  localPlayer = nullptr;
  directPlay->Close();
  DestroyDirectPlayInterface();
  CreateDirectPlayInterface();
  for (int32_t i = 0; i < 6; ++i) playerOrder[i] = i;
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x0074fcc0 ?CreateGroup@SessionManager@@QAEXPAKPADPAXKK@Z (SessionManager::CreateGroup)
void SessionManager::CreateGroup(uint32_t* id, const char* name, const void* data, uint32_t size, uint32_t flags) {
  DPNAME groupName;
  groupName.dwSize = 0x10;
  groupName.dwFlags = flags;
  groupName.lpszShortNameA = name;
  groupName.lpszLongNameA = nullptr;
  const uint32_t result = uint32_t(directPlay->CreateGroup(id, &groupName, nullptr, 0, flags));
  ReportError(result);
  auto* group = new FIDPGroup(*id, 0, &groupName, flags);
  if (data) group->SetGroupData(data, size);
  groups.Add(group);
  SetGroupData(*id, data, size, 0);
  ReportError(result);
}

// MCX.EXE 2.99.7.2601 @ 0x0074fe40 ?AddPlayerToGroup@SessionManager@@QAEHKK@Z (SessionManager::AddPlayerToGroup)
int32_t SessionManager::AddPlayerToGroup(uint32_t group, uint32_t player) {
  int32_t found = 0;
  groups.current = groups.head;
  if (player == 0) player = localId;
  for (int32_t i = 0; i < groups.count; ++i) {
    FIDPGroup* g = groups.ReadAndNext();
    if (g->id == group) {
      if (g->AddPlayer(player) != 0) {
        FIDPPlayer* p = GetPlayer(player);
        if (!p) break;
        p->JoinGroup(group);
      }
      found = 1;
      break;
    }
  }
  if (found) ReportError(uint32_t(directPlay->AddPlayerToGroup(group, player)));
  return found;
}

// MCX.EXE 2.99.7.2601 @ 0x0074ff70 ?RemovePlayerWithID@SessionManager@@QAEHK@Z (SessionManager::RemovePlayerWithID)
int32_t SessionManager::RemovePlayerWithID(uint32_t id) {
  FIDPPlayer* player = GetPlayer(id);
  return player ? RemovePlayerFromGame(player) : -1;
}

// MCX.EXE 2.99.7.2601 @ 0x0074ffb0 ?RemovePlayerFromGame@SessionManager@@QAEHPAVFIDPPlayer@@@Z (SessionManager::RemovePlayerFromGame)
int32_t SessionManager::RemovePlayerFromGame(FIDPPlayer* player) {
  if (removingPlayer) return -1;
  removingPlayer = 1;
  if (player->x5e4 == 0) {
    removingPlayer = 0;
    return -1;
  }
  auto* message = static_cast<uint8_t*>(linkUpHeap->malloc(0xc));
  for (int32_t i = 0; i < 6; ++i) message[i + 2] = 0;
  uint16_t kind = 0;
  kind |= 0x1000;
  kind &= 0xfc00;
  kind |= 9;
  std::memcpy(message, &kind, 2);
  const uint32_t id = player->id;
  std::memcpy(message + 8, &id, 4);
  SendMessageToPlayerGuaranteed(player->id, message, 0xc, 1);
  player->x5e4 = 0;
  linkUpHeap->free(message);
  removingPlayer = 0;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x007500e0 ?RemovePlayerFromGroup@SessionManager@@QAEHKK@Z (SessionManager::RemovePlayerFromGroup)
int32_t SessionManager::RemovePlayerFromGroup(uint32_t group, uint32_t player) {
  int32_t removed = 0;
  FLink<FIDPGroup>* link = groups.head;
  if (player == 0) player = localId;
  FIDPGroup* g = link ? link->data : nullptr;
  while (g) {
    if (g->id == group) {
      if (g->RemovePlayer(player) != 0) {
        FIDPPlayer* p = GetPlayer(player);
        if (p) {
          p->LeaveGroup(group);
          removed = 1;
        }
      }
      break;
    }
    Assert(link != nullptr, 0, nullptr);
    link = link->next;
    g = link ? link->data : nullptr;
  }
  if (removed) ReportError(uint32_t(directPlay->DeletePlayerFromGroup(group, player)));
  return removed;
}

// MCX.EXE 2.99.7.2601 @ 0x00750200 ?SetGroupData@SessionManager@@QAEXKPAXKK@Z (SessionManager::SetGroupData)
void SessionManager::SetGroupData(uint32_t group, const void* data, uint32_t size, uint32_t flags) {
  if (data && size) ReportError(uint32_t(directPlay->SetGroupData(group, data, size, flags)));
}

// MCX.EXE 2.99.7.2601 @ 0x00751510 ?ClearSessionList@SessionManager@@AAEXXZ (SessionManager::ClearSessionList)
void SessionManager::ClearSessionList() {
  sessions.current = sessions.head;
  if (!currentSession) {
    FIDPSession::ClearList(sessions);
    return;
  }
  for (int32_t i = 0; i < sessions.count; ++i) {
    FIDPSession* session = sessions.ReadAndNext();
    if (currentSession == session) continue;
    sessions.Del(session);
    delete session;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00751750 ?GetSessions@SessionManager@@QAEPAV?$FLinkedList@VFIDPSession@@@@XZ (SessionManager::GetSessions)
FLinkedList<FIDPSession>* SessionManager::GetSessions() {
  if (!directPlay) return nullptr;
  ClearSessionList();
  DPSESSIONDESC2 desc{};
  desc.dwSize = 0x50;
  desc.guidApplication = thisAppGUID;
  directPlay->EnumSessions(&desc, 0, enumSessionsCallback, this, 0xd1);
  sessions.current = sessions.head;
  return &sessions;
}

// MCX.EXE 2.99.7.2601 @ 0x00751850 ?GetPlayers@SessionManager@@QAEPAV?$FLinkedList@VFIDPPlayer@@@@PAVFIDPSession@@@Z (SessionManager::GetPlayers)
FLinkedList<FIDPPlayer>* SessionManager::GetPlayers(FIDPSession* session) {
  if (localId == 0) EnumeratePlayers(session);
  else players.current = players.head;
  players.current = players.head;
  return &players;
}

// MCX.EXE 2.99.7.2601 @ 0x007518b0 ?EnumeratePlayers@SessionManager@@IAEXPAVFIDPSession@@@Z (SessionManager::EnumeratePlayers)
void SessionManager::EnumeratePlayers(FIDPSession* session) {
  FIDPPlayer::ClearList(players);
  Assert(directPlay != nullptr, 0, nullptr);
  Assert(connectionType >= 0, 0, nullptr);
  if (!session) directPlay->EnumPlayers(nullptr, EnumPlayersCallback, this, 0);
  else directPlay->EnumPlayers(&session->desc.guidInstance, EnumPlayersCallback, this, 0x80);
  players.current = players.head;
  if (currentSession) currentSession->desc.dwCurrentPlayers = uint32_t(players.count);
}

// MCX.EXE 2.99.7.2601 @ 0x007519b0 ?GetGroups@SessionManager@@QAEPAV?$FLinkedList@VFIDPGroup@@@@PAVFIDPSession@@@Z (SessionManager::GetGroups)
FLinkedList<FIDPGroup>* SessionManager::GetGroups(FIDPSession* session) {
  FIDPGroup::ClearList(groups);
  Assert(directPlay != nullptr, 0, nullptr);
  Assert(connectionType >= 0, 0, nullptr);
  if (!session) directPlay->EnumGroups(nullptr, EnumGroupsCallback, this, 0);
  else directPlay->EnumPlayers(&session->desc.guidInstance, EnumGroupsCallback, this, 0x80);
  groups.current = groups.head;
  return &groups;
}

// MCX.EXE 2.99.7.2601 @ 0x00751d90 ?ProcessSystemMessages@SessionManager@@QAEHXZ (SessionManager::ProcessSystemMessages)
int32_t SessionManager::ProcessSystemMessages() {
  const int32_t count = systemMessages->Size();
  for (int32_t i = 0; i < count; ++i) {
    FIDPMessage* message = systemMessages->Head();
    HandlePreSystemMessage(message);
    systemMessages->TossHead();
    if (systemCallback) systemCallback(message, systemContext);
    uint32_t type;
    std::memcpy(&type, message->buffer, 4);
    if (type == 0x31) return -1;
    HandlePostSystemMessage(message);
    AddMessageToEmptyQueue(message);
  }
  return count;
}

// MCX.EXE 2.99.7.2601 @ 0x00752f00 ?StartGame@SessionManager@@QAEXXZ (SessionManager::StartGame)
void SessionManager::StartGame() {
  uint8_t message[8];
  for (int32_t i = 0; i < 6; ++i) message[2 + i] = 0;
  const uint16_t kind = 0x1005;
  std::memcpy(message, &kind, 2);
  SendMessageToGroupGuaranteed(0, message, 8);
  x134 = 1;
}

// MCX.EXE 2.99.7.2601 @ 0x00753e50 ?SwitchServers@SessionManager@@QAEXXZ (SessionManager::SwitchServers)
void SessionManager::SwitchServers() {
  if (isServer == 0 || launchedFromLobby != 0) return;
  int32_t most = 100000;
  FLink<FIDPPlayer>* link = players.head;
  FIDPPlayer* player = link ? link->data : nullptr;
  FIDPPlayer* best = player;
  while (player) {
    if (most < int32_t(player->x5ec)) {
      best = player;
      most = int32_t(player->x5ec);
    }
    Assert(link != nullptr, 0, nullptr);
    link = link->next;
    player = link ? link->data : nullptr;
  }
  if (best != localPlayer) {
    serverId = best->id;
    isServer = 0;
    std::memcpy(x_a8 + 8, &serverId, 4);
    SendMessageToGroupGuaranteed(0, x_a8, 0xc);
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00754680 ?GetAverageBandwidth@SessionManager@@QAEJPAH@Z (SessionManager::GetAverageBandwidth)
int32_t SessionManager::GetAverageBandwidth(int32_t*) { return currentSession ? -3 : -1; }

// MCX.EXE 2.99.7.2601 @ 0x00754850
int32_t comparePlayerNumbers(const void* a, const void* b) {
  const int32_t x = *static_cast<const int32_t*>(a), y = *static_cast<const int32_t*>(b);
  if (y < x) return 1;
  if (x < y) return -1;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00754700 ?GivePlayerAnID@SessionManager@@AAEXPAVFIDPPlayer@@@Z (SessionManager::GivePlayerAnID)
void SessionManager::GivePlayerAnID(FIDPPlayer* player) {
  int32_t numbers[7];
  FLink<FIDPPlayer>* link = players.head;
  for (int32_t i = 0; i < 6; ++i) numbers[i + 1] = 30000;
  numbers[0] = 0;
  int32_t count = players.count;
  if (count > 6) count = 6;  // FIX (A): docs/fixes.md (SessionManager::GivePlayerAnID).
  for (int32_t i = 0; i < count; ++i) {
    FIDPPlayer* p = link ? link->data : nullptr;
    numbers[i + 1] = p->playerNumber;
    Assert(link != nullptr, 0, nullptr);
    link = link->next;
  }
  std::qsort(numbers + 1, size_t(count), 4, comparePlayerNumbers);
  int32_t number = numbers[count] + 1;
  for (int32_t i = 1; i < count; ++i) {
    if (numbers[i] + 1 < numbers[i + 1]) {
      number = numbers[i] + 1;
      break;
    }
  }
  player->playerNumber = number;
  player->x5e4 = 1;
}

// MCX.EXE 2.99.7.2601 @ 0x00754880 ?AddPlayerOrGroup@SessionManager@@IAEXKKKPAUDPNAME@@K@Z (SessionManager::AddPlayerOrGroup)
void SessionManager::AddPlayerOrGroup(uint32_t playerType, uint32_t id, uint32_t parent, const DPNAME* name,
                                      uint32_t flags) {
  FLink<FIDPPlayer>* link = players.head;
  if (playerType != 1) {
    bool missing = true;
    groups.current = groups.head;
    for (int32_t i = 0; i < groups.count; ++i) {
      if (groups.ReadAndNext()->id == id) {
        missing = false;
        break;
      }
    }
    if (missing) groups.Add(new FIDPGroup(id, parent, name, flags));
    return;
  }
  if (GetPlayer(id)) return;
  auto* player = new FIDPPlayer(id, name, flags);
  Assert(player != nullptr, 0, "Player is null");
  if (x138 == 0) {
    x7c.Add(player);
  } else if (isServer != 0 || launchedFromLobby == 0) {
    GivePlayerAnID(player);
    if (player->playerNumber < 0 || player->playerNumber > 5)
      Fatal(uint32_t(player->playerNumber), "Could not connect to game.");
  }
  players.Add(player);
  if (isServer == 0 && launchedFromLobby != 0) player->x5e4 = 0;
  if (launchedFromLobby != 0) {
    for (int32_t i = 0; i < 6; ++i) {
      if (newPlayerNumbers[i] == id) {
        player->playerNumber = i;
        player->x5e4 = 1;
      }
    }
  }
  currentSession->desc.dwCurrentPlayers = uint32_t(players.count);
  if (isServer == 0) return;
  auto* message = static_cast<uint8_t*>(::operator new(0x21));
  uint16_t kind = 0;
  kind |= 0x1000;
  std::memcpy(message, &kind, 2);
  reinterpret_cast<MessageTagger*>(message + 2)->Clear();
  kind &= 0xfc00;
  kind |= 2;
  std::memcpy(message, &kind, 2);
  for (int32_t i = 0; i < 6; ++i) std::memset(message + i * 4 + 8, 0, 4);
  FIDPPlayer* p = link ? link->data : nullptr;
  while (p) {
    const int64_t at = int64_t(p->playerNumber) * 4 + 8;
    if (at >= 0 && at + 4 <= 0x21) std::memcpy(message + at, &p->id, 4);  // FIX (A): docs/fixes.md (SessionManager::AddPlayerOrGroup).
    if (p->id == localId) message[0x20] = uint8_t(p->playerNumber);
    Assert(link != nullptr, 0, nullptr);
    link = link->next;
    p = link ? link->data : nullptr;
  }
  if (launchedFromLobby == 0) {
    SendMessageToPlayerGuaranteed(player->id, message, 0x21, 1);
  } else {
    SendMessageToGroupGuaranteed(0, message, 0x21);
  }
  SendPlayersInGroupMessages(player->id);
  ::operator delete(message);
}

// MCX.EXE 2.99.7.2601 @ 0x00754f20 ?GetPlayerNumber@SessionManager@@QAEPAVFIDPPlayer@@J@Z (SessionManager::GetPlayerNumber)
FIDPPlayer* SessionManager::GetPlayerNumber(int32_t number) {
  FLink<FIDPPlayer>* link = players.head;
  FIDPPlayer* player = link ? link->data : nullptr;
  while (player) {
    if (player->playerNumber == number) return player;
    Assert(link != nullptr, 0, nullptr);
    link = link->next;
    player = link ? link->data : nullptr;
  }
  return nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x00754fc0 ?PlayerOrGroupLeaving@SessionManager@@IAEXKK@Z (SessionManager::PlayerOrGroupLeaving)
void SessionManager::PlayerOrGroupLeaving(uint32_t playerType, uint32_t id) {
  if (playerType != 1) return;
  FIDPPlayer* leaving = GetPlayer(id);
  if (!leaving) return;
  leaving->x5e4 = 0;
  if (leaving->id != serverId) return;
  FIDPPlayer* next = nullptr;
  // FIX (A): docs/fixes.md (SessionManager::PlayerOrGroupLeaving): playerOrder and the words after it, to the object's end.
  const int32_t order[9] = {playerOrder[0], playerOrder[1], playerOrder[2], playerOrder[3], playerOrder[4],
                           playerOrder[5], int32_t(lastCounter), int32_t(xb98), modemCount};
  for (int32_t i = 0; !next && i < 9; ++i) {
    next = GetPlayerNumber(order[i]);
    if (next && next->x5e4 == 0) next = nullptr;
  }
  Assert(next != nullptr, 0, "No more players");
  if (!next) return;
  if (next == localPlayer) isServer = 1;
  serverId = next->id;
}

// MCX.EXE 2.99.7.2601 @ 0x007550d0 ?DeletePlayerOrGroup@SessionManager@@IAEXKK@Z (SessionManager::DeletePlayerOrGroup)
void SessionManager::DeletePlayerOrGroup(uint32_t playerType, uint32_t id) {
  if (playerType == 1) {
    FIDPPlayer* player = GetPlayer(id);
    if (!player) return;
    players.Del(player);
    delete player;
    currentSession->desc.dwCurrentPlayers = uint32_t(players.count);
    for (int32_t i = 0; i < 6; ++i)
      if (playerIds[i] != -1) playerIds[i] = int32_t(id);
    return;
  }
  FIDPGroup* group = GetGroup(id);
  if (group) groups.Del(group);
}

// MCX.EXE 2.99.7.2601 @ 0x007556d0 ?HandlePreSystemMessage@SessionManager@@AAEXPAVFIDPMessage@@@Z (SessionManager::HandlePreSystemMessage)
void SessionManager::HandlePreSystemMessage(FIDPMessage* message) {
  uint32_t m[3];
  std::memcpy(m, message->buffer, sizeof m);
  if (m[0] == 7) {
    FIDPGroup* group = GetGroup(m[1]);
    Assert(group != nullptr, 0, "group is null");
    if (!group) return;  // FIX (A): docs/fixes.md (SessionManager::HandlePreSystemMessage).
    uint32_t player = m[2];
    if (group->AddPlayer(player) != 0) {
      FIDPPlayer* p = GetPlayer(m[2]);
      if (p) p->JoinGroup(m[1]);
    }
  } else if (m[0] == 3) {
    DPMSG_CREATEPLAYERORGROUP made;  // FIX (A): docs/fixes.md (IDirectPlay3): DPMSG_*.
    std::memcpy(&made, message->buffer, sizeof made);
    AddPlayerOrGroup(made.dwPlayerType, made.dpId, made.dpIdParent, &made.dpnName, made.dwFlags);
  } else if (m[0] == 5) {
    PlayerOrGroupLeaving(m[1], m[2]);
  } else if (m[0] == 0x104 && launchedFromLobby != 0 && (m[2] & 1) != 0) {
    sessionLocked = 1;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00755820 ?HandlePostSystemMessage@SessionManager@@AAEXPAVFIDPMessage@@@Z (SessionManager::HandlePostSystemMessage)
void SessionManager::HandlePostSystemMessage(FIDPMessage* message) {
  uint32_t m[3];
  std::memcpy(m, message->buffer, sizeof m);
  if (m[0] == 5) {
    DeletePlayerOrGroup(m[1], m[2]);
  } else if (m[0] == 0x21) {
    FIDPGroup* group = GetGroup(m[1]);
    if (!group) return;  // FIX (A): docs/fixes.md (SessionManager::HandlePreSystemMessage).
    uint32_t player = m[2];
    if (group->RemovePlayer(player) != 0) {
      FIDPPlayer* p = GetPlayer(m[2]);
      if (p) p->LeaveGroup(m[1]);
    }
  }
}

// MCX.EXE 2.99.7.2601 @ 0x007569f0 ?GetProfileData@SessionManager@@QAEXPAD@Z (SessionManager::GetProfileData)
void SessionManager::GetProfileData(char* text) {
  uint8_t tag = 0xff;
  char line[64];
  players.current = players.head;
  for (int32_t i = 0; i < players.count; ++i) {
    FIDPPlayer* p = players.ReadAndNext();
    if (p == localPlayer) continue;
    std::sprintf(line, "[%02d]:  SC:%02d ", p->playerNumber, uint32_t(p->sendCount));
    std::strcat(text, line);
    if (p->verifyList.count > 0) {
      p->verifyList.current = p->verifyList.head;
      FIDPMessage* first = p->verifyList.head ? p->verifyList.head->data : nullptr;
      const int64_t at = 2 + int64_t(p->playerNumber);
      if (at >= 0 && at < int64_t(first->bufferSize)) tag = first->buffer[at];  // FIX (A): docs/fixes.md (SessionManager::GetProfileData).
    }
    std::sprintf(line, "(%02d) ", uint32_t(tag));
    std::strcat(text, line);
    std::sprintf(line, "Rcv %02d |||  ", uint32_t(p->nextToProcess));
    std::strcat(text, line);
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00756b80 ?OutputSessionManagerStats@@YAXXZ (OutputSessionManagerStats): never called; preserved.
void OutputSessionManagerStats() {
  SessionManager* manager = SessionManager::GetGlobalPointer(nullptr);
  FLinkedList<FIDPPlayer>* list = manager->GetPlayers(nullptr);
  auto* it = new SessionListIterator{list, list->head};
  it->at = it->list->head;
  const int32_t count = list->count;
  char line[512];
  for (int32_t i = 0; i < count; ++i) {
    FIDPPlayer* p = it->at ? it->at->data : nullptr;
    std::snprintf(line, sizeof line, "Messages to player %s - vlist size = %d\n", p->shortName, p->verifyList.count);
    Assert(it->at != nullptr, 0, nullptr);
    it->at = it->at->next;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00756cf0 ?GetStats@SessionManager@@QAEJPAD@Z (SessionManager::GetStats)
int32_t SessionManager::GetStats(char* text) {
  FLink<FIDPPlayer>* link = players.head;
  if (!currentSession) return -1;
  if (isServer == 0) {
    FIDPPlayer* server = GetPlayer(serverId);
    std::sprintf(text, "Latency to server (%s) = %d", server->shortName, server->lastLatency);
  } else {
    std::sprintf(text, "Latencies -- ");
    FIDPPlayer* p = link ? link->data : nullptr;
    char line[512];
    while (p) {
      if (p != localPlayer) {
        std::sprintf(line, "<%s: %4d> ", p->shortName, p->lastLatency);
        std::strcat(text, line);
      }
      Assert(link != nullptr, 0, nullptr);
      link = link->next;
      p = link ? link->data : nullptr;
    }
  }
  return 0;
}

namespace {
uint16_t messageKind(const void* message) {
  uint16_t kind;
  std::memcpy(&kind, message, 2);
  return kind;
}
void setMessageKind(void* message, uint16_t kind) { std::memcpy(message, &kind, 2); }
void resetVerifies(uint8_t* const (&buffers)[6]) {
  for (int32_t i = 0; i < 6; ++i) {
    setMessageKind(buffers[i], 1);
    buffers[i][2] = 0;
  }
}
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x0074d4a0: a static initializer (__xc_a entry 0x00789060).
void initThisAppGuid() { clearThisAppGuid(); }
namespace {
[[maybe_unused]] const bool thisAppGuidCleared = (initThisAppGuid(), true);  // 0x00789060
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x00751b70 ?SendVerifies@SessionManager@@IAEHXZ (SessionManager::SendVerifies): never called; preserved.
int32_t SessionManager::SendVerifies() {
  for (int32_t i = 0; i < 6; ++i) {
    if (verifyBuffers[i][2] == 0) continue;
    FIDPPlayer* player = GetPlayerNumber(i);
    if (player) SendMessageA(player->id, verifyBuffers[i], uint32_t(verifyBuffers[i][2]) * 6 + 3);
  }
  resetVerifies(verifyBuffers);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00751c70 ?ProcessMessages@SessionManager@@QAEXXZ (SessionManager::ProcessMessages)
void SessionManager::ProcessMessages() {
  if (localId == 0) return;
  if (x138 != 0 && players.count > 1 && isServer != 0) {
    const uint32_t now = linkUpCounter();  // FIX (A): docs/fixes.md (linkUpCounter): QueryPerformanceCounter 0x0077a0ac (import).
    if (lastCounter < now) {
      SendPing();
      lastCounter = now + xb98 * TicksPerMS;
    }
  }
  ReceiveThread();
  UpdateGuaranteedMessages();
  if (ProcessSystemMessages() == -1) return;
  ProcessApplicationMessages();
}

// MCX.EXE 2.99.7.2601 @ 0x00751d50 ?ShiftPointerArray@@YAXPAPAXHH@Z (ShiftPointerArray): never called; preserved.
void ShiftPointerArray(void** array, int32_t from, int32_t last) {
  std::memmove(array + from, array + from + 1, size_t(last - from) * sizeof(void*));
  array[last] = nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x00751e50 ?ProcessGuaranteedMessages@SessionManager@@IAEXXZ (SessionManager::ProcessGuaranteedMessages)
void SessionManager::ProcessGuaranteedMessages() {
  FLink<FIDPPlayer>* link = players.head;
  FIDPPlayer* player = link ? link->data : nullptr;
  while (player) {
    if (player != localPlayer) {
      while (FIDPMessage* message = player->NextMessageToProcess()) {
        if (!message->buffer) {
          delete message;
          continue;
        }
        HandleApplicationMessage(message);
        if ((messageKind(message->buffer) & 0x3ff) == 9) return;
      }
    }
    Assert(link != nullptr, 0, nullptr);
    link = link->next;
    player = link ? link->data : nullptr;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00751fa0 ?ProcessApplicationMessages@SessionManager@@IAEHXZ (SessionManager::ProcessApplicationMessages)
int32_t SessionManager::ProcessApplicationMessages() {
  const int32_t count = applicationMessages->Size();
  for (FIDPMessage* message = applicationMessages->Head(); message; message = applicationMessages->Head()) {
    HandleApplicationMessage(message);
    if ((messageKind(message->buffer) & 0x3ff) == 9) return -1;
    applicationMessages->TossHead();
  }
  ProcessGuaranteedMessages();
  return count;
}

// MCX.EXE 2.99.7.2601 @ 0x00752030 ?ReceiveThread@SessionManager@@IAEKXZ (SessionManager::ReceiveThread)
int32_t SessionManager::ReceiveThread() {
  if (!localPlayer) return -1;
  inReceiveThread = 1;
  resetVerifies(verifyBuffers);
  int32_t result;
  do {
    FIDPMessage* message = GetMessageFromEmptyQueue();
    if (!message) return 0;  // FIX (A): docs/fixes.md (SessionManager::GetMessageFromEmptyQueue).
    result = message->ReceiveMessage(directPlay);
    if (result != 0) {
      AddMessageToEmptyQueue(message);
    } else if (message->fromId == 0) {
      systemMessages->Add(message);
    } else {
      RTProcessApplicationMessage(message);
    }
  } while (result == 0);
  for (int32_t i = 0; i < 6; ++i) {
    if (verifyBuffers[i][2] == 0) continue;
    SendMessageA(RTGetIDFromPlayerNumber(i), verifyBuffers[i], uint32_t(verifyBuffers[i][2]) * 6 + 3);
  }
  inReceiveThread = 0;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x007521b0 ?RTProcessApplicationMessage@SessionManager@@IAEXPAVFIDPMessage@@@Z (SessionManager::RTProcessApplicationMessage)
void SessionManager::RTProcessApplicationMessage(FIDPMessage* message) {
  FIDPPlayer* from = RTGetPlayer(message->fromId);
  if (!from) {
    AddMessageToEmptyQueue(message);
    return;
  }
  uint8_t* const header = message->buffer;
  const uint16_t kind = messageKind(header);
  auto idAt = [&](int32_t i) {
    uint32_t id;
    std::memcpy(&id, header + 8 + 4 * i, 4);
    return id;
  };
  if (x138 != 0) {
    if ((kind & 0x1000) == 0 || (kind & 0x3ff) == 9) {
      if ((kind & 0x3ff) != 1) {
        applicationMessages->Add(message);
        return;
      }
      for (int32_t i = 0; i < int32_t(header[2]); ++i) {
        const int64_t at = int64_t(localPlayer->playerNumber) + i * 6 + 3;
        if (at < 0 || at >= int64_t(message->bufferSize)) break;  // FIX (A): docs/fixes.md (SessionManager::RTProcessApplicationMessage).
        FIDPMessage* verified = from->RemoveFromVerifyList(header[at]);
        if (verified) AddMessageToEmptyQueue(verified);
      }
      AddMessageToEmptyQueue(message);
      return;
    }
    RTHandleNewGuaranteedMessage(message, from);
    return;
  }
  if ((kind & 0x3ff) != 2) {
    if ((kind & 0x1000) == 0 || (kind & 0x3ff) == 9) applicationMessages->Add(message);
    else if (launchedFromLobby == 0) x50->Add(message);
    else AddMessageToEmptyQueue(message);
    return;
  }
  const int32_t had = players.count;
  if (launchedFromLobby == 0) {
    FLink<FIDPPlayer>* link = players.head;
    FIDPPlayer* p = link ? link->data : nullptr;
    while (p) {
      int32_t number = -1;
      for (int32_t i = 0; i < 6; ++i)
        if (idAt(i) == p->id) {
          number = i;
          break;
        }
      p->playerNumber = number;
      p->x5e4 = 1;
      if (p->playerNumber > 5) return;
      Assert(link != nullptr, 0, nullptr);
      link = link->next;
      p = link ? link->data : nullptr;
    }
  } else {
    for (int32_t i = 0; i < 6; ++i) {
      if (idAt(i) == 0) continue;
      FIDPPlayer* p = GetPlayer(idAt(i));
      if (!p) {
        newPlayerNumbers[i] = idAt(i);
      } else {
        p->playerNumber = i;
        p->x5e4 = 1;
      }
    }
  }
  // FIX (A): docs/fixes.md (SessionManager::RTProcessApplicationMessage): the server's number past the message.
  if (8 + 4 * uint32_t(header[0x20]) + 4 <= message->bufferSize) serverId = idAt(header[0x20]);
  if (localPlayer->playerNumber == -1) {
    AddMessageToEmptyQueue(message);
    return;
  }
  x138 = 1;
  if (launchedFromLobby == 0) {
    int32_t walked = 0;
    FLink<FIDPPlayer>* link = players.head;
    FIDPPlayer* p = link ? link->data : nullptr;
    while (p) {
      if (p->playerNumber == -1) {
        GivePlayerAnID(p);
        if (p->playerNumber < 0 || p->playerNumber > 5) return;
      }
      Assert(link != nullptr, 0, nullptr);
      link = link->next;
      p = link ? link->data : nullptr;
      ++walked;
    }
    if (walked < had) return;
  }
  const uint8_t count = header[localPlayer->playerNumber + 2];
  from->HandleIncomingMessage(message, count);
  from->NextMessageToProcess();
  // FIX (A): docs/fixes.md (SessionManager::RTProcessApplicationMessage): the sender's verify buffer.
  uint8_t* verify = from->playerNumber == -1 ? verifyBuffer
                    : from->playerNumber >= 0 && from->playerNumber < 6 ? verifyBuffers[from->playerNumber]
                                                                         : nullptr;
  if (verify) {
    const uint32_t at = 3 + uint32_t(verify[2]) * 6;
    for (int32_t i = 0; i < 6; ++i) verify[at + i] = 0;
    verify[int64_t(at) + from->playerNumber] = count;
    ++verify[2];
  }
  AddMessageToEmptyQueue(message);
  const int32_t waiting = x50->Size();
  for (int32_t i = 0; i < waiting; ++i) {
    FIDPMessage* held = x50->Head();
    FIDPPlayer* sender = RTGetPlayer(held->fromId);
    if (!sender) AddMessageToEmptyQueue(held);
    else RTHandleNewGuaranteedMessage(held, sender);
    x50->TossHead();
  }
  SendPreIDGuaranteedMessages();
}

// MCX.EXE 2.99.7.2601 @ 0x00752740 ?RTHandleNewGuaranteedMessage@SessionManager@@IAEXPAVFIDPMessage@@PAVFIDPPlayer@@@Z (SessionManager::RTHandleNewGuaranteedMessage)
void SessionManager::RTHandleNewGuaranteedMessage(FIDPMessage* message, FIDPPlayer* player) {
  int32_t kept = 0;
  const uint8_t count = message->buffer[2 + localPlayer->playerNumber];
  if (!player || player->playerNumber >= 6 || player->playerNumber < 0) return;
  uint8_t* verify = verifyBuffers[player->playerNumber];
  if (verify[2] < 0x28) {
    const uint32_t at = 3 + uint32_t(verify[2]) * 6;
    for (int32_t i = 0; i < 6; ++i) verify[at + i] = 0;
    verify[at + uint32_t(player->playerNumber)] = count;
    ++verify[2];
    kept = player->HandleIncomingMessage(message, count);
  }
  if (kept == 0) AddMessageToEmptyQueue(message);
}

// MCX.EXE 2.99.7.2601 @ 0x00752860 ?RTGetIDFromPlayerNumber@SessionManager@@IAEKH@Z (SessionManager::RTGetIDFromPlayerNumber)
uint32_t SessionManager::RTGetIDFromPlayerNumber(int32_t number) {
  FLink<FIDPPlayer>* link = players.head;
  FIDPPlayer* player = link ? link->data : nullptr;
  while (player) {
    if (player->playerNumber == number) return player->id;
    Assert(link != nullptr, 0, nullptr);
    link = link->next;
    player = link ? link->data : nullptr;
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00752910 ?RTGetPlayer@SessionManager@@IAEPAVFIDPPlayer@@K@Z (SessionManager::RTGetPlayer)
FIDPPlayer* SessionManager::RTGetPlayer(uint32_t id) {
  FLink<FIDPPlayer>* link = players.head;
  FIDPPlayer* player = link ? link->data : nullptr;
  while (player) {
    if (player->id == id) return player;
    Assert(link != nullptr, 0, nullptr);
    link = link->next;
    player = link ? link->data : nullptr;
  }
  return nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x007529b0 ?UpdatePlayerGuaranteedMessages@SessionManager@@IAEXPAVFIDPPlayer@@K@Z (SessionManager::UpdatePlayerGuaranteedMessages)
void SessionManager::UpdatePlayerGuaranteedMessages(FIDPPlayer* player, uint32_t now) {
  player->verifyList.current = player->verifyList.head;
  const int32_t count = player->verifyList.count;
  for (int32_t i = 0; i < count; ++i) {
    FIDPMessage* message = player->verifyList.ReadAndNext();
    const bool due = player->x5e8 * message->inVerifyList < (now - message->sendTime) / TicksPerMS;
    if ((player->x5e4 != 0 || (messageKind(message->buffer) & 0x3ff) == 9) && due) {
      SendMessageA(player->id, message->buffer, message->dataSize);
      message->resendCount = 1;
      ++message->inVerifyList;
      message->sendTime = now;
      if (message->resendCount == 0) message->firstSendTime = message->sendTime;
    }
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00752b10 ?UpdateGuaranteedMessages@SessionManager@@IAEXXZ (SessionManager::UpdateGuaranteedMessages)
void SessionManager::UpdateGuaranteedMessages() {
  const uint32_t now = linkUpCounter();  // FIX (A): docs/fixes.md (linkUpCounter): QueryPerformanceCounter 0x0077a0ac (import).
  FLink<FIDPPlayer>* link = players.head;
  FIDPPlayer* player = link ? link->data : nullptr;
  while (player) {
    if (player != localPlayer) UpdatePlayerGuaranteedMessages(player, now);
    Assert(link != nullptr, 0, nullptr);
    link = link->next;
    player = link ? link->data : nullptr;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00752bc0 ?UpdateFilesToSend@SessionManager@@IAEXXZ (SessionManager::UpdateFilesToSend): never called; preserved.
void SessionManager::UpdateFilesToSend() {
  const int32_t count = filesToSend.count;
  filesToSend.current = filesToSend.head;
  for (int32_t i = 0; i < count; ++i) {
    FileTransferInfo* file = filesToSend.current->data;
    const int32_t done = file->PrepareNextMessage();
    SendMessageFromInfo(file->message);
    if (done == 0) continue;
    filesToSend.Del(file);
    if (file->done) file->done(file->fileName, 0);
    delete file;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00752df0 ?SetupMessageSendCounts@SessionManager@@IAEXPAUFIGuaranteedMessageHeader@@PAV?$FLinkedList@VFIDPPlayer@@@@@Z (SessionManager::SetupMessageSendCounts)
void SessionManager::SetupMessageSendCounts(uint8_t* message, FLinkedList<FIDPPlayer>* list) {
  FLink<FIDPPlayer>* link = list->head;
  FIDPPlayer* player = link ? link->data : nullptr;
  while (player) {
    if (player != localPlayer && player->x5e4 != 0 && player->playerNumber != -1 && player->playerNumber < 6) {
      ++player->sendCount;
      message[player->playerNumber + 2] = player->sendCount;
    }
    Assert(link != nullptr, 0, nullptr);
    link = link->next;
    player = link ? link->data : nullptr;
  }
  setMessageKind(message, messageKind(message) | 0x800 | 0x1000);
}

// MCX.EXE 2.99.7.2601 @ 0x00752f80 ?SendPing@SessionManager@@IAEHXZ (SessionManager::SendPing)
int32_t SessionManager::SendPing() {
  uint8_t message[0x100] = {};  // FIX (A): docs/fixes.md (SessionManager::SendPing).
  setMessageKind(message, messageKind(message) | 10);
  if (isServer == 0) {
    SendMessageToGroupGuaranteed(0, message, 9);
    return 0;
  }
  int32_t numbers[6];
  uint32_t count = 0;
  FLink<FIDPPlayer>* link = players.head;
  FIDPPlayer* player = link ? link->data : nullptr;
  while (player) {
    // FIX (A): docs/fixes.md (SessionManager::SendPing): six numbers.
    if (player != localPlayer && count < 6) numbers[count++] = player->playerNumber;
    Assert(link != nullptr, 0, nullptr);
    link = link->next;
    player = link ? link->data : nullptr;
  }
  Assert(count == uint32_t(players.count - 1), 0, "nPlayers is incorrect");
  crt_qsort(numbers, count, 4, comparePlayerLatencies);
  message[8] = uint8_t(count);
  for (uint32_t i = 0; i < count; ++i) message[9 + i] = uint8_t(numbers[i]);
  SendMessageToGroupGuaranteed(0, message, uint32_t(message[8]) + 9);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00753140
int comparePlayerLatencies(const void* a, const void* b) {
  SessionManager* manager = SessionManager::GetGlobalPointer(nullptr);
  FIDPPlayer* first = manager ? manager->GetPlayerNumber(*static_cast<const int32_t*>(a)) : nullptr;
  FIDPPlayer* second = manager ? manager->GetPlayerNumber(*static_cast<const int32_t*>(b)) : nullptr;
  if (!first || !second) return 0;  // FIX (A): docs/fixes.md (SessionManager::SendPing).
  if (second->AverageLatency() < first->AverageLatency()) return 1;
  if (first->AverageLatency() < second->AverageLatency()) return -1;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x007531c0 ?SendPlayersInGroupMessages@SessionManager@@IAEXK@Z (SessionManager::SendPlayersInGroupMessages)
void SessionManager::SendPlayersInGroupMessages(uint32_t player) {
  auto* message = static_cast<uint8_t*>(linkUpHeap->malloc(300));
  groups.current = groups.head;
  for (int32_t i = 0; i < groups.count; ++i) {
    std::memset(message, 0, 300);
    setMessageKind(message, (messageKind(message) & 0xfc00) | 3);
    FIDPGroup* group = groups.ReadAndNext();
    std::memcpy(message + 8, &group->id, 4);
    group->players.current = group->players.head;
    for (int32_t k = 0; k < group->players.count; ++k) {
      uint32_t* id = group->players.ReadAndNext();
      if (0xc + 4 * k + 4 > 300) continue;  // FIX (A): docs/fixes.md (SessionManager::SendPlayersInGroupMessages).
      std::memcpy(message + 0xc + 4 * k, id, 4);
    }
    if (player == 0) SendMessageToGroupGuaranteed(0, message, 0x24);
    else SendMessageToPlayerGuaranteed(player, message, 0x24, 1);
  }
  linkUpHeap->free(message);
}

// MCX.EXE 2.99.7.2601 @ 0x00753360 ?SendPreIDGuaranteedMessages@SessionManager@@IAEXXZ (SessionManager::SendPreIDGuaranteedMessages)
void SessionManager::SendPreIDGuaranteedMessages() {
  x54->Head();
  int32_t count = x54->Size();
  for (int32_t i = 0; i < count; ++i) {
    FIDPMessage* message = x54->Head();
    SendMessageFromInfo(message);
    AddMessageToEmptyQueue(message);
    x54->TossHead();
  }
  count = x58->Size();
  x58->Head();
  for (int32_t i = 0; i < count; ++i) {
    FIDPMessage* message = x58->Head();
    if ((messageKind(message->buffer) & 0x1000) == 0) SendMessageToServer(message->buffer, message->dataSize);
    else SendMessageToServerGuaranteed(message->buffer, message->dataSize);
    x58->TossHead();
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00753470 ?SendMessageToGroupGuaranteed@SessionManager@@QAEXKPAUFIGuaranteedMessageHeader@@K@Z (SessionManager::SendMessageToGroupGuaranteed)
void SessionManager::SendMessageToGroupGuaranteed(uint32_t group, void* message, uint32_t size) {
  if (x138 == 0) {
    if (launchedFromLobby != 0) return;
    FIDPMessage* held = GetMessageFromEmptyQueue();
    if (!held) return;  // FIX (A): docs/fixes.md (SessionManager::GetMessageFromEmptyQueue).
    setMessageKind(message, messageKind(message) | 0x800);
    held->SetMessageBuffer(message, size);
    held->playerId = group;
    x54->Add(held);
    return;
  }
  FLinkedList<FIDPPlayer> members;
  FLinkedList<FIDPPlayer>* list = &players;
  if (group != 0) {
    list = &members;
    GetPlayerListForGroup(group, list);
  }
  if (sessionLocked == 0 || launchedFromLobby == 0) {
    FLink<FIDPPlayer>* link = list->head;
    FIDPPlayer* player = link ? link->data : nullptr;
    while (player) {
      if (player != localPlayer) SendMessageToPlayerGuaranteed(player->id, message, size, 1);
      Assert(link != nullptr, 0, nullptr);
      link = link->next;
      player = link ? link->data : nullptr;
    }
  } else {
    FLink<FIDPPlayer>* link = list->head;
    FIDPPlayer* player = link ? link->data : nullptr;
    while (player) {
      if (player != localPlayer && player->IsVerifyListFull()) RemovePlayerFromGame(player);
      Assert(link != nullptr, 0, nullptr);
      link = link->next;
      player = link ? link->data : nullptr;
    }
    SetupMessageSendCounts(static_cast<uint8_t*>(message), list);
    if (SendMessageA(group, message, size) == 0) {
      link = list->head;
      player = link ? link->data : nullptr;
      while (player) {
        if (player->x5e4 != 0 && player != localPlayer) {
          const uint32_t id = player->id;
          FIDPMessage* copy = GetMessageFromEmptyQueue();
          if (copy) {  // FIX (A): docs/fixes.md (SessionManager::GetMessageFromEmptyQueue).
            setMessageKind(message, messageKind(message) & 0xf7ff);
            copy->SetMessageBuffer(message, size);
            copy->playerId = id;
            player->AddToVerifyList(copy);
          }
        }
        Assert(link != nullptr, 0, nullptr);
        link = link->next;
        player = link ? link->data : nullptr;
      }
    }
  }
  if (group != 0)
    while (members.head) members.Del(members.head->data);
}

// MCX.EXE 2.99.7.2601 @ 0x007539d0 ?GetPlayerListForGroup@SessionManager@@IAEXKPAV?$FLinkedList@VFIDPPlayer@@@@@Z (SessionManager::GetPlayerListForGroup)
void SessionManager::GetPlayerListForGroup(uint32_t group, FLinkedList<FIDPPlayer>* list) {
  FIDPGroup* found = GetGroup(group);
  Assert(found != nullptr, 0, "Group does not exist");
  if (!found) return;  // FIX (A): docs/fixes.md (SessionManager::GetPlayerListForGroup).
  found->players.current = found->players.head;
  const int32_t count = found->players.count;
  for (int32_t i = 0; i < count; ++i) list->Add(GetPlayer(*found->players.ReadAndNext()));
}

// MCX.EXE 2.99.7.2601 @ 0x00753b30 ?TallyLatencies@SessionManager@@IAEKXZ (SessionManager::TallyLatencies)
uint32_t SessionManager::TallyLatencies() {
  uint32_t total = 0;
  FLink<FIDPPlayer>* link = players.head;
  FIDPPlayer* player = link ? link->data : nullptr;
  while (player) {
    if (player != localPlayer) total += uint32_t(player->AverageLatency());
    Assert(link != nullptr, 0, nullptr);
    link = link->next;
    player = link ? link->data : nullptr;
  }
  if (players.count == 1) return 0;
  return total / uint32_t(players.count - 1);
}

// MCX.EXE 2.99.7.2601 @ 0x00753c10 ?ProcessLatencyMessage@SessionManager@@IAEXPAUFIMessageHeader@@K@Z (SessionManager::ProcessLatencyMessage)
void SessionManager::ProcessLatencyMessage(const uint8_t* message, uint32_t from) {
  FIDPPlayer* sender = GetPlayer(from);
  Assert(sender != nullptr, 0, "ProcessLatencyMessage - null player");
  if (!sender) return;  // FIX (A): docs/fixes.md (SessionManager::ProcessLatencyMessage).
  std::memcpy(&sender->x5e0, message + 8, 4);
  bool all = true;
  FLink<FIDPPlayer>* link = players.head;
  FIDPPlayer* player = link ? link->data : nullptr;
  while (player) {
    if (player->x5e0 == 0) {
      all = false;
      break;
    }
    Assert(link != nullptr, 0, nullptr);
    link = link->next;
    player = link ? link->data : nullptr;
  }
  xe8 = all ? 1 : 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00753d10 ?SendLatencyInfo@SessionManager@@QAEXXZ (SessionManager::SendLatencyInfo)
void SessionManager::SendLatencyInfo() {
  if (isServer == 0) {
    uint8_t message[0xc];
    const uint32_t latency = TallyLatencies();
    for (int32_t i = 0; i < 6; ++i) message[2 + i] = 0;
    setMessageKind(message, 0x100c);
    std::memcpy(message + 8, &latency, 4);
    SendMessageToServerGuaranteed(message, 0xc);
    return;
  }
  localPlayer->x5e0 = TallyLatencies();
  if (localPlayer->x5e0 == 0) localPlayer->x5e0 = 1000;
}

// MCX.EXE 2.99.7.2601 @ 0x00753f80 ?SendMessageToPlayerGuaranteed@SessionManager@@QAEXKPAUFIGuaranteedMessageHeader@@KH@Z (SessionManager::SendMessageToPlayerGuaranteed)
void SessionManager::SendMessageToPlayerGuaranteed(uint32_t to, void* message, uint32_t size, int32_t count) {
  auto* header = static_cast<uint8_t*>(message);
  if (x138 == 0) {
    if (launchedFromLobby != 0) return;
    FIDPMessage* held = GetMessageFromEmptyQueue();
    if (!held) return;  // FIX (A): docs/fixes.md (SessionManager::GetMessageFromEmptyQueue).
    setMessageKind(header, messageKind(header) & 0xf7ff);
    held->SetMessageBuffer(header, size);
    held->playerId = to;
    x54->Add(held);
    return;
  }
  FIDPPlayer* player = GetPlayer(to);
  if (player == localPlayer || !player) return;
  if ((messageKind(header) & 0x3ff) != 9) {
    if (player->x5e4 == 0) return;
    if (player->IsVerifyListFull() && RemovePlayerFromGame(player) == 0) return;
  }
  if (count != 0 && player->playerNumber > -1 && player->playerNumber < 6) {
    ++player->sendCount;
    header[player->playerNumber + 2] = player->sendCount;
  }
  setMessageKind(header, (messageKind(header) | 0x1000) & 0xf7ff);
  const uint32_t sent = linkUpMilliseconds();  // FIX (A): docs/fixes.md (linkUpCounter): timeGetTime 0x0077a304 (import).
  const int32_t result = SendMessageA(to, header, size);
  FIDPMessage* copy = GetMessageFromEmptyQueue();
  if (!copy) return;  // FIX (A): docs/fixes.md (SessionManager::GetMessageFromEmptyQueue).
  setMessageKind(header, messageKind(header) & 0xf7ff);
  copy->SetMessageBuffer(header, size);
  copy->playerId = to;
  player->AddToVerifyList(copy);
  if (result != 0) {
    copy->sendTime = sent - player->x5e8 * TicksPerMS;
    if (copy->resendCount == 0) copy->firstSendTime = copy->sendTime;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x007541b0 ?SendMessageToServerGuaranteed@SessionManager@@QAEXPAUFIGuaranteedMessageHeader@@K@Z (SessionManager::SendMessageToServerGuaranteed)
void SessionManager::SendMessageToServerGuaranteed(void* message, uint32_t size) {
  if (x138 != 0) {
    SendMessageToPlayerGuaranteed(serverId, message, size, 1);
    return;
  }
  FIDPMessage* held = GetMessageFromEmptyQueue();
  if (!held) return;  // FIX (A): docs/fixes.md (SessionManager::GetMessageFromEmptyQueue).
  setMessageKind(message, messageKind(message) & 0xf7ff);
  held->SetMessageBuffer(message, size);
  held->playerId = serverId;
  x58->Add(held);
}

// MCX.EXE 2.99.7.2601 @ 0x00754260 ?BroadcastMessage@SessionManager@@QAEXPAUFIMessageHeader@@K@Z (SessionManager::BroadcastMessage)
void SessionManager::BroadcastMessage(void* message, uint32_t size) { SendMessageA(0, message, size); }

// MCX.EXE 2.99.7.2601 @ 0x00754280 ?SendMessageToServer@SessionManager@@QAEXPAUFIMessageHeader@@K@Z (SessionManager::SendMessageToServer)
void SessionManager::SendMessageToServer(void* message, uint32_t size) {
  if (x138 == 0) {
    FIDPMessage* held = GetMessageFromEmptyQueue();
    if (!held) return;  // FIX (A): docs/fixes.md (SessionManager::GetMessageFromEmptyQueue).
    setMessageKind(message, messageKind(message) & 0xf7ff);
    held->SetMessageBuffer(message, size);
    held->playerId = serverId;
    x58->Add(held);
  } else if (serverId != localId) {
    SendMessageA(serverId, message, size);
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00754350 ?SendMessageA@SessionManager@@IAEJKPAUFIMessageHeader@@K@Z (SessionManager::SendMessageA)
int32_t SessionManager::SendMessageA(uint32_t to, const void* message, uint32_t size) {
  if (size > 0x200) size = 0x200;
  const int32_t result = directPlay->Send(localId, to, 0, message, size);
  ReportError(uint32_t(result));
  return result;
}

// MCX.EXE 2.99.7.2601 @ 0x007543f0 ?BroadcastFile@SessionManager@@QAEHPAD0P6AX0PAX@Z@Z (SessionManager::BroadcastFile)
int32_t SessionManager::BroadcastFile(const char* fileName, const char* folder, void (*done)(const char*, uintptr_t)) {
  auto* file = new FileTransferInfo(localId, 0, fileName, folder, 0, FileTransferInfo::SEND);
  file->done = done;
  file->transferId = xb44;
  if (int32_t(++xb44) > 0xff) xb44 = 0;
  filesToSend.Add(file);
  int32_t size = 0;
  uint8_t* begin = file->CreateBeginTransferMessage(size);
  BroadcastMessage(begin, uint32_t(size));
  linkUpHeap->free(begin);
  return int32_t(xb44) - 1;
}

// MCX.EXE 2.99.7.2601 @ 0x00754570 ?SendMessageFromInfo@SessionManager@@IAEXPAVFIDPMessage@@@Z (SessionManager::SendMessageFromInfo)
void SessionManager::SendMessageFromInfo(FIDPMessage* message) {
  const uint16_t kind = messageKind(message->buffer);
  if (message->playerId == 0) SendMessageToGroupGuaranteed(0, message->buffer, message->dataSize);
  else if (kind & 0x800) SendMessageToGroupGuaranteed(message->playerId, message->buffer, message->dataSize);
  else if ((kind & 0x1000) == 0) SendMessageA(message->playerId, message->buffer, message->dataSize);
  else SendMessageToPlayerGuaranteed(message->playerId, message->buffer, message->dataSize, 1);
}

// MCX.EXE 2.99.7.2601 @ 0x007558d0 ?HandleApplicationMessage@SessionManager@@IAEXPAVFIDPMessage@@@Z (SessionManager::HandleApplicationMessage)
void SessionManager::HandleApplicationMessage(FIDPMessage* message) {
  bool callback = true;
  uint8_t* const body = message->buffer;
  auto word = [&](uint32_t at) {
    uint32_t v;
    std::memcpy(&v, body + at, 4);
    return v;
  };
  switch (messageKind(body) & 0x3ff) {
    case 2:
      if (launchedFromLobby != 0) {
        for (int32_t i = 0; i < 6; ++i) {
          const uint32_t id = word(8 + 4 * i);
          if (id == 0) continue;
          FIDPPlayer* player = GetPlayer(id);
          if (!player) {
            newPlayerNumbers[i] = id;
          } else {
            player->playerNumber = i;
            player->x5e4 = 1;
          }
        }
      }
      break;
    case 3: {
      FIDPGroup* group = GetGroup(word(8));
      if (group) {
        for (int32_t i = 0; word(0xc + 4 * i) != 0 && i < 6; ++i) {
          uint32_t id = word(0xc + 4 * i);
          FIDPPlayer* player;
          if (group->AddPlayer(id) && (player = GetPlayer(id)) != nullptr) player->JoinGroup(word(8));
        }
      }
      callback = false;
      break;
    }
    case 5:
      x134 = 1;
      break;
    case 6:
      serverId = word(8);
      isServer = serverId == localId ? 1 : 0;
      callback = true;
      break;
    case 7: {
      callback = false;
      // FIX (A): docs/fixes.md (SessionManager::HandleApplicationMessage): the text ends in the buffer.
      if (message->bufferSize <= 7 || !std::memchr(body + 7, 0, message->bufferSize - 7)) break;
      char* name = std::strtok(reinterpret_cast<char*>(body + 7), "\\");
      char* folder = std::strtok(nullptr, "");
      if (!name) break;  // FIX (A): docs/fixes.md (SessionManager::HandleApplicationMessage).
      auto* file = new FileTransferInfo(message->fromId, localId, name, folder, word(2), FileTransferInfo::RECEIVE);
      file->transferId = body[6];
      filesToReceive.Add(file);
      break;
    }
    case 8: {
      callback = false;
      const int32_t size = int32_t(message->dataSize);
      if (size < 9) break;  // FIX (A): docs/fixes.md (SessionManager::HandleApplicationMessage).
      filesToReceive.current = filesToReceive.head;
      const int32_t count = filesToReceive.count;
      for (int32_t i = 0; i < count; ++i) {
        FileTransferInfo* file = filesToReceive.ReadAndNext();
        if (file->transferId != body[8]) continue;
        if (file->AddBytes(body + 9, size - 9) != 0) {
          filesToReceive.Del(file);
          if (fileCallback) fileCallback(file->fileName, fileContext);
          delete file;
        }
        break;
      }
      break;
    }
    case 10:
      HandlePingUpdate(message);
      callback = false;
      break;
    case 0xb:
      ProcessSystemInfoMessage(body, message->fromId);
      callback = false;
      break;
    case 0xc:
      ProcessLatencyMessage(body, message->fromId);
      callback = true;
      break;
    default:
      break;
  }
  if (callback && applicationCallback) applicationCallback(message, applicationContext);
  AddMessageToEmptyQueue(message);
}

// MCX.EXE 2.99.7.2601 @ 0x00756030 ?HandlePingUpdate@SessionManager@@IAEXPAVFIDPMessage@@@Z (SessionManager::HandlePingUpdate)
void SessionManager::HandlePingUpdate(FIDPMessage* message) {
  if (message->fromId != serverId) return;
  const uint8_t* body = message->buffer;
  // FIX (A): docs/fixes.md (SessionManager::HandlePingUpdate): six numbers.
  for (int32_t i = 0; i < int32_t(body[8]) && i < 6; ++i) playerOrder[i] = int32_t(body[9 + i]);
}

// MCX.EXE 2.99.7.2601 @ 0x0074d560 ?DisableCallerID@@YAXXZ (DisableCallerID)
void DisableCallerID() {
  uint32_t size = 0x40;
  char on[13] = "at#cid=1<cr>";   // 0x007a3de0
  char off[13] = "at#cid=0<cr>";  // 0x007a3dd0
  if (DisabledCallerID != 0) return;
  for (int32_t i = 0; i < 6; ++i) {
    char modem[0x40];
    char path[0x100];
    std::snprintf(modem, sizeof modem, "000%d\\EnableCallerID", i);
    std::snprintf(path, sizeof path, "System\\CurrentControlSet\\Services\\Class\\Modem\\%s", modem);
    winstub::HKEY key = nullptr;
    if (winstub::RegOpenKeyA(winstub::hkeyLocalMachine(), path, &key) != 0) continue;
    uint8_t value[0x40] = {};
    winstub::RegQueryValueExA(key, "1", nullptr, nullptr, value, &size);
    if (crt_strcmpi(reinterpret_cast<char*>(value), on) == 0) {
      DisabledCallerID = 1;
      CallerIDChanged[i] = 1;
      winstub::RegSetValueExA(key, "1", 0, 1, reinterpret_cast<uint8_t*>(off), uint32_t(std::strlen(off)));
    } else {
      CallerIDChanged[i] = 0;
    }
  }
}

// MCX.EXE 2.99.7.2601 @ 0x0074d6d0 ?ReEnableCallerID@@YAXXZ (ReEnableCallerID)
void ReEnableCallerID() {
  char on[13] = "at#cid=1<cr>";  // 0x007a3de0
  if (DisabledCallerID != 0) {
    for (int32_t i = 0; i < 6; ++i) {
      if (CallerIDChanged[i] == 0) continue;
      char modem[0x40];
      char path[0x100];
      std::snprintf(modem, sizeof modem, "000%d\\EnableCallerID", i);
      std::snprintf(path, sizeof path, "System\\CurrentControlSet\\Services\\Class\\Modem\\%s", modem);
      winstub::HKEY key = nullptr;
      if (winstub::RegOpenKeyA(winstub::hkeyLocalMachine(), path, &key) == 0)
        winstub::RegSetValueExA(key, "1", 0, 1, reinterpret_cast<uint8_t*>(on), uint32_t(std::strlen(on)));
      CallerIDChanged[i] = 0;
    }
  }
  DisabledCallerID = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00750370 ?ConnectIPX@SessionManager@@QAEXXZ (SessionManager::ConnectIPX)
void SessionManager::ConnectIPX() { SetCurrentConnection(2); }

// MCX.EXE 2.99.7.2601 @ 0x00750390 ?EnableDialupNetworking@SessionManager@@KAJK@Z (SessionManager::EnableDialupNetworking)
int32_t SessionManager::EnableDialupNetworking(uint32_t autodial) {
  winstub::HKEY key = nullptr;
  int32_t result = winstub::RegOpenKeyExA(reinterpret_cast<winstub::HKEY>(uintptr_t(0x80000003)),
                                          ".Default\\Software\\Microsoft\\Windows\\CurrentVersion\\Internet Settings",
                                          0, 0xf003f, &key);
  if (result == 0) {
    result = winstub::RegSetValueExA(key, "EnableAutodial", 0, 3, reinterpret_cast<const uint8_t*>(&autodial), 4);
    winstub::RegCloseKey(key);
  }
  return result;
}

// MCX.EXE 2.99.7.2601 @ 0x00750560 ?ConnectModem@SessionManager@@QAEJPAD0@Z (SessionManager::ConnectModem)
int32_t SessionManager::ConnectModem(const char* phone, const char* modem) {
  if (modem == nullptr) return -1;
  DPCOMPOUNDADDRESSELEMENT elements[3];
  elements[0].guidDataType = DPAID_ServiceProvider;
  elements[0].dwDataSize = 0x10;
  elements[0].lpData = &DPSPGUID_MODEM;
  int32_t count = 1;
  if (std::strlen(modem) > 1) {
    elements[1].guidDataType = DPAID_Modem;
    elements[1].dwDataSize = uint32_t(std::strlen(modem) + 1);
    elements[1].lpData = modem;
    count = 2;
  }
  elements[count].guidDataType = DPAID_Phone;
  elements[count].dwDataSize = uint32_t(std::strlen(phone) + 1);
  elements[count].lpData = phone;
  const int32_t result = InitializeConnection(elements, uint32_t(count + 1));
  if (result == 0) connectionType = 8;
  return result;
}

// MCX.EXE 2.99.7.2601 @ 0x007506d0 ?ConnectComPort@SessionManager@@QAEJKKKKK@Z (SessionManager::ConnectComPort)
int32_t SessionManager::ConnectComPort(uint32_t port, uint32_t baud, uint32_t stopBits, uint32_t parity,
                                       uint32_t flowControl) {
  uint32_t settings[5] = {port, baud, stopBits, parity, flowControl};
  DPCOMPOUNDADDRESSELEMENT elements[2];
  elements[0].guidDataType = DPAID_ServiceProvider;
  elements[0].dwDataSize = 0x10;
  elements[0].lpData = &DPSPGUID_SERIAL;
  elements[1].guidDataType = DPAID_ComPort;
  elements[1].dwDataSize = 0x14;
  elements[1].lpData = settings;
  const int32_t result = InitializeConnection(elements, 2);
  if (result == 0) {
    connectionType = 4;
    GetSessions();
  }
  return result;
}

// MCX.EXE 2.99.7.2601 @ 0x00750890 ?ModemCallback@@YGHABU_GUID@@KPBXPAX@Z (ModemCallback)
int32_t ModemCallback(const LinkUpGuid* dataType, uint32_t size, const void* data, void*) {
  if (std::memcmp(dataType, &DPAID_Modem, 0x10) == 0) SessionManager::GetGlobalPointer(nullptr)->AddModemName(data, size);
  return SessionManager::GetGlobalPointer(nullptr)->modemCount < 10;
}

// MCX.EXE 2.99.7.2601 @ 0x007508f0 ?AddModemName@SessionManager@@QAEXPBXK@Z (SessionManager::AddModemName)
void SessionManager::AddModemName(const void* names, uint32_t size) {
  const char* at = static_cast<const char*>(names);
  uint32_t read = 0;
  while (read < size) {
    if (modemCount < 0 || modemCount >= 10) return;  // FIX (A): docs/fixes.md (SessionManager::AddModemName).
    char* name = modemNames[modemCount];
    std::strncpy(name, at, 0x3f);
    read += uint32_t(std::strlen(name)) + 1;
    at += std::strlen(name) + 1;
    if (std::strlen(name) < 2) return;
    ++modemCount;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x007509d0 ?FindModems@SessionManager@@QAEHXZ (SessionManager::FindModems)
int32_t SessionManager::FindModems() {
  if (currentSession != nullptr) return -1;
  if (ConnectModem("", "") != 0) return -1;
  modemCount = 0;
  uint32_t size = 0;  // FIX (A): docs/fixes.md (SessionManager::FindModems).
  directPlay->GetPlayerAddress(0, nullptr, &size);
  if (size == 0) return -1;
  void* address = linkUpHeap->malloc(size);
  directPlay->GetPlayerAddress(0, address, &size);
  IDirectPlayLobby2* lobby = nullptr;
  CreateLobby(&lobby);
  lobby->EnumAddress(ModemCallback, address, size, this);
  lobby->Release();
  linkUpHeap->free(address);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00750ad0 ?GetModemName@SessionManager@@QAEPADJ@Z (SessionManager::GetModemName)
char* SessionManager::GetModemName(int32_t index) {
  // FIX (A): docs/fixes.md (SessionManager::GetModemName).
  if (index < 0 || index >= 10) return nullptr;
  return index < modemCount ? modemNames[index] : nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x00750b60 ?WasLaunchedFromLobby@SessionManager@@QAEHXZ (SessionManager::WasLaunchedFromLobby)
int32_t SessionManager::WasLaunchedFromLobby() {
  uint32_t size = 0;
  IDirectPlayLobby2* lobby = newLobby();  // FIX (A): docs/fixes.md (SessionManager): DirectPlayLobbyCreateA 0x00775818.
  ReportError(lobby != nullptr ? 0u : uint32_t(DPERR_GENERIC));
  const uint32_t result = uint32_t(lobby->GetConnectionSettings(0, nullptr, &size));
  int32_t lobbied = 0;
  if (result == uint32_t(DPERR_NOTLOBBIED)) lobbied = 0;
  else if (result == uint32_t(DPERR_BUFFERTOOSMALL) || result == 0) lobbied = 1;
  if (lobby != nullptr) lobby->Release();
  return lobbied;
}

// MCX.EXE 2.99.7.2601 @ 0x00750c00 ?SetupLobbyConnection@SessionManager@@QAEKP6AXXZ0@Z (SessionManager::SetupLobbyConnection)
uint32_t SessionManager::SetupLobbyConnection(void (*status)(), void (*done)()) {
  IDirectPlayLobby2* lobby = nullptr;
  IDirectPlay3* lobbyPlay = nullptr;
  DPLCONNECTION* connection = nullptr;
  uint32_t size = 0;
  FIDPNetworkProtocol protocol;
  if (directPlay != nullptr) {
    directPlay->Close();
    directPlay->Release();
    directPlay = nullptr;
  }
  lobby = newLobby();  // FIX (A): docs/fixes.md (SessionManager): CoCreateInstance 0x00750cb1 (CLSID_DirectPlayLobby).
  uint32_t result = lobby != nullptr ? 0u : 0x80040154u;
  ReportError(result);
  result = uint32_t(lobby->GetConnectionSettings(0, nullptr, &size));
  if (result != uint32_t(DPERR_NOTLOBBIED)) {
    if (result != uint32_t(DPERR_BUFFERTOOSMALL)) ReportError(result);
    connection = static_cast<DPLCONNECTION*>(linkUpHeap->malloc(size));
    result = uint32_t(lobby->GetConnectionSettings(0, connection, &size));
    ReportError(result);
    if (connection->lpSessionDesc->dwMaxPlayers > 6) return 0x80004005u;
    connection->lpSessionDesc->dwFlags = 0x44;
    if (connection->lpSessionDesc->dwMaxPlayers == 0) {
      oldVersionOfMPlayer = 1;
      connection->lpSessionDesc->dwMaxPlayers = 6;
    } else {
      oldVersionOfMPlayer = 0;
    }
    result = uint32_t(lobby->SetConnectionSettings(0, 0, connection));
    ReportError(result);
    isServer = (connection->dwFlags & 2) != 0 ? 1 : 0;
    if (isServer == 0 && status != nullptr) status();
    result = uint32_t(lobby->Connect(0, &lobbyPlay, nullptr));
    if (isServer == 0 && done != nullptr) done();  // FIX (A): docs/fixes.md (SessionManager::SetupLobbyConnection).
    if (result == 0 && (result = uint32_t(lobbyPlay->QueryInterface(&IID_IDirectPlay3A, &directPlay))) == 0) {
      SetConnectionType(&protocol, &connection->guidSP);
      connectionType = protocol.protocolType;
      EnumerateConnections();
      Assert(currentSession == nullptr, 0, nullptr);
      char name[0x20];
      if (isServer == 0 || connectionType == 0x10) {
        std::strcpy(name, "No name");  // 0x007a3d74
        connection->lpSessionDesc->lpszSessionNameA = name;
      }
      currentSession = new FIDPSession(*connection->lpSessionDesc);
      Assert(currentSession != nullptr, 0, nullptr);
      sessions.Add(currentSession);
      result = uint32_t(CreatePlayer(connection->lpPlayerName->lpszShortNameA));
      ReportError(result);
      if (result == 0) {
        if (players.count > 6) {
          LeaveSession();
          result = 0x80004005u;
        } else {
          if (isServer != 0 && players.count > 1) {
            auto* message = static_cast<uint8_t*>(::operator new(0x21));
            uint16_t kind = 0x1000;
            std::memcpy(message, &kind, 2);
            std::memset(message + 2, 0, 6);
            kind &= 0xfc00;
            kind |= 2;
            std::memcpy(message, &kind, 2);
            int32_t number = 0;
            for (; number < 6; ++number) std::memset(message + number * 4 + 8, 0, 4);
            FLink<FIDPPlayer>* link = players.head;
            FIDPPlayer* player = link != nullptr ? link->data : nullptr;
            while (player != nullptr) {
              player->playerNumber = number;
              player->x5e4 = 1;
              // FIX (A): docs/fixes.md (SessionManager::SetupLobbyConnection): 0x00751338 past the 0x21 bytes.
              if (number * 4 + 8 < 0x21) message[number * 4 + 8] = uint8_t(player->id);
              if (player->id == localId) message[0x20] = uint8_t(number);
              Assert(link != nullptr, 0, nullptr);
              link = link->next;
              player = link != nullptr ? link->data : nullptr;
              ++number;
            }
            if (number > 1) SendMessageToGroupGuaranteed(0, message, 0x21);
            ::operator delete(message);
          }
          SendSystemInformation();
        }
      }
    }
  }
  if (lobby != nullptr) lobby->Release();
  if (lobbyPlay != nullptr) lobbyPlay->Release();
  if (connection != nullptr) linkUpHeap->free(connection);
  if (directPlay == nullptr) {
    // FIX (A): docs/fixes.md (SessionManager): CoCreateInstance 0x007514a5 (import).
    directPlay = sessionManagerHooks.createDirectPlay ? sessionManagerHooks.createDirectPlay() : nullptr;
    Assert(directPlay != nullptr, 0, nullptr);
  }
  return result;
}

// MCX.EXE 2.99.7.2601 @ 0x00751a90 ?Dial@SessionManager@@QAEJXZ (SessionManager::Dial)
int32_t SessionManager::Dial() {
  if (connectionType != 8) return 1;
  ClearSessionList();
  DPSESSIONDESC2 desc;
  desc.dwSize = 0x50;
  desc.guidApplication = thisAppGUID;
  const int32_t result = directPlay->EnumSessions(&desc, 0, enumSessionsCallback, this, 0xd1);
  if (result == 0 && DisabledCallerID != 0) {
    if (sessionManagerHooks.reEnableCallerID) sessionManagerHooks.reEnableCallerID();
    DisabledCallerID = 0;
  }
  return result;
}

// MCX.EXE 2.99.7.2601 @ 0x00751b50 ?CancelDialing@SessionManager@@QAEXXZ (SessionManager::CancelDialing)
void SessionManager::CancelDialing() {
  DestroyDirectPlayInterface();
  CreateDirectPlayInterface();
}

namespace {
// 0x00755460, 0x00755560
int32_t serviceInstalled(const char* service, const char* fallback) {
  int32_t result = -1;
  winstub::HKEY a = nullptr, b = nullptr, c = nullptr;
  if (winstub::RegOpenKeyExA(winstub::hkeyLocalMachine(), "Enum", 0, 0x20019, &a) == 0) {
    if (winstub::RegOpenKeyExA(a, "Network", 0, 0x20019, &b) == 0) {
      result = winstub::RegOpenKeyExA(b, service, 0, 0x20019, &c);
      if (result == 0) winstub::RegCloseKey(c);
      winstub::RegCloseKey(b);
    }
    winstub::RegCloseKey(a);
  }
  if (result != 0 && winstub::RegOpenKeyExA(winstub::hkeyLocalMachine(), fallback, 0, 0x20019, &a) == 0) result = 0;
  return result;
}
}

// MCX.EXE 2.99.7.2601 @ 0x00755460 ?isTCPAvailable@SessionManager@@QAEHXZ (SessionManager::isTCPAvailable)
int32_t SessionManager::isTCPAvailable() {
  if (xe0 == 0) {
    serviceInstalled("MSTCP", "System\\CurrentControlSet\\Services\\vxd\\mstcp");
    xe4 = 1;  // FIX (A): docs/fixes.md (SessionManager::isTCPAvailable).
    xe0 = 1;
  }
  return int32_t(xe4);
}

// MCX.EXE 2.99.7.2601 @ 0x00755560 ?isIPXAvailable@SessionManager@@QAEHXZ (SessionManager::isIPXAvailable)
int32_t SessionManager::isIPXAvailable() {
  if (xd8 == 0) {
    const int32_t result = serviceInstalled("NWLINK", "System\\CurrentControlSet\\Services\\nwlink");
    xdc = result == 0 ? 1 : 0;
    xd8 = 1;
  }
  return int32_t(xdc);
}

// MCX.EXE 2.99.7.2601 @ 0x00755660 ?isModemAvailable@SessionManager@@QAEHXZ (SessionManager::isModemAvailable)
int32_t SessionManager::isModemAvailable() {
  if (xd0 == 0) {
    if (FindModems() == 0) xd4 = GetModemName(0) != nullptr ? 1 : 0;
    else xd4 = 0;
  }
  return int32_t(xd4);
}
