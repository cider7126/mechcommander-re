#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#if defined(_WIN32) && !defined(NOMINMAX)
#define NOMINMAX
#endif
#include <enet/enet.h>

#include "check.h"
#include "frontend/sdl/net_enet.h"

namespace {
using sdlfe::EnetTransport;
using sdlfe::NetOptions;

NetOptions loopback() {
  NetOptions o;
  o.bind = "127.0.0.1";
  o.discovery_port = 0;
  return o;
}
std::string at(const EnetTransport& t) { return "127.0.0.1:" + std::to_string(t.port()); }

struct Machine {
  std::unique_ptr<EnetTransport> t;
  std::vector<net::Packet> got;
  explicit Machine(NetOptions o = loopback()) : t(std::make_unique<EnetTransport>(o)) {}
  void drain() {
    net::Packet p;
    while (t->receive(&p)) got.push_back(std::move(p));
  }
  int events(uint32_t kind, uint32_t id) const {
    int n = 0;
    for (const net::Packet& p : got) n += p.from == 0 && p.sys.kind == kind && p.sys.id == id;
    return n;
  }
  bool has_event(uint32_t kind, uint32_t id) const { return events(kind, id) > 0; }
  int messages_from(uint32_t from, uint8_t type) const {
    int n = 0;
    for (const net::Packet& p : got) n += p.from == from && !p.data.empty() && p.data[0] == type;
    return n;
  }
};
bool pump(std::vector<Machine*> ms, const std::function<bool()>& done) {
  for (int i = 0; i < 300; ++i) {
    for (Machine* m : ms) m->t->service(1), m->drain();
    if (done()) return true;
  }
  return false;
}
std::function<void()> running(std::vector<Machine*> ms) {
  return [ms] {
    for (Machine* m : ms) m->t->service(1), m->drain();
  };
}
net::SessionDesc session(const char* name) {
  net::SessionDesc d;
  d.name = name;
  return d;
}
}

TEST(net_enet_three_machines_join_talk_and_part) {
  Machine a;
  NetOptions o = loopback();
  o.while_waiting = running({&a});
  Machine b(o), c(o);
  EXPECT(a.t->ok() && b.t->ok() && c.t->ok() && a.t->port() != 0 && a.t->port() != b.t->port());
  net::SessionDesc d = session("Loop");
  d.user[2] = 77;
  EXPECT(a.t->host(d) && a.t->create_player("Ann", "Ann the host") == 1 && a.t->is_host(1));
  EXPECT(b.t->join(at(*a.t), ""));
  const net::SessionDesc got = b.t->session_desc();
  EXPECT(got.name == "Loop" && got.user[2] == 77 && got.max_players == net::kMaxPlayers &&
         got.flags == (net::kSessionKeepAlive | net::kSessionMigrateHost));
  std::vector<net::Transport::Member> ps;
  EXPECT(b.t->players(&ps) && ps.size() == 1 && ps[0].id == 1 && ps[0].short_name == "Ann");
  EXPECT(b.t->create_player("Bob", "Bob") == 2 && b.t->is_host(1) && !b.t->is_host(2));
  EXPECT(pump({&a, &b}, [&] { return a.has_event(net::kSysCreatePlayerOrGroup, 2); }));
  EXPECT(!b.has_event(net::kSysCreatePlayerOrGroup, 2));
  EXPECT(c.t->join(at(*a.t), "") && c.t->create_player("Cy", "Cy") == 3);
  EXPECT(pump({&a, &b, &c}, [&] {
    return a.has_event(net::kSysCreatePlayerOrGroup, 3) && b.has_event(net::kSysCreatePlayerOrGroup, 3);
  }));
  const uint8_t hello[8] = {0x1f, 0, 8, 0, 'h', 'i', 0, 0};
  EXPECT(c.t->send(2, hello, 8, true));
  const uint8_t all[4] = {0x14, 0, 4, 0};
  EXPECT(b.t->send(0, all, 4, false));
  EXPECT(pump({&a, &b, &c}, [&] {
    return b.messages_from(3, 0x1f) == 1 && a.messages_from(2, 0x14) == 1 && c.messages_from(2, 0x14) == 1;
  }));
  EXPECT(a.messages_from(3, 0x1f) == 0 && b.messages_from(2, 0x14) == 0);
  for (const net::Packet& p : b.got)
    if (p.from == 3) EXPECT(p.to == 2 && p.data.size() == 8 && std::memcmp(p.data.data(), hello, 8) == 0);
  EXPECT(!b.t->send(2, all, 4, false) && !b.t->send(99, all, 4, false));
  const uint32_t team = b.t->create_group("Red");
  EXPECT(team != 0 && b.t->add_to_group(team, 3) && !b.t->add_to_group(team, 3));
  const uint8_t rec[3] = {7, 8, 9};
  EXPECT(c.t->set_data(false, 3, rec, 3));
  EXPECT(pump({&a, &b, &c}, [&] {
    return a.has_event(net::kSysCreatePlayerOrGroup, team) && c.has_event(net::kSysAddPlayerToGroup, 3) &&
           a.has_event(net::kSysSetPlayerOrGroupData, 3) && b.has_event(net::kSysSetPlayerOrGroupData, 3);
  }));
  EXPECT(!b.has_event(net::kSysCreatePlayerOrGroup, team) && !b.has_event(net::kSysAddPlayerToGroup, 3) &&
         !c.has_event(net::kSysSetPlayerOrGroupData, 3));
  for (const net::Packet& p : a.got)
    if (p.from == 0 && p.sys.kind == net::kSysCreatePlayerOrGroup && p.sys.id == team)
      EXPECT(p.sys.player_type == net::kPlayerTypeGroup && p.sys.short_name == "Red");
  std::vector<uint32_t> members;
  EXPECT(a.t->group_players(team, &members) && members.size() == 1 && members[0] == 3);
  EXPECT(b.t->group_players(team, &members) && members.size() == 1);
  uint8_t buf[4] = {};
  uint32_t size = 2;
  EXPECT(!a.t->get_data(false, 3, buf, &size) && size == 3);
  size = 4;
  EXPECT(a.t->get_data(false, 3, buf, &size) && size == 3 && buf[2] == 9);
  const uint8_t team_chat[4] = {0x1f, 0, 4, 0};
  EXPECT(a.t->send(team, team_chat, 4, true));
  EXPECT(pump({&a, &b, &c}, [&] { return c.messages_from(1, 0x1f) == 1; }));
  EXPECT(b.messages_from(1, 0x1f) == 0);
  EXPECT(b.t->delete_from_group(team, 3) && b.t->destroy_group(team));
  EXPECT(pump({&a, &b, &c}, [&] {
    return a.has_event(net::kSysDeletePlayerFromGroup, 3) && c.has_event(net::kSysDestroyPlayerOrGroup, team);
  }));
  EXPECT(!a.t->group_players(team, &members));
  EXPECT(!b.t->destroy_player(3) && a.t->destroy_player(3));
  EXPECT(pump({&a, &b, &c}, [&] {
    return c.has_event(net::kSysDestroyPlayerOrGroup, 3) && a.has_event(net::kSysDestroyPlayerOrGroup, 3) &&
           b.has_event(net::kSysDestroyPlayerOrGroup, 3);
  }));
}

TEST(net_enet_the_host_leaves_and_another_takes_over) {
  Machine a;
  NetOptions o = loopback();
  o.while_waiting = running({&a});
  Machine b(o), c(o);
  EXPECT(a.t->host(session("Move")) && a.t->create_player("Ann", "Ann") == 1);
  EXPECT(b.t->join(at(*a.t), "") && b.t->create_player("Bob", "Bob") == 2);
  EXPECT(c.t->join(at(*a.t), "") && c.t->create_player("Cy", "Cy") == 3);
  EXPECT(pump({&a, &b, &c}, [&] { return b.has_event(net::kSysCreatePlayerOrGroup, 3); }));
  a.t->close();
  EXPECT(pump({&b, &c}, [&] {
    return b.has_event(net::kSysDestroyPlayerOrGroup, 1) && c.has_event(net::kSysDestroyPlayerOrGroup, 1);
  }));
  EXPECT(b.has_event(net::kSysHost, 0) && !c.has_event(net::kSysHost, 0));
  EXPECT(!b.has_event(net::kSysSessionLost, 0) && !c.has_event(net::kSysSessionLost, 0));
  EXPECT(b.t->is_host(2) && c.t->is_host(2));
  const uint8_t hi[4] = {0x1f, 0, 4, 0};
  EXPECT(c.t->send(2, hi, 4, false) && b.t->send(3, hi, 4, true));
  EXPECT(pump({&b, &c}, [&] { return b.messages_from(3, 0x1f) == 1 && c.messages_from(2, 0x1f) == 1; }));
  net::SessionDesc d = b.t->session_desc();
  d.user[0] = 5;
  EXPECT(b.t->set_session_desc(d) && !c.t->set_session_desc(d));
  EXPECT(pump({&b, &c}, [&] { return c.t->session_desc().user[0] == 5; }));
  NetOptions od = loopback();
  od.while_waiting = running({&b, &c});
  Machine e(od);
  EXPECT(e.t->join(at(*b.t), "") && e.t->create_player("Eve", "Eve") == 4);
  EXPECT(pump({&b, &c, &e}, [&] { return c.has_event(net::kSysCreatePlayerOrGroup, 4); }));
  EXPECT(b.t->destroy_player(4));
  EXPECT(pump({&b, &c, &e}, [&] { return e.has_event(net::kSysDestroyPlayerOrGroup, 4); }));
}

TEST(net_enet_a_joiner_cut_off_loses_the_session) {
  NetOptions oa = loopback();
  oa.timeout_ms = 400;
  Machine a(oa);
  NetOptions ob = loopback();
  ob.timeout_ms = 400;
  ob.while_waiting = running({&a});
  Machine b(ob);
  EXPECT(a.t->host(session("Cut")) && a.t->create_player("Ann", "Ann") == 1);
  EXPECT(b.t->join(at(*a.t), "") && b.t->create_player("Bob", "Bob") == 2);
  EXPECT(pump({&a, &b}, [&] { return a.has_event(net::kSysCreatePlayerOrGroup, 2); }));
  a.t->abandon();
  const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(10);
  while (!b.has_event(net::kSysSessionLost, 0) && std::chrono::steady_clock::now() < until) b.t->service(5), b.drain();
  EXPECT(b.has_event(net::kSysDestroyPlayerOrGroup, 1) && b.has_event(net::kSysSessionLost, 0));
  EXPECT(!b.has_event(net::kSysHost, 0));
  const uint8_t hi[2] = {1, 2};
  EXPECT(!b.t->send(1, hi, 2, false));
  Machine c(oa);
  NetOptions od = ob;
  od.while_waiting = running({&c});
  Machine d(od);
  EXPECT(c.t->host(session("Bye")) && c.t->create_player("Cy", "Cy") == 1);
  EXPECT(d.t->join(at(*c.t), "") && d.t->create_player("Di", "Di") == 2);
  EXPECT(pump({&c, &d}, [&] { return c.has_event(net::kSysCreatePlayerOrGroup, 2); }));
  c.t->close();
  EXPECT(pump({&c, &d}, [&] { return d.has_event(net::kSysHost, 0); }));
  EXPECT(!d.has_event(net::kSysSessionLost, 0) && d.t->is_host(2));
}

TEST(net_enet_session_desc_the_lock_the_password_and_full) {
  Machine a;
  NetOptions o = loopback();
  o.while_waiting = running({&a});
  Machine b(o), c(o), x(o);
  net::SessionDesc d = session("Door");
  d.password = "mech";
  d.max_players = 3;
  EXPECT(a.t->host(d) && a.t->create_player("Ann", "Ann") == 1);
  EXPECT(!b.t->join(at(*a.t), "") && !b.t->join(at(*a.t), "Mech"));
  EXPECT(b.t->join(at(*a.t), "mech") && b.t->create_player("Bob", "Bob") == 2);
  d.user[3] = 1;
  d.flags |= net::kSessionNewPlayersDisabled;
  EXPECT(a.t->set_session_desc(d) && !b.t->set_session_desc(d));
  EXPECT(pump({&a, &b}, [&] { return b.has_event(net::kSysSetSessionDesc, 0); }));
  EXPECT(!a.has_event(net::kSysSetSessionDesc, 0));
  EXPECT(b.t->session_desc().user[3] == 1 && (b.t->session_desc().flags & net::kSessionNewPlayersDisabled));
  for (const net::Packet& p : b.got)
    if (p.from == 0 && p.sys.kind == net::kSysSetSessionDesc) EXPECT(p.sys.desc.name == "Door");
  EXPECT(!c.t->join(at(*a.t), "mech"));
  d.flags &= ~net::kSessionNewPlayersDisabled;
  EXPECT(a.t->set_session_desc(d));
  EXPECT(c.t->join(at(*a.t), "mech") && c.t->create_player("Cy", "Cy") == 3);
  EXPECT(!x.t->join(at(*a.t), "mech"));
  d.max_players = 0;
  EXPECT(!a.t->set_session_desc(d));
  d.max_players = net::kMaxPlayers + 1;
  EXPECT(!a.t->set_session_desc(d));
  Machine y;
  EXPECT(!y.t->host(d));
}

TEST(net_enet_two_joining_at_once_meet) {
  Machine a;
  NetOptions o = loopback();
  o.while_waiting = running({&a});
  Machine b(o), c(o), x(o);
  net::SessionDesc d = session("Race");
  d.max_players = 3;
  EXPECT(a.t->host(d) && a.t->create_player("Ann", "Ann") == 1);
  EXPECT(b.t->join(at(*a.t), "") && c.t->join(at(*a.t), ""));
  EXPECT(b.t->create_player("Bob", "Bob") == 2 && c.t->create_player("Cy", "Cy") == 3);
  EXPECT(pump({&a, &b, &c}, [&] {
    return b.has_event(net::kSysCreatePlayerOrGroup, 3) && c.has_event(net::kSysCreatePlayerOrGroup, 2);
  }));
  std::vector<net::Transport::Member> ps;
  EXPECT(c.t->players(&ps) && ps.size() == 3);
  const uint8_t hi[4] = {0x1f, 0, 4, 0};
  EXPECT(c.t->send(2, hi, 4, true) && b.t->send(3, hi, 4, true));
  EXPECT(pump({&a, &b, &c}, [&] { return b.messages_from(3, 0x1f) == 1 && c.messages_from(2, 0x1f) == 1; }));
  EXPECT(!x.t->join(at(*a.t), ""));
  Machine a2;
  NetOptions o2 = loopback();
  o2.while_waiting = running({&a2});
  Machine p(o2), q(o2);
  d.max_players = 2;
  EXPECT(a2.t->host(d) && a2.t->create_player("Ann", "Ann") == 1);
  EXPECT(p.t->join(at(*a2.t), "") && q.t->join(at(*a2.t), ""));
  EXPECT(p.t->create_player("P", "P") == 2 && q.t->create_player("Q", "Q") == 0);
}

TEST(net_enet_the_loss_and_delay_shim) {
  Machine a;
  EXPECT(a.t->host(session("Shim")) && a.t->create_player("Ann", "Ann") == 1);
  NetOptions lossy = loopback();
  lossy.loss = 1.0;
  lossy.while_waiting = running({&a});
  Machine b(lossy);
  EXPECT(b.t->join(at(*a.t), "") && b.t->create_player("Bob", "Bob") == 2);
  EXPECT(pump({&a, &b}, [&] { return a.has_event(net::kSysCreatePlayerOrGroup, 2); }));
  const uint8_t state[4] = {0x0f, 0, 4, 0}, chat[4] = {0x1f, 0, 4, 0};
  for (int i = 0; i < 5; ++i) EXPECT(a.t->send(2, state, 4, false));
  EXPECT(a.t->send(2, chat, 4, true));
  EXPECT(pump({&a, &b}, [&] { return b.messages_from(1, 0x1f) == 1; }));
  EXPECT(b.messages_from(1, 0x0f) == 0);
  NetOptions slow = loopback();
  slow.delay_ms = 300;
  slow.while_waiting = running({&a});
  Machine c(slow);
  EXPECT(c.t->join(at(*a.t), "") && c.t->create_player("Cy", "Cy") == 3);
  EXPECT(pump({&a, &c}, [&] { return a.has_event(net::kSysCreatePlayerOrGroup, 3); }));
  const auto t0 = std::chrono::steady_clock::now();
  EXPECT(a.t->send(3, state, 4, false));
  EXPECT(pump({&a, &c}, [&] { return c.messages_from(1, 0x0f) == 1; }));
  EXPECT(std::chrono::steady_clock::now() - t0 >= std::chrono::milliseconds(290));
}

TEST(net_enet_forged_frames_are_dropped) {
  Machine a;
  NetOptions o = loopback();
  o.while_waiting = running({&a});
  Machine b(o);
  EXPECT(a.t->host(session("Trust")) && a.t->create_player("Ann", "Ann") == 1);
  EXPECT(b.t->join(at(*a.t), "") && b.t->create_player("Bob", "Bob") == 2);
  ENetAddress any{};
  enet_address_set_host(&any, "127.0.0.1");
  ENetHost* raw = enet_host_create(&any, 4, 2, 0, 0);
  EXPECT(raw != nullptr);
  ENetAddress to{};
  enet_address_set_host(&to, "127.0.0.1");
  to.port = a.t->port();
  ENetPeer* link = enet_host_connect(raw, &to, 2, 0);
  auto put = [&](std::vector<uint8_t> f) {
    enet_peer_send(link, 0, enet_packet_create(f.data(), f.size(), ENET_PACKET_FLAG_RELIABLE));
  };
  auto spin = [&](int ms) {
    for (int i = 0; i < ms; ++i) {
      ENetEvent ev;
      while (enet_host_service(raw, &ev, 0) > 0)
        if (ev.type == ENET_EVENT_TYPE_RECEIVE) enet_packet_destroy(ev.packet);
      a.t->service(1), a.drain(), b.t->service(0), b.drain();
    }
  };
  spin(100);
  EXPECT(link->state == ENET_PEER_STATE_CONNECTED);
  put({2, 1, 0, 0, 0, 0, 0, 0, 0});
  put({4, 1, 0, 0, 0, 'Z', 1, 0, 0, 0, 'Z'});
  spin(100);
  EXPECT(a.has_event(net::kSysCreatePlayerOrGroup, 3));
  put({1, 2, 0, 0, 0, 1, 0, 0, 0, 0x1f, 0});
  put({1, 3, 0, 0, 0, 1, 0, 0, 0, 0x1e, 0});
  put({13});
  put({15, 1, 0, 0, 0, 'X', 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0});
  put({6, 9, 0, 0, 0, 1, 0, 0, 0, 'Y', 1, 0, 0, 0, 'Y', 0, 0, 0, 0, 0, 0});
  put({7, 2, 0, 0, 0});
  put({1, 2, 0, 0, 0, 0});
  spin(150);
  EXPECT(a.messages_from(3, 0x1e) == 1 && a.messages_from(2, 0x1f) == 0);
  EXPECT(a.t->is_host(1) && a.t->session_desc().name == "Trust" && !a.has_event(net::kSysCreatePlayerOrGroup, 9));
  std::vector<net::Transport::Member> ps;
  EXPECT(a.t->players(&ps) && ps.size() == 3);
  const uint8_t hi[4] = {0x1f, 0, 4, 0};
  EXPECT(b.t->send(1, hi, 4, true));
  EXPECT(pump({&a, &b}, [&] { return a.messages_from(2, 0x1f) == 1; }));
  enet_peer_reset(link);
  enet_host_destroy(raw);
}

TEST(net_enet_search_finds_a_host_on_the_lan_and_by_address) {
  NetOptions oa = loopback();
  Machine a(oa);
  net::SessionDesc d = session("Lan game");
  d.password = "pw";
  d.user[0] = 1, d.user[1] = 0x1234;
  EXPECT(a.t->host(d) && a.t->create_player("Ann", "Ann") == 1 && a.t->discovery_port() != 0);
  Machine b;
  b.t->search_port = a.t->discovery_port();
  b.t->lan_address = "127.0.0.1";
  std::vector<net::FoundGame> lan, direct, silent;
  for (int i = 0; i < 200 && lan.empty(); ++i) {
    EXPECT(b.t->find_sessions("", &lan) == net::kOk);
    a.t->service(1);
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
  }
  EXPECT(lan.size() == 1);
  if (!lan.empty())
    EXPECT(lan[0].name == "Lan game" && lan[0].players == 1 && lan[0].max_players == net::kMaxPlayers &&
           lan[0].user[1] == 0x1234 && lan[0].password && lan[0].flags == d.flags && lan[0].address == at(*a.t));
  for (int i = 0; i < 200 && direct.empty(); ++i) {
    EXPECT(b.t->find_sessions(at(*a.t), &direct) == net::kOk);
    a.t->service(1);
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
  }
  EXPECT(direct.size() == 1 && direct[0].name == "Lan game" && direct[0].address == at(*a.t));
  Machine quiet;
  const auto t0 = std::chrono::steady_clock::now();
  for (int i = 0; i < 30; ++i) {
    EXPECT(b.t->find_sessions(at(*quiet.t), &silent) == net::kOk);
    quiet.t->service(1);
  }
  EXPECT(silent.empty());
  EXPECT(std::chrono::steady_clock::now() - t0 < std::chrono::seconds(2));
  EXPECT(b.t->find_sessions("no such host:x", &silent) != net::kOk);
  b.t->stop_search();
}

TEST(net_enet_search_drops_broken_answers) {
  EXPECT(enet_initialize() == 0);
  const ENetSocket fake = enet_socket_create(ENET_SOCKET_TYPE_DATAGRAM);
  EXPECT(fake != ENET_SOCKET_NULL);
  enet_socket_set_option(fake, ENET_SOCKOPT_NONBLOCK, 1);
  ENetAddress a{};
  enet_address_set_host(&a, "127.0.0.1");
  a.port = 0;
  EXPECT(enet_socket_bind(fake, &a) == 0);
  enet_socket_get_address(fake, &a);
  auto frame = [](uint32_t protocol, uint16_t port, const std::string& name, uint32_t players, uint32_t max,
                  size_t cut) {
    std::vector<uint8_t> b = {'M', 'C', 'G', 'R', '!'};
    auto u32 = [&](uint32_t v) {
      for (int i = 0; i < 4; ++i) b.push_back(static_cast<uint8_t>(v >> (8 * i)));
    };
    u32(protocol);
    b.push_back(static_cast<uint8_t>(port)), b.push_back(static_cast<uint8_t>(port >> 8));
    u32(static_cast<uint32_t>(name.size()));
    b.insert(b.end(), name.begin(), name.end());
    u32(players), u32(max), u32(0x44);
    b.push_back(1);
    for (int i = 0; i < 4; ++i) u32(7);
    if (cut) b.resize(b.size() - cut);
    return b;
  };
  const std::string evil = std::string("Good\x01name", 9) + std::string(1, '\0') + std::string(300, 'X');
  const std::vector<std::vector<uint8_t>> answers = {
      frame(1, 40001, "Too many", 7, 6, 0),
      frame(1, 40002, "No limit", 0, 0, 0),
      frame(1, 40003, "Big limit", 1, 7, 0),
      frame(2, 40004, "Other protocol", 1, 6, 0),
      frame(1, 40005, "Cut short", 1, 6, 6),
      frame(1, 0, "No port", 1, 6, 0),
      frame(1, 40007, evil, 2, 6, 0),
  };
  Machine b;
  std::vector<net::FoundGame> got;
  const std::string where = "127.0.0.1:" + std::to_string(a.port);
  for (int i = 0; i < 200; ++i) {
    b.t->find_sessions(where, &got);
    uint8_t buf[256];
    ENetBuffer in{};
    in.data = buf, in.dataLength = sizeof buf;
    ENetAddress from{};
    while (enet_socket_receive(fake, &from, &in, 1) > 0)
      for (const std::vector<uint8_t>& f : answers) {
        ENetBuffer out{};
        out.data = const_cast<uint8_t*>(f.data()), out.dataLength = f.size();
        enet_socket_send(fake, &from, &out, 1);
      }
    if (!got.empty()) break;
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  for (int i = 0; i < 5; ++i) b.t->find_sessions(where, &got), std::this_thread::sleep_for(std::chrono::milliseconds(5));
  EXPECT(got.size() == 1);
  if (!got.empty()) {
    EXPECT(got[0].name == "Good?name" && got[0].players == 2 && got[0].max_players == 6 && got[0].password &&
           got[0].flags == 0x44);
    EXPECT(got[0].address == "127.0.0.1:40007");
  }
  b.t->stop_search();
  enet_socket_destroy(fake);
}

TEST(net_enet_probes_are_padded_and_limited) {
  Machine a;
  net::SessionDesc d = session("");
  d.name = std::string(80, 'N');
  EXPECT(a.t->host(d) && a.t->create_player("Ann", "Ann") == 1);
  EXPECT(enet_initialize() == 0);
  const ENetSocket s = enet_socket_create(ENET_SOCKET_TYPE_DATAGRAM);
  enet_socket_set_option(s, ENET_SOCKOPT_NONBLOCK, 1);
  ENetAddress game{}, lan{};
  enet_address_set_host(&game, "127.0.0.1"), enet_address_set_host(&lan, "127.0.0.1");
  game.port = a.t->port(), lan.port = a.t->discovery_port();
  auto probe = [&](const ENetAddress& to, size_t size) {
    std::vector<uint8_t> f(size, 0);
    std::memcpy(f.data(), "MCGR?", 5);
    ENetBuffer b{};
    b.data = f.data(), b.dataLength = f.size();
    enet_socket_send(s, &to, &b, 1);
  };
  auto answers = [&](int ms, size_t* largest) {
    int n = 0;
    for (int i = 0; i < ms; ++i) {
      a.t->service(1);
      uint8_t buf[512];
      ENetBuffer b{};
      b.data = buf, b.dataLength = sizeof buf;
      ENetAddress from{};
      int k;
      while ((k = enet_socket_receive(s, &from, &b, 1)) > 0) {
        ++n;
        if (largest) *largest = std::max(*largest, static_cast<size_t>(k));
      }
    }
    return n;
  };
  probe(game, 5), probe(lan, 5), probe(game, 127), probe(lan, 127);
  EXPECT(answers(150, nullptr) == 0);
  size_t largest = 0;
  probe(game, 128), probe(lan, 128);
  EXPECT(answers(150, &largest) == 2 && largest <= 128);
  std::this_thread::sleep_for(std::chrono::milliseconds(1100));
  for (int i = 0; i < 20; ++i) probe(game, 128);
  EXPECT(answers(200, nullptr) == 4);
  std::this_thread::sleep_for(std::chrono::milliseconds(1100));
  probe(game, 128);
  EXPECT(answers(150, nullptr) == 1);
  enet_socket_destroy(s);
}

TEST(net_start_parses_host_and_join) {
  auto parse = [](std::vector<const char*> args, net::NetStart* out, std::string* error, std::vector<int>* ours) {
    std::vector<char*> argv;
    for (const char* a : args) argv.push_back(const_cast<char*>(a));
    for (int i = 0; i < static_cast<int>(argv.size());) {
      const int was = i;
      if (net::parseNetStart(static_cast<int>(argv.size()), argv.data(), &i, out, error)) ours->push_back(was);
      else ++i;
    }
  };
  net::NetStart s;
  std::string err;
  std::vector<int> ours;
  parse({"mcg", "--frames", "3", "--join", "10.0.0.2:27940", "--write-dir", "w"}, &s, &err, &ours);
  EXPECT(s.mode == net::NetStart::kJoin && s.address == "10.0.0.2:27940" && err.empty() && ours == std::vector<int>{3});
  s = {}, ours.clear();
  parse({"mcg", "--host"}, &s, &err, &ours);
  EXPECT(s.mode == net::NetStart::kHost && s.address.empty() && err.empty() && ours == std::vector<int>{1});
  s = {}, ours.clear();
  parse({"mcg", "--join"}, &s, &err, &ours);
  EXPECT(s.mode == net::NetStart::kNone && !err.empty());
  s = {}, err.clear(), ours.clear();
  parse({"mcg", "--join", "--host"}, &s, &err, &ours);
  EXPECT(!err.empty() && s.mode == net::NetStart::kHost);
  s = {}, err.clear(), ours.clear();
  parse({"mcg", "--host", "--join", "x"}, &s, &err, &ours);
  EXPECT(!err.empty() && s.mode == net::NetStart::kHost);
  s = {}, err.clear(), ours.clear();
  parse({"mcg", "--hostile", "--join=x"}, &s, &err, &ours);
  EXPECT(s.mode == net::NetStart::kNone && err.empty() && ours.empty());
}
