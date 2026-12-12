#pragma once
#include <cstdint>

#include "LinkUp/linkedlist.h"
#include "LinkUp/linkup.h"

// FIX (A): docs/fixes.md (DPSESSIONDESC2).
struct DPSESSIONDESC2 {
  uint32_t dwSize = 0;                     // +0x00
  uint32_t dwFlags = 0;                    // +0x04
  LinkUpGuid guidInstance;                 // +0x08
  LinkUpGuid guidApplication;              // +0x18
  uint32_t dwMaxPlayers = 0;               // +0x28
  uint32_t dwCurrentPlayers = 0;           // +0x2c
  const char* lpszSessionNameA = nullptr;  // +0x30
  const char* lpszPasswordA = nullptr;     // +0x34
  uint32_t dwReserved1 = 0;                // +0x38
  uint32_t dwReserved2 = 0;                // +0x3c
  uint32_t dwUser1 = 0;                    // +0x40
  uint32_t dwUser2 = 0;                    // +0x44
  uint32_t dwUser3 = 0;                    // +0x48
  uint32_t dwUser4 = 0;                    // +0x4c
};
constexpr uint32_t DPSESSION_PASSWORDREQUIRED = 0x400;

class FIDPSession {
 public:
  DPSESSIONDESC2 desc;      // +0x04
  char name[0x40] = {};     // +0x54
  char password[0x40] = {};  // +0x94

  FIDPSession();
  explicit FIDPSession(DPSESSIONDESC2 description);
  FIDPSession(FIDPSession& other);
  void Initialize(DPSESSIONDESC2 description);
  virtual ~FIDPSession();
  void SetName(const char* sessionName);
  void SetPassword(const char* sessionPassword);
  static void ClearList(FLinkedList<FIDPSession>& list);
};

class FIDPNetworkProtocol {
 public:
  char shortName[0x40] = {};   // +0x04
  char longName[0x100] = {};   // +0x44
  void* connection = nullptr;  // +0x144
  int32_t protocolType = 0;    // +0x148

  FIDPNetworkProtocol();
  virtual ~FIDPNetworkProtocol();
  void destroy();
  int32_t SetConnectionBuffer(const void* buffer, int32_t size);
  void SetShortName(const char* text);
  void SetLongName(const char* text);
  // MCX.EXE 2.99.7.2601 @ 0x0074a3a0 ?GetShortName@FIDPNetworkProtocol@@QAEPADXZ (FIDPNetworkProtocol::GetShortName)
  char* GetShortName() { return shortName; }
  // MCX.EXE 2.99.7.2601 @ 0x0074a3c0 ?GetProtocolType@FIDPNetworkProtocol@@QAEHXZ (FIDPNetworkProtocol::GetProtocolType)
  int32_t GetProtocolType() { return protocolType; }
  static void ClearList(FLinkedList<FIDPNetworkProtocol>& list);
};
