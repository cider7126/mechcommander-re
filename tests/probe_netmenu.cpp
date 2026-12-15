// MC1-288's probe: the front end's network menus (logistics/logmain.cpp, M1b) against test_logistics_netmenu.py, on the
// world probe_li_run(-1) leaves (Logistics::init).
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <new>
#include <string>
#include <vector>

#include "HonorB.h"
#include "LinkUp/linkup.h"
#include "gui/asystem.h"
#include "gui/events.h"
#include "logistics/logdlg.h"
#include "logistics/loggen.h"
#include "logistics/logistics.h"
#include "logistics/logsession.h"
#include "netsession.h"
#include "network/multplyr.h"

#if defined(_WIN32)
#define PROBE extern "C" __declspec(dllexport)
#else
#define PROBE extern "C" __attribute__((visibility("default")))
#endif

namespace {
std::vector<int32_t> nmLog;
MultiPlayer nmNet;
FIDPSession nmSession;
std::string nmModems[4];
int32_t nmWorld[16];  // 0 modem, 1 ipx, 2 tcp: available; 3 modems; 4 sessionFound; 5 join; 6 create; 7 dial; 8 comport; 9 modem connect; 10 lock

void push(std::initializer_list<int32_t> v) { nmLog.insert(nmLog.end(), v); }

// DoExitToZone1's fake registry: the Zone key, the browser's command, the game's values, and what CreateProcessA answers.
struct ZoneWorld {
  int32_t zone = 0, web = 0, game = 0, launch = 0, error = 0;
  std::string browser;
  std::vector<std::pair<std::string, std::string>> values;
} nmZone;

int32_t sumOf(const char* text) {
  if (text == nullptr) return -1;
  int32_t h = 0;
  for (const unsigned char* c = reinterpret_cast<const unsigned char*>(text); *c != 0; ++c) h = int32_t((int64_t(h) * 31 + *c) & 0x7fffffff);
  return h;
}
struct NmDirectPlay : IDirectPlay3 {
  int32_t Receive(uint32_t*, uint32_t*, uint32_t, void*, uint32_t*) override { return DPERR_NOMESSAGES; }
};

aObject* screenAt(int32_t offset) {
  switch (offset) {
    case 0x4b8: return logFields.sessionScreen;
    case 0x4bc: return logFields.screen4bc;
    case 0x4c0: return logFields.splashA;
    case 0x4c4: return logFields.screen4c4;
    case 0x4c8: return logFields.splashB;
    case 0x4cc: return logFields.mainScreen;
    case 0x4d0: return logFields.screen4d0;
    case 0x4d4: return logFields.fileScreenA;
    default: return nullptr;
  }
}
aObject* elementAt(int32_t offset, int32_t index) {
  GenericScreen* s = static_cast<GenericScreen*>(screenAt(offset));
  return s != nullptr && s->elements != nullptr && index >= 0 && index < s->numElements ? s->elements[index] : nullptr;
}
int32_t where(aObject* screen) {
  if (screen == nullptr) return 0;
  int32_t k = 1;
  for (int32_t off : {0x4b8, 0x4bc, 0x4c0, 0x4c4, 0x4c8, 0x4cc, 0x4d0, 0x4d4}) {
    if (screenAt(off) == screen) return k;
    ++k;
  }
  return 99;
}
int32_t routineId(const void* f) {
  if (f == nullptr) return 0;
  struct Entry { const void* fn; int32_t id; };
  const Entry table[] = {
      {reinterpret_cast<const void*>(&TCPIPXDialogCallback), 1}, {reinterpret_cast<const void*>(&GOCallback), 2},
      {reinterpret_cast<const void*>(&AllGoneCallback), 3}, {reinterpret_cast<const void*>(&CancelToMPlayer), 4},
      {reinterpret_cast<const void*>(&CancelToConnect), 5}, {reinterpret_cast<const void*>(&CancelToLAN), 6},
      {reinterpret_cast<const void*>(&CallDoTheIPXThang), 7}, {reinterpret_cast<const void*>(&CallDoTheTCPThang), 8},
      {reinterpret_cast<const void*>(&CancelDial), 9}, {reinterpret_cast<const void*>(&CancelToSession), 10},
      {reinterpret_cast<const void*>(&MPXCampaignCDTester), 11}, {reinterpret_cast<const void*>(&DoExitToZone), 12},
      {reinterpret_cast<const void*>(&DoExitToMplayer), 13}, {reinterpret_cast<const void*>(&DoExitToZone1), 14},
  };
  for (const Entry& e : table)
    if (e.fn == f) return e.id;
  return 99;
}
}  // namespace

// on: a MultiPlayer with a session manager; the rest of nmWorld is set by probe_nm_set.
PROBE void probe_nm_set(int32_t index, int32_t value) { nmWorld[index] = value; }

PROBE void probe_nm_net(int32_t on, int32_t host, int32_t server, int32_t current, int32_t connection, int32_t players, int32_t types, int32_t maxPlayers, int32_t currentPlayers) {
  events.MPlayer = on != 0 ? static_cast<void*>(&nmNet) : nullptr;
  nmNet.isHost = host;
  testSessionClear();
  for (int32_t k = 0; k < players; ++k) {
    char name[16];
    std::snprintf(name, sizeof name, "P%d", 0x10 + k);
    FIDPPlayer* p = testSessionAdd(uint32_t(0x10 + k * 3), k, name, k == 0);
    p->lastLatency = uint32_t(40 * (k + 1));
  }
  SessionManager& m = testSessionManager();
  static NmDirectPlay dp;
  m.directPlay = &dp;
  nmNet.sessionManager = &m;
  std::memset(&nmSession.desc, 0, sizeof nmSession.desc);
  nmSession.desc.guidInstance.data1 = 0x1234;
  nmSession.desc.dwMaxPlayers = uint32_t(maxPlayers);
  nmSession.desc.dwCurrentPlayers = uint32_t(currentPlayers);
  m.currentSession = current != 0 ? &nmSession : nullptr;
  m.connectionType = connection;
  m.isServer = uint32_t(server);
  m.connectionTypes = uint32_t(types);
  for (int32_t k = 0; k < 4; ++k) nmModems[k] = "Modem " + std::to_string(k);
}

PROBE void probe_nm_hooks() {
  nmLog.clear();
  logNetCalls = LogNetCalls{
      [](SessionManager*) { push({10, nmWorld[0]}); return nmWorld[0]; },
      [](SessionManager*) { push({11, nmWorld[1]}); return nmWorld[1]; },
      [](SessionManager*) { push({12, nmWorld[2]}); return nmWorld[2]; },
      [](SessionManager*) { push({13, nmWorld[3]}); return nmWorld[3]; },
      [](SessionManager*, int32_t index) { push({14, index}); return index >= 0 && index < 4 ? &nmModems[index][0] : static_cast<char*>(nullptr); },
      [](SessionManager*) { push({15}); },
      [](SessionManager*, const char* address) { push({16, sumOf(address)}); },
      [](SessionManager*, const char* phone, const char* modem) { push({17, sumOf(phone), sumOf(modem)}); return nmWorld[9]; },
      [](SessionManager*, uint32_t port, uint32_t baud, uint32_t a, uint32_t b, uint32_t c) {
        push({18, int32_t(port), int32_t(baud), int32_t(a), int32_t(b), int32_t(c)});
        return nmWorld[8];
      },
      [](SessionManager*) { push({19}); return nmWorld[7]; },
      [](SessionManager*) { push({20}); },
      [](SessionManager*) { push({21}); return nmWorld[10]; },
      [](SessionManager* m, FIDPSession*) { push({22}); return &m->players; },
      [](SessionManager*, const LinkUpGuid* guid) {
        if (guid == nullptr) return static_cast<FIDPSession*>(nullptr);
        push({23});
        return nmWorld[4] != 0 ? &nmSession : static_cast<FIDPSession*>(nullptr);
      },
      [](SessionManager*, const LinkUpGuid*, const char* name) { push({24, sumOf(name)}); return nmWorld[5]; },
      [](MultiPlayer*, const char* name, const char* player, int32_t max) { push({25, sumOf(name), sumOf(player), max}); return nmWorld[6]; },
      [](MultiPlayer*, const char* name, const char* player) { push({26, sumOf(name), sumOf(player)}); return nmWorld[5]; },
  };
  logScreenHooks.activateTgaPalette = [](const char*) { push({30}); };
  logMainHooks.internetDisabled = 0;  // FIX (B): the original enables the button
  logMainHooks.killTheGame = [] { push({1}); };
  logMainHooks.leaveSession = [] { push({2}); };
  sessionScreenHooks.sendPing = [](SessionManager*) { push({3}); };
  logNetHooks = LogNetHooks();
  logNetHooks.savePlayerName = [](const char* name) { push({4, sumOf(name)}); };
  logNetHooks.totalPhysical = []() -> uint32_t { return uint32_t(nmWorld[13]); };
  logNetHooks.launchMPlayNow = []() -> int32_t { push({5}); return nmWorld[12]; };
  logNetHooks.registryKeyExists = [](const char*) -> int32_t { return nmZone.zone; };
  logNetHooks.registryEnumValue = [](const char* key, uint32_t index, char* name, uint32_t* nameSize, uint32_t* type, uint8_t* data,
                                     uint32_t* dataSize) -> int32_t {
    const bool web = std::strstr(key, "CLASSES") != nullptr;
    const std::string* text = nullptr;
    const std::string* label = nullptr;
    static const std::string defaultName;
    if (web) {
      if (nmZone.web == 0 || index != 0) return nmZone.web == 0 ? 6 : 259;
      text = &nmZone.browser;
      label = &defaultName;
    } else {
      if (nmZone.game == 0) return 6;
      if (index >= nmZone.values.size()) return 259;
      label = &nmZone.values[index].first;
      text = &nmZone.values[index].second;
    }
    if (text->size() + 1 > *dataSize) return 234;
    if (label->size() + 1 > *nameSize) return 234;
    std::memcpy(name, label->c_str(), label->size() + 1);
    std::memcpy(data, text->c_str(), text->size() + 1);
    *nameSize = uint32_t(label->size());
    *dataSize = uint32_t(text->size() + 1);
    *type = 1;
    return 0;
  };
  logNetHooks.createProcess = [](const char* application, const char* command, uint32_t* error) -> int32_t {
    push({40, sumOf(application), sumOf(command)});
    *error = uint32_t(nmZone.error);
    return nmZone.launch;
  };
  logNetHooks.messageBox = [](const char* text, const char* title) { push({41, sumOf(text), sumOf(title)}); };
  logNetHooks.initWindowMode = []() { push({42}); };
}

PROBE void probe_nm_zone(int32_t zone, int32_t web, int32_t game, int32_t launch, int32_t error, const char* browser, int32_t count,
                         const char* names, const char* values) {
  nmZone.zone = zone;
  nmZone.web = web;
  nmZone.game = game;
  nmZone.launch = launch;
  nmZone.error = error;
  nmZone.browser = browser;
  nmZone.values.clear();
  const char* n = names;
  const char* v = values;
  for (int32_t k = 0; k < count; ++k) {
    nmZone.values.emplace_back(n, v);
    n += std::strlen(n) + 1;
    v += std::strlen(v) + 1;
  }
}

PROBE void probe_nm_session(int32_t maxPlayers, int32_t currentPlayers) {
  nmSession.desc.dwMaxPlayers = uint32_t(maxPlayers);
  nmSession.desc.dwCurrentPlayers = uint32_t(currentPlayers);
}

PROBE void probe_nm_text(int32_t offset, int32_t index, const char* text) {
  lTextObject* t = static_cast<lTextObject*>(elementAt(offset, index));
  if (t != nullptr) std::strcpy(t->buffer, text);
}

PROBE void probe_nm_games(int32_t offset, int32_t index, int32_t games, int32_t selected) {
  GameList* list = static_cast<GameList*>(elementAt(offset, index));
  if (list == nullptr) return;
  list->numGames = games;
  list->selected = selected;
}

PROBE void probe_nm_screen(int32_t offset, int32_t state) {
  logFields.currentScreen = screenAt(offset);
  logFields.screenState = state;
}

// op: 1 void routine a, 2 callback a(b)
PROBE void probe_nm_call(int32_t op, int32_t a, int32_t b) {
  static void (*const routines[])() = {ShowModemScreen, ShowSerialScreen, ShowLANScreen, ShowInternet, CancelToConnect, CancelToLAN,
                                         HostGame, JoinGame, CreateSession, GO, Leave, WaitForCall, GetNumber, Dial, CreateSerialSession,
                                         SerialJoinButtonPressed, CancelToMPlayer, CancelToSession, CancelDial, ShowMultiPlayer,
                                         DoExitToMplayer, DoExitToZone, DoExitToZone1, ConnectScreen};
  if (op == 1) {
    routines[a]();
  } else if (op == 2) {
    switch (a) {
      case 0: TCPIPXDialogCallback(b); break;
      case 1: CallDoTheIPXThang(b); break;
      case 2: CallDoTheTCPThang(b); break;
      case 3: MPXCampaignCDTester(b); break;
      case 4: GOCallback(); break;
      case 5: AllGoneCallback(b); break;
      default: break;
    }
  }
}

PROBE void probe_nm_handler(int32_t which, int32_t offset, int32_t index, int32_t type, int32_t wParam, int32_t key) {
  aEvent event;
  event.type = type;
  event.wParam = uint32_t(wParam);
  event.key = uint8_t(key);
  aObject* object = index < 0 ? screenAt(offset) : elementAt(offset, index);
  if (object == nullptr) return;
  switch (which) {
    case 0: ImageHandleEvent(object, &event); break;
    case 1: ModemListHandleEvent(object, &event); break;
    case 2: PlayerListHandleEvent(object, &event); break;
    case 3: ReadyRoomPlayerListHandleEvent(object, &event); break;
    case 4: LanScreenHandleEvent(object, &event); break;
    case 5: ComPortTextHandleEvent(object, &event); break;
    case 6: SerialScreenHandleEvent(object, &event); break;
    case 7: ModemScreenHandleEvent(object, &event); break;
    default: break;
  }
}

PROBE int32_t probe_nm_log(int32_t* out) {
  const int32_t n = int32_t(nmLog.size());
  for (int32_t k = 0; k < n; ++k) out[k] = nmLog[k];
  nmLog.clear();
  return n;
}

PROBE int32_t probe_nm_dump(int32_t* out) {
  std::vector<int32_t> v;
  v.insert(v.end(), {where(logFields.currentScreen), logFields.screenState, logFields.previousScreenState, NumLANPlayers});
  for (int32_t off : {0x4b8, 0x4bc, 0x4c0, 0x4c4, 0x4c8, 0x4cc, 0x4d0, 0x4d4}) {
    aObject* s = screenAt(off);
    v.push_back(s != nullptr ? s->showing : -1);
  }
  for (ReusableDialog* d : {logFields.reusableDialog, static_cast<ReusableDialog*>(logFields.dialog18ac)}) {
    if (d == nullptr) continue;
    v.insert(v.end(), {routineId(reinterpret_cast<const void*>(d->callbackRoutine)), d->twoButton, d->timeout, d->keepCallback,
                       d->text != nullptr ? sumOf(d->text) : -1, d->showing});
    for (lDialogButton* b : {d->button1, d->button2}) v.push_back(b != nullptr ? routineId(reinterpret_cast<const void*>(b->callback()->execRoutine)) : -1);
  }
  for (auto [offset, index] : {std::pair{0x4c8, 2}, std::pair{0x4c8, 3}, std::pair{0x4c4, 10}, std::pair{0x4c0, 3}}) {
    lScrollTextObject* list = static_cast<lScrollTextObject*>(elementAt(offset, index));
    if (list == nullptr) {
      v.push_back(-9);
      continue;
    }
    v.push_back(list->highlightLine[0]);
    for (int32_t line = 1; line <= 8; ++line) {
      char text[0x100] = {};
      const int32_t got = list->getTextLine(line, text, 0xff);
      v.push_back(got);
      v.push_back(got != 0 ? sumOf(text) : 0);
    }
  }
  for (int32_t k = 0; k < int32_t(v.size()); ++k) out[k] = v[k];
  return int32_t(v.size());
}
