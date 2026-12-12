// FIX (A): docs/multiplayer-port.md section 4 (the DirectPlay3 object).
#include <chrono>
#include <cstring>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "Lib/Heap.h"
#include "LinkUp/dpobject.h"
#include "LinkUp/linkup.h"
#include "LinkUp/session.h"
#include "LinkUp/sessionmanager.h"
#include "Lib/writefolder.h"
#include "check.h"
#include "frontend/sdl/net_enet.h"

namespace {
using sdlfe::EnetTransport;

struct Fixture {
  std::function<void()> waiting;
  DirectPlay3::MakeTransport make() {
    return [this](bool) {
      sdlfe::NetOptions o;
      o.bind = "127.0.0.1";
      o.discovery_port = 0;
      o.timeout_ms = 400;
      o.while_waiting = [this] {
        if (waiting) waiting();
      };
      return std::unique_ptr<net::Transport>(new EnetTransport(o));
    };
  }
};

void service(DirectPlay3& d) {
  if (d.transport()) static_cast<EnetTransport*>(d.transport())->service(1);
}
std::string at(DirectPlay3& d) {
  return "127.0.0.1:" + std::to_string(static_cast<EnetTransport*>(d.transport())->port());
}

std::vector<uint8_t> address(const char* inet) {
  DPCOMPOUNDADDRESSELEMENT e[2];
  e[0].guidDataType = DPAID_ServiceProvider;
  e[0].dwDataSize = 0x10;
  e[0].lpData = &DPSPGUID_TCPIP;
  e[1].guidDataType = DPAID_INet;
  e[1].dwDataSize = inet ? uint32_t(std::strlen(inet) + 1) : 0;
  e[1].lpData = inet;
  DirectPlayLobby2 lobby;
  uint32_t size = 0;
  EXPECT(lobby.CreateCompoundAddress(e, inet ? 2 : 1, nullptr, &size) == DPERR_BUFFERTOOSMALL);
  std::vector<uint8_t> b(size);
  EXPECT(lobby.CreateCompoundAddress(e, inet ? 2 : 1, b.data(), &size) == DP_OK);
  return b;
}

struct Got {
  uint32_t from = 0, to = 0;
  std::vector<uint8_t> bytes;
};
bool receive(DirectPlay3& d, Got* out) {
  uint8_t buffer[0x200];
  uint32_t size = sizeof buffer;
  if (d.Receive(&out->from, &out->to, DPRECEIVE_ALL, buffer, &size) != DP_OK) return false;
  out->bytes.assign(buffer, buffer + size);
  return true;
}
template <class M>
const M& as(const Got& g) {
  return *reinterpret_cast<const M*>(g.bytes.data());
}
bool until(std::vector<DirectPlay3*> all, const std::function<bool()>& done, int ms = 5000) {
  const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
  while (std::chrono::steady_clock::now() < end) {
    for (DirectPlay3* d : all) service(*d);
    if (done()) return true;
  }
  return false;
}

struct Session {
  std::vector<DPSESSIONDESC2> found;
  std::vector<std::string> names;
  bool timedOut = false;
};
int32_t onSession(const DPSESSIONDESC2* desc, uint32_t*, uint32_t flags, void* context) {
  auto* s = static_cast<Session*>(context);
  if (flags & DPESC_TIMEDOUT) {
    s->timedOut = true;
    return 0;
  }
  s->found.push_back(*desc);
  s->names.push_back(desc->lpszSessionNameA);
  return 1;
}
int32_t onMember(uint32_t id, uint32_t, const DPNAME* name, uint32_t, void* context) {
  static_cast<std::vector<std::pair<uint32_t, std::string>>*>(context)->push_back({id, name->lpszShortNameA});
  return 1;
}
struct Connection {
  LinkUpGuid sp;
  std::vector<uint8_t> buffer;
  std::string name;
};
int32_t onConnection(const LinkUpGuid* sp, void* connection, uint32_t size, const DPNAME* name, uint32_t,
                     void* context) {
  auto* c = static_cast<std::vector<Connection>*>(context);
  const auto* b = static_cast<const uint8_t*>(connection);
  c->push_back({*sp, std::vector<uint8_t>(b, b + size), name->lpszShortNameA});
  return 1;
}
}

TEST(dpobject_host_join_talk_groups_and_lose) {
  Fixture fa, fb;
  DirectPlay3 a(fa.make()), b(fb.make());
  fb.waiting = [&] { service(a); };
  std::vector<Connection> connections;
  EXPECT(a.EnumConnections(&thisAppGUID, onConnection, &connections, 0) == DP_OK);
  EXPECT(connections.size() == 1 && connections[0].sp == DPSPGUID_TCPIP);
  EXPECT(a.InitializeConnection(connections[0].buffer.data(), 0) == DP_OK);
  EXPECT(a.InitializeConnection(connections[0].buffer.data(), 0) == DPERR_ALREADYINITIALIZED);
  DPSESSIONDESC2 desc;
  desc.dwSize = 0x50;
  desc.dwFlags = DPSESSION_KEEPALIVE | DPSESSION_MIGRATEHOST;
  desc.dwMaxPlayers = 6;
  desc.lpszSessionNameA = "Game";
  desc.lpszPasswordA = "pw";
  EXPECT(a.Open(&desc, DPOPEN_CREATE | DPOPEN_RETURNSTATUS) == DP_OK);
  DPNAME ann;
  ann.lpszShortNameA = ann.lpszLongNameA = "Ann";
  uint32_t idA = 0, idB = 0;
  EXPECT(a.CreatePlayer(&idA, &ann, nullptr, nullptr, 0, 0) == DP_OK && idA == 1);

  const std::vector<uint8_t> there = address(at(a).c_str());
  EXPECT(b.EnumSessions(&desc, 0, onSession, nullptr, 0xd1) == DPERR_UNINITIALIZED);
  EXPECT(b.InitializeConnection(there.data(), 0) == DP_OK);
  Session open, hidden;
  EXPECT(until({&a, &b}, [&] {
    open = {};
    b.EnumSessions(&desc, 0, onSession, &open, 0xd1);
    return !open.found.empty();
  }));
  EXPECT(open.timedOut && open.names[0] == "Game" && (open.found[0].dwFlags & DPSESSION_PASSWORDREQUIRED) &&
         open.found[0].dwCurrentPlayers == 1 && open.found[0].dwMaxPlayers == 6);
  b.EnumSessions(&desc, 0, onSession, &hidden, DPENUMSESSIONS_AVAILABLE | DPENUMSESSIONS_ASYNC);
  EXPECT(hidden.found.empty() && hidden.timedOut);
  DPSESSIONDESC2 join = open.found[0];
  join.lpszPasswordA = "no";
  EXPECT(b.Open(&join, DPOPEN_JOIN) == DPERR_NOCONNECTION);
  join.lpszPasswordA = "pw";
  EXPECT(b.Open(&join, DPOPEN_JOIN | DPOPEN_RETURNSTATUS) == DP_OK);
  DPNAME bob;
  bob.lpszShortNameA = "Bob";
  bob.lpszLongNameA = "Robert";
  EXPECT(b.CreatePlayer(&idB, &bob, nullptr, nullptr, 0, 0) == DP_OK && idB == 2);

  uint32_t from = 9, to = 9, small = 8;
  uint8_t tiny[8];
  EXPECT(until({&a, &b}, [&] { return a.Receive(&from, &to, DPRECEIVE_ALL, tiny, &small) == DPERR_BUFFERTOOSMALL; }));
  EXPECT(small == sizeof(DPMSG_CREATEPLAYERORGROUP) + 4 + 7 && from == 9);
  uint8_t buffer[0x80];
  uint32_t size = sizeof buffer;
  EXPECT(a.Receive(&from, &to, DPRECEIVE_ALL, buffer, &size) == DP_OK && from == DPID_SYSMSG && to == idA);
  EXPECT(size == small);
  const auto& made = *reinterpret_cast<const DPMSG_CREATEPLAYERORGROUP*>(buffer);
  EXPECT(made.dwType == DPSYS_CREATEPLAYERORGROUP && made.dwPlayerType == DPPLAYERTYPE_PLAYER && made.dpId == idB &&
         std::string(made.dpnName.lpszShortNameA) == "Bob" && std::string(made.dpnName.lpszLongNameA) == "Robert" &&
         made.dwCurrentPlayers == 2);
  EXPECT(made.dpnName.lpszShortNameA == reinterpret_cast<const char*>(buffer) + sizeof made &&
         made.dpnName.lpszLongNameA == reinterpret_cast<const char*>(buffer) + sizeof made + 4);

  const uint8_t hello[5] = {0x10, 1, 2, 3, 4};
  EXPECT(a.Send(idA, idB, 0, hello, 5) == DP_OK);
  Got h;
  EXPECT(until({&a, &b}, [&] { return receive(b, &h) && h.from != DPID_SYSMSG; }));
  EXPECT(h.from == idA && h.to == idB && h.bytes == std::vector<uint8_t>(hello, hello + 5));

  std::vector<std::pair<uint32_t, std::string>> players;
  EXPECT(b.EnumPlayers(nullptr, onMember, &players, 0) == DP_OK && players.size() == 2);

  DPNAME all;
  all.lpszShortNameA = "AllPlayerGroup";
  uint32_t group = 0;
  EXPECT(a.CreateGroup(&group, &all, nullptr, 0, 0) == DP_OK && group != 0);
  EXPECT(a.AddPlayerToGroup(group, idB) == DP_OK);
  bool added = false;
  EXPECT(until({&a, &b}, [&] {
    Got m;
    while (receive(b, &m))
      if (m.from == DPID_SYSMSG && as<DPMSG_GENERIC>(m).dwType == DPSYS_ADDPLAYERTOGROUP)
        added = as<DPMSG_ADDPLAYERTOGROUP>(m).dpIdGroup == group && as<DPMSG_ADDPLAYERTOGROUP>(m).dpIdPlayer == idB;
    return added;
  }));
  std::vector<std::pair<uint32_t, std::string>> inGroup;
  EXPECT(a.EnumGroupPlayers(group, nullptr, onMember, &inGroup, 0) == DP_OK && inGroup.size() == 1 &&
         inGroup[0].second == "Bob");

  desc.dwFlags |= DPSESSION_NEWPLAYERSDISABLED;
  EXPECT(b.SetSessionDesc(&desc, 0) != DP_OK && a.SetSessionDesc(&desc, 0) == DP_OK);
  bool locked = false;
  EXPECT(until({&a, &b}, [&] {
    Got m;
    while (receive(b, &m))
      if (m.from == DPID_SYSMSG && as<DPMSG_GENERIC>(m).dwType == DPSYS_SETSESSIONDESC) {
        const auto& s = as<DPMSG_SETSESSIONDESC>(m);
        locked = (s.dpDesc.dwFlags & DPSESSION_NEWPLAYERSDISABLED) && std::string(s.dpDesc.lpszSessionNameA) == "Game";
      }
    return locked;
  }));

  static_cast<EnetTransport*>(a.transport())->abandon();
  bool lost = false;
  EXPECT(until({&b}, [&] {
    Got m;
    while (receive(b, &m))
      if (m.from == DPID_SYSMSG && as<DPMSG_GENERIC>(m).dwType == DPSYS_SESSIONLOST) lost = true;
    return lost;
  }, 8000));
  EXPECT(b.Close() == DP_OK);
}

TEST(dpobject_session_manager_connects) {
  UserHeap* before = linkUpHeap;
  linkUpHeap = nullptr;
  InitLinkUpHeap();
  const uint32_t left = linkUpHeap->totalCoreLeft();
  static Fixture f;
  static int sessionsAsked = 0, leaves = 0;
  struct Recording : DirectPlay3 {
    using DirectPlay3::DirectPlay3;
    ~Recording() override { ++leaves; }
    const void* given = nullptr;
    int32_t EnumSessions(const DPSESSIONDESC2* desc, uint32_t timeout, DPENUMSESSIONSCALLBACK2 callback,
                         void* context, uint32_t flags) override {
      if (callback == enumSessionsCallback) return ++sessionsAsked, DP_OK;
      return DirectPlay3::EnumSessions(desc, timeout, callback, context, flags);
    }
    int32_t InitializeConnection(const void* connection, uint32_t flags) override {
      given = connection;
      return DirectPlay3::InitializeConnection(connection, flags);
    }
    int32_t EnumConnections(const LinkUpGuid*, DPENUMCONNECTIONSCALLBACK callback, void* context, uint32_t) override {
      static int round = 0;
      const std::string inet(size_t(8 * ++round), 'x');
      const std::vector<uint8_t> b = address(inet.c_str());
      DPNAME name;
      name.lpszShortNameA = name.lpszLongNameA = "TCP/IP";
      callback(&DPSPGUID_TCPIP, const_cast<uint8_t*>(b.data()), uint32_t(b.size()), &name, 0, context);
      return DP_OK;
    }
  };
  static Recording* made = nullptr;
  sessionManagerHooks.createDirectPlay = []() -> IDirectPlay3* { return made = new Recording(f.make()); };
  LinkUpGuid app;
  app.data1 = 0x12345678;
  auto* m = new SessionManager(app);
  EXPECT(TicksPerMS == 1000000 && thisAppGUID == app && SessionManager::GetGlobalPointer(&f) == m);
  EXPECT(!SessionManager::ReleaseGlobalPointer(m) && SessionManager::ReleaseGlobalPointer(&f));
  EXPECT(m->connections.count == 1 && m->connectionTypes == 1 && m->GetConnections()->Head()->protocolType == 1);
  EXPECT(m->connectionType == -1 && m->SetCurrentConnection(1) == 0 && m->connectionType == 1 && sessionsAsked == 1);
  DirectPlay3* first = made;
  const void* old = m->connections.Head()->connection;
  EXPECT(m->SetCurrentConnection(1) == 0 && made != first && sessionsAsked == 2 && m->connections.count == 1);
  EXPECT(made->given == m->connections.Head()->connection && made->given != old);
  m->ConnectTCP("127.0.0.1:1");
  EXPECT(m->connectionType == 1 && leaves == 2);
  Session s;
  EXPECT(made->EnumSessions(nullptr, 0, onSession, &s, 0xd1) == DP_OK && s.timedOut);
  delete m;
  EXPECT(SessionManager::GetGlobalPointer(&f) == nullptr && leaves == 3);
  sessionManagerHooks = {};
  EXPECT(linkUpHeap->totalCoreLeft() < left);
  DestroyLinkUpHeap();
  linkUpHeap = before;
}

TEST(dpobject_home_directory_is_the_write_folder) {
  SessionManager* m = nullptr;
  setWriteFolder("");
  m->SetHomeDirectory("C:\\games\\mcx");
  EXPECT(std::string(HomeDirectory) == "C:\\games\\mcx");
  setWriteFolder("/saves/mcg/");
  m->SetHomeDirectory("C:\\games\\mcx");
  EXPECT(std::string(HomeDirectory) == "/saves/mcg");
  setWriteFolder("/saves/other");
  m->SetHomeDirectory(std::string(0x300, 'x').c_str());
  EXPECT(std::string(HomeDirectory) == "/saves/other");
  setWriteFolder("");
  m->SetHomeDirectory(std::string(0x300, 'x').c_str());
  EXPECT(std::string(HomeDirectory).size() == 0x1ff);
  HomeDirectory[0] = 0;
}
