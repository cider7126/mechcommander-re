#pragma once
// FIX (A): docs/multiplayer-port.md section 4 (the DirectPlay3 object).
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "LinkUp/dplay.h"
#include "network/transport.h"

class DirectPlayLobby2 : public IDirectPlayLobby2 {
 public:
  int32_t CreateCompoundAddress(const DPCOMPOUNDADDRESSELEMENT* elements, uint32_t count, void* address,
                                uint32_t* size) override;
  int32_t EnumAddress(DPENUMADDRESSCALLBACK callback, const void* address, uint32_t size, void* context) override;
};

class DirectPlay3 : public IDirectPlay3 {
 public:
  using MakeTransport = std::function<std::unique_ptr<net::Transport>(bool hosting)>;
  explicit DirectPlay3(MakeTransport make);
  ~DirectPlay3() override;

  int32_t AddPlayerToGroup(uint32_t group, uint32_t player) override;
  int32_t Close() override;
  int32_t CreateGroup(uint32_t* id, const DPNAME* name, const void* data, uint32_t size, uint32_t flags) override;
  int32_t CreatePlayer(uint32_t* id, const DPNAME* name, void* event, const void* data, uint32_t size,
                       uint32_t flags) override;
  int32_t DeletePlayerFromGroup(uint32_t group, uint32_t player) override;
  int32_t EnumGroupPlayers(uint32_t group, const LinkUpGuid* instance, DPENUMPLAYERSCALLBACK2 callback,
                           void* context, uint32_t flags) override;
  int32_t EnumGroups(const LinkUpGuid* instance, DPENUMPLAYERSCALLBACK2 callback, void* context,
                     uint32_t flags) override;
  int32_t EnumPlayers(const LinkUpGuid* instance, DPENUMPLAYERSCALLBACK2 callback, void* context,
                      uint32_t flags) override;
  int32_t EnumSessions(const DPSESSIONDESC2* desc, uint32_t timeout, DPENUMSESSIONSCALLBACK2 callback,
                       void* context, uint32_t flags) override;
  int32_t Open(const DPSESSIONDESC2* desc, uint32_t flags) override;
  int32_t Receive(uint32_t* idFrom, uint32_t* idTo, uint32_t flags, void* data, uint32_t* dataSize) override;
  int32_t Send(uint32_t from, uint32_t to, uint32_t flags, const void* data, uint32_t size) override;
  int32_t SetGroupData(uint32_t group, const void* data, uint32_t size, uint32_t flags) override;
  int32_t SetSessionDesc(const DPSESSIONDESC2* desc, uint32_t flags) override;
  int32_t EnumConnections(const LinkUpGuid* application, DPENUMCONNECTIONSCALLBACK callback, void* context,
                          uint32_t flags) override;
  int32_t InitializeConnection(const void* connection, uint32_t flags) override;

  net::Transport* transport() { return transport_.get(); }
  net::Transport& link(bool hosting = false);
  static LinkUpGuid instanceFor(const std::string& address);

 private:
  MakeTransport make_;
  std::unique_ptr<net::Transport> transport_;
  bool hosting_ = false;
  bool initialized_ = false;
  std::string address_;
  std::map<std::string, std::string> found_;
  std::map<std::string, uint32_t> counts_;
  std::vector<net::FoundGame> games_;
  net::Packet pending_;
  bool hasPending_ = false;
  uint32_t localId_ = 0;
  int32_t enumMembers(bool groups, uint32_t group, DPENUMPLAYERSCALLBACK2 callback, void* context, uint32_t flags);
  uint32_t systemMessage(const net::Packet& p, uint8_t* out, uint32_t room);
};
