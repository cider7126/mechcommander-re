#include "LinkUp/session.h"

#include <cstring>

#include "Lib/Heap.h"
#include "Lib/aError.h"

// MCX.EXE 2.99.7.2601 @ 0x0074cf70 ??0FIDPSession@@QAE@XZ (FIDPSession::FIDPSession)
FIDPSession::FIDPSession() {
  std::strcpy(name, "");
  std::strcpy(password, "");
  desc = {};
  desc.dwSize = 0x50;
  desc.dwFlags = 0x44;
  desc.guidApplication = thisAppGUID;
  desc.dwMaxPlayers = 6;
}

// MCX.EXE 2.99.7.2601 @ 0x0074d040 ??0FIDPSession@@QAE@UDPSESSIONDESC2@@@Z (FIDPSession::FIDPSession)
FIDPSession::FIDPSession(DPSESSIONDESC2 description) { Initialize(description); }

// MCX.EXE 2.99.7.2601 @ 0x0074d080 ??0FIDPSession@@QAE@AAV0@@Z (FIDPSession::FIDPSession)
FIDPSession::FIDPSession(FIDPSession& other) { Initialize(other.desc); }

// MCX.EXE 2.99.7.2601 @ 0x0074d0c0 ?Initialize@FIDPSession@@QAEXUDPSESSIONDESC2@@@Z (FIDPSession::Initialize)
void FIDPSession::Initialize(DPSESSIONDESC2 description) {
  std::strcpy(name, "");
  std::strcpy(password, "");
  desc = {};  // FIX (A): docs/fixes.md (DPSESSIONDESC2).
  desc.dwSize = description.dwSize;
  desc.dwFlags = description.dwFlags;
  desc.guidApplication = description.guidApplication;
  desc.dwMaxPlayers = description.dwMaxPlayers;
  desc.dwCurrentPlayers = description.dwCurrentPlayers;
  desc.guidInstance = description.guidInstance;
  desc.dwUser1 = description.dwUser1;
  desc.dwUser2 = description.dwUser2;
  SetName(description.lpszSessionNameA);
  SetPassword(description.lpszPasswordA);
}

// MCX.EXE 2.99.7.2601 @ 0x0074d1c0 ??1FIDPSession@@UAE@XZ (FIDPSession::~FIDPSession)
FIDPSession::~FIDPSession() = default;

// MCX.EXE 2.99.7.2601 @ 0x0074d1e0 ?SetName@FIDPSession@@QAEXPAD@Z (FIDPSession::SetName)
void FIDPSession::SetName(const char* sessionName) {
  if (!sessionName) std::strcpy(name, "No name");
  else std::strncpy(name, sessionName, 0x3f);
  desc.lpszSessionNameA = name;
}

// MCX.EXE 2.99.7.2601 @ 0x0074d240 ?SetPassword@FIDPSession@@QAEXPAD@Z (FIDPSession::SetPassword)
void FIDPSession::SetPassword(const char* sessionPassword) {
  if (!sessionPassword) {
    desc.lpszPasswordA = nullptr;
    desc.dwFlags &= ~DPSESSION_PASSWORDREQUIRED;
  } else {
    std::strncpy(password, sessionPassword, 0x3f);
    desc.lpszPasswordA = password;
    desc.dwFlags |= DPSESSION_PASSWORDREQUIRED;
  }
  desc.lpszPasswordA = password;
}

// MCX.EXE 2.99.7.2601 @ 0x0074d2c0 ?ClearList@FIDPSession@@SAXAAV?$FLinkedList@VFIDPSession@@@@@Z (FIDPSession::ClearList)
void FIDPSession::ClearList(FLinkedList<FIDPSession>& list) {
  const int32_t n = list.count;
  list.current = list.head;
  for (int32_t i = 0; i < n; ++i) {
    FIDPSession* session = list.current->data;
    list.Del(session);
    if (session) delete session;
  }
  Assert(list.count == 0, 0, nullptr);
}

// MCX.EXE 2.99.7.2601 @ 0x0074d930 ??0FIDPNetworkProtocol@@QAE@XZ (FIDPNetworkProtocol::FIDPNetworkProtocol)
FIDPNetworkProtocol::FIDPNetworkProtocol() {
  std::strcpy(shortName, "");
  std::strcpy(longName, "");
  connection = nullptr;
  protocolType = -1;
}

// MCX.EXE 2.99.7.2601 @ 0x0074d9c0 ??1FIDPNetworkProtocol@@UAE@XZ (FIDPNetworkProtocol::~FIDPNetworkProtocol)
FIDPNetworkProtocol::~FIDPNetworkProtocol() { destroy(); }

// MCX.EXE 2.99.7.2601 @ 0x0074d9e0 ?destroy@FIDPNetworkProtocol@@QAEXXZ (FIDPNetworkProtocol::destroy)
void FIDPNetworkProtocol::destroy() {
  if (connection) linkUpHeap->free(connection);
}

// MCX.EXE 2.99.7.2601 @ 0x0074da10 ?SetConnectionBuffer@FIDPNetworkProtocol@@QAEHPAXH@Z (FIDPNetworkProtocol::SetConnectionBuffer)
int32_t FIDPNetworkProtocol::SetConnectionBuffer(const void* buffer, int32_t size) {
  if (connection) linkUpHeap->free(connection);
  connection = linkUpHeap->malloc(uint32_t(size));
  if (!connection) return -1;
  std::memcpy(connection, buffer, size_t(size));
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0074da90 ?SetShortName@FIDPNetworkProtocol@@QAEXPAD@Z (FIDPNetworkProtocol::SetShortName)
void FIDPNetworkProtocol::SetShortName(const char* text) {
  if (!text) std::strcpy(shortName, "");
  else std::strncpy(shortName, text, 0x3f);
}

// MCX.EXE 2.99.7.2601 @ 0x0074dad0 ?SetLongName@FIDPNetworkProtocol@@QAEXPAD@Z (FIDPNetworkProtocol::SetLongName)
void FIDPNetworkProtocol::SetLongName(const char* text) {
  if (!text) std::strcpy(longName, "");
  else std::strncpy(longName, text, 0xff);
}

// MCX.EXE 2.99.7.2601 @ 0x0074db20 ?ClearList@FIDPNetworkProtocol@@SAXAAV?$FLinkedList@VFIDPNetworkProtocol@@@@@Z (FIDPNetworkProtocol::ClearList)
void FIDPNetworkProtocol::ClearList(FLinkedList<FIDPNetworkProtocol>& list) {
  const int32_t n = list.count;
  list.current = list.head;
  for (int32_t i = 0; i < n; ++i) {
    FIDPNetworkProtocol* protocol = list.current->data;
    list.Del(protocol);
    protocol->destroy();
    if (protocol) delete protocol;
  }
  Assert(list.count == 0, 0, nullptr);
}
