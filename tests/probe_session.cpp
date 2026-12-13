// MC1-286's probe: the lobby screen (logistics/logsession.cpp: SessionScreen's init, destroy, draw, handleEvent and
// activate) against test_logistics_session.py.
#include <cstdint>
#include <cstring>
#include <new>
#include <string>
#include <vector>

#include "HonorB.h"
#include "LinkUp/linkup.h"
#include "gui/asystem.h"
#include "gui/atimer.h"
#include "gui/events.h"
#include "logistics/logbri.h"
#include "logistics/loggen.h"
#include "logistics/logistics.h"
#include "logistics/logsession.h"
#include "logistics/ticker.h"
#include "mission/mission.h"
#include "netsession.h"
#include "logistics/logdlg.h"
#include "network/multplyr.h"

#define PROBE extern "C" __attribute__((visibility("default")))

namespace {
std::vector<int32_t> ssLog;
SessionScreen* ssScreen = nullptr;
lObject* ssWindow = nullptr;
MultiPlayer ssNet;
uint32_t ssClock = 0;
int32_t ssGroupIds[2] = {0x31, 0x32};
FIDPSession ssSession;
std::string ssMission, ssPlayers;

void push(std::initializer_list<int32_t> v) { ssLog.insert(ssLog.end(), v); }
struct SsDirectPlay : IDirectPlay3 {
  int32_t Receive(uint32_t*, uint32_t*, uint32_t, void*, uint32_t*) override { return DPERR_NOMESSAGES; }
  int32_t AddPlayerToGroup(uint32_t g, uint32_t p) override { push({92, 3, int32_t(g), int32_t(p)}); return 0; }
  int32_t DeletePlayerFromGroup(uint32_t g, uint32_t p) override { push({92, 7, int32_t(g), int32_t(p)}); return 0; }
};

int32_t sumOf(const uint8_t* data, int32_t n) {
  int32_t h = 0;
  for (int32_t k = 0; k < n; ++k) h = int32_t((int64_t(h) + int64_t(k + 1) * data[k]) & 0x7fffffff);
  return h;
}

int32_t routineId(const void* f) {
  if (f == nullptr) return 0;
  if (f == reinterpret_cast<const void*>(&lScreenSwitchEventHandler)) return 1;
  if (f == reinterpret_cast<const void*>(&LoadMissionCallback)) return 2;
  if (f == reinterpret_cast<const void*>(&StartMissionCallback)) return 3;
  if (f == reinterpret_cast<const void*>(&SessionScreenDrawRoutine)) return 4;
  if (f == reinterpret_cast<const void*>(&CancelToMPlayer)) return 5;
  if (f == reinterpret_cast<const void*>(&Cancel)) return 6;
  if (f == reinterpret_cast<const void*>(&LogisticsChatCallback)) return 7;
  if (f == reinterpret_cast<const void*>(&MPCancelCallback)) return 8;
  if (f == reinterpret_cast<const void*>(&MPLoadWorkedCallback)) return 9;
  if (f == reinterpret_cast<const void*>(&techTabRoutine)) return 10;
  if (f == reinterpret_cast<const void*>(&incrementTeam1RP)) return 11;
  if (f == reinterpret_cast<const void*>(&incrementTeam2RP)) return 12;
  if (f == reinterpret_cast<const void*>(&decrementTeam1RP)) return 13;
  if (f == reinterpret_cast<const void*>(&decrementTeam2RP)) return 14;
  if (f == reinterpret_cast<const void*>(&ChatTeamButtonEventHandler)) return 15;
  if (f == reinterpret_cast<const void*>(&lToolButtonEventHandler)) return 16;
  return -1;
}

// A port's width, height and pixels' sum; -9 for none.
void portOf(std::vector<int32_t>& v, aPort* p, bool pixels = true) {
  if (p == nullptr) {
    v.push_back(-9);
    return;
  }
  const int32_t n = p->width() * p->height();
  v.insert(v.end(), {p->width(), p->height()});
  const WINDOW* w = p->bitmap();
  v.push_back(w != nullptr && w->buffer != nullptr ? (pixels ? sumOf(w->buffer, n) : 0) : -9);
}

int32_t parentCode(aObject* parent) {
  if (parent == nullptr) return 0;
  if (parent == ssScreen) return 1;
  if (parent == ssWindow) return 2;
  if (parent == logFields.chatWindow) return 3;
  return 4;
}

void objectOf(std::vector<int32_t>& v, aObject* o) {
  if (o == nullptr) {
    v.push_back(-9);
    return;
  }
  v.insert(v.end(), {o->xValue, o->yValue, o->widthValue, o->heightValue, o->stateValue, o->showing, o->transparent,
                     o->backColorValue, o->numChildren, parentCode(o->parent), routineId(reinterpret_cast<const void*>(o->paintRoutine)),
                     routineId(reinterpret_cast<const void*>(o->eventRoutine)), o->dropTargetCount});
}

void buttonOf(std::vector<int32_t>& v, lButton* b) {
  objectOf(v, b);
  if (b == nullptr) return;
  portOf(v, b->lportValue, false);
  portOf(v, b->upPicture);
  portOf(v, b->downPicture);
  portOf(v, b->grayPicture);
  portOf(v, b->overPicture);
  v.insert(v.end(), {b->callbackValue != nullptr ? routineId(reinterpret_cast<const void*>(b->callbackValue->execRoutine)) : -1,
                     b->disabled, int32_t(b->clickSound)});
}

void textOf(std::vector<int32_t>& v, lTextObject* t) {
  objectOf(v, t);
  if (t == nullptr) return;
  portOf(v, t->lportValue);
  v.insert(v.end(), {t->bufferSize, t->cursor, t->cursorX, t->type, t->font == guiFonts.lgWhiteFont ? 1 : t->font == guiFonts.lgBlackFont ? 2 : 0});
  const std::string text = t->buffer != nullptr ? t->buffer : "";
  v.push_back(int32_t(text.size()));
  for (char c : text) v.push_back(uint8_t(c));
}
}  // namespace

// The world: the application, the screen window, the fonts, the chat window and the ticker, the hooks logged.
PROBE void probe_lb_world() {
  if (application == nullptr) application = new aSystem;
  if (ssWindow == nullptr) ssWindow = new lObject;
  events.screenWindow = ssWindow;
  if (logFields.ticker == nullptr) {
    logFields.ticker = new Ticker;
    logFields.ticker->init(3, 3, 0xcd, 1, static_cast<lPort*>(nullptr));
    logFields.ticker->setFont(guiFonts.medWhiteFont);
  }
  if (logFields.chatWindow == nullptr) {
    logFields.chatWindow = new LogChatWindow;
    logFields.chatWindow->init(7, 0x44, 0xbf, 0x101, 100000);
    logFields.chatWindow->ShowGUIWindow(0);
  }
  auto& h = sessionScreenHooks;
  h.cancelToMPlayer = []() { push({90}); };
  h.cancelToSession = []() { push({91}); };
  h.sendPing = [](SessionManager*) { push({88}); };
  logGenHooks.cancel = []() { push({87}); };
  logMultiHooks.sendToGroup = [](void*, uint32_t group, void* message, uint32_t size) {
    push({89, int32_t(group), int32_t(size)});
    const bool fourth = size == 0x10 && static_cast<uint8_t*>(message)[0] == 0x2b && static_cast<uint8_t*>(message)[1] == 0x10;
    const bool masked = static_cast<uint8_t*>(message)[1] == 0x10 && (static_cast<uint8_t*>(message)[0] == 0x27 || static_cast<uint8_t*>(message)[0] == 0x28);
    for (uint32_t k = 0; k < size && k < (fourth ? 16u : 12u); ++k) push({masked && k >= 8 && k < 12 ? 0 : static_cast<uint8_t*>(message)[k]});
  };
  linkUpHooks.milliseconds = []() { return ssClock; };
  briefingScreenHooks.setUpMainScreen = [](int32_t) { push({87}); };
  logFields.currentScreen = ssWindow;
  logFields.mainScreen = nullptr;
  if (logFields.reusableDialog == nullptr) {
    logFields.reusableDialog = new ReusableDialog;
    logFields.reusableDialog->init(0, 0, 0, 0, nullptr);
  }
}

// MPlayer: on or off; host and server flags; the first and second groups' counts (-1 no group); the session players'
// ids (count, from 0x10, the local one first); the current session (0 none).
PROBE void probe_lb_net(int32_t on, int32_t host, int32_t server, int32_t count1, int32_t count2, int32_t players,
                        int32_t current, int32_t local) {
  events.MPlayer = on != 0 ? static_cast<void*>(&ssNet) : nullptr;
  ssNet.isHost = host;
  ssNet.innerSphereGroup = uint32_t(ssGroupIds[0]);
  ssNet.clanGroup = uint32_t(ssGroupIds[1]);
  testSessionClear();
  for (int32_t k = 0; k < players; ++k) {
    char name[16];
    std::snprintf(name, sizeof name, "P%d", 0x10 + k);
    testSessionAdd(uint32_t(0x10 + k * 3), local < 0 ? 99 : (k == 0 ? local : k), name, k == 0 && local >= 0);
  }
  SessionManager& m = testSessionManager();
  m.localId = 0x77;
  m.isServer = uint32_t(server);
  m.currentSession = current != 0 ? &ssSession : nullptr;
  static SsDirectPlay dp;
  m.directPlay = &dp;
  ssNet.sessionManager = &m;
  while (m.groups.head) {
    FIDPGroup* g = m.groups.head->data;
    m.groups.Del(g);
    delete g;
  }
  const int32_t counts[2] = {count1, count2};
  for (int32_t i = 0; i < 2; ++i) {
    if (counts[i] < 0) continue;
    auto* group = new FIDPGroup;
    group->id = uint32_t(ssGroupIds[i]);
    for (int32_t k = 0; k < counts[i]; ++k) {
      uint32_t pid = uint32_t(k + 1);
      group->AddPlayer(pid);
    }
    m.groups.Add(group);
  }
  for (int32_t k = 0; k < 6; ++k) ssNet.sessionCheckedIn[k] = 0x55;
  ssNet.chatCallback = nullptr;
}

PROBE void probe_lb_make() {
  ssScreen = new SessionScreen;
  ssScreen->init(0, 0, 0x280, 0x1e0, nullptr);
  logFields.sessionScreen = ssScreen;
  ssLog.clear();
}

// 0 activate(arg), 1 draw, 2 destroy, 3 display
PROBE void probe_lb_call(int32_t which, int32_t arg) {
  switch (which) {
    case 0: ssScreen->activate(arg); break;
    case 1: ssScreen->draw(); break;
    case 2: ssScreen->destroy(); break;
    case 3: ssScreen->display(); break;
    case 4: ssScreen->cancelMission(); break;
    default: break;
  }
}

// 0 assignPlayer(a, b, c, d), 1 controlsOn, 2 controlsOff, 3 someoneCheckedIn, 4 setPlayerId(name object a, id b), 5 fileReport(a as
// a name index, b the state), 6 setTeamTechBase(a, b), 7 checkGoodToGo, 8 setTeam1RP(a), 9 setTeam2RP(a)
PROBE void probe_lb_call4(int32_t which, int32_t a, int32_t b, int32_t c, int32_t d) {
  switch (which) {
    case 0: ssScreen->assignPlayer(uint32_t(a), char(b), char(c), d); break;
    case 1: ssScreen->controlsOn(); break;
    case 2: ssScreen->controlsOff(); break;
    case 3: ssScreen->someoneCheckedIn(); break;
    case 4: ssScreen->playerNames[a]->setPlayerId(uint32_t(b)); break;
    case 5: ssScreen->fileReport(uint32_t(a), b); break;
    case 6: ssScreen->setTeamTechBase(char(a), char(b)); break;
    case 10: MPCancelCallback(); break;
    case 7: ssScreen->checkGoodToGo(); break;
    case 8: ssScreen->setTeam1RP(a); break;
    case 9: ssScreen->setTeam2RP(a); break;
    default: break;
  }
}

// An event to a child: 0 session button, 1 exit button, 2-5 the spinners, 6-9 the techbase buttons, 10-15 the name objects, 16 the
// chat input; flags: bit 0 left, 1 middle, 2 right, 3 alt, 4 ctrl, 5 shift.
PROBE void probe_lb_child(int32_t which, int32_t type, int32_t x, int32_t y, int32_t wParam, int32_t key, int32_t flags) {
  aObject* const targets[17] = {ssScreen->sessionButton, ssScreen->exitButton, ssScreen->team1Up, ssScreen->team1Down, ssScreen->team2Up,
                                ssScreen->team2Down, ssScreen->techButton[0], ssScreen->techButton[1], ssScreen->techButton[2],
                                ssScreen->techButton[3], ssScreen->playerNames[0], ssScreen->playerNames[1], ssScreen->playerNames[2],
                                ssScreen->playerNames[3], ssScreen->playerNames[4], ssScreen->playerNames[5], logFields.chatWindow->input};
  aEvent e;
  e.type = type, e.x = x, e.y = y, e.wParam = uint32_t(wParam), e.key = uint8_t(key);
  e.left = flags & 1, e.middle = (flags >> 1) & 1, e.right = (flags >> 2) & 1, e.alt = (flags >> 3) & 1, e.ctrl = (flags >> 4) & 1,
  e.shift = (flags >> 5) & 1;
  targets[which]->handleEvent(&e);
}

// type; the object of a drop (the index of a name object, -1 none); x, y; wParam
PROBE void probe_lb_event(int32_t type, int32_t object, int32_t x, int32_t y, int32_t wParam) {
  aEvent e;
  e.type = type, e.x = x, e.y = y, e.wParam = uint32_t(wParam);
  if (object >= 0) e.object = ssScreen->playerNames[object];
  ssScreen->handleEvent(&e);
}

// 0 clock, 1 ping window's end, 2 pinging, 3 launchedFromLobby, 4 name i's id, 5 name i moved to (a, b)
PROBE void probe_lb_set(int32_t what, int32_t a, int32_t b, int32_t c) {
  switch (what) {
    case 0: ssClock = uint32_t(a); break;
    case 1: sessionPingUntil = uint32_t(a); break;
    case 2: sessionPinging = a; break;
    case 3: launchedFromLobby = a; break;
    case 4: ssScreen->playerNames[a]->playerId = uint32_t(b); break;
    case 5: ssScreen->playerNames[a]->moveTo(b, c, 0); break;
    case 6: ssScreen->team1Points->setStringBuffer(a == 0 ? "0" : a == 1 ? "7" : a == 2 ? "12345" : "x"); break;
    case 7: ssScreen->team2Points->setStringBuffer(a == 0 ? "0" : a == 1 ? "9" : a == 2 ? "2000" : "y"); break;
    case 8: ssScreen->team1Sent = a; break;
    case 9: ssScreen->team2Sent = a; break;
    case 10: ssMission = "Mission text"; ssScreen->missionText = a != 0 ? ssMission.data() : nullptr; break;
    case 11: ssPlayers = "Players text"; ssScreen->playersText = a != 0 ? ssPlayers.data() : nullptr; break;
    case 12: std::memset(ssScreen->mapName, 0, sizeof ssScreen->mapName); if (a != 0) std::strncpy(ssScreen->mapName, "MapName", 11); break;
    case 13: ssNet.isHost = a; break;
    case 14: ssNet.clanGroup = uint32_t(a); break;
    case 15: ssScreen->playerNames[a]->fileState = uint8_t(b); break;
    default: break;
  }
}

PROBE int32_t probe_lb_dump(int32_t* out) {
  std::vector<int32_t> v;
  SessionScreen* s = ssScreen;
  objectOf(v, s);
  portOf(v, s->lportValue);
  portOf(v, s->lbackground);
  v.insert(v.end(), {s->numPlayers, s->rowsFilled, s->slotA[0], s->slotA[1], s->slotA[2], s->slotB[0], s->slotB[1], s->slotB[2],
                     s->team1Sent, s->team2Sent, s->techbase1, s->techbase2, int32_t(s->missionText != nullptr),
                     int32_t(s->missionFile != nullptr), int32_t(s->playersText != nullptr)});
  for (int32_t k = 0; k < 12; ++k) v.push_back(uint8_t(s->mapName[k]));
  for (int32_t k = 0; k < 6; ++k) {
    if (s->dropTargets != nullptr && k < s->dropTargetCount)
      v.insert(v.end(), {s->dropTargets[k].left, s->dropTargets[k].top, s->dropTargets[k].right, s->dropTargets[k].bottom});
    else
      v.push_back(-9);
  }
  for (lButton* b : {static_cast<lButton*>(s->sessionButton), static_cast<lButton*>(s->exitButton), s->loadButton, s->beginButton,
                     static_cast<lButton*>(s->team1Up), static_cast<lButton*>(s->team1Down), static_cast<lButton*>(s->team2Up),
                     static_cast<lButton*>(s->team2Down)})
    buttonOf(v, b);
  for (lToolButton* b : s->techButton) {
    buttonOf(v, b);
    if (b != nullptr) v.insert(v.end(), {b->toggled, b->team, b->isTech});
  }
  if (s->sessionButton != nullptr) v.push_back(s->sessionButton->toggled);
  if (s->exitButton != nullptr) v.push_back(s->exitButton->toggled);
  textOf(v, s->team1Points);
  textOf(v, s->team2Points);
  lScrollTextObject* d = s->description;
  objectOf(v, d);
  if (d != nullptr) {
    portOf(v, d->lportValue, false);
    v.insert(v.end(), {d->scrolling, d->fontSize, d->tab != nullptr ? d->tab->showing : -9, d->textLength, int32_t(d->lines)});
    const std::string text = d->textBuffer != nullptr ? d->textBuffer : "";
    v.push_back(int32_t(text.size()));
    for (char c : text) v.push_back(uint8_t(c));
  }
  for (PlayerNameObject* p : s->playerNames) {
    objectOf(v, p);
    if (p == nullptr) continue;
    portOf(v, p->lportValue);
    v.insert(v.end(), {p->fileState, int32_t(p->playerId), p->draggable, p->name != nullptr, p->font == guiFonts.lgWhiteFont});
  }
  aObject* chat = logFields.chatWindow;
  objectOf(v, chat);
  aObject* ticker = logFields.ticker;
  objectOf(v, ticker);
  v.insert(v.end(), {logFields.ticker->stripX, logFields.ticker->stripY, logFields.ticker->parent == s ? int32_t(logFields.ticker->lportValue == s->lportValue) : -1});
  auto* lights = static_cast<MPPlayerLights*>(logFields.networkWindow);
  objectOf(v, lights);
  if (lights != nullptr) {
    v.insert(v.end(), {lights->numPlayers});
    for (int32_t k = 0; k < 6; ++k) v.insert(v.end(), {int32_t(lights->ids[k]), lights->status[k]});
  }
  if (ReusableDialog* dlg = logFields.reusableDialog) {
    v.insert(v.end(), {dlg->twoButton, dlg->middleRows, routineId(reinterpret_cast<const void*>(dlg->callbackRoutine)), dlg->timeout,
                       dlg->timeoutResult, dlg->keepCallback, dlg->text != nullptr ? 1 : 0});
    const std::string text = dlg->text != nullptr ? dlg->text : "";
    v.push_back(int32_t(text.size()));
    for (char c : text) v.push_back(uint8_t(c));
    for (lDialogButton* b : {dlg->button1, dlg->button2})
      v.insert(v.end(), {b->callbackValue != nullptr ? routineId(reinterpret_cast<const void*>(b->callbackValue->execRoutine)) : -1, b->disabled});
    portOf(v, dlg->button1->upPicture);
    portOf(v, dlg->button1->downPicture);
    objectOf(v, dlg);
  }
  for (int32_t k = 0; k < 6; ++k) v.push_back(ssNet.sessionCheckedIn[k]);
  v.insert(v.end(), {routineId(reinterpret_cast<const void*>(ssNet.chatCallback)), int32_t(sessionPingUntil), sessionPinging});
  std::memcpy(out, v.data(), v.size() * 4);
  return int32_t(v.size());
}

// The screen's own pixels hold what the heap block held (docs/fixes.md, lPort::init): scrubbed on both sides.
PROBE void probe_lb_scrub() {
  aPort* port = ssScreen->lport();
  if (port == nullptr || port->bitmap() == nullptr || port->bitmap()->buffer == nullptr) return;
  std::memset(port->bitmap()->buffer, 0x5a, size_t(port->width() * port->height()));
}

PROBE int32_t probe_lb_pixels(uint8_t* out) {
  aPort* port = ssScreen->lport();
  if (port == nullptr || port->bitmap() == nullptr || port->bitmap()->buffer == nullptr) return -1;
  const int32_t n = port->width() * port->height();
  std::memcpy(out, port->bitmap()->buffer, size_t(n));
  return n;
}

// The timers: the object's code (1 the screen, 2 the lights, 3 other) and id, in order.
PROBE int32_t probe_lb_timers(int32_t* out) {
  int32_t n = 0;
  aTimerManager* m = application->timerManager;
  for (int32_t i = 0; i < m->count; ++i) {
    aTimer* t = m->timers[i];
    if (t == nullptr) continue;
    out[n++] = t->object == ssScreen ? 1 : t->object == logFields.networkWindow ? 2 : 3;
    out[n++] = t->id;
  }
  return n;
}

PROBE int32_t probe_lb_log(int32_t* out, int32_t cap) {
  const int32_t n = int32_t(std::min<size_t>(ssLog.size(), size_t(cap)));
  for (int32_t i = 0; i < n; ++i) out[i] = ssLog[size_t(i)];
  ssLog.clear();
  return n;
}

PROBE void probe_lb_free() {
  if (ssScreen != nullptr) {
    for (aObject* child : {static_cast<aObject*>(logFields.networkWindow), static_cast<aObject*>(logFields.chatWindow),
                           static_cast<aObject*>(logFields.ticker)})
      if (child != nullptr && child->parent == ssScreen) ssScreen->removeChild(child);
    delete ssScreen;
    ssScreen = nullptr;
  }
  logFields.sessionScreen = nullptr;
}
