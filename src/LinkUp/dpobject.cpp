#include "LinkUp/dpobject.h"

#include <cstring>

#include "LinkUp/linkup.h"

// FIX (A): docs/multiplayer-port.md section 4 (the DirectPlay3 object).

namespace {
void put32(std::vector<uint8_t>& b, uint32_t v) {
  for (int i = 0; i < 4; ++i) b.push_back(uint8_t(v >> (8 * i)));
}
uint32_t get32(const uint8_t* p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24; }

std::string key(const LinkUpGuid& g) { return std::string(reinterpret_cast<const char*>(&g), sizeof g); }

net::SessionDesc toNet(const DPSESSIONDESC2& d) {
  net::SessionDesc n;
  n.name = d.lpszSessionNameA ? d.lpszSessionNameA : "";
  n.password = d.lpszPasswordA ? d.lpszPasswordA : "";
  n.flags = d.dwFlags & ~DPSESSION_PASSWORDREQUIRED;
  n.max_players = d.dwMaxPlayers;
  n.user[0] = d.dwUser1, n.user[1] = d.dwUser2, n.user[2] = d.dwUser3, n.user[3] = d.dwUser4;
  return n;
}

struct Strings {
  uint8_t* base;
  uint32_t room, used;
  const char* add(const std::string& s) {
    const uint32_t n = uint32_t(s.size() + 1);
    const uint32_t at = used;
    used += n;
    if (used > room) return nullptr;
    std::memcpy(base + at, s.c_str(), n);
    return reinterpret_cast<const char*>(base + at);
  }
};
}

int32_t DirectPlayLobby2::CreateCompoundAddress(const DPCOMPOUNDADDRESSELEMENT* elements, uint32_t count,
                                                void* address, uint32_t* size) {
  std::vector<uint8_t> b;
  put32(b, count);
  for (uint32_t i = 0; i < count; ++i) {
    const auto* g = reinterpret_cast<const uint8_t*>(&elements[i].guidDataType);
    b.insert(b.end(), g, g + sizeof(LinkUpGuid));
    put32(b, elements[i].dwDataSize);
    const auto* d = static_cast<const uint8_t*>(elements[i].lpData);
    b.insert(b.end(), d, d + elements[i].dwDataSize);
  }
  const uint32_t room = *size;
  *size = uint32_t(b.size());
  if (!address || room < b.size()) return DPERR_BUFFERTOOSMALL;
  std::memcpy(address, b.data(), b.size());
  return DP_OK;
}

int32_t DirectPlayLobby2::EnumAddress(DPENUMADDRESSCALLBACK callback, const void* address, uint32_t size,
                                      void* context) {
  if (!callback || !address || size < 4) return DPERR_INVALIDPARAMS;
  const auto* p = static_cast<const uint8_t*>(address);
  const uint8_t* end = p + size;
  const uint32_t count = get32(p);
  p += 4;
  for (uint32_t i = 0; i < count; ++i) {
    if (end - p < 20) return DPERR_INVALIDPARAMS;
    LinkUpGuid g;
    std::memcpy(&g, p, sizeof g);
    const uint32_t n = get32(p + sizeof g);
    const uint8_t* d = p + sizeof g + 4;
    if (uint32_t(end - d) < n) return DPERR_INVALIDPARAMS;
    if (!callback(&g, n, d, context)) break;
    p = d + n;
  }
  return DP_OK;
}

DirectPlay3::DirectPlay3(MakeTransport make) : make_(std::move(make)) {}

net::Transport& DirectPlay3::link(bool hosting) {
  if (!transport_ || hosting != hosting_) {
    transport_.reset();
    transport_ = make_(hosting);
    hosting_ = hosting;
  }
  return *transport_;
}

DirectPlay3::~DirectPlay3() {
  if (transport_) transport_->close();
}

LinkUpGuid DirectPlay3::instanceFor(const std::string& address) {
  uint64_t h = 1469598103934665603ull, k = 1099511628211ull;
  LinkUpGuid g;
  uint8_t bytes[16];
  for (int part = 0; part < 2; ++part) {
    for (char c : address) h = (h ^ uint8_t(c)) * k;
    h = (h ^ uint64_t(part + 1)) * k;
    std::memcpy(bytes + 8 * part, &h, 8);
  }
  std::memcpy(&g, bytes, sizeof g);
  return g;
}

int32_t DirectPlay3::EnumConnections(const LinkUpGuid*, DPENUMCONNECTIONSCALLBACK callback, void* context,
                                     uint32_t) {
  DPCOMPOUNDADDRESSELEMENT sp;
  sp.guidDataType = DPAID_ServiceProvider;
  sp.dwDataSize = sizeof(LinkUpGuid);
  sp.lpData = &DPSPGUID_TCPIP;
  DirectPlayLobby2 lobby;
  uint32_t size = 0;
  lobby.CreateCompoundAddress(&sp, 1, nullptr, &size);
  std::vector<uint8_t> address(size);
  lobby.CreateCompoundAddress(&sp, 1, address.data(), &size);
  DPNAME name;
  name.dwSize = sizeof name;
  name.lpszShortNameA = "Internet TCP/IP Connection For DirectPlay";
  name.lpszLongNameA = name.lpszShortNameA;
  callback(&DPSPGUID_TCPIP, address.data(), size, &name, 0, context);
  return DP_OK;
}

int32_t DirectPlay3::InitializeConnection(const void* connection, uint32_t) {
  if (initialized_) return DPERR_ALREADYINITIALIZED;
  const auto* p = static_cast<const uint8_t*>(connection);
  if (!p) return DPERR_INVALIDPARAMS;
  const uint32_t count = get32(p);
  p += 4;
  bool tcp = false;
  std::string address;
  for (uint32_t i = 0; i < count; ++i) {
    LinkUpGuid g;
    std::memcpy(&g, p, sizeof g);
    const uint32_t n = get32(p + sizeof g);
    const uint8_t* d = p + sizeof g + 4;
    if (g == DPAID_ServiceProvider && n == sizeof(LinkUpGuid)) {
      LinkUpGuid sp;
      std::memcpy(&sp, d, sizeof sp);
      tcp = sp == DPSPGUID_TCPIP;
    } else if (g == DPAID_INet && n) {
      address.assign(reinterpret_cast<const char*>(d), strnlen(reinterpret_cast<const char*>(d), n));
    }
    p = d + n;
  }
  if (!tcp) return DPERR_UNSUPPORTED;
  // FIX (A): docs/fixes.md (DirectPlay3::InitializeConnection): --join.
  if (address.empty() && net::netStartOption.mode == net::NetStart::kJoin) address = net::netStartOption.address;
  address_ = address;
  initialized_ = true;
  return DP_OK;
}

int32_t DirectPlay3::EnumSessions(const DPSESSIONDESC2* desc, uint32_t, DPENUMSESSIONSCALLBACK2 callback,
                                  void* context, uint32_t flags) {
  if (!initialized_) return DPERR_UNINITIALIZED;
  if (flags & DPENUMSESSIONS_STOPASYNC) {
    link(hosting_).stop_search();
    return DP_OK;
  }
  const int32_t result = link(hosting_).find_sessions(address_, &games_);
  if (result != net::kOk) return result;
  for (const net::FoundGame& game : games_) {
    const bool full = game.players >= game.max_players || (game.flags & DPSESSION_NEWPLAYERSDISABLED);
    if ((flags & DPENUMSESSIONS_AVAILABLE) && !(flags & DPENUMSESSIONS_ALL) && full) continue;
    if (game.password && !(flags & DPENUMSESSIONS_PASSWORDREQUIRED)) continue;
    DPSESSIONDESC2 d;
    d.dwSize = 0x50;
    d.dwFlags = game.flags | (game.password ? DPSESSION_PASSWORDREQUIRED : 0);
    d.guidInstance = instanceFor(game.address);
    if (desc) d.guidApplication = desc->guidApplication;
    d.dwMaxPlayers = game.max_players;
    d.dwCurrentPlayers = game.players;
    d.lpszSessionNameA = game.name.c_str();
    d.dwUser1 = game.user[0], d.dwUser2 = game.user[1], d.dwUser3 = game.user[2], d.dwUser4 = game.user[3];
    found_[key(d.guidInstance)] = game.address;
    counts_[key(d.guidInstance)] = game.players;
    uint32_t timeout = 0;
    if (!callback(&d, &timeout, 0, context)) return DP_OK;
  }
  uint32_t timeout = 0;
  callback(nullptr, &timeout, DPESC_TIMEDOUT, context);
  return DP_OK;
}

int32_t DirectPlay3::Open(const DPSESSIONDESC2* desc, uint32_t flags) {
  if (!initialized_) return DPERR_UNINITIALIZED;
  if (flags & DPOPEN_CREATE) return link(true).host(toNet(*desc)) ? DP_OK : DPERR_CANTCREATESESSION;
  auto at = found_.find(key(desc->guidInstance));
  if (at == found_.end()) return DPERR_NOSESSIONS;
  link().stop_search();
  return link().join(at->second, desc->lpszPasswordA ? desc->lpszPasswordA : "") ? DP_OK : DPERR_NOCONNECTION;
}

int32_t DirectPlay3::Close() {
  if (transport_) transport_->close();
  hasPending_ = false;
  localId_ = 0;
  return DP_OK;
}

int32_t DirectPlay3::CreatePlayer(uint32_t* id, const DPNAME* name, void*, const void* data, uint32_t size,
                                  uint32_t) {
  const std::string shortName = name && name->lpszShortNameA ? name->lpszShortNameA : "";
  const std::string longName = name && name->lpszLongNameA ? name->lpszLongNameA : "";
  const uint32_t made = link(hosting_).create_player(shortName, longName);
  if (!made) return DPERR_CANTCREATEPLAYER;
  if (data && size) link(hosting_).set_data(false, made, data, size);
  localId_ = made;
  *id = made;
  return DP_OK;
}

int32_t DirectPlay3::CreateGroup(uint32_t* id, const DPNAME* name, const void* data, uint32_t size, uint32_t) {
  std::string text;
  if (name && name->lpszShortNameA) text = name->lpszShortNameA;
  else if (name && name->lpszLongNameA) text = name->lpszLongNameA;
  const uint32_t made = link(hosting_).create_group(text);
  if (!made) return DPERR_CANTCREATEGROUP;
  if (data && size) link(hosting_).set_data(true, made, data, size);
  *id = made;
  return DP_OK;
}

int32_t DirectPlay3::AddPlayerToGroup(uint32_t group, uint32_t player) {
  return link(hosting_).add_to_group(group, player) ? DP_OK : DPERR_INVALIDGROUP;
}

int32_t DirectPlay3::DeletePlayerFromGroup(uint32_t group, uint32_t player) {
  return link(hosting_).delete_from_group(group, player) ? DP_OK : DPERR_INVALIDGROUP;
}

int32_t DirectPlay3::enumMembers(bool groups, uint32_t group, DPENUMPLAYERSCALLBACK2 callback, void* context,
                                 uint32_t) {
  std::vector<net::Transport::Member> members;
  if (groups) {
    if (!link(hosting_).groups(&members)) return DPERR_NOCONNECTION;
  } else {
    if (!link(hosting_).players(&members)) return DPERR_NOCONNECTION;
    if (group) {
      std::vector<uint32_t> ids;
      if (!link(hosting_).group_players(group, &ids)) return DPERR_INVALIDGROUP;
      std::vector<net::Transport::Member> in;
      for (uint32_t id : ids)
        for (const auto& m : members)
          if (m.id == id) in.push_back(m);
      members = in;
    }
  }
  for (const auto& m : members) {
    DPNAME name;
    name.dwSize = sizeof name;
    name.lpszShortNameA = m.short_name.c_str();
    name.lpszLongNameA = m.long_name.c_str();
    if (!callback(m.id, groups ? DPPLAYERTYPE_GROUP : DPPLAYERTYPE_PLAYER, &name, 0, context)) break;
  }
  return DP_OK;
}

int32_t DirectPlay3::EnumPlayers(const LinkUpGuid* instance, DPENUMPLAYERSCALLBACK2 callback, void* context,
                                 uint32_t flags) {
  if (instance && (flags & DPENUMPLAYERS_SESSION)) {
    auto at = counts_.find(key(*instance));
    if (at == counts_.end()) return DPERR_NOSESSIONS;
    for (uint32_t i = 0; i < at->second; ++i) {
      DPNAME name;
      name.dwSize = sizeof name;
      name.lpszShortNameA = name.lpszLongNameA = "";
      if (!callback(i + 1, DPPLAYERTYPE_PLAYER, &name, 0, context)) break;
    }
    return DP_OK;
  }
  return enumMembers(false, 0, callback, context, flags);
}

int32_t DirectPlay3::EnumGroups(const LinkUpGuid*, DPENUMPLAYERSCALLBACK2 callback, void* context, uint32_t flags) {
  return enumMembers(true, 0, callback, context, flags);
}

int32_t DirectPlay3::EnumGroupPlayers(uint32_t group, const LinkUpGuid*, DPENUMPLAYERSCALLBACK2 callback,
                                      void* context, uint32_t flags) {
  return enumMembers(false, group, callback, context, flags);
}

int32_t DirectPlay3::Send(uint32_t, uint32_t to, uint32_t flags, const void* data, uint32_t size) {
  return link(hosting_).send(to, data, size, (flags & DPSEND_GUARANTEED) != 0) ? DP_OK : DPERR_INVALIDPLAYER;
}

int32_t DirectPlay3::SetGroupData(uint32_t group, const void* data, uint32_t size, uint32_t) {
  return link(hosting_).set_data(true, group, data, size) ? DP_OK : DPERR_INVALIDGROUP;
}

int32_t DirectPlay3::SetSessionDesc(const DPSESSIONDESC2* desc, uint32_t) {
  return link(hosting_).set_session_desc(toNet(*desc)) ? DP_OK : static_cast<int32_t>(0x8877000au);
}

uint32_t DirectPlay3::systemMessage(const net::Packet& p, uint8_t* out, uint32_t room) {
  const net::SystemEvent& e = p.sys;
  auto place = [&](auto& message, std::initializer_list<std::pair<const char**, const std::string*>> texts) {
    using M = std::remove_reference_t<decltype(message)>;
    Strings s{out, room, uint32_t(sizeof(M))};
    for (auto& [field, text] : texts) *field = s.add(*text);
    if (s.used <= room) std::memcpy(out, &message, sizeof(M));
    return s.used;
  };
  switch (e.kind) {
    case DPSYS_CREATEPLAYERORGROUP: {
      DPMSG_CREATEPLAYERORGROUP m;
      m.dwType = e.kind, m.dwPlayerType = e.player_type, m.dpId = e.id;
      std::vector<net::Transport::Member> members;
      if (link(hosting_).players(&members)) m.dwCurrentPlayers = uint32_t(members.size());
      m.dpnName.dwSize = sizeof(DPNAME);
      return place(m, {{&m.dpnName.lpszShortNameA, &e.short_name}, {&m.dpnName.lpszLongNameA, &e.long_name}});
    }
    case DPSYS_DESTROYPLAYERORGROUP: {
      DPMSG_DESTROYPLAYERORGROUP m;
      m.dwType = e.kind, m.dwPlayerType = e.player_type, m.dpId = e.id;
      m.dpnName.dwSize = sizeof(DPNAME);
      return place(m, {{&m.dpnName.lpszShortNameA, &e.short_name}, {&m.dpnName.lpszLongNameA, &e.long_name}});
    }
    case DPSYS_ADDPLAYERTOGROUP:
    case DPSYS_DELETEPLAYERFROMGROUP: {
      DPMSG_ADDPLAYERTOGROUP m;
      m.dwType = e.kind, m.dpIdGroup = e.group, m.dpIdPlayer = e.id;
      return place(m, {});
    }
    case DPSYS_SETPLAYERORGROUPDATA: {
      DPMSG_SETPLAYERORGROUPDATA m;
      m.dwType = e.kind, m.dwPlayerType = e.player_type, m.dpId = e.id;
      return place(m, {});
    }
    case DPSYS_SETSESSIONDESC: {
      DPMSG_SETSESSIONDESC m;
      m.dwType = e.kind;
      m.dpDesc.dwSize = 0x50;
      m.dpDesc.dwFlags = e.desc.flags | (e.desc.password.empty() ? 0 : DPSESSION_PASSWORDREQUIRED);
      m.dpDesc.guidApplication = thisAppGUID;
      m.dpDesc.dwMaxPlayers = e.desc.max_players;
      m.dpDesc.dwUser1 = e.desc.user[0], m.dpDesc.dwUser2 = e.desc.user[1];
      m.dpDesc.dwUser3 = e.desc.user[2], m.dpDesc.dwUser4 = e.desc.user[3];
      return place(m, {{&m.dpDesc.lpszSessionNameA, &e.desc.name}, {&m.dpDesc.lpszPasswordA, &e.desc.password}});
    }
    default: {
      DPMSG_GENERIC m;
      m.dwType = e.kind;
      return place(m, {});
    }
  }
}

int32_t DirectPlay3::Receive(uint32_t* idFrom, uint32_t* idTo, uint32_t, void* data, uint32_t* dataSize) {
  if (!hasPending_) {
    if (!link(hosting_).receive(&pending_)) return DPERR_NOMESSAGES;
    hasPending_ = true;
  }
  const uint32_t room = *dataSize;
  uint8_t* out = static_cast<uint8_t*>(data);
  uint32_t need;
  if (pending_.from == DPID_SYSMSG) {
    need = systemMessage(pending_, out, out ? room : 0);
  } else {
    need = uint32_t(pending_.data.size());
    if (out && need <= room) std::memcpy(out, pending_.data.data(), need);
  }
  *dataSize = need;
  if (!out || need > room) return DPERR_BUFFERTOOSMALL;
  *idFrom = pending_.from;
  *idTo = pending_.from == DPID_SYSMSG ? localId_ : pending_.to;
  hasPending_ = false;
  return DP_OK;
}
