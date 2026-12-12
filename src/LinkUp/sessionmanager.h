#pragma once
#include <cstddef>
#include <cstdint>

#include "LinkUp/dplay.h"
#include "LinkUp/linkedlist.h"

class FIDPGroup;
class FIDPMessage;
class FIDPNetworkProtocol;
class FIDPPlayer;
class FIDPSession;
class FileTransferInfo;
class SessionManager;

// MCX.EXE 2.99.7.2601 @ 0x0074d560 ?DisableCallerID@@YAXXZ (DisableCallerID)
void DisableCallerID();
// MCX.EXE 2.99.7.2601 @ 0x0074d6d0 ?ReEnableCallerID@@YAXXZ (ReEnableCallerID)
void ReEnableCallerID();
int32_t sessionEnableDialupNetworking(uint32_t autodial);
int32_t sessionWasLaunchedFromLobby(SessionManager* manager);
uint32_t sessionSetupLobbyConnection(SessionManager* manager, void (*status)(), void (*done)());

struct SessionManagerHooks {
  uint32_t (*receiveThread)(SessionManager*) = nullptr;  // 0x00752030 SessionManager::ReceiveThread
  IDirectPlay3* (*createDirectPlay)() = nullptr;  // FIX (A): stands for CoCreateInstance 0x0077a324 (import)
  // FIX (A): stands for DirectPlayLobbyCreateA 0x00775818 and CoCreateInstance 0x0077a324 (CLSID_DirectPlayLobby)
  IDirectPlayLobby2* (*createLobby)() = nullptr;
  void (*disableCallerID)() = DisableCallerID;                                    // 0x0074d560
  void (*reEnableCallerID)() = ReEnableCallerID;                                  // 0x0074d6d0
  int32_t (*enableDialupNetworking)(uint32_t autodial) = sessionEnableDialupNetworking;  // 0x00750390
  int32_t (*wasLaunchedFromLobby)(SessionManager*) = sessionWasLaunchedFromLobby;        // 0x00750b60
  uint32_t (*setupLobbyConnection)(SessionManager*, void (*status)(), void (*done)()) =
      sessionSetupLobbyConnection;  // 0x00750c00
};
extern SessionManagerHooks sessionManagerHooks;

struct SessionListIterator {
  FLinkedList<FIDPPlayer>* list = nullptr;  // +0x00
  FLink<FIDPPlayer>* at = nullptr;          // +0x04
};

class SessionManager {
 public:
  FLinkedList<FIDPNetworkProtocol> connections;  // +0x04
  FLinkedList<FIDPSession> sessions;             // +0x14
  FLinkedList<FIDPPlayer> players;               // +0x24
  FLinkedList<FIDPGroup> groups;                 // +0x34
  FIDPMsgList* emptyQueue = nullptr;             // +0x44
  FIDPMsgList* systemMessages = nullptr;         // +0x48
  FIDPMsgList* applicationMessages = nullptr;    // +0x4c
  FIDPMsgList* x50 = nullptr;                    // +0x50
  FIDPMsgList* x54 = nullptr;                    // +0x54
  FIDPMsgList* x58 = nullptr;                    // +0x58
  FLinkedList<FileTransferInfo> filesToSend;     // +0x5c
  FLinkedList<FileTransferInfo> filesToReceive;  // +0x6c
  FLinkedList<FIDPPlayer> x7c;                   // +0x7c
  SessionListIterator* playerIterator = nullptr;  // +0x8c
  int32_t playerIds[6] = {};                     // +0x90
  uint8_t* x_a8 = nullptr;                       // +0xa8
  FIDPSession* currentSession = nullptr;         // +0xac
  int32_t connectionType = 0;                    // +0xb0
  void* xb4 = nullptr;                           // +0xb4
  void* xb8 = nullptr;                           // +0xb8
  uint32_t xbc = 0;                              // +0xbc
  uint32_t localId = 0;                          // +0xc0
  uint32_t serverId = 0;                         // +0xc4
  FIDPPlayer* localPlayer = nullptr;             // +0xc8
  uint32_t xcc = 0;                              // +0xcc
  uint32_t xd0 = 0, xd4 = 0;                     // +0xd0, +0xd4
  uint32_t xd8 = 0, xdc = 0;                     // +0xd8, +0xdc
  uint32_t xe0 = 0, xe4 = 0;                     // +0xe0, +0xe4
  uint32_t xe8 = 0;                              // +0xe8
  uint32_t autodial = 0;                         // +0xec
  void (*applicationCallback)(FIDPMessage*, uintptr_t) = nullptr;  // +0x110
  uintptr_t applicationContext = 0;              // +0x114
  void (*systemCallback)(FIDPMessage*, uintptr_t) = nullptr;  // +0x118
  uintptr_t systemContext = 0;                   // +0x11c
  uint32_t x120 = 0, x124 = 0;                   // +0x120, +0x124
  void (*fileCallback)(const char* fileName, uintptr_t) = nullptr;  // +0x128
  uintptr_t fileContext = 0;                     // +0x12c
  uint32_t isServer = 0;                         // +0x130
  uint32_t x134 = 0;                             // +0x134
  uint32_t x138 = 0;                             // +0x138
  IDirectPlay3* directPlay = nullptr;            // +0x13c
  uint32_t connectionTypes = 0;                  // +0x140
  char modemNames[10][0x100] = {};               // +0x144
  uint32_t xb44 = 0;                             // +0xb44
  uint8_t* verifyBuffer = nullptr;               // +0xb48
  uint8_t* verifyBuffers[6] = {};                // +0xb4c
  uint32_t xb64[6] = {};                         // +0xb64
  int32_t playerOrder[6] = {};                   // +0xb7c
  uint32_t lastCounter = 0;                      // +0xb94
  uint32_t xb98 = 0;                             // +0xb98
  int32_t modemCount = 0;                        // +0xb9c

  static void* operator new(size_t size);
  static void operator delete(void* block);
  explicit SessionManager(LinkUpGuid application);
  virtual ~SessionManager();
  virtual void destroy();
  int32_t CreateDirectPlayInterface();
  int32_t DestroyDirectPlayInterface();
  void AddMessageToEmptyQueue(FIDPMessage* message);
  FIDPMessage* GetMessageFromEmptyQueue();
  int32_t EnumerateConnections();
  void SetConnectionType(FIDPNetworkProtocol* protocol, const LinkUpGuid* serviceProvider);
  static int32_t AddConnection(SessionManager* manager, const LinkUpGuid* serviceProvider, void* connection,
                               uint32_t size, const DPNAME* name, uint32_t flags, SessionManager* context);
  void SetHomeDirectory(const char* folder);
  int32_t SetCurrentConnection(int32_t type);
  void ConnectTCP(const char* address);
  int32_t InitializeConnection(const DPCOMPOUNDADDRESSELEMENT* elements, uint32_t count);
  FLinkedList<FIDPNetworkProtocol>* GetConnections();
  int32_t ReportError(uint32_t error);
  static int32_t CreateLobby(IDirectPlayLobby2** lobby);
  static uint32_t DisableDialupNetworking();
  // MCX.EXE 2.99.7.2601 @ 0x00750370 ?ConnectIPX@SessionManager@@QAEXXZ
  void ConnectIPX();
  // MCX.EXE 2.99.7.2601 @ 0x00750390 ?EnableDialupNetworking@SessionManager@@KAJK@Z
  static int32_t EnableDialupNetworking(uint32_t autodial);
  // MCX.EXE 2.99.7.2601 @ 0x00750560 ?ConnectModem@SessionManager@@QAEJPAD0@Z
  int32_t ConnectModem(const char* phone, const char* modem);
  // MCX.EXE 2.99.7.2601 @ 0x007506d0 ?ConnectComPort@SessionManager@@QAEJKKKKK@Z
  int32_t ConnectComPort(uint32_t port, uint32_t baud, uint32_t stopBits, uint32_t parity, uint32_t flowControl);
  // MCX.EXE 2.99.7.2601 @ 0x007508f0 ?AddModemName@SessionManager@@QAEXPBXK@Z
  void AddModemName(const void* names, uint32_t size);
  // MCX.EXE 2.99.7.2601 @ 0x007509d0 ?FindModems@SessionManager@@QAEHXZ
  int32_t FindModems();
  // MCX.EXE 2.99.7.2601 @ 0x00750ad0 ?GetModemName@SessionManager@@QAEPADJ@Z
  char* GetModemName(int32_t index);
  // MCX.EXE 2.99.7.2601 @ 0x00750b60 ?WasLaunchedFromLobby@SessionManager@@QAEHXZ
  int32_t WasLaunchedFromLobby();
  // MCX.EXE 2.99.7.2601 @ 0x00750c00 ?SetupLobbyConnection@SessionManager@@QAEKP6AXXZ0@Z
  uint32_t SetupLobbyConnection(void (*status)(), void (*done)());
  // MCX.EXE 2.99.7.2601 @ 0x00751a90 ?Dial@SessionManager@@QAEJXZ
  int32_t Dial();
  // MCX.EXE 2.99.7.2601 @ 0x00751b50 ?CancelDialing@SessionManager@@QAEXXZ
  void CancelDialing();
  // MCX.EXE 2.99.7.2601 @ 0x00755460 ?isTCPAvailable@SessionManager@@QAEHXZ
  int32_t isTCPAvailable();
  // MCX.EXE 2.99.7.2601 @ 0x00755560 ?isIPXAvailable@SessionManager@@QAEHXZ
  int32_t isIPXAvailable();
  // MCX.EXE 2.99.7.2601 @ 0x00755660 ?isModemAvailable@SessionManager@@QAEHXZ
  int32_t isModemAvailable();
  static SessionManager* GetGlobalPointer(void* owner);
  static int32_t ReleaseGlobalPointer(void* owner);

  static int32_t AddSession(SessionManager* manager, const DPSESSIONDESC2* desc, uint32_t* timeout, uint32_t flags,
                            void* context);
  static int32_t NewPlayerEnumeration(SessionManager* manager, uint32_t id, uint32_t playerType, const DPNAME* name,
                                      uint32_t flags);
  static int32_t NewGroupEnumeration(SessionManager* manager, uint32_t id, const DPNAME* name, uint32_t flags);
  FIDPGroup* GetGroup(uint32_t id);
  FIDPPlayer* GetPlayer(uint32_t id);
  int32_t CreatePlayer(const char* name);
  int32_t HostSession(FIDPSession& session, const char* name);
  FIDPSession* FindMatchingSession(const LinkUpGuid* instance);
  int32_t JoinSession(const LinkUpGuid* instance, const char* name);
  void SendSystemInformation();
  int32_t ReadyToChooseServer();
  void ProcessSystemInfoMessage(const uint8_t* message, uint32_t from);
  int32_t LockSession();
  int32_t LeaveSession();
  void CreateGroup(uint32_t* id, const char* name, const void* data, uint32_t size, uint32_t flags);
  int32_t AddPlayerToGroup(uint32_t group, uint32_t player);
  int32_t RemovePlayerWithID(uint32_t id);
  int32_t RemovePlayerFromGame(FIDPPlayer* player);
  int32_t RemovePlayerFromGroup(uint32_t group, uint32_t player);
  void SetGroupData(uint32_t group, const void* data, uint32_t size, uint32_t flags);
  void ClearSessionList();
  FLinkedList<FIDPSession>* GetSessions();
  FLinkedList<FIDPPlayer>* GetPlayers(FIDPSession* session);
  void EnumeratePlayers(FIDPSession* session);
  FLinkedList<FIDPGroup>* GetGroups(FIDPSession* session);
  int32_t ProcessSystemMessages();
  void StartGame();
  void SwitchServers();
  int32_t GetAverageBandwidth(int32_t* bandwidth);
  void GivePlayerAnID(FIDPPlayer* player);
  void AddPlayerOrGroup(uint32_t playerType, uint32_t id, uint32_t parent, const DPNAME* name, uint32_t flags);
  FIDPPlayer* GetPlayerNumber(int32_t number);
  void PlayerOrGroupLeaving(uint32_t playerType, uint32_t id);
  void DeletePlayerOrGroup(uint32_t playerType, uint32_t id);
  void HandlePreSystemMessage(FIDPMessage* message);
  void HandlePostSystemMessage(FIDPMessage* message);
  void GetProfileData(char* text);
  int32_t GetStats(char* text);

  int32_t SendVerifies();
  void ProcessMessages();
  void ProcessGuaranteedMessages();
  int32_t ProcessApplicationMessages();
  int32_t ReceiveThread();
  void RTProcessApplicationMessage(FIDPMessage* message);
  void RTHandleNewGuaranteedMessage(FIDPMessage* message, FIDPPlayer* player);
  uint32_t RTGetIDFromPlayerNumber(int32_t number);
  FIDPPlayer* RTGetPlayer(uint32_t id);
  void UpdatePlayerGuaranteedMessages(FIDPPlayer* player, uint32_t now);
  void UpdateGuaranteedMessages();
  void UpdateFilesToSend();
  void SetupMessageSendCounts(uint8_t* message, FLinkedList<FIDPPlayer>* list);
  int32_t SendPing();
  void SendPlayersInGroupMessages(uint32_t player);
  void SendPreIDGuaranteedMessages();
  void SendMessageToGroupGuaranteed(uint32_t group, void* message, uint32_t size);
  void GetPlayerListForGroup(uint32_t group, FLinkedList<FIDPPlayer>* list);
  uint32_t TallyLatencies();
  void ProcessLatencyMessage(const uint8_t* message, uint32_t from);
  void SendLatencyInfo();
  void SendMessageToPlayerGuaranteed(uint32_t to, void* message, uint32_t size, int32_t count);
  void SendMessageToServerGuaranteed(void* message, uint32_t size);
  void BroadcastMessage(void* message, uint32_t size);
  void SendMessageToServer(void* message, uint32_t size);
  int32_t SendMessageA(uint32_t to, const void* message, uint32_t size);
  int32_t BroadcastFile(const char* fileName, const char* folder, void (*done)(const char*, uintptr_t));
  void SendMessageFromInfo(FIDPMessage* message);
  void HandleApplicationMessage(FIDPMessage* message);
  void HandlePingUpdate(FIDPMessage* message);
};

void ShiftPointerArray(void** array, int32_t from, int32_t last);
int comparePlayerLatencies(const void* a, const void* b);
void initThisAppGuid();
extern int32_t inReceiveThread;  // 0x0080a67c

uint32_t SessionManagerReceiveThread(void* manager);
int32_t enumConnectionsCallback(const LinkUpGuid* serviceProvider, void* connection, uint32_t size,
                                const DPNAME* name, uint32_t flags, void* context);
int32_t enumSessionsCallback(const DPSESSIONDESC2* desc, uint32_t* timeout, uint32_t flags, void* context);
int32_t EnumPlayersCallback(uint32_t id, uint32_t playerType, const DPNAME* name, uint32_t flags, void* context);
int32_t EnumGroupsCallback(uint32_t id, uint32_t playerType, const DPNAME* name, uint32_t flags, void* context);
int32_t comparePlayerNumbers(const void* a, const void* b);
void OutputSessionManagerStats();

extern uint32_t sessionManagerMade;   // 0x0080a680
extern SessionManager* sessionManager;  // 0x0080a684
extern void* sessionManagerOwner;     // 0x0080a688
extern uint32_t newPlayerNumbers[6];  // 0x0080a660
extern int32_t sessionLocked;         // 0x0080a694
extern int32_t DisabledCallerID;      // 0x0080a698
extern int32_t CallerIDChanged[6];    // 0x0080a618
extern int32_t oldVersionOfMPlayer;   // 0x007a3d7c
// MCX.EXE 2.99.7.2601 @ 0x00750890 ?ModemCallback@@YGHABU_GUID@@KPBXPAX@Z (ModemCallback)
int32_t ModemCallback(const LinkUpGuid* dataType, uint32_t size, const void* data, void* context);
extern int32_t removingPlayer;        // 0x0080a69c
