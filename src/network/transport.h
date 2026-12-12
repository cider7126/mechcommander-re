#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// FIX (A): DirectPlay 3 is gone (docs/multiplayer-port.md section 4).
namespace net {

constexpr uint32_t kMaxPlayers = 6;  // FIDPSession::FIDPSession 0x0074cf70 (+0x2c)

constexpr uint32_t kSessionNewPlayersDisabled = 0x1;  // LockSession 0x0074fac0
constexpr uint32_t kSessionMigrateHost = 0x4;
constexpr uint32_t kSessionKeepAlive = 0x40;

struct SessionDesc {
  std::string name;
  std::string password;
  uint32_t flags = kSessionKeepAlive | kSessionMigrateHost;
  uint32_t max_players = kMaxPlayers;
  uint32_t user[4] = {};
};

struct FoundGame {
  std::string name;
  uint32_t flags = 0;
  uint32_t max_players = 0, players = 0;
  uint32_t user[4] = {};
  bool password = false;
  std::string address;
};

// HandlePreSystemMessage 0x007556d0, HandlePostSystemMessage 0x00755820.
enum SystemKind : uint32_t {
  kSysCreatePlayerOrGroup = 0x0003,
  kSysDestroyPlayerOrGroup = 0x0005,
  kSysAddPlayerToGroup = 0x0007,
  kSysDeletePlayerFromGroup = 0x0021,
  kSysSessionLost = 0x0031,
  kSysHost = 0x0101,
  kSysSetPlayerOrGroupData = 0x0102,
  kSysSetSessionDesc = 0x0104,
};
constexpr uint32_t kPlayerTypeGroup = 0, kPlayerTypePlayer = 1;

struct SystemEvent {
  uint32_t kind = 0;
  uint32_t player_type = 0;
  uint32_t id = 0;
  uint32_t group = 0;
  std::string short_name, long_name;
  SessionDesc desc;
};

struct Packet {
  uint32_t from = 0;
  uint32_t to = 0;
  std::vector<uint8_t> data;
  SystemEvent sys;
};

constexpr int32_t kOk = 0;
constexpr int32_t kErrGeneric = static_cast<int32_t>(0x80004005u);
constexpr int32_t kErrNoConnection = static_cast<int32_t>(0x887700aau);

class Transport {
 public:
  struct Member {
    uint32_t id = 0;
    std::string short_name, long_name;
  };

  virtual ~Transport() = default;
  virtual bool host(const SessionDesc& desc) = 0;
  virtual bool join(const std::string& address, const std::string& password) = 0;
  virtual uint32_t create_player(const std::string& short_name, const std::string& long_name) = 0;
  virtual SessionDesc session_desc() const = 0;
  virtual bool set_session_desc(const SessionDesc& desc) = 0;
  virtual void close() = 0;
  // SendMessageA 0x00754350
  virtual bool send(uint32_t to, const void* data, size_t size, bool guaranteed) = 0;
  virtual bool receive(Packet* out) = 0;
  virtual bool is_host(uint32_t id) const = 0;
  virtual uint32_t create_group(const std::string& name) = 0;
  virtual bool destroy_group(uint32_t group) = 0;
  virtual bool add_to_group(uint32_t group, uint32_t player) = 0;
  virtual bool delete_from_group(uint32_t group, uint32_t player) = 0;
  virtual bool destroy_player(uint32_t player) = 0;
  virtual bool players(std::vector<Member>* out) = 0;
  virtual bool groups(std::vector<Member>* out) = 0;
  virtual bool group_players(uint32_t group, std::vector<uint32_t>* out) = 0;
  virtual bool set_data(bool group, uint32_t id, const void* data, uint32_t size) = 0;
  virtual bool get_data(bool group, uint32_t id, void* data, uint32_t* size) = 0;
  virtual int32_t find_sessions(const std::string& address, std::vector<FoundGame>* out) = 0;
  virtual void stop_search() = 0;
};

struct NetStart {
  enum Mode { kNone, kHost, kJoin } mode = kNone;
  std::string address;
};
bool parseNetStart(int argc, char** argv, int* i, NetStart* out, std::string* error);
extern NetStart netStartOption;

}
