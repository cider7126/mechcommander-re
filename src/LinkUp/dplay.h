#pragma once
// FIX (A): docs/multiplayer-port.md section 4 (the DirectPlay3 object).
#include <cstdint>

struct LinkUpGuid {
  uint32_t data1 = 0;
  uint16_t data2 = 0, data3 = 0;
  uint8_t data4[8] = {};
};
inline bool operator==(const LinkUpGuid& a, const LinkUpGuid& b) {
  if (a.data1 != b.data1 || a.data2 != b.data2 || a.data3 != b.data3) return false;
  for (int i = 0; i < 8; ++i)
    if (a.data4[i] != b.data4[i]) return false;
  return true;
}

constexpr LinkUpGuid DPSPGUID_MODEM{0x44eaa760, 0xcb68, 0x11cf, {0x9c, 0x4e, 0x00, 0xa0, 0xc9, 0x05, 0x42, 0x5e}};   // 0x00785b30
constexpr LinkUpGuid DPSPGUID_SERIAL{0x0f1d6860, 0x88d9, 0x11cf, {0x9c, 0x4e, 0x00, 0xa0, 0xc9, 0x05, 0x42, 0x5e}};  // 0x00785b40
constexpr LinkUpGuid DPSPGUID_TCPIP{0x36e95ee0, 0x8577, 0x11cf, {0x96, 0x0c, 0x00, 0x80, 0xc7, 0x53, 0x4e, 0x82}};   // 0x00785b50
constexpr LinkUpGuid DPSPGUID_IPX{0x685bc400, 0x9d2c, 0x11cf, {0xa9, 0xcd, 0x00, 0xaa, 0x00, 0x68, 0x86, 0xe3}};     // 0x00785b60
constexpr LinkUpGuid DPSPGUID_x784a38{0xd8d29744, 0x208a, 0x11d0, {0xbc, 0x9d, 0x00, 0xa0, 0x24, 0x29, 0x67, 0xb6}};  // 0x00784a38
// SessionManager::ConnectTCP 0x00750490
constexpr LinkUpGuid DPAID_ServiceProvider{0x07d916c0, 0xe0af, 0x11cf, {0x9c, 0x4e, 0x00, 0xa0, 0xc9, 0x05, 0x42, 0x5e}};
constexpr LinkUpGuid DPAID_INet{0xc4a54da0, 0xe0af, 0x11cf, {0x9c, 0x4e, 0x00, 0xa0, 0xc9, 0x05, 0x42, 0x5e}};
constexpr LinkUpGuid DPAID_Modem{0xf6dcc200, 0xa2fe, 0x11d0, {0x9c, 0x4f, 0x00, 0xa0, 0xc9, 0x05, 0x42, 0x5e}};    // 0x00785a10
constexpr LinkUpGuid DPAID_Phone{0x78ec89a0, 0xe0af, 0x11cf, {0x9c, 0x4e, 0x00, 0xa0, 0xc9, 0x05, 0x42, 0x5e}};    // 0x00785a30
constexpr LinkUpGuid DPAID_ComPort{0xf2f0ce00, 0xe0af, 0x11cf, {0x9c, 0x4e, 0x00, 0xa0, 0xc9, 0x05, 0x42, 0x5e}};  // 0x007859c0
constexpr LinkUpGuid IID_IDirectPlay3A{0x133efe41, 0x32dc, 0x11d0, {0x9c, 0xfb, 0x00, 0xa0, 0xc9, 0x0a, 0x43, 0xcb}};  // 0x00785ba0

struct DPNAME {
  uint32_t dwSize = 0;                   // +0x00
  uint32_t dwFlags = 0;                  // +0x04
  const char* lpszShortNameA = nullptr;  // +0x08
  const char* lpszLongNameA = nullptr;   // +0x0c
};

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

struct DPCOMPOUNDADDRESSELEMENT {
  LinkUpGuid guidDataType;  // +0x00
  uint32_t dwDataSize = 0;  // +0x10
  const void* lpData = nullptr;  // +0x14
};

// FIX (A): docs/fixes.md (IDirectPlay3): DPMSG_*.
struct DPMSG_GENERIC {
  uint32_t dwType = 0;  // +0x00
};
struct DPMSG_CREATEPLAYERORGROUP {
  uint32_t dwType = 0;            // +0x00
  uint32_t dwPlayerType = 0;      // +0x04
  uint32_t dpId = 0;              // +0x08
  uint32_t dwCurrentPlayers = 0;  // +0x0c
  const void* lpData = nullptr;   // +0x10
  uint32_t dwDataSize = 0;        // +0x14
  DPNAME dpnName;                 // +0x18
  uint32_t dpIdParent = 0;        // +0x28
  uint32_t dwFlags = 0;           // +0x2c
};
struct DPMSG_DESTROYPLAYERORGROUP {
  uint32_t dwType = 0;               // +0x00
  uint32_t dwPlayerType = 0;         // +0x04
  uint32_t dpId = 0;                 // +0x08
  const void* lpLocalData = nullptr;  // +0x0c
  uint32_t dwLocalDataSize = 0;      // +0x10
  const void* lpRemoteData = nullptr;  // +0x14
  uint32_t dwRemoteDataSize = 0;     // +0x18
  DPNAME dpnName;                    // +0x1c
  uint32_t dpIdParent = 0;           // +0x2c
  uint32_t dwFlags = 0;              // +0x30
};
struct DPMSG_ADDPLAYERTOGROUP {
  uint32_t dwType = 0;     // +0x00
  uint32_t dpIdGroup = 0;  // +0x04
  uint32_t dpIdPlayer = 0;  // +0x08
};
using DPMSG_DELETEPLAYERFROMGROUP = DPMSG_ADDPLAYERTOGROUP;
struct DPMSG_SETPLAYERORGROUPDATA {
  uint32_t dwType = 0;        // +0x00
  uint32_t dwPlayerType = 0;  // +0x04
  uint32_t dpId = 0;          // +0x08
  const void* lpData = nullptr;  // +0x0c
  uint32_t dwDataSize = 0;    // +0x10
};
struct DPMSG_SETSESSIONDESC {
  uint32_t dwType = 0;  // +0x00
  DPSESSIONDESC2 dpDesc;  // +0x04
};
struct DPMSG_SESSIONLOST {
  uint32_t dwType = 0;  // +0x00
};
struct DPMSG_HOST {
  uint32_t dwType = 0;  // +0x00
};

constexpr uint32_t DPSYS_CREATEPLAYERORGROUP = 0x0003, DPSYS_DESTROYPLAYERORGROUP = 0x0005,
                   DPSYS_ADDPLAYERTOGROUP = 0x0007, DPSYS_DELETEPLAYERFROMGROUP = 0x0021,
                   DPSYS_SESSIONLOST = 0x0031, DPSYS_HOST = 0x0101, DPSYS_SETPLAYERORGROUPDATA = 0x0102,
                   DPSYS_SETSESSIONDESC = 0x0104;
constexpr uint32_t DPPLAYERTYPE_GROUP = 0, DPPLAYERTYPE_PLAYER = 1;
constexpr uint32_t DPID_SYSMSG = 0, DPID_ALLPLAYERS = 0;

constexpr int32_t DP_OK = 0;
constexpr int32_t DPERR_UNSUPPORTED = static_cast<int32_t>(0x80004001u);
constexpr int32_t DPERR_GENERIC = static_cast<int32_t>(0x80004005u);
constexpr int32_t DPERR_INVALIDPARAMS = static_cast<int32_t>(0x80070057u);
constexpr int32_t DPERR_ALREADYINITIALIZED = static_cast<int32_t>(0x88770005u);
constexpr int32_t DPERR_BUFFERTOOSMALL = static_cast<int32_t>(0x8877001eu);
constexpr int32_t DPERR_CANTCREATEGROUP = static_cast<int32_t>(0x88770032u);
constexpr int32_t DPERR_CANTCREATEPLAYER = static_cast<int32_t>(0x8877003cu);
constexpr int32_t DPERR_CANTCREATESESSION = static_cast<int32_t>(0x88770046u);
constexpr int32_t DPERR_INVALIDOBJECT = static_cast<int32_t>(0x88770082u);
constexpr int32_t DPERR_INVALIDPLAYER = static_cast<int32_t>(0x88770096u);
constexpr int32_t DPERR_INVALIDGROUP = static_cast<int32_t>(0x8877009bu);
constexpr int32_t DPERR_NOCONNECTION = static_cast<int32_t>(0x887700aau);
constexpr int32_t DPERR_NOMESSAGES = static_cast<int32_t>(0x887700beu);
constexpr int32_t DPERR_NOSESSIONS = static_cast<int32_t>(0x887700dcu);
constexpr uint32_t DPENUMPLAYERS_SESSION = 0x80;
constexpr int32_t DPERR_UNINITIALIZED = static_cast<int32_t>(0x8877015eu);
constexpr int32_t DPERR_INVALIDPASSWORD = static_cast<int32_t>(0x88770154u);
constexpr int32_t DPERR_NOTLOBBIED = static_cast<int32_t>(0x8877042eu);

constexpr uint32_t DPRECEIVE_ALL = 1;
constexpr uint32_t DPSEND_GUARANTEED = 1;
constexpr uint32_t DPOPEN_JOIN = 1, DPOPEN_CREATE = 2, DPOPEN_RETURNSTATUS = 0x80;
constexpr uint32_t DPENUMSESSIONS_AVAILABLE = 1, DPENUMSESSIONS_ALL = 2, DPENUMSESSIONS_ASYNC = 0x10,
                   DPENUMSESSIONS_STOPASYNC = 0x20, DPENUMSESSIONS_PASSWORDREQUIRED = 0x40,
                   DPENUMSESSIONS_RETURNSTATUS = 0x80;
constexpr uint32_t DPESC_TIMEDOUT = 1;
constexpr uint32_t DPSESSION_NEWPLAYERSDISABLED = 1, DPSESSION_MIGRATEHOST = 4, DPSESSION_KEEPALIVE = 0x40,
                   DPSESSION_PASSWORDREQUIRED = 0x400;

using DPENUMPLAYERSCALLBACK2 = int32_t (*)(uint32_t id, uint32_t playerType, const DPNAME* name, uint32_t flags,
                                          void* context);
using DPENUMSESSIONSCALLBACK2 = int32_t (*)(const DPSESSIONDESC2* desc, uint32_t* timeout, uint32_t flags,
                                           void* context);
using DPENUMCONNECTIONSCALLBACK = int32_t (*)(const LinkUpGuid* serviceProvider, void* connection, uint32_t size,
                                             const DPNAME* name, uint32_t flags, void* context);

// FIX (A): docs/fixes.md (IDirectPlay3).
struct IDirectPlay3 {
  virtual ~IDirectPlay3() = default;
  // +0x00
  virtual int32_t QueryInterface(const LinkUpGuid*, IDirectPlay3** out) {
    AddRef();
    *out = this;
    return 0;
  }
  // +0x04
  virtual uint32_t AddRef() { return ++references; }
  // +0x08
  virtual uint32_t Release() {
    if (--references != 0) return references;
    delete this;
    return 0;
  }
  uint32_t references = 1;
  // +0x0c
  virtual int32_t AddPlayerToGroup(uint32_t, uint32_t) { return DPERR_UNSUPPORTED; }
  // +0x10
  virtual int32_t Close() { return DPERR_UNSUPPORTED; }
  // +0x14
  virtual int32_t CreateGroup(uint32_t*, const DPNAME*, const void*, uint32_t, uint32_t) { return DPERR_UNSUPPORTED; }
  // +0x18
  virtual int32_t CreatePlayer(uint32_t*, const DPNAME*, void*, const void*, uint32_t, uint32_t) {
    return DPERR_UNSUPPORTED;
  }
  // +0x1c
  virtual int32_t DeletePlayerFromGroup(uint32_t, uint32_t) { return DPERR_UNSUPPORTED; }
  // +0x28
  virtual int32_t EnumGroupPlayers(uint32_t, const LinkUpGuid*, DPENUMPLAYERSCALLBACK2, void*, uint32_t) {
    return DPERR_UNSUPPORTED;
  }
  // +0x2c
  virtual int32_t EnumGroups(const LinkUpGuid*, DPENUMPLAYERSCALLBACK2, void*, uint32_t) { return DPERR_UNSUPPORTED; }
  // +0x30
  virtual int32_t EnumPlayers(const LinkUpGuid*, DPENUMPLAYERSCALLBACK2, void*, uint32_t) { return DPERR_UNSUPPORTED; }
  // +0x34
  virtual int32_t EnumSessions(const DPSESSIONDESC2*, uint32_t, DPENUMSESSIONSCALLBACK2, void*, uint32_t) {
    return DPERR_UNSUPPORTED;
  }
  // +0x48
  virtual int32_t GetPlayerAddress(uint32_t, void*, uint32_t*) { return DPERR_UNSUPPORTED; }
  // +0x60
  virtual int32_t Open(const DPSESSIONDESC2*, uint32_t) { return DPERR_UNSUPPORTED; }
  // +0x64
  virtual int32_t Receive(uint32_t* idFrom, uint32_t* idTo, uint32_t flags, void* data, uint32_t* dataSize) = 0;
  // +0x68
  virtual int32_t Send(uint32_t, uint32_t, uint32_t, const void*, uint32_t) { return DPERR_UNSUPPORTED; }
  // +0x6c
  virtual int32_t SetGroupData(uint32_t, const void*, uint32_t, uint32_t) { return DPERR_UNSUPPORTED; }
  // +0x7c
  virtual int32_t SetSessionDesc(const DPSESSIONDESC2*, uint32_t) { return DPERR_UNSUPPORTED; }
  // +0x8c
  virtual int32_t EnumConnections(const LinkUpGuid*, DPENUMCONNECTIONSCALLBACK, void*, uint32_t) {
    return DPERR_UNSUPPORTED;
  }
  // +0x98
  virtual int32_t InitializeConnection(const void*, uint32_t) { return DPERR_UNSUPPORTED; }
};

// FIX (A): docs/fixes.md (IDirectPlayLobby2).
using DPENUMADDRESSCALLBACK = int32_t (*)(const LinkUpGuid* dataType, uint32_t size, const void* data, void* context);

struct DPLCONNECTION {
  uint32_t dwSize = 0;                     // +0x00
  uint32_t dwFlags = 0;                    // +0x04
  DPSESSIONDESC2* lpSessionDesc = nullptr;  // +0x08
  DPNAME* lpPlayerName = nullptr;          // +0x0c
  LinkUpGuid guidSP;                       // +0x10
  void* lpAddress = nullptr;               // +0x20
  uint32_t dwAddressSize = 0;              // +0x24
};

struct IDirectPlayLobby2 {
  virtual ~IDirectPlayLobby2() = default;
  // +0x08
  virtual uint32_t Release() {
    delete this;
    return 0;
  }
  // +0x0c
  virtual int32_t Connect(uint32_t, IDirectPlay3**, void*) { return DPERR_NOTLOBBIED; }
  // +0x14
  virtual int32_t EnumAddress(DPENUMADDRESSCALLBACK, const void*, uint32_t, void*) { return DPERR_UNSUPPORTED; }
  // +0x20
  virtual int32_t GetConnectionSettings(uint32_t, void*, uint32_t*) { return DPERR_NOTLOBBIED; }
  // +0x30
  virtual int32_t SetConnectionSettings(uint32_t, uint32_t, DPLCONNECTION*) { return DPERR_NOTLOBBIED; }
  // +0x38
  virtual int32_t CreateCompoundAddress(const DPCOMPOUNDADDRESSELEMENT* elements, uint32_t count, void* address,
                                        uint32_t* size) = 0;
};
