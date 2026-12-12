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

struct SessionManagerHooks {
  int32_t (*leaveSession)(SessionManager*) = nullptr;  // 0x0074fb50 SessionManager::LeaveSession
  int32_t (*getSessions)(SessionManager*) = nullptr;   // 0x00751750 SessionManager::GetSessions
  uint32_t (*receiveThread)(SessionManager*) = nullptr;  // 0x00752030 SessionManager::ReceiveThread
  IDirectPlay3* (*createDirectPlay)() = nullptr;  // FIX (A): stands for CoCreateInstance 0x0077a324 (import)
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
  uint32_t xc0 = 0;                              // +0xc0
  uint32_t xc4 = 0;                              // +0xc4
  FIDPPlayer* xc8 = nullptr;                     // +0xc8
  uint32_t xcc = 0;                              // +0xcc
  uint32_t xd0 = 0, xd4 = 0;                     // +0xd0, +0xd4
  uint32_t xd8 = 0, xdc = 0;                     // +0xd8, +0xdc
  uint32_t xe0 = 0, xe4 = 0;                     // +0xe0, +0xe4
  uint32_t xe8 = 0;                              // +0xe8
  uint32_t autodial = 0;                         // +0xec
  uint32_t x110 = 0, x114 = 0;                   // +0x110, +0x114
  uint32_t x118 = 0, x11c = 0;                   // +0x118, +0x11c
  uint32_t x120 = 0, x124 = 0;                   // +0x120, +0x124
  uint32_t x128 = 0, x12c = 0;                   // +0x128, +0x12c
  uint32_t x130 = 0;                             // +0x130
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
  static SessionManager* GetGlobalPointer(void* owner);
  static int32_t ReleaseGlobalPointer(void* owner);
};

uint32_t SessionManagerReceiveThread(void* manager);
int32_t enumConnectionsCallback(const LinkUpGuid* serviceProvider, void* connection, uint32_t size,
                                const DPNAME* name, uint32_t flags, void* context);

extern uint32_t sessionManagerMade;   // 0x0080a680
extern SessionManager* sessionManager;  // 0x0080a684
extern void* sessionManagerOwner;     // 0x0080a688
