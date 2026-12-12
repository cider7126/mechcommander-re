#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "network/transport.h"

// FIX (A): DirectPlay 3 is gone (docs/multiplayer-port.md section 4).
namespace sdlfe {

constexpr uint16_t kDefaultPort = 27940;
constexpr uint16_t kDiscoveryPort = 27941;

struct NetOptions {
  std::string bind = "0.0.0.0";
  uint16_t port = 0;
  double loss = 0;
  uint32_t delay_ms = 0;
  uint32_t timeout_ms = 0;
  std::function<void()> while_waiting;
  int32_t discovery_port = kDiscoveryPort;
};

class EnetTransport : public net::Transport {
 public:
  explicit EnetTransport(NetOptions o = {});
  ~EnetTransport() override;
  bool ok() const { return host_ != nullptr; }
  void abandon();
  uint16_t port() const;

  bool host(const net::SessionDesc& desc) override;
  bool join(const std::string& address, const std::string& password) override;
  uint32_t create_player(const std::string& short_name, const std::string& long_name) override;
  net::SessionDesc session_desc() const override;
  bool set_session_desc(const net::SessionDesc& desc) override;
  void close() override;
  bool send(uint32_t to, const void* data, size_t size, bool guaranteed) override;
  bool receive(net::Packet* out) override;
  bool is_host(uint32_t id) const override;
  uint32_t create_group(const std::string& name) override;
  bool destroy_group(uint32_t group) override;
  bool add_to_group(uint32_t group, uint32_t player) override;
  bool delete_from_group(uint32_t group, uint32_t player) override;
  bool destroy_player(uint32_t player) override;
  bool players(std::vector<Member>* out) override;
  bool groups(std::vector<Member>* out) override;
  bool group_players(uint32_t group, std::vector<uint32_t>* out) override;
  bool set_data(bool group, uint32_t id, const void* data, uint32_t size) override;
  bool get_data(bool group, uint32_t id, void* data, uint32_t* size) override;
  int32_t find_sessions(const std::string& address, std::vector<net::FoundGame>* out) override;
  void stop_search() override;
  uint16_t search_port = kDiscoveryPort;
  std::string lan_address;
  uint16_t discovery_port() const;

  void service(uint32_t ms = 0);

  struct Impl;

 private:
  std::unique_ptr<Impl> impl_;
  void* host_ = nullptr;
};

}
