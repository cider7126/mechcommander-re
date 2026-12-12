#include "frontend/sdl/net_enet.h"

// FIX (A): enet.h brings in <windows.h> on Windows; without NOMINMAX its min/max macros break std::min and std::max.
#if defined(_WIN32) && !defined(NOMINMAX)
#define NOMINMAX
#endif
#include <enet/enet.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <random>

namespace sdlfe {
namespace {

// FIX (A): docs/multiplayer-port.md section 4, the wire.
enum Kind : uint8_t {
  kGame = 1,
  kHello = 2,
  kWelcome = 3,
  kCreate = 4,
  kId = 5,
  kPlayer = 6,
  kMesh = 7,
  kGroupMade = 8, kGroupGone = 9, kGroupAdd = 10, kGroupDel = 11,
  kData = 12,
  kKick = 13,
  kRefused = 14,
  kDesc = 15,
};
constexpr uint32_t kProtocol = 1;
constexpr uint32_t kGoodbye = 1;

struct Writer {
  std::vector<uint8_t> b;
  void u8(uint8_t v) { b.push_back(v); }
  void u16(uint16_t v) { u8(v & 0xff), u8(v >> 8); }
  void u32(uint32_t v) { u16(v & 0xffff), u16(v >> 16); }
  void bytes(const void* p, size_t n) {
    u32(static_cast<uint32_t>(n));
    b.insert(b.end(), static_cast<const uint8_t*>(p), static_cast<const uint8_t*>(p) + n);
  }
  void str(const std::string& s) { bytes(s.data(), s.size()); }
  void desc(const net::SessionDesc& d) {
    str(d.name), str(d.password), u32(d.flags), u32(d.max_players);
    for (uint32_t u : d.user) u32(u);
  }
};
struct Reader {
  const uint8_t* p;
  size_t n, at = 0;
  bool bad = false;
  Reader(const uint8_t* d, size_t size) : p(d), n(size) {}
  bool need(size_t k) {
    if (k > n - std::min(at, n)) bad = true;
    return !bad;
  }
  uint8_t u8() { return need(1) ? p[at++] : 0; }
  uint16_t u16() {
    const uint16_t lo = u8();
    return static_cast<uint16_t>(lo | u8() << 8);
  }
  uint32_t u32() {
    const uint32_t lo = u16();
    return lo | static_cast<uint32_t>(u16()) << 16;
  }
  std::vector<uint8_t> bytes() {
    const uint32_t k = u32();
    if (!need(k)) return {};
    std::vector<uint8_t> v(p + at, p + at + k);
    at += k;
    return v;
  }
  std::string str() {
    const std::vector<uint8_t> v = bytes();
    return std::string(v.begin(), v.end());
  }
  net::SessionDesc desc() {
    net::SessionDesc d;
    d.name = str(), d.password = str(), d.flags = u32(), d.max_players = u32();
    for (uint32_t& u : d.user) u = u32();
    return d;
  }
};

uint32_t now_ms() { return enet_time_get(); }

bool parse_address(const std::string& text, uint16_t default_port, ENetAddress* out) {
  std::string h = text;
  uint16_t port = default_port;
  const size_t colon = text.rfind(':');
  if (colon != std::string::npos) {
    h = text.substr(0, colon);
    const int p = std::atoi(text.c_str() + colon + 1);
    if (p <= 0 || p > 0xffff) return false;
    port = static_cast<uint16_t>(p);
  }
  if (h.empty()) h = "127.0.0.1";
  if (enet_address_set_host(out, h.c_str()) != 0) return false;
  out->port = port;
  return true;
}

std::string address_text(const ENetAddress& a) {
  char ip[64] = {};
  enet_address_get_host_ip(&a, ip, sizeof ip);
  return std::string(ip) + ":" + std::to_string(a.port);
}

// FIX (A): docs/multiplayer-port.md section 4, the search.
constexpr char kAsk[] = "MCGR?";
constexpr char kAnswer[] = "MCGR!";
constexpr size_t kNameMax = 63;
constexpr size_t kAskSize = 128;
constexpr int kAnswersPerSecond = 4;
const uint8_t* ask_frame() {
  static uint8_t f[kAskSize] = {'M', 'C', 'G', 'R', '?'};
  return f;
}
bool is_probe(const uint8_t* d, size_t n) { return n >= 5 && std::memcmp(d, kAsk, 5) == 0; }
bool probe_ok(size_t n) { return n >= kAskSize; }

std::vector<uint8_t> answer_frame(const net::SessionDesc& d, uint32_t players, uint16_t game_port) {
  Writer w;
  w.b.assign(kAnswer, kAnswer + 5);
  w.u32(kProtocol), w.u16(game_port), w.str(d.name.substr(0, kNameMax)), w.u32(players), w.u32(d.max_players),
      w.u32(d.flags), w.u8(d.password.empty() ? 0 : 1);
  for (uint32_t u : d.user) w.u32(u);
  return w.b;
}

bool parse_answer(const uint8_t* d, size_t n, const ENetAddress& from, net::FoundGame* out) {
  if (n < 5 || std::memcmp(d, kAnswer, 5) != 0) return false;
  Reader r(d + 5, n - 5);
  if (r.u32() != kProtocol) return false;
  ENetAddress game = from;
  game.port = r.u16();
  std::string name = r.str();
  out->players = r.u32(), out->max_players = r.u32(), out->flags = r.u32(), out->password = r.u8() != 0;
  for (uint32_t& u : out->user) u = r.u32();
  if (r.bad || game.port == 0) return false;
  if (out->max_players == 0 || out->max_players > net::kMaxPlayers || out->players > out->max_players) return false;
  name = name.substr(0, std::min(name.find('\0'), kNameMax));
  for (char& ch : name)
    if (static_cast<unsigned char>(ch) < 0x20 || ch == 0x7f) ch = '?';
  out->name = name;
  out->address = address_text(game);
  return true;
}

}

struct AnswerLimit {
  struct Window {
    uint32_t start = 0;
    int count = 0;
  };
  std::map<uint32_t, Window> by_host;
  bool allow(const ENetAddress& from) {
    const uint32_t now = now_ms();
    if (by_host.size() > 256)
      for (auto it = by_host.begin(); it != by_host.end();)
        it = static_cast<int32_t>(now - it->second.start) >= 1000 ? by_host.erase(it) : std::next(it);
    Window& w = by_host[from.host];
    if (w.count == 0 || static_cast<int32_t>(now - w.start) >= 1000) w.start = now, w.count = 0;
    return ++w.count <= kAnswersPerSecond;
  }
};

struct EnetTransport::Impl {
  struct Player {
    uint32_t id = 0;
    std::string short_name, long_name;
    ENetPeer* link = nullptr;
    ENetAddress address{};
    bool announced = true;
    std::vector<uint8_t> data;
    std::vector<std::pair<uint8_t, std::vector<uint8_t>>> pending;
  };
  struct Group {
    uint32_t id = 0;
    std::string name;
    std::vector<uint32_t> members;
    std::vector<uint8_t> data;
  };
  struct Held {
    uint32_t due = 0;
    net::Packet p;
  };

  NetOptions o;
  ENetHost* host = nullptr;
  bool opened = false, hosting = false;
  uint32_t local_id = 0, host_id = 0, next_id = 1, groups_made = 0;
  net::SessionDesc desc;
  std::map<uint32_t, Player> players;
  std::vector<Group> groups;
  std::deque<Held> inbox;
  ENetPeer* to_host = nullptr;
  bool welcomed = false, refused = false;
  uint32_t given_id = 0;
  std::mt19937 rng{1999};
  ENetSocket lan = ENET_SOCKET_NULL;
  ENetSocket search = ENET_SOCKET_NULL;
  std::string search_for;
  uint32_t search_sent = 0;
  std::vector<net::FoundGame> found;
  AnswerLimit limit;

  std::vector<uint8_t> answer() const {
    uint32_t n = 0;
    for (const auto& [id, pl] : players) n += pl.announced ? 1 : 0;
    ENetAddress a{};
    if (host) enet_socket_get_address(host->socket, &a);
    return answer_frame(desc, n, a.port);
  }
  void drain(ENetSocket s, bool answer_probes, bool keep_answers);
  void open_lan() {
    if (o.discovery_port < 0 || lan != ENET_SOCKET_NULL) return;
    const ENetSocket s = enet_socket_create(ENET_SOCKET_TYPE_DATAGRAM);
    if (s == ENET_SOCKET_NULL) return;
    enet_socket_set_option(s, ENET_SOCKOPT_NONBLOCK, 1);
    enet_socket_set_option(s, ENET_SOCKOPT_REUSEADDR, 1);
    ENetAddress a{};
    enet_address_set_host(&a, o.bind.c_str());
    a.port = static_cast<uint16_t>(o.discovery_port);
    if (enet_socket_bind(s, &a) == 0) lan = s;
    else enet_socket_destroy(s);
  }

  Group* group(uint32_t id) {
    for (Group& g : groups)
      if (g.id == id) return &g;
    return nullptr;
  }
  Player* by_link(ENetPeer* p) {
    if (!p) return nullptr;
    for (auto& [id, pl] : players)
      if (pl.link == p) return &pl;
    return nullptr;
  }
  bool member(ENetPeer* from) { return !from || by_link(from); }
  bool from_host(ENetPeer* from) {
    const Player* pl = by_link(from);
    return pl && pl->id == host_id;
  }
  bool quiet = false;
  void apply_here(const std::vector<uint8_t>& frame) {
    quiet = true;
    on_frame(nullptr, 0, frame.data(), frame.size());
    quiet = false;
  }
  void event(const net::SystemEvent& e) {
    if (quiet) return;
    net::Packet p;
    p.sys = e;
    hold(std::move(p));
  }
  void hold(net::Packet&& p) { inbox.push_back(Held{now_ms() + o.delay_ms, std::move(p)}); }

  void put(ENetPeer* to, uint8_t channel, const std::vector<uint8_t>& frame) {
    if (!to) return;
    ENetPacket* pk = enet_packet_create(frame.data(), frame.size(),
                                        channel == 0 ? ENET_PACKET_FLAG_RELIABLE : ENET_PACKET_FLAG_UNSEQUENCED);
    if (enet_peer_send(to, channel, pk) != 0) enet_packet_destroy(pk);
  }
  void to_player(Player& pl, uint8_t channel, const std::vector<uint8_t>& frame) {
    if (pl.link && pl.link->state == ENET_PEER_STATE_CONNECTED) put(pl.link, channel, frame);
    else pl.pending.emplace_back(channel, frame);
  }
  void to_everyone(uint8_t channel, const std::vector<uint8_t>& frame) {
    for (auto& [id, pl] : players)
      if (id != local_id) to_player(pl, channel, frame);
  }
  void player_made(const Player& pl) {
    net::SystemEvent e;
    e.kind = net::kSysCreatePlayerOrGroup, e.player_type = net::kPlayerTypePlayer, e.id = pl.id;
    e.short_name = pl.short_name, e.long_name = pl.long_name;
    event(e);
  }
  void refuse(ENetPeer* to) {
    Writer w;
    w.u8(kRefused);
    put(to, 0, w.b);
  }

  void wait() {
    service(o.while_waiting ? 1 : 10);
    if (o.while_waiting) o.while_waiting();
  }
  void on_frame(ENetPeer* from, uint8_t channel, const uint8_t* d, size_t n);
  void on_disconnect(ENetPeer* p, uint32_t why);
  void service(uint32_t ms);
};

namespace {
std::vector<std::pair<ENetHost*, EnetTransport::Impl*>>& intercepts() {
  static std::vector<std::pair<ENetHost*, EnetTransport::Impl*>> v;
  return v;
}
}

EnetTransport::EnetTransport(NetOptions o) : impl_(std::make_unique<Impl>()) {
  static const bool up = enet_initialize() == 0;
  if (!up) return;
  impl_->o = o;
  if (const char* l = std::getenv("MCG_NET_LOSS")) impl_->o.loss = std::atof(l);
  if (const char* d = std::getenv("MCG_NET_DELAY")) impl_->o.delay_ms = static_cast<uint32_t>(std::atoi(d));
  ENetAddress a{};
  if (enet_address_set_host(&a, o.bind.c_str()) != 0) return;
  a.port = o.port;
  impl_->host = enet_host_create(&a, 16, 2, 0, 0);
  host_ = impl_->host;
  if (!impl_->host) return;
  impl_->host->intercept = [](ENetHost* h, ENetEvent*) -> int {
    if (!is_probe(h->receivedData, h->receivedDataLength)) return 0;
    Impl* m = nullptr;
    for (auto& [host, impl] : intercepts())
      if (host == h) m = impl;
    if (m && m->hosting && probe_ok(h->receivedDataLength) && m->limit.allow(h->receivedAddress)) {
      const std::vector<uint8_t> f = m->answer();
      ENetBuffer out{};
      out.data = const_cast<uint8_t*>(f.data()), out.dataLength = f.size();
      enet_socket_send(h->socket, &h->receivedAddress, &out, 1);
    }
    return 1;
  };
  intercepts().emplace_back(impl_->host, impl_.get());
}

void EnetTransport::abandon() {
  if (!impl_->host) return;
  enet_host_destroy(impl_->host);
  impl_->host = nullptr;
  host_ = nullptr;
}

EnetTransport::~EnetTransport() {
  close();
  stop_search();
  auto& ic = intercepts();
  ic.erase(std::remove_if(ic.begin(), ic.end(), [&](const auto& e) { return e.second == impl_.get(); }), ic.end());
  if (impl_->host) {
    enet_host_flush(impl_->host);
    enet_host_destroy(impl_->host);
  }
}

uint16_t EnetTransport::port() const {
  if (!impl_->host) return 0;
  ENetAddress a{};
  enet_socket_get_address(impl_->host->socket, &a);
  return a.port;
}

bool EnetTransport::host(const net::SessionDesc& d) {
  Impl& m = *impl_;
  if (!m.host || m.opened || d.max_players == 0 || d.max_players > net::kMaxPlayers) return false;
  m.opened = m.hosting = true;
  m.desc = d;
  m.desc.name = d.name.substr(0, kNameMax);
  m.next_id = 1;
  m.open_lan();
  return true;
}

bool EnetTransport::join(const std::string& address, const std::string& password) {
  Impl& m = *impl_;
  if (!m.host || m.opened) return false;
  ENetAddress a{};
  if (!parse_address(address, kDefaultPort, &a)) return false;
  m.to_host = enet_host_connect(m.host, &a, 2, 0);
  if (!m.to_host) return false;
  m.welcomed = m.refused = false;
  m.desc.password = password;
  const uint32_t until = now_ms() + 5000;
  while (!m.welcomed && !m.refused && m.to_host && static_cast<int32_t>(until - now_ms()) > 0) m.wait();
  if (!m.welcomed) {
    if (m.to_host) enet_peer_reset(m.to_host);
    m.to_host = nullptr;
    m.players.clear(), m.groups.clear();
    m.desc = {};
    return false;
  }
  m.opened = true;
  return true;
}

uint32_t EnetTransport::create_player(const std::string& s, const std::string& l) {
  Impl& m = *impl_;
  if (!m.opened || m.local_id) return 0;
  if (m.hosting) {
    m.local_id = m.next_id++;
    if (!m.host_id) m.host_id = m.local_id;
  } else {
    Writer w;
    w.u8(kCreate), w.str(s), w.str(l);
    m.put(m.to_host, 0, w.b);
    m.given_id = 0, m.refused = false;
    const uint32_t until = now_ms() + 5000;
    while (!m.given_id && !m.refused && m.to_host && static_cast<int32_t>(until - now_ms()) > 0) m.wait();
    if (!m.given_id) return 0;
    m.local_id = m.given_id;
    for (auto& [id, pl] : m.players)
      if (id != m.local_id && !pl.link) pl.link = enet_host_connect(m.host, &pl.address, 2, 0);
  }
  Impl::Player& me = m.players[m.local_id];
  me.id = m.local_id, me.short_name = s, me.long_name = l;
  return m.local_id;
}

net::SessionDesc EnetTransport::session_desc() const { return impl_->desc; }

bool EnetTransport::is_host(uint32_t id) const { return id && id == impl_->host_id; }

void EnetTransport::close() {
  Impl& m = *impl_;
  if (!m.host) return;
  for (ENetPeer* p = m.host->peers; p < &m.host->peers[m.host->peerCount]; ++p)
    if (p->state != ENET_PEER_STATE_DISCONNECTED) enet_peer_disconnect(p, kGoodbye);
  enet_host_flush(m.host);
  m.players.clear(), m.groups.clear(), m.inbox.clear();
  m.opened = m.hosting = false;
  m.local_id = m.host_id = 0;
  m.desc = {};
  m.to_host = nullptr;
  if (m.lan != ENET_SOCKET_NULL) enet_socket_destroy(m.lan);
  m.lan = ENET_SOCKET_NULL;
}

uint16_t EnetTransport::discovery_port() const {
  ENetAddress a{};
  if (impl_->lan == ENET_SOCKET_NULL || enet_socket_get_address(impl_->lan, &a) != 0) return 0;
  return a.port;
}

void EnetTransport::Impl::drain(ENetSocket s, bool answer_probes, bool keep_answers) {
  for (;;) {
    uint8_t buf[512];
    ENetBuffer b{};
    b.data = buf, b.dataLength = sizeof buf;
    ENetAddress from{};
    const int n = enet_socket_receive(s, &from, &b, 1);
    if (n <= 0) return;
    if (is_probe(buf, static_cast<size_t>(n))) {
      if (!answer_probes || !probe_ok(static_cast<size_t>(n)) || !limit.allow(from)) continue;
      const std::vector<uint8_t> f = answer();
      ENetBuffer out{};
      out.data = const_cast<uint8_t*>(f.data()), out.dataLength = f.size();
      enet_socket_send(s, &from, &out, 1);
      continue;
    }
    net::FoundGame g;
    if (!keep_answers || !parse_answer(buf, static_cast<size_t>(n), from, &g)) continue;
    auto same = std::find_if(found.begin(), found.end(), [&](const net::FoundGame& x) { return x.address == g.address; });
    if (same != found.end()) *same = g;
    else found.push_back(g);
  }
}

int32_t EnetTransport::find_sessions(const std::string& address, std::vector<net::FoundGame>* out) {
  Impl& m = *impl_;
  if (m.search == ENET_SOCKET_NULL || address != m.search_for) {
    stop_search();
    const ENetSocket s = enet_socket_create(ENET_SOCKET_TYPE_DATAGRAM);
    if (s == ENET_SOCKET_NULL) {
      out->clear();
      return net::kErrGeneric;
    }
    enet_socket_set_option(s, ENET_SOCKOPT_NONBLOCK, 1);
    enet_socket_set_option(s, ENET_SOCKOPT_BROADCAST, 1);
    m.search = s, m.search_for = address, m.search_sent = 0, m.found.clear();
  }
  if (m.search_sent == 0 || static_cast<int32_t>(now_ms() - m.search_sent) >= 1000) {
    ENetAddress to{};
    bool ok;
    if (address.empty() && lan_address.empty()) to.host = ENET_HOST_BROADCAST, to.port = search_port, ok = true;
    else if (address.empty()) ok = parse_address(lan_address, search_port, &to);
    else ok = parse_address(address, kDefaultPort, &to);
    if (!ok) {
      out->clear();
      return net::kErrNoConnection;
    }
    ENetBuffer ask{};
    ask.data = const_cast<uint8_t*>(ask_frame()), ask.dataLength = kAskSize;
    enet_socket_send(m.search, &to, &ask, 1);
    m.search_sent = now_ms() | 1;
  }
  m.drain(m.search, false, true);
  *out = m.found;
  return net::kOk;
}

void EnetTransport::stop_search() {
  Impl& m = *impl_;
  if (m.search != ENET_SOCKET_NULL) enet_socket_destroy(m.search);
  m.search = ENET_SOCKET_NULL;
  m.search_for.clear();
  m.found.clear();
}

bool EnetTransport::send(uint32_t to, const void* data, size_t size, bool guaranteed) {
  Impl& m = *impl_;
  if (!m.opened || !m.local_id) return false;
  Writer w;
  w.u8(kGame), w.u32(m.local_id), w.u32(to);
  w.b.insert(w.b.end(), static_cast<const uint8_t*>(data), static_cast<const uint8_t*>(data) + size);
  const uint8_t ch = guaranteed ? 0 : 1;
  if (to == 0) {
    m.to_everyone(ch, w.b);
  } else if (Impl::Group* g = m.group(to)) {
    for (uint32_t pid : g->members)
      if (pid != m.local_id && m.players.count(pid)) m.to_player(m.players[pid], ch, w.b);
  } else if (m.players.count(to) && to != m.local_id) {
    m.to_player(m.players[to], ch, w.b);
  } else {
    return false;
  }
  return true;
}

bool EnetTransport::receive(net::Packet* out) {
  Impl& m = *impl_;
  m.service(0);
  if (m.inbox.empty() || static_cast<int32_t>(m.inbox.front().due - now_ms()) > 0) return false;
  *out = std::move(m.inbox.front().p);
  m.inbox.pop_front();
  return true;
}

void EnetTransport::service(uint32_t ms) { impl_->service(ms); }

void EnetTransport::Impl::service(uint32_t ms) {
  if (!host) return;
  if (lan != ENET_SOCKET_NULL) drain(lan, hosting, false);
  ENetEvent ev;
  bool first = true;
  while (enet_host_service(host, &ev, first ? ms : 0) > 0) {
    first = false;
    switch (ev.type) {
      case ENET_EVENT_TYPE_CONNECT: {
        if (o.timeout_ms) enet_peer_timeout(ev.peer, 0, o.timeout_ms, o.timeout_ms);
        // FIX (A): docs/multiplayer-port.md (N7, the transport).
        enet_peer_throttle_configure(ev.peer, ENET_PEER_PACKET_THROTTLE_INTERVAL, 0, 0);
        if (ev.peer == to_host && !welcomed) {
          Writer w;
          w.u8(kHello), w.u32(kProtocol), w.str(desc.password);
          put(ev.peer, 0, w.b);
        } else if (Player* pl = by_link(ev.peer)) {
          Writer w;
          w.u8(kMesh), w.u32(local_id);
          put(ev.peer, 0, w.b);
          for (auto& [ch, f] : pl->pending) put(ev.peer, ch, f);
          pl->pending.clear();
        }
        break;
      }
      case ENET_EVENT_TYPE_RECEIVE:
        on_frame(ev.peer, ev.channelID, ev.packet->data, ev.packet->dataLength);
        enet_packet_destroy(ev.packet);
        break;
      case ENET_EVENT_TYPE_DISCONNECT:
        on_disconnect(ev.peer, ev.data);
        break;
      default:
        break;
    }
  }
  enet_host_flush(host);
}

// FIX (A): docs/multiplayer-port.md section 4, trust.
void EnetTransport::Impl::on_frame(ENetPeer* from, uint8_t channel, const uint8_t* d, size_t n) {
  if (n < 1) return;
  if (channel == 1 && o.loss > 0 && std::uniform_real_distribution<double>(0, 1)(rng) < o.loss) return;
  Reader r(d, n);
  const uint8_t kind = r.u8();
  switch (kind) {
    case kGame: {
      net::Packet p;
      p.from = r.u32(), p.to = r.u32();
      const Player* sender = by_link(from);
      if (r.bad || !sender || sender->id != p.from) return;
      p.data.assign(d + r.at, d + n);
      hold(std::move(p));
      return;
    }
    case kHello: {
      if (!hosting || !from) return;
      const uint32_t protocol = r.u32();
      const std::string password = r.str();
      if (r.bad || protocol != kProtocol || players.size() >= desc.max_players ||
          (desc.flags & net::kSessionNewPlayersDisabled) || password != desc.password) {
        refuse(from);
        return;
      }
      Writer w;
      w.u8(kWelcome), w.desc(desc), w.u32(host_id);
      w.u32(static_cast<uint32_t>(players.size()));
      for (auto& [id, pl] : players) {
        const ENetAddress a = pl.link ? pl.link->address : ENetAddress{};
        w.u32(id), w.str(pl.short_name), w.str(pl.long_name), w.u32(a.host), w.u16(a.port),
            w.bytes(pl.data.data(), pl.data.size());
      }
      w.u32(static_cast<uint32_t>(groups.size()));
      for (const Group& g : groups) {
        w.u32(g.id), w.str(g.name), w.bytes(g.data.data(), g.data.size());
        w.u32(static_cast<uint32_t>(g.members.size()));
        for (uint32_t mid : g.members) w.u32(mid);
      }
      put(from, 0, w.b);
      return;
    }
    case kWelcome: {
      if (!from || from != to_host || welcomed) return;
      const net::SessionDesc got = r.desc();
      host_id = r.u32();
      const uint32_t np = r.u32();
      for (uint32_t i = 0; i < np && !r.bad; ++i) {
        Player pl;
        pl.id = r.u32(), pl.short_name = r.str(), pl.long_name = r.str();
        pl.address.host = r.u32(), pl.address.port = r.u16();
        pl.data = r.bytes();
        if (pl.id == host_id) pl.link = to_host;
        players[pl.id] = pl;
      }
      const uint32_t ng = r.u32();
      for (uint32_t i = 0; i < ng && !r.bad; ++i) {
        Group g;
        g.id = r.u32(), g.name = r.str(), g.data = r.bytes();
        const uint32_t k = r.u32();
        for (uint32_t j = 0; j < k && !r.bad; ++j) g.members.push_back(r.u32());
        groups.push_back(g);
      }
      if (r.bad || !players.count(host_id)) {
        players.clear(), groups.clear();
        refused = true;
        return;
      }
      desc = got;
      welcomed = true;
      return;
    }
    case kRefused:
      if (from && from == to_host) refused = true;
      return;
    case kCreate: {
      if (!hosting || !from || by_link(from)) return;
      Player pl;
      pl.short_name = r.str(), pl.long_name = r.str();
      if (r.bad) return;
      if (players.size() >= desc.max_players) {
        refuse(from);
        return;
      }
      pl.id = next_id++, pl.link = from, pl.address = from->address;
      players[pl.id] = pl;
      Writer id;
      id.u8(kId), id.u32(pl.id), id.u32(static_cast<uint32_t>(players.size() - 1));
      for (auto& [oid, op] : players) {
        if (oid == pl.id) continue;
        const ENetAddress oa = op.link ? op.link->address : ENetAddress{};
        id.u32(oid), id.str(op.short_name), id.str(op.long_name), id.u32(oa.host), id.u16(oa.port);
      }
      put(from, 0, id.b);
      Writer told;
      told.u8(kPlayer), told.u32(pl.id), told.str(pl.short_name), told.str(pl.long_name),
          told.u32(from->address.host), told.u16(from->address.port);
      for (auto& [oid, op] : players)
        if (oid != local_id && oid != pl.id) to_player(op, 0, told.b);
      player_made(pl);
      return;
    }
    case kId: {
      if (!from || from != to_host) return;
      const uint32_t id = r.u32(), count = r.u32();
      for (uint32_t i = 0; i < count && !r.bad; ++i) {
        Player pl;
        pl.id = r.u32(), pl.short_name = r.str(), pl.long_name = r.str();
        pl.address.host = r.u32(), pl.address.port = r.u16();
        if (r.bad || players.count(pl.id)) continue;
        players[pl.id] = pl;
        player_made(pl);
      }
      if (!r.bad && id) given_id = id;
      return;
    }
    case kPlayer: {
      if (!from_host(from)) return;
      Player pl;
      pl.id = r.u32(), pl.short_name = r.str(), pl.long_name = r.str();
      pl.address.host = r.u32(), pl.address.port = r.u16();
      if (r.bad || !pl.id) return;
      if (players.count(pl.id)) {
        Player& was = players[pl.id];
        if (was.announced) return;
        was.short_name = pl.short_name, was.long_name = pl.long_name, was.address = pl.address, was.announced = true;
      } else {
        players[pl.id] = pl;
      }
      player_made(players[pl.id]);
      return;
    }
    case kMesh: {
      const uint32_t id = r.u32();
      if (r.bad || !id || !from || id == local_id) return;
      if (players.count(id) && players[id].link && players[id].link != from) return;
      if (!players.count(id)) {
        Player ph;
        ph.id = id, ph.announced = false;
        players[id] = ph;
      }
      Player& pl = players[id];
      pl.link = from;
      for (auto& [ch, f] : pl.pending) put(from, ch, f);
      pl.pending.clear();
      return;
    }
    case kGroupMade: {
      if (!member(from)) return;
      Group g;
      g.id = r.u32(), g.name = r.str();
      if (r.bad || !g.id || group(g.id) || players.count(g.id)) return;
      groups.push_back(g);
      net::SystemEvent e;
      e.kind = net::kSysCreatePlayerOrGroup, e.player_type = net::kPlayerTypeGroup, e.id = g.id;
      e.short_name = e.long_name = g.name;
      event(e);
      return;
    }
    case kGroupGone: {
      if (!member(from)) return;
      const uint32_t id = r.u32();
      if (r.bad || !group(id)) return;
      groups.erase(std::remove_if(groups.begin(), groups.end(), [&](const Group& g) { return g.id == id; }),
                   groups.end());
      net::SystemEvent e;
      e.kind = net::kSysDestroyPlayerOrGroup, e.player_type = net::kPlayerTypeGroup, e.id = id;
      event(e);
      return;
    }
    case kGroupAdd:
    case kGroupDel: {
      if (!member(from)) return;
      const uint32_t gid = r.u32(), pid = r.u32();
      Group* g = group(gid);
      if (r.bad || !g) return;
      auto it = std::find(g->members.begin(), g->members.end(), pid);
      if (kind == kGroupAdd && it != g->members.end()) return;
      if (kind == kGroupDel && it == g->members.end()) return;
      if (kind == kGroupAdd) g->members.push_back(pid);
      else g->members.erase(it);
      net::SystemEvent e;
      e.kind = kind == kGroupAdd ? net::kSysAddPlayerToGroup : net::kSysDeletePlayerFromGroup;
      e.group = gid, e.id = pid;
      event(e);
      return;
    }
    case kData: {
      if (!member(from)) return;
      const bool is_group = r.u8() != 0;
      const uint32_t id = r.u32();
      std::vector<uint8_t> v = r.bytes();
      if (r.bad) return;
      if (is_group) {
        Group* g = group(id);
        if (!g) return;
        g->data = std::move(v);
      } else {
        if (!players.count(id)) return;
        players[id].data = std::move(v);
      }
      net::SystemEvent e;
      e.kind = net::kSysSetPlayerOrGroupData;
      e.player_type = is_group ? net::kPlayerTypeGroup : net::kPlayerTypePlayer, e.id = id;
      event(e);
      return;
    }
    case kDesc: {
      if (!from_host(from)) return;
      const net::SessionDesc got = r.desc();
      if (r.bad || got.max_players == 0 || got.max_players > net::kMaxPlayers) return;
      desc = got;
      net::SystemEvent e;
      e.kind = net::kSysSetSessionDesc, e.desc = got;
      event(e);
      return;
    }
    case kKick: {
      if (!from_host(from)) return;
      const uint32_t was = local_id;
      for (ENetPeer* p = host->peers; p < &host->peers[host->peerCount]; ++p)
        if (p->state != ENET_PEER_STATE_DISCONNECTED) enet_peer_disconnect_later(p, 0);
      players.clear(), groups.clear();
      opened = hosting = false;
      local_id = host_id = 0;
      to_host = nullptr;
      net::SystemEvent e;
      e.kind = net::kSysDestroyPlayerOrGroup, e.player_type = net::kPlayerTypePlayer, e.id = was;
      event(e);
      return;
    }
    default:
      return;
  }
}

// FIX (A): docs/multiplayer-port.md section 4, the host leaving.
void EnetTransport::Impl::on_disconnect(ENetPeer* p, uint32_t why) {
  if (p == to_host && !welcomed) {
    to_host = nullptr;
    return;
  }
  Player* pl = by_link(p);
  if (!pl) return;
  const uint32_t gone = pl->id;
  const bool announced = pl->announced;
  players.erase(gone);
  for (Group& g : groups) g.members.erase(std::remove(g.members.begin(), g.members.end(), gone), g.members.end());
  if (p == to_host) to_host = nullptr;
  if (announced) {
    net::SystemEvent e;
    e.kind = net::kSysDestroyPlayerOrGroup, e.player_type = net::kPlayerTypePlayer, e.id = gone;
    event(e);
  }
  bool others = false;
  for (auto& [id, q] : players) others = others || (id != local_id && q.announced);
  if (why != kGoodbye && !hosting && opened && local_id && !others) {
    players.clear(), groups.clear();
    opened = false;
    local_id = host_id = 0;
    to_host = nullptr;
    desc = {};
    net::SystemEvent lost;
    lost.kind = net::kSysSessionLost;
    event(lost);
    return;
  }
  if (gone == host_id && opened && local_id) {
    uint32_t lowest = local_id;
    for (auto& [id, q] : players)
      if (q.announced) lowest = std::min(lowest, id);
    host_id = lowest;
    if (lowest == local_id) {
      hosting = true;
      for (auto& [id, q] : players) next_id = std::max(next_id, id + 1);
      open_lan();
      net::SystemEvent h;
      h.kind = net::kSysHost;
      event(h);
    }
  }
}

uint32_t EnetTransport::create_group(const std::string& name) {
  Impl& m = *impl_;
  if (!m.local_id) return 0;
  Impl::Group g;
  g.id = 0x10000u * m.local_id + ++m.groups_made;
  g.name = name;
  Writer w;
  w.u8(kGroupMade), w.u32(g.id), w.str(name);
  m.to_everyone(0, w.b);
  m.apply_here(w.b);
  return g.id;
}

bool EnetTransport::destroy_group(uint32_t gid) {
  Impl& m = *impl_;
  if (!m.local_id || !m.group(gid)) return false;
  Writer w;
  w.u8(kGroupGone), w.u32(gid);
  m.to_everyone(0, w.b);
  m.apply_here(w.b);
  return true;
}

bool EnetTransport::add_to_group(uint32_t gid, uint32_t pid) {
  Impl& m = *impl_;
  Impl::Group* g = m.group(gid);
  if (!m.local_id || !g || !m.players.count(pid) ||
      std::find(g->members.begin(), g->members.end(), pid) != g->members.end())
    return false;
  Writer w;
  w.u8(kGroupAdd), w.u32(gid), w.u32(pid);
  m.to_everyone(0, w.b);
  m.apply_here(w.b);
  return true;
}

bool EnetTransport::delete_from_group(uint32_t gid, uint32_t pid) {
  Impl& m = *impl_;
  Impl::Group* g = m.group(gid);
  if (!m.local_id || !g || std::find(g->members.begin(), g->members.end(), pid) == g->members.end()) return false;
  Writer w;
  w.u8(kGroupDel), w.u32(gid), w.u32(pid);
  m.to_everyone(0, w.b);
  m.apply_here(w.b);
  return true;
}

bool EnetTransport::destroy_player(uint32_t pid) {
  Impl& m = *impl_;
  if (!m.local_id) return false;
  if (pid == m.local_id) {
    close();
    return true;
  }
  if (!m.hosting || !m.players.count(pid) || !m.players[pid].link) return false;
  Writer w;
  w.u8(kKick);
  m.put(m.players[pid].link, 0, w.b);
  return true;
}

bool EnetTransport::players(std::vector<Member>* out) {
  out->clear();
  for (auto& [id, pl] : impl_->players)
    if (pl.announced) out->push_back(Member{id, pl.short_name, pl.long_name});
  return impl_->opened;
}

bool EnetTransport::groups(std::vector<Member>* out) {
  out->clear();
  for (const Impl::Group& g : impl_->groups) out->push_back(Member{g.id, g.name, g.name});
  return impl_->opened;
}

bool EnetTransport::group_players(uint32_t gid, std::vector<uint32_t>* out) {
  out->clear();
  const Impl::Group* g = impl_->group(gid);
  if (!g) return false;
  *out = g->members;
  return true;
}

bool EnetTransport::set_data(bool is_group, uint32_t id, const void* data, uint32_t size) {
  Impl& m = *impl_;
  const bool known = is_group ? m.group(id) != nullptr : m.players.count(id) != 0;
  if (!m.local_id || !known) return false;
  Writer w;
  w.u8(kData), w.u8(is_group ? 1 : 0), w.u32(id), w.bytes(data, size);
  m.to_everyone(0, w.b);
  m.apply_here(w.b);
  return true;
}

bool EnetTransport::get_data(bool is_group, uint32_t id, void* data, uint32_t* size) {
  Impl& m = *impl_;
  const std::vector<uint8_t>* from = nullptr;
  if (is_group) {
    if (Impl::Group* g = m.group(id)) from = &g->data;
  } else if (m.players.count(id)) {
    from = &m.players[id].data;
  }
  if (!from) {
    *size = 0;
    return false;
  }
  const uint32_t have = *size;
  *size = static_cast<uint32_t>(from->size());
  if (!data || have < from->size()) return false;
  if (!from->empty()) std::memcpy(data, from->data(), from->size());
  return true;
}

bool EnetTransport::set_session_desc(const net::SessionDesc& d) {
  Impl& m = *impl_;
  if (!m.hosting || !m.local_id || d.max_players == 0 || d.max_players > net::kMaxPlayers) return false;
  m.desc = d;
  m.desc.name = d.name.substr(0, kNameMax);
  Writer w;
  w.u8(kDesc), w.desc(m.desc);
  m.to_everyone(0, w.b);
  return true;
}

}
