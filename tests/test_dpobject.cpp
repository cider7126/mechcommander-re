// FIX (A): docs/multiplayer-port.md section 4 (the DirectPlay3 object).
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <functional>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "Lib/Heap.h"
#include "LinkUp/dpmessage.h"
#include "LinkUp/dpobject.h"
#include "LinkUp/dpplayer.h"
#include "LinkUp/linkup.h"
#include "LinkUp/session.h"
#include "LinkUp/sessionmanager.h"
#include "Lib/writefolder.h"
#include "check.h"
#include "frontend/sdl/net_enet.h"
#include "gui/events.h"
#include "logistics/logistics.h"
#include "main.h"
#include "mission/mission.h"
#include "network/multplyr.h"

namespace {
using sdlfe::EnetTransport;

struct Fixture {
  std::function<void()> waiting;
  double loss = 0;
  DirectPlay3::MakeTransport make() {
    return [this](bool) {
      sdlfe::NetOptions o;
      o.bind = "127.0.0.1";
      o.discovery_port = 0;
      o.timeout_ms = 400;
      o.loss = loss;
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
  static int makes = 0;
  makes = 0;
  sessionManagerHooks.createDirectPlay = []() -> IDirectPlay3* { return ++makes, made = new Recording(f.make()); };
  LinkUpGuid app;
  app.data1 = 0x12345678;
  auto* m = new SessionManager(app);
  EXPECT(TicksPerMS == 1000 && thisAppGUID == app && SessionManager::GetGlobalPointer(&f) == m);
  EXPECT(!SessionManager::ReleaseGlobalPointer(m) && SessionManager::ReleaseGlobalPointer(&f));
  EXPECT(m->connections.count == 1 && m->connectionTypes == 1 && m->GetConnections()->Head()->protocolType == 1);
  EXPECT(m->connectionType == -1 && m->SetCurrentConnection(1) == 0 && m->connectionType == 1 && sessionsAsked == 1);
  const int firstMakes = makes;
  EXPECT(m->SetCurrentConnection(1) == 0 && makes == firstMakes + 1 && sessionsAsked == 2 && m->connections.count == 1);
  EXPECT(made->given == m->connections.Head()->connection);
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

// N7 over loopback under N1's loss shim (MC1-274): a host and two joiners, their ids given by the host's id message,
// then numbered guaranteed messages each to each and the host's to everyone, every one arriving once and in order
// (docs/multiplayer-port.md section 7).
namespace {
struct Arrived {
  int32_t receiver;
  uint8_t sender, way;
  uint32_t seq;
};
std::vector<Arrived> arrived;
std::set<std::vector<uint8_t>> firstSends;
int32_t resends = 0;
// Each machine's DirectPlay, counting the numbered messages' sends again (resends).
struct Counting : DirectPlay3 {
  using DirectPlay3::DirectPlay3;
  int32_t Send(uint32_t from, uint32_t to, uint32_t flags, const void* data, uint32_t size) override {
    const auto* b = static_cast<const uint8_t*>(data);
    if (size == 14 && (b[0] | (b[1] & 3) << 8) == 0x20) {
      std::vector<uint8_t> key(b + 8, b + 14);
      key.push_back(uint8_t(to)), key.push_back(uint8_t(from));
      if (!firstSends.insert(key).second) ++resends;
    }
    return DirectPlay3::Send(from, to, flags, data, size);
  }
};
void onApplication(FIDPMessage* message, uintptr_t receiver) {
  const uint8_t* b = message->buffer;
  if ((b[0] | (b[1] & 3) << 8) != 0x20 || message->dataSize != 14) return;
  uint32_t seq;
  std::memcpy(&seq, b + 10, 4);
  arrived.push_back({int32_t(receiver), b[8], b[9], seq});
}
DirectPlay3* dpOf(SessionManager* m) { return static_cast<DirectPlay3*>(m->directPlay); }
}  // namespace

TEST(dpobject_guaranteed_messages_under_loss) {
  UserHeap* before = linkUpHeap;
  linkUpHeap = nullptr;
  InitLinkUpHeap();
  // (the pace: the host's two a round to each player, five a second; a spread past 127 unacknowledged drops the player,
  // IsVerifyListFull 0x0074b3f0: 25.4 s, six tries at +0x5e8's 1,500 ms steps)
  constexpr int32_t kPlayers = 3, kMessages = 100, kGapMs = 400;
  const double loss = std::getenv("MCG_TEST_LOSS") ? std::atof(std::getenv("MCG_TEST_LOSS")) : 0.05;
  static Fixture fs[kPlayers];
  static SessionManager* m[kPlayers] = {};
  static int32_t making = 0;
  for (int32_t i = 0; i < kPlayers; ++i) {
    fs[i].loss = loss;
    fs[i].waiting = [i] {
      for (int32_t j = 0; j < kPlayers; ++j)
        if (j != i && m[j] && m[j]->directPlay) service(*dpOf(m[j]));
    };
  }
  sessionManagerHooks.createDirectPlay = []() -> IDirectPlay3* { return new Counting(fs[making].make()); };
  LinkUpGuid app;
  app.data1 = 0x274;
  // three machines' managers in one process: the original makes one (0x0080a680), the global the host's
  for (making = 0; making < kPlayers; ++making) {
    sessionManagerMade = 0;
    m[making] = new SessionManager(app);
  }
  sessionManager = m[0];
  arrived.clear();
  firstSends.clear();
  resends = 0;
  making = 0;
  m[0]->ConnectTCP("");
  DPSESSIONDESC2 desc{};
  desc.dwSize = 0x50;
  desc.dwFlags = DPSESSION_KEEPALIVE | DPSESSION_MIGRATEHOST;
  desc.dwMaxPlayers = 6;
  desc.guidApplication = app;
  desc.lpszSessionNameA = "Game";
  FIDPSession hosted(desc);
  EXPECT(m[0]->HostSession(hosted, "Host") == 0);
  const std::string there = at(*dpOf(m[0]));
  auto frame = [&] {
    for (int32_t i = 0; i < kPlayers; ++i) {
      if (m[i]->directPlay) service(*dpOf(m[i]));
      m[i]->ProcessMessages();
    }
  };
  for (making = 1; making < kPlayers; ++making) {
    SessionManager* j = m[making];
    j->ConnectTCP(there.c_str());
    for (int32_t tries = 0; tries < 20 && j->GetSessions()->count == 0; ++tries) frame();
    EXPECT(j->sessions.count == 1);
    if (j->sessions.count != 1) return;
    EXPECT(j->JoinSession(&j->sessions.head->data->desc.guidInstance, making == 1 ? "Ann" : "Bob") == 0);
  }
  // the ids: every manager with every player numbered, the id message taken (+0x138)
  auto numbered = [&] {
    for (SessionManager* x : m) {
      if (x->x138 == 0 || x->players.count != kPlayers) return false;
      for (FLink<FIDPPlayer>* l = x->players.head; l; l = l->next)
        if (l->data->playerNumber < 0 || l->data->playerNumber > 5 || l->data->x5e4 == 0) return false;
    }
    return true;
  };
  const auto deadline = [](int32_t s) { return std::chrono::steady_clock::now() + std::chrono::seconds(s); };
  for (auto end = deadline(30); !numbered() && std::chrono::steady_clock::now() < end;) frame();
  EXPECT(numbered());
  for (int32_t i = 0; i < kPlayers; ++i) {
    m[i]->applicationCallback = onApplication;
    m[i]->applicationContext = uintptr_t(i);
  }
  // each sends kMessages to each other player (way 0) and the host kMessages to everyone (way 1), a few a frame
  uint32_t sent = 0;
  for (uint32_t seq = 0; seq < uint32_t(kMessages); ++seq) {
    for (int32_t i = 0; i < kPlayers; ++i) {
      for (int32_t k = 0; k < kPlayers; ++k) {
        if (k == i) continue;
        uint8_t message[14] = {0x20, 0, 0, 0, 0, 0, 0, 0, uint8_t(i), 0};
        std::memcpy(message + 10, &seq, 4);
        m[i]->SendMessageToPlayerGuaranteed(m[k]->localId, message, 14, 1);
        ++sent;
      }
    }
    uint8_t message[14] = {0x20, 0, 0, 0, 0, 0, 0, 0, 0, 1};
    std::memcpy(message + 10, &seq, 4);
    m[0]->SendMessageToGroupGuaranteed(0, message, 14);
    sent += kPlayers - 1;
    for (auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(kGapMs);
         std::chrono::steady_clock::now() < end;)
      frame();
  }
  auto waiting = [&] {
    int32_t n = 0;
    for (SessionManager* x : m)
      for (FLink<FIDPPlayer>* l = x->players.head; l; l = l->next) n += l->data->verifyList.count;
    return n;
  };
  for (auto end = deadline(120); (arrived.size() < sent || waiting() > 0) && std::chrono::steady_clock::now() < end;)
    frame();
  // every (sender, receiver, way) in order, each once
  uint32_t next[kPlayers][kPlayers][2] = {};
  bool inOrder = true;
  for (const Arrived& a : arrived) {
    uint32_t& want = next[a.sender][a.receiver][a.way];
    if (a.seq != want) inOrder = false;
    want = a.seq + 1;
  }
  std::fprintf(stderr, "guaranteed under loss %.2f: %zu of %u arrived, %d resent, %d unverified\n", loss,
               arrived.size(), sent, resends, waiting());
  EXPECT(arrived.size() == sent && inOrder && waiting() == 0 && (loss == 0 || resends > 0));
  if (arrived.size() != sent || waiting() != 0)  // (each machine's view of the others, for a failure)
    for (int32_t i = 0; i < kPlayers; ++i)
      for (FLink<FIDPPlayer>* l = m[i]->players.head; l; l = l->next) {
        const FIDPPlayer* p = l->data;
        const FIDPMessage* v = p->verifyList.head ? p->verifyList.head->data : nullptr;
        std::fprintf(stderr, "  machine %d, player %u: number %d, active %u, %d unacknowledged (oldest count %d, %u tries, "
                     "%u ms), next %u, %u held, empty queue %d\n", i, p->id, p->playerNumber, p->x5e4,
                     p->verifyList.count, v ? v->buffer[2 + p->playerNumber] : -1, v ? v->inVerifyList : 0,
                     v ? (linkUpCounter() - v->sendTime) / TicksPerMS : 0, p->nextIncoming, p->incomingCount,
                     m[i]->emptyQueue->count);
      }
  for (int32_t i = kPlayers - 1; i >= 0; --i) {
    delete m[i];
    m[i] = nullptr;
  }
  sessionManagerHooks = {};
  DestroyLinkUpHeap();
  linkUpHeap = before;
}

// N8 (MC1-275): one MultiPlayer hosting, leaving and hosting again over loopback, as the connect screen's Cancel
// (0x007037d8) leaves it: each CreatePlayer adds 900 messages to the empty queue that LeaveSession keeps
// (docs/multiplayer-port.md section 8, the heap).
namespace {
int32_t mpAsserts = 0;
std::string mpLastAssert;
struct MpWorld {
  UserHeap* savedLinkUp = linkUpHeap;
  UserHeap* savedSystem = systemHeap;
  void* savedPlayer = events.MPlayer;
  const AssertHooks savedAsserts = assertHooks;
  const MultiPlayerHooks savedHooks = multiPlayerHooks;
  const LogScreenHooks savedScreen = logScreenHooks;
  void* savedLog = globalLogPtr;
  const std::filesystem::path savedDir = std::filesystem::current_path();
  MpWorld() {
    // (initUpdateFrequencies reads prefs.cfg where the game runs)
    const std::filesystem::path dir = std::filesystem::path(MCG_TEST_TMP) / "dpobject_multiplayer";
    std::filesystem::create_directories(dir);
    std::FILE* prefs = std::fopen((dir / "prefs.cfg").string().c_str(), "wb");
    std::fputs("FITini\r\n[Multiplayer]\r\nf MoverUpdateFrequency = 0.25\r\nFITend\r\n", prefs);
    std::fclose(prefs);
    std::filesystem::current_path(dir);
    linkUpHeap = nullptr;
    systemHeap = new UserHeap;
    systemHeap->init(0x100000, "SystemHeap");
    mpAsserts = 0;
    assertHooks.showDialog = [](const char* text, uint32_t) {
      ++mpAsserts;
      mpLastAssert = text ? text : "";
      assertState.errorReturn = ERROR_RETURN_IGNORE;
    };
    globalLogPtr = nullptr;
  }
  ~MpWorld() {
    std::filesystem::current_path(savedDir);
    sessionManagerHooks = {};
    if (linkUpHeap) DestroyLinkUpHeap();
    linkUpHeap = savedLinkUp;
    delete systemHeap;
    systemHeap = savedSystem;
    events.MPlayer = savedPlayer;
    assertHooks = savedAsserts;
    multiPlayerHooks = savedHooks;
    logScreenHooks = savedScreen;
    globalLogPtr = savedLog;
  }
};
// userInit's making of MPlayer (0x0075a73f) and its manager (init(a, b, c) makes one when none is made).
MultiPlayer* makeMultiPlayer() {
  sessionManagerMade = 0;
  auto* p = new MultiPlayer;
  p->init();
  events.MPlayer = p;
  EXPECT(p->init(0x7d000, 0x100, 0x64) == 0 && p->sessionManager != nullptr && p->messageBuffer != nullptr);
  return p;
}
SessionManager* managerOf(MultiPlayer* p) { return static_cast<SessionManager*>(p->sessionManager); }
}  // namespace

TEST(dpobject_multiplayer_hosts_again_and_again) {
  MpWorld world;
  static Fixture f;
  sessionManagerHooks.createDirectPlay = []() -> IDirectPlay3* { return new DirectPlay3(f.make()); };
  MultiPlayer* p = makeMultiPlayer();
  SessionManager* m = managerOf(p);
  const uint32_t start = linkUpHeap->totalCoreLeft();
  int32_t hosted = 0;
  for (int32_t cycle = 0; cycle < 8; ++cycle) {
    // (the connect screen's TCP/IP choice, DoTheTCPThang 0x00703bc0, then Host)
    EXPECT(p->connectInternet("") == 0 && m->connectionType == 1);
    const int32_t asserts = mpAsserts;
    const int32_t result = p->createSession("Game", "Host", 6);
    if (result != 0 || mpAsserts != asserts) break;
    // (without the guard, the fourth: 2700 messages, 260,848 bytes left, and the next one's buffer null)
    EXPECT(linkUpHeap->totalCoreLeft() >= 0x3f000 && m->emptyQueue->count <= 2700);
    ++hosted;
    EXPECT(p->isServer == 1 && p->isHost == 1 && p->serverId == m->localId && p->allPlayerGroup != 0);
    p->leaveSession();
    EXPECT(m->localId == 0 && p->isServer == 0 && p->serverId == 0);
  }
  EXPECT(hosted == 8 && start > 0x1c0000);
  deleteMultiPlayer(p);
  events.MPlayer = nullptr;
}

// N8 (MC1-275): a host and a joining MultiPlayer over loopback (the joiner's address from --join); the host removes the joiner (type 9) and sends it a
// chat line after: the joiner's handleLocalPlayerRemoved (0x00604300) leaves the session once, the message left at the
// head of the application list is not handled again (ProcessMessages ends at once without a local id), the chat after
// it never comes, the host sees the joiner go, and the lost connection's exit deletes MPlayer
// (docs/multiplayer-port.md section 8).
TEST(dpobject_multiplayer_removed_player_leaves_once) {
  MpWorld world;
  static Fixture fs[2];
  static int32_t making = 0;
  static SessionManager* host = nullptr;
  static MultiPlayer* p = nullptr;
  static int32_t removed = 0, chats = 0;
  removed = chats = 0;
  for (int32_t i = 0; i < 2; ++i)
    fs[i].waiting = [i] {
      SessionManager* other = i == 0 ? (p ? managerOf(p) : nullptr) : host;
      if (other && other->directPlay) service(*dpOf(other));
    };
  sessionManagerHooks.createDirectPlay = []() -> IDirectPlay3* { return new DirectPlay3(fs[making].make()); };
  logScreenHooks.destroyMultiplayer = [] { ++removed; };
  multiPlayerHooks.handleAppChat = [](FIDPMessage*, void*) { ++chats; };
  LinkUpGuid app;
  app.data1 = 0x275;
  InitLinkUpHeap();
  sessionManagerMade = 0;
  making = 0;
  host = new SessionManager(app);
  making = 1;
  p = makeMultiPlayer();
  SessionManager* m = managerOf(p);
  making = 0;
  host->ConnectTCP("");
  DPSESSIONDESC2 desc{};
  desc.dwSize = 0x50;
  desc.dwFlags = DPSESSION_KEEPALIVE | DPSESSION_MIGRATEHOST;
  desc.dwMaxPlayers = 6;
  desc.guidApplication = app;
  desc.lpszSessionNameA = "Game";
  FIDPSession hosted(desc);
  EXPECT(host->HostSession(hosted, "Host") == 0);
  const std::string there = at(*dpOf(host));
  auto frame = [&] {
    for (SessionManager* x : {host, m})
      if (x->directPlay) service(*dpOf(x));
    host->ProcessMessages();
    m->ProcessMessages();
  };
  // the connect screen's TCP/IP choice gives no address (ConnectTCP(""), 0x00703bc0): mcg's --join gives it
  making = 1;
  const net::NetStart savedStart = net::netStartOption;
  net::netStartOption.mode = net::NetStart::kJoin;
  net::netStartOption.address = there;
  EXPECT(p->connectInternet("") == 0);
  net::netStartOption = savedStart;
  int32_t joined = -1;
  for (int32_t tries = 0; tries < 40 && joined != 0; ++tries) {
    frame();
    joined = p->joinSession("Game", "Ann");
  }
  EXPECT(joined == 0 && m->localId != 0);  // (the server's id comes with the system information: serverId 0 yet)
  const auto deadline = [](int32_t s) { return std::chrono::steady_clock::now() + std::chrono::seconds(s); };
  auto numbered = [&] {
    for (SessionManager* x : {host, m})
      if (x->x138 == 0 || x->players.count != 2) return false;
    return true;
  };
  for (auto end = deadline(30); !numbered() && std::chrono::steady_clock::now() < end;) frame();
  EXPECT(numbered());
  // the host's type 9 to the joiner, then a chat line (type 0xd)
  uint8_t remove[10] = {9, 0x10};
  host->SendMessageToPlayerGuaranteed(m->localId, remove, 10, 1);
  uint8_t chat[12] = {0xd, 0x10, 0, 0, 0, 0, 0, 0, 'h', 'i', 0};
  host->SendMessageToPlayerGuaranteed(m->localId, chat, 12, 1);
  for (auto end = deadline(30); removed == 0 && std::chrono::steady_clock::now() < end;) frame();
  for (auto end = std::chrono::steady_clock::now() + std::chrono::seconds(2); std::chrono::steady_clock::now() < end;)
    frame();
  EXPECT(removed == 1 && chats == 0);
  EXPECT(m->localId == 0 && m->localPlayer == nullptr && p->localPlayer == -1 && p->serverId == 0);
  EXPECT(LastConnectionType == 1 && events.MPlayer == p);
  for (auto end = deadline(10); host->players.count != 1 && std::chrono::steady_clock::now() < end;) frame();
  EXPECT(host->players.count == 1);
  delete host;
  host = nullptr;
  launchedFromLobby = 0;
  LostConnectionDialogExit();
  EXPECT(events.MPlayer == nullptr && linkUpHeap == nullptr);
  p = nullptr;
}
