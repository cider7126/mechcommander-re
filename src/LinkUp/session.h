#pragma once
#include <cstdint>

#include "LinkUp/linkedlist.h"
#include "LinkUp/linkup.h"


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
