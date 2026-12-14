// MC1-219's probe: the script debugger's event routine (HonorB.cpp ABLDebuggerEventRoutine) against
// test_abl_debug_callback.py.
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "HonorB.h"
#include "LinkUp/session.h"
#include "LinkUp/sessionmanager.h"
#include "Object/gameobj.h"
#include "Object/warrior.h"
#include "abl/abldbug.h"
#include "gui/atextbox.h"
#include "gui/events.h"
#include "mission/scenario.h"
#include "network/multplyr.h"

#if defined(_WIN32)
#define PROBE extern "C" __declspec(dllexport)
#else
#define PROBE extern "C" __attribute__((visibility("default")))
#endif

namespace {
std::vector<int32_t> dcLog;
Debugger dcDebugger;
Scenario* dcScenario = nullptr;
std::vector<MechWarrior*> dcWarriors;
std::vector<GameObject*> dcObjects;
SessionManager* dcManager = nullptr;
FLinkedList<FIDPSession> dcSessions;
FLink<FIDPSession>* dcLink = nullptr;
FIDPSession* dcSession = nullptr;
char* dcPlayer = nullptr;
int32_t dcConnect = 0;
bool dcManagerMade = false;

int32_t sumOf(const char* text) {
  int32_t h = 0;
  if (text != nullptr)
    for (; *text != 0; ++text) h = int32_t((int64_t(h) * 31 + uint8_t(*text)) & 0x7fffffff);
  return h;
}

void put(std::initializer_list<int32_t> values) { dcLog.insert(dcLog.end(), values); }

void printed(char* s) { put({17, sumOf(s)}); }

int32_t offsetIn(const char* base, const char* at) { return at == nullptr ? -1 : int32_t(at - base); }
const char* dcText = nullptr;
}  // namespace

// world: see test_abl_debug_callback.py (World.words); module: the debugger's module (an ABL address, id written).
// text: the input line's bytes (NUL-terminated). out: the log, then the state compared; the count is returned.
PROBE int32_t probe_dc_run(const int32_t* w, uint32_t module, const char* text, int32_t* out) {
  dcLog.clear();
  dcDebugger = Debugger{};
  dcDebugger.init(printed, 0);
  dcDebugger.debugModule = module;
  debugger = w[0] != 0 ? &dcDebugger : nullptr;
  ABLDebuggerPending = w[1];
  const int32_t numWarriors = w[4];
  for (MechWarrior* p : dcWarriors) std::free(p);
  for (GameObject* o : dcObjects) std::free(o);
  dcWarriors.assign(size_t(numWarriors) + 1, nullptr);
  dcObjects.clear();
  auto object = [&](int32_t partId) -> GameObject* {
    if (partId < 0) return nullptr;
    auto* o = static_cast<GameObject*>(std::calloc(1, sizeof(GameObject)));
    o->partId = partId;
    dcObjects.push_back(o);
    return o;
  };
  for (int32_t k = 1; k <= numWarriors; ++k) {
    const int32_t* v = w + 16 + 8 * (k - 1);
    if (v[0] == 0) continue;
    auto* p = static_cast<MechWarrior*>(std::calloc(1, sizeof(MechWarrior)));
    p->curTacOrder.code = v[1];
    p->curTacOrder.target = object(v[2]);
    p->targetObject = object(v[3]);
    p->curTacOrder.wayPoints[0] = vector_3d{float(v[4]), float(v[5]), float(v[6])};
    p->debugFlag = v[7];
    dcWarriors[size_t(k)] = p;
  }
  if (dcScenario == nullptr) dcScenario = static_cast<Scenario*>(std::calloc(1, sizeof(Scenario)));
  dcScenario->module = w[2];
  dcScenario->numWarriors = numWarriors;
  dcScenario->warriors = dcWarriors.data();
  events.scenario = w[3] != 0 ? dcScenario : nullptr;
  if (dcManager == nullptr) dcManager = static_cast<SessionManager*>(std::calloc(1, sizeof(SessionManager)));
  dcManager->connectionType = w[8];
  dcManager->isServer = uint32_t(w[9]);
  dcManagerMade = w[7] != 0;
  delete dcLink;
  delete dcSession;
  dcLink = nullptr;
  dcSession = nullptr;
  dcSessions = FLinkedList<FIDPSession>();
  dcSession = new FIDPSession;
  for (int32_t k = 0; k < 16; ++k) reinterpret_cast<uint8_t*>(&dcSession->desc.guidInstance)[k] = uint8_t(0x30 + 7 * k);
  if (w[11] == 0) {
    dcLink = new FLink<FIDPSession>(dcSession);
    dcSessions.head = dcLink;
  }
  dcSessions.count = w[10];
  if (dcPlayer == nullptr) dcPlayer = static_cast<char*>(std::calloc(1, 0x2458));
  events.MPlayer = w[12] != 0 ? dcPlayer : nullptr;
  dcConnect = w[13];

  AblDebuggerHooks& h = ablDebuggerHooks;
  h.processCommand = [](int32_t command, char* t, int32_t number, AblAddr m) {
    put({1, command, offsetIn(dcText, t), sumOf(t), number, int32_t(m)});
  };
  h.debugMode = []() { put({2}); };
  h.globalManager = []() -> SessionManager* {
    put({3});
    return dcManagerMade ? dcManager : nullptr;
  };
  h.startGame = [](SessionManager*) { put({4}); };
  h.hostSession = [](SessionManager*, FIDPSession& s, const char* name) {
    put({5, sumOf(s.name), int32_t(s.desc.dwMaxPlayers), sumOf(name)});
  };
  h.getSessions = [](SessionManager*) -> FLinkedList<FIDPSession>* {
    put({6});
    return &dcSessions;
  };
  h.joinSession = [](SessionManager*, const LinkUpGuid* guid, const char* name) {
    int32_t s = 0;
    for (int32_t k = 0; k < 16; ++k) s = s * 31 + reinterpret_cast<const uint8_t*>(guid)[k];
    put({7, s, sumOf(name)});
  };
  h.connectTCP = [](SessionManager*, const char* address) { put({8, sumOf(address)}); };
  h.processSystemMessages = [](SessionManager*) { put({9}); };
  h.initLinkUpHeap = []() { put({10}); };
  h.newManager = []() -> SessionManager* {
    put({11});
    return dcManager;
  };
  h.newPlayer = []() -> MultiPlayer* {
    put({12});
    events.MPlayer = dcPlayer;
    return static_cast<MultiPlayer*>(static_cast<void*>(dcPlayer));
  };
  h.connectIPX = [](MultiPlayer*) -> int32_t {
    put({13});
    return dcConnect;
  };
  multiPlayerHooks.sendChat = [](MultiPlayer*, uint32_t to, const char* t) {
    put({14, int32_t(to), offsetIn(dcText, t), sumOf(t)});
  };
  multiPlayerHooks.deleteMultiPlayer = [](MultiPlayer*) { put({15}); };

  const size_t size = sizeof(aTextObject);
  auto* input = static_cast<aTextObject*>(std::calloc(1, size));
  std::strncpy(input->text, text, 0xfe);
  input->length = 77;
  dcText = input->text;
  aEvent event{};
  event.type = w[14];
  event.key = uint8_t(w[15]);
  ABLDebuggerEventRoutine(input, &event);
  int32_t n = int32_t(dcLog.size());
  std::memcpy(out, dcLog.data(), size_t(n) * 4);
  out[n++] = input->length;
  out[n++] = input->text[0];
  out[n++] = events.MPlayer != nullptr;
  out[n++] = ABLDebuggerPending;
  out[n++] = dcSessions.current != nullptr;
  for (int32_t k = 1; k <= numWarriors; ++k) out[n++] = dcWarriors[size_t(k)] != nullptr ? dcWarriors[size_t(k)]->debugFlag : -1;
  std::free(input);
  events.MPlayer = nullptr;
  return n;
}
