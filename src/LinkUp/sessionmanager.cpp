#include "LinkUp/sessionmanager.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "Lib/Heap.h"
#include "Lib/aError.h"
#include "Lib/writefolder.h"
#include "LinkUp/dpgroup.h"
#include "LinkUp/dpmessage.h"
#include "LinkUp/dpobject.h"
#include "LinkUp/linkup.h"
#include "LinkUp/dpplayer.h"
#include "LinkUp/session.h"
#include "gui/asystem.h"
#include "mission/mission.h"
#include "win32stub.h"

SessionManagerHooks sessionManagerHooks;
uint32_t sessionManagerMade = 0;          // 0x0080a680
SessionManager* sessionManager = nullptr;  // 0x0080a684
void* sessionManagerOwner = nullptr;      // 0x0080a688
uint32_t newPlayerNumbers[6] = {};         // 0x0080a660
int32_t sessionLocked = 0;                 // 0x0080a694
int32_t DisabledCallerID = 0;              // 0x0080a698
int32_t removingPlayer = 0;                // 0x0080a69c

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
  x110 = x114 = 0;
  systemCallback = nullptr;
  systemContext = 0;
  x120 = x124 = x128 = x12c = 0;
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
  const int32_t result = directPlay->InitializeConnection(buffer, 0);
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
    for (int32_t i = 0; i < 900; ++i) emptyQueue->Add(new FIDPMessage(localId, 0x200));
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
    if (sessionManagerHooks.sendMessageToServerGuaranteed)
      sessionManagerHooks.sendMessageToServerGuaranteed(this, message, 0xc);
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
  if (sessionManagerHooks.sendMessageToPlayerGuaranteed)
    sessionManagerHooks.sendMessageToPlayerGuaranteed(this, player->id, message, 0xc, 1);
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
  if (sessionManagerHooks.sendMessageToGroupGuaranteed)
    sessionManagerHooks.sendMessageToGroupGuaranteed(this, 0, message, 8);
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
    if (sessionManagerHooks.sendMessageToGroupGuaranteed)
      sessionManagerHooks.sendMessageToGroupGuaranteed(this, 0, x_a8, 0xc);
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
    if (sessionManagerHooks.sendMessageToPlayerGuaranteed)
      sessionManagerHooks.sendMessageToPlayerGuaranteed(this, player->id, message, 0x21, 1);
  } else if (sessionManagerHooks.sendMessageToGroupGuaranteed) {
    sessionManagerHooks.sendMessageToGroupGuaranteed(this, 0, message, 0x21);
  }
  if (sessionManagerHooks.sendPlayersInGroupMessages) sessionManagerHooks.sendPlayersInGroupMessages(this, player->id);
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
