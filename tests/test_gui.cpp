// The interface's base where the original runs off its own memory (MC1-40): the port's guards, each case made to
// happen (also under the address sanitizer). The rest is checked against the original: test_gui.py. docs/gui.md.
#ifdef _WIN32
#include <process.h>
#define getpid _getpid
#else
#include <unistd.h>
#endif

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

#include "upgrades/widescreen/widescreen.h"
#include "Camera/camera.h"
#include "netsession.h"
#include "network/multplyr.h"
#include "Color/Color.h"
#include "HonorB.h"
#include "Lib/File.h"
#include "Lib/Heap.h"
#include "Lib/Inifile.h"
#include "Lib/Packet.h"
#include "Lib/writefolder.h"
#include "Object/objtype.h"
#include "Sound/soundsys.h"
#include "abl/abldbug.h"
#include "check.h"
#include "gui/abutton.h"
#include "gui/afont.h"
#include "gui/ahelp.h"
#include "gui/alistbox.h"
#include "gui/aobject.h"
#include "gui/aport.h"
#include "gui/ascroll.h"
#include "gui/asystem.h"
#include "gui/atextbox.h"
#include "gui/atimer.h"
#include "gui/awindow.h"
#include "gui/display.h"
#include "gui/events.h"
#include "gui/gdi.h"
#include "gui/scrlpane.h"
#include "logistics/logrep.h"
#include "logistics/logbri.h"
#include "logistics/loggen.h"
#include "logistics/logdlg.h"
#include "logistics/loginit.h"
#include "logistics/logistics.h"
#include "Vfx/canvas.h"
#include "Vfx/sprites.h"
#include "Vfx/vfx.h"
#include "logistics/logpur.h"
#include "logistics/purchase.h"
#include "logistics/logscenario.h"
#include "logistics/invblock.h"
#include "logistics/lport.h"
#include "logistics/misslog.h"
#include "logistics/mrblock.h"
#include "logistics/ticker.h"
#include "main.h"
#include "mission/mission.h"
#include "mission/scenario.h"
#include "fixes/fixes.h"
#include "iface/iface.h"

namespace {

uint32_t tick = 0;

// guiHeap, an application with a timer manager, and a 64 by 48 screen port; all gone again on leaving.
struct Gui {
  std::vector<uint8_t> screen = std::vector<uint8_t>(64 * 48, 0);
  aSystem* madeApp = nullptr;
  uint32_t (*savedTick)() = nullptr;

  Gui() {
    guiHeap = new UserHeap;
    guiHeap->init(0x100000, "GuiHeap");
    if (!application) application = madeApp = new aSystem;
    application->screenWidth = 64;
    application->screenHeight = 48;
    screenPort = new aPort;
    screenPort->init(64, 48);
    screenPort->bitmap()->buffer = screen.data();
    application->timerManager = new aTimerManager;
    application->timerManager->Init();
    savedTick = display.tickCount;
    display.tickCount = [] { return tick; };
  }
  ~Gui() {
    display.tickCount = savedTick;
    application->timerManager->destroy();
    aTimerManager::operator delete(application->timerManager);
    application->timerManager = nullptr;
    application->numCallbacks = 0;
    screenPort->bitmap()->buffer = nullptr;
    screenPort->destroy();
    delete screenPort;
    screenPort = nullptr;
    if (madeApp) {
      delete madeApp;
      application = nullptr;
    }
    guiHeap->destroy();
    delete guiHeap;
    guiHeap = nullptr;
  }
};

// An object whose timer event removes all its timers (action 2), or one by id (1), or adds one (3).
class Handler : public aObject {
 public:
  static void* operator new(size_t size) { return ::operator new(size); }
  static void operator delete(void* p) { ::operator delete(p); }
  int32_t action = 0;
  int32_t events = 0;
  void handleEvent(aEvent*) override {
    ++events;
    aTimerManager* m = application->timerManager;
    if (action == 1) m->RemoveTimer(this, 0);
    if (action == 2) m->RemoveTimers(this);
    if (action == 3) m->AddTimer(this, 9, 0, 0, 0, 0);
  }
};

}  // namespace

// addChild: no object (the original reads its parent first) and a 256th child (past the list, once the player
// ignores the assert); child(-1); an iconized object drawn with no icon; SetBit on an object grown past its port.

// MPlayer for the logistics screens: team, home team's count (its group 0x77), the local player "Pilot".
static MultiPlayer& guiNetwork(int32_t team, int32_t home) {
  static MultiPlayer net;
  net.localTeam = team;
  net.teamTarget = 0x77;
  testSessionClear();
  testSessionAdd(1, 0, "Pilot", true);
  testSessionGroup(0x77, home);
  net.sessionManager = &testSessionManager();
  return net;
}

TEST(gui_object_guards) {
  Gui g;
  const std::string dir = std::string(MCG_TEST_TMP) + "/gui_object_guards";
  std::filesystem::create_directories(dir);
  setWriteFolder(dir);  // the assert's report
  static int asserts = 0;
  asserts = 0;
  const AssertHooks saved = assertHooks;
  assertHooks.showDialog = [](const char*, uint32_t) {
    ++asserts;
    assertState.errorReturn = ERROR_RETURN_IGNORE;
  };
  aObject* root = new aObject;
  root->init(0, 0, 64, 48, nullptr);
  events.screenWindow = root;  // setState redraws the screen's children
  root->addChild(nullptr);
  EXPECT(root->numberOfChildren() == 0);
  std::vector<aObject*> kids;
  for (int i = 0; i < 256; ++i) {
    kids.push_back(new aObject);
    kids.back()->init(i % 60, i % 40, 4, 4, nullptr);
    root->addChild(kids.back());
  }
  assertHooks = saved;
  setWriteFolder("");
  EXPECT(asserts == 1);  // "Too many children!", ignored
  EXPECT(root->numberOfChildren() == 255);
  EXPECT(kids[255]->parent == root && root->child(254) != kids[255]);  // its parent set, as the original's; not listed
  EXPECT(root->child(-1) == nullptr);
  EXPECT(root->child(254) == kids[254]);
  aObject* small = kids[0];
  small->setState(2);
  EXPECT(small->state() == 2 && small->icon() == nullptr);
  small->draw();  // nothing: no icon to draw
  aObject* grown = kids[1];
  grown->init(0, 0, 30, 30, nullptr);
  grown->resize(4, 4);  // the port too
  grown->maximize();    // back to init's size; the port stays 4 by 4
  EXPECT(grown->width() == 30 && grown->port()->width() == 4);
  // Past the port's 16 bytes: nowhere (guiHeap's arena, which the sanitizer doesn't see into: compared here).
  uint8_t* bits = static_cast<uint8_t*>(grown->port()->bits());
  const std::vector<uint8_t> after(bits + 16, bits + 1024);
  grown->SetBit(29, 29, 7);
  EXPECT(std::memcmp(after.data(), bits + 16, after.size()) == 0);
  grown->SetBit(5, 0, 9);    // the row is the object's width (quirk): at 5, in the port's second row
  EXPECT(static_cast<uint8_t*>(grown->port()->bits())[5] == 9);
  for (aObject* k : kids) {
    k->destroy();
    delete k;
  }
  root->numChildren = 0;
  events.screenWindow = nullptr;
  root->destroy();
  delete root;
}

// A negative index; a timer event freeing its own timer and another (the original writes the time into the freed
// block); 100 timers and then a removal left waiting (the original writes the object over the 100th).
TEST(gui_timer_guards) {
  Gui g;
  aTimerManager* m = application->timerManager;
  Handler* a = new Handler;
  Handler* b = new Handler;
  EXPECT(m->GetTimer(int16_t(-1)) == nullptr);
  m->RemoveTimer(int32_t(-1));
  // a's event removes both its timers: its own (now) and the other (after the unlock).
  a->action = 2;
  tick = 1000;
  EXPECT(m->AddTimer(a, 0, 10, 0, 0, 0) == 0);
  EXPECT(m->AddTimer(a, 1, 500, 0, 0, 0) == 0);
  // The timer's block in guiHeap (the port's timer lives beside it, docs/heaps.md): where the original's was. The
  // guard's own catch is the sanitizer's: unguarded, the port writes into its freed timer, not into the block.
  const uint8_t* firstBlock = static_cast<const uint8_t*>(
      guiHeap->at(heapObjectAddress(guiHeap, m->GetTimer(int16_t(0)))));
  tick = 0x5eed1234;  // what the original would write into the freed block's free-list link (+4)
  TimerCallback();
  EXPECT(a->events == 1);
  EXPECT(m->count == 0);
  uint32_t word;
  std::memcpy(&word, firstBlock + 4, 4);
  EXPECT(word != 0x5eed1234);
  EXPECT(guiHeap->malloc(64) != nullptr);  // the heap's free list still whole
  // 99 timers, then b's event adds the 100th (in the first waiting removal's place); a removal left waiting then
  // lets it go.
  tick = 2000;
  a->action = 0;
  b->action = 3;
  for (int i = 0; i < 98; ++i) EXPECT(m->AddTimer(a, int16_t(i), 1u << 30, 0, 0, 0) == 0);
  EXPECT(m->AddTimer(b, 0, 5, 0, 0, 0) == 0);
  EXPECT(m->count == 99);
  tick = 3000;
  TimerCallback();
  EXPECT(b->events == 1);
  EXPECT(m->count == 100);
  EXPECT(m->slot(99) != nullptr && m->slot(99)->object == b && m->slot(99)->id == 9);
  m->LockTimersExcept(nullptr);
  m->RemoveTimer(a, 3);  // left waiting: first, the 100th let go
  EXPECT(m->count == 99 && m->whackCount == 1);
  m->UnlockTimers();
  EXPECT(m->count == 98 && m->whackCount == 0);
  for (int i = 0; i < m->count; ++i) EXPECT(m->slot(i)->object == a || m->slot(i)->object == b);
  m->destroy();
  m->Init();
  delete a;
  delete b;
}

// WM_ACTIVATEAPP (0x0061235a): focus gone stops the game, except in a network game, which stays active.
TEST(gui_network_game_stays_active_when_focus_goes) {
  Gui g;
  const int32_t savedActive = shell.applicationActive, savedFull = shell.gFullScreen, savedReady = shell.gOutputReady;
  shell.gFullScreen = 0;
  shell.gOutputReady = 0;
  shell.applicationActive = 1;
  WndProc(WM_ACTIVATEAPP, 0, 0);
  EXPECT(shell.applicationActive == 0);
  WndProc(WM_ACTIVATEAPP, 1, 0);
  EXPECT(shell.applicationActive == 1);
  int32_t player = 0;
  events.MPlayer = &player;
  WndProc(WM_ACTIVATEAPP, 0, 0);
  EXPECT(shell.applicationActive == 1);
  events.MPlayer = nullptr;
  shell.applicationActive = savedActive;
  shell.gFullScreen = savedFull;
  shell.gOutputReady = savedReady;
}

// A scenario-timed timer is due once interval + last < the scenario's time in ms (0x00615956, C0): a NaN time is due.
TEST(gui_timer_scenario_time_nan_is_due) {
  Gui g;
  aTimerManager* m = application->timerManager;
  Handler* a = new Handler;
  const float savedTime = events.scenarioTime;
  events.scenarioTime = 0.0f;
  tick = 0;
  EXPECT(m->AddTimer(a, 0, 100, 0, 0, 1) == 0);
  events.scenarioTime = 0.05f;
  TimerCallback();
  EXPECT(a->events == 0);
  events.scenarioTime = std::numeric_limits<float>::quiet_NaN();
  TimerCallback();
  EXPECT(a->events == 1);
  events.scenarioTime = 0.2f;
  TimerCallback();
  EXPECT(a->events == 2);
  events.scenarioTime = savedTime;
  m->destroy();
  m->Init();
  delete a;
}

// Deleting a chat input runs its own destroy (0x00618690), which lets go of its team button.
TEST(gui_deleting_a_chat_input_lets_go_its_team_button) {
  Gui g;
  static int gone = 0;
  gone = 0;
  struct Team : aToolButton {
    ~Team() override { ++gone; }
  };
  aChatInput* input = new aChatInput;
  EXPECT(input->aObject::init(0, 0, 40, 12, nullptr) == 0);
  Team* team = new Team;
  EXPECT(team->init(0, 0, 8, 8, nullptr) == 0);
  input->teamButton = team;
  delete input;
  EXPECT(gone == 1);
}

// The ABL debugger's output pane (ScrollingTextWindow, MC1-55; never made in the game): a line every 10 pixels, each
// print moving the lines up one and writing at the foot, 2 pixels in, in the system font; resize wipes it. A font of
// 128 characters, each 3 by 4 pixels of its number + 1.
TEST(abl_debugger_text_window_scrolls_a_line_each_print) {
  Gui g;
  constexpr uint32_t kCount = 128, kTable = 0x10 + kCount * 4, kGlyph = 4 + 3 * 4;
  std::vector<uint8_t> data(kTable + kCount * kGlyph, 0);
  auto put = [&](uint32_t at, uint32_t v) { std::memcpy(&data[at], &v, 4); };
  put(0, 0x2e31);
  put(4, kCount);
  put(8, 4);
  for (uint32_t k = 0; k < kCount; ++k) {
    put(0x10 + 4 * k, kTable + k * kGlyph);
    put(kTable + k * kGlyph, 3);
    std::memset(&data[kTable + k * kGlyph + 4], int(k + 1), 12);
  }
  aFont font;
  font.data = data.data();
  for (int i = 0; i < 256; ++i) font.colors[i] = uint8_t(i);
  aFont* savedFont = guiFonts.systemFont;
  guiFonts.systemFont = &font;
  {
    ScrollingTextWindow w;
    w.init();
    EXPECT(w.cols == 0 && w.rows == 0);
    EXPECT(w.init(0, 0, 40, 30, "debug") == 0);
    EXPECT(w.cols == 4 && w.rows == 3);
    auto pixel = [&](int32_t x, int32_t y) {
      WINDOW* b = w.port()->bitmap();
      return b->buffer[y * (b->x_max + 1) + x];
    };
    EXPECT(pixel(0, 0) == 0xff && pixel(39, 29) == 0xff);  // wiped to init's back color (none: 0xff)
    w.setBackColor(0x16);
    char a[] = "A", b[] = "B";
    w.print(a);
    EXPECT(pixel(2, 20) == 'A' + 1 && pixel(4, 23) == 'A' + 1);
    EXPECT(pixel(1, 20) == 0x16 && pixel(2, 24) == 0x16 && pixel(39, 29) == 0x16);  // the foot filled
    EXPECT(pixel(2, 19) == 0xff);
    w.print(b);
    EXPECT(pixel(2, 10) == 'A' + 1 && pixel(2, 20) == 'B' + 1);
    EXPECT(pixel(2, 9) == 0xff && pixel(2, 0) == 0xff);
    w.resize(50, 40);
    EXPECT(w.cols == 5 && w.rows == 4);
    EXPECT(pixel(2, 10) == 0x16 && pixel(2, 20) == 0x16);
    w.print(a);
    EXPECT(pixel(2, 30) == 'A' + 1);
  }
  guiFonts.systemFont = savedFont;
}

// The widgets' crashes the original has, guarded (FIX (A), docs/fixes.md): a button let go with no parent, a
// separator's callback or message, negative indexes into a menu and the button bars, a bar laid out 0 to a row, a
// scroll bar 18 high dragged (a division by zero: a crash on x86, 0 on arm64), a title bar with no window.
TEST(gui_widget_guards) {
  Gui g;
  static int ran = 0;
  ran = 0;
  aFont blank;  // no file: 0 high
  aFont* const savedFont = guiFonts.whiteFont;
  guiFonts.whiteFont = &blank;
  aEvent e;
  e.clear();

  // A loose button: pressed, then let go over it. Let go and no callback, its parent's place not read.
  aButton* button = new aButton;
  EXPECT(button->init(0, 0, 10, 10, nullptr) == 0);
  button->callback()->setExec([] { ++ran; });
  e.type = EVENT_LEFT_DOWN;
  e.x = e.y = 4;
  button->handleEvent(&e);
  EXPECT(application->grabbedObject() == button);
  e.type = EVENT_LEFT_UP;
  button->handleEvent(&e);
  EXPECT(application->grabbedObject() == nullptr && ran == 0);
  aCloseButton* close = new aCloseButton;
  EXPECT(close->init(0, 0, 10, 10, nullptr) == 0);
  close->callback()->setExec([] { ++ran; });
  e.type = EVENT_LEFT_DOWN;
  close->handleEvent(&e);
  e.type = EVENT_LEFT_UP;
  close->handleEvent(&e);
  EXPECT(application->grabbedObject() == nullptr && ran == 0);

  // A menu: an item, a separator. The separator's callback and message, and every index call at -1.
  aMenu* menu = new aMenu;
  EXPECT(menu->init(0, 0, 40, 40, nullptr) == 0);
  char item[] = "Item";
  EXPECT(menu->AddItem(item) == 0);
  EXPECT(menu->AddSeparator() == 2);
  menu->SetCallback(1, [] { ++ran; });
  menu->SetMessage(1, menu, 0x20);
  menu->SetCallback(-1, [] { ++ran; });
  menu->SetMessage(-1, menu, 0x20);
  menu->SetItemData(-1, 7);
  menu->SetItemLetter(-1, 'x');
  char other[] = "Other";
  EXPECT(menu->ChangeItemString(-1, other) == -0x1111fffd);
  EXPECT(menu->GetItemData(-1) == -0x1111fffd);
  EXPECT(menu->GetItemLetter(-1) == '\x03');
  EXPECT(menu->RemoveItem(int16_t(-1)) == 0);
  EXPECT(menu->count == 2 && menu->GetItemData(0) == 0 && menu->GetItemData(1) == -1);
  // Before the lists: the letters' flag (itemData[-1] there), the item text (letters[-1] is its pointer's last
  // byte), the item height (callbacks[-1], called through as a callback).
  EXPECT(menu->hasLetters == 0 && menu->itemHeight == 8);
  EXPECT(std::strcmp(menu->items, "Item") == 0);
  EXPECT(ran == 0);

  // A window bar: two buttons, -1 everywhere, then 0 to a row (nothing laid out).
  aWindowBar* bar = new aWindowBar;
  EXPECT(bar->init(0, 0, 10, 10, nullptr) == 0);
  aButton* b1 = new aButton;
  aButton* b2 = new aButton;
  b1->init(0, 0, 32, 32, nullptr);
  b2->init(0, 0, 32, 32, nullptr);
  EXPECT(bar->AddButton(b1) == 0 && bar->AddButton(b2) == 0);
  EXPECT(bar->GetButton(-1) == nullptr);
  EXPECT(bar->RemoveButton(-1) == -0x1111fffd);
  EXPECT(bar->InsertButton(b1, -1) == -0x1111ffff);
  EXPECT(bar->GetButton(0) == b1 && bar->GetButton(1) == b2);
  bar->SetMaxLength(1);  // one to a row: the second under the first
  const int32_t barW = bar->width(), barH = bar->height(), b2x = b2->x(), b2y = b2->y();
  EXPECT(b2x == 0 && b2y == 32);
  bar->SetMaxLength(0);  // unguarded on arm64 (no trap): laid out along one row, the second beside the first
  EXPECT(bar->width() == barW && bar->height() == barH && b2->x() == b2x && b2->y() == b2y);

  // A scroll bar 18 high (made by hand: init needs art.pak) with its tab dragged.
  aScrollBar* scroll = new aScrollBar;
  EXPECT(scroll->aObject::init(0, 0, 18, 18, nullptr) == 0);
  aObject* tab = new aObject;
  EXPECT(tab->init(1, 1, 16, 16, nullptr) == 0);
  scroll->addChild(tab);
  scroll->tab = tab;
  scroll->scrollPos = 5;
  e.type = EVENT_LEFT_DOWN;
  e.x = e.y = 9;
  ScrollTabHandler(tab, &e);
  e.type = EVENT_MOUSE_MOVE;
  e.y = 12;
  ScrollTabHandler(tab, &e);
  EXPECT(scroll->scrollPos == 5);
  e.type = EVENT_LEFT_UP;
  ScrollTabHandler(tab, &e);

  // A title bar with no window: pressed, moved and let go, nothing.
  aTitleBar* titleBar = new aTitleBar;
  for (int32_t type : {EVENT_LEFT_DOWN, EVENT_MOUSE_MOVE, EVENT_LEFT_UP}) {
    e.type = type;
    titleBar->handleEvent(&e);
  }
  EXPECT(application->grabbedObject() == nullptr);

  delete titleBar;
  scroll->tab = nullptr;
  scroll->removeChild(tab);
  tab->destroy();
  delete tab;
  scroll->aObject::destroy();
  delete scroll;
  bar->destroy();  // its buttons too
  delete bar;
  menu->destroy();
  delete menu;
  for (aButton* b : {static_cast<aButton*>(close), button}) {
    b->destroy();
    delete b;
  }
  guiFonts.whiteFont = savedFont;
}

namespace {
// A VFX font of every character 1 by 2 pixels of color 0x77 (character 0 ends a string).
std::vector<uint8_t> dotFont() {
  constexpr uint32_t count = 256, glyph = 4 + 2, tableEnd = 0x10 + count * 4;
  std::vector<uint8_t> f(tableEnd + count * glyph, 0);
  auto put = [&](uint32_t at, uint32_t v) { std::memcpy(f.data() + at, &v, 4); };
  put(0, 0x2e31);
  put(4, count);
  put(8, 2);
  for (uint32_t k = 0; k < count; ++k) {
    const uint32_t at = tableEnd + k * glyph;
    put(0x10 + k * 4, at);
    put(at, 1);
    f[at + 4] = f[at + 5] = 0x77;
  }
  return f;
}

// A row of the object's pixels with the font's color in it.
bool rowHasText(aObject* o, int32_t row) {
  const auto* bits = static_cast<const uint8_t*>(o->port()->bits());
  for (int32_t x = 0; x < o->width(); ++x)
    if (bits[row * o->width() + x] == 0x77) return true;
  return false;
}
}  // namespace

// The boxes' crashes the original has, guarded (FIX (A), docs/fixes.md): a list's rows above its first line (the
// top below 0) and its negative indexes; a help tip of 64 characters or more; a holder retiled with no active pane;
// a scroll tab dragged outside a scroll text box; a scroll text box's Print(null) with two bytes left; a chat
// input's Enter outside a chat window; a chat line longer than 2 KB or taller than its window; a scroll port's
// pixels before it is drawn.
TEST(gui_box_guards) {
  Gui g;
  std::vector<uint8_t> fontData = dotFont();
  aFont dots;
  dots.data = fontData.data();
  for (int i = 0; i < 256; ++i) dots.colors[i] = uint8_t(i);
  const GuiFonts savedFonts = guiFonts;
  for (aFont** f = &guiFonts.systemFont; f < reinterpret_cast<aFont**>(&guiFonts + 1); ++f) *f = &dots;
  aEvent e;
  e.clear();

  // A list of one line (one row high): drawn at its top, the line's text; at -1, the row above it gets none (the 40
  // bytes before the lines, here "XX", were the original's text).
  aListBox* list = new aListBox;
  EXPECT(list->init(0, 0, 40, 30, nullptr) == 0);
  EXPECT(list->itemHeight == 10);
  char line[] = "ab";
  EXPECT(list->AddItem(line) == 0);
  list->draw();
  EXPECT(rowHasText(list, 4));
  char* const heapLines = list->items;
  std::vector<char> lines(40 + 4000, 0);
  std::strcpy(lines.data(), "XX");
  std::memcpy(lines.data() + 40, heapLines, 4000);
  list->items = lines.data() + 40;
  list->top = -1;
  list->draw();
  EXPECT(!rowHasText(list, 4));
  char other[] = "cd";
  EXPECT(list->ChangeItemString(-1, other) == -0x1111fffd);
  EXPECT(list->GetItemString(-1) == nullptr);
  EXPECT(std::strcmp(list->items, "ab") == 0);
  list->items = heapLines;
  list->destroy();
  delete list;

  // A help tip of 70 characters: 63 kept, the object it floats below untouched.
  Font* const savedLineFont = lineFont;
  lineFont = nullptr;
  aFloatHelp* help = new aFloatHelp;
  EXPECT(help->init(0, 0, 20, 10, nullptr) == 0);
  auto* const thing = reinterpret_cast<GameObject*>(uintptr_t(0x12345678));
  help->object = thing;
  help->SetHelpText(std::string(70, 'h').c_str());
  EXPECT(help->object == thing && std::strlen(help->text) == 63);
  help->object = nullptr;
  help->destroy();
  delete help;
  lineFont = savedLineFont;

  // A holder with no active pane, not tiled, the word before its panes (the drop targets) not null: nothing.
  aHolderObject* holder = new aHolderObject;
  EXPECT(holder->init(0, 0, 40, 40, nullptr) == 0);
  aObject* pane = new aObject;
  EXPECT(pane->init(3, 3, 10, 10, nullptr) == 0);
  holder->panes[0] = pane;
  holder->activePane = -1;
  holder->tiled = 0;
  GuiRect rect{};
  holder->dropTargets = &rect;
  holder->Retile();
  EXPECT(pane->x() == 3 && pane->width() == 10);
  holder->dropTargets = nullptr;
  holder->panes[0] = nullptr;
  pane->destroy();
  delete pane;
  holder->aObject::destroy();
  delete holder;

  // A scroll tab with no box around it, pressed and dragged: it stays.
  aObject* tab = new aObject;
  EXPECT(tab->init(0, 20, 8, 8, nullptr) == 0);
  e.type = EVENT_LEFT_DOWN;
  e.x = 2;
  e.y = 22;
  ScrollTabEventHandler(tab, &e);
  e.type = EVENT_MOUSE_MOVE;
  e.y = 30;
  ScrollTabEventHandler(tab, &e);
  EXPECT(tab->y() == 20);
  e.type = EVENT_LEFT_UP;
  ScrollTabEventHandler(tab, &e);
  tab->destroy();
  delete tab;

  // A scroll text box: its pixels zeroed before it is drawn; Print(null) with two bytes left, the color kept.
  aScrollTextObject* box = new aScrollTextObject;
  EXPECT(box->init(0, 0, 32, 40, nullptr) == 0);
  const auto* pixels = static_cast<const uint8_t*>(box->port()->bits());
  bool zero = true;
  for (int32_t i = 0; i < 32 * 40; ++i) zero = zero && pixels[i] == 0;
  EXPECT(zero);
  box->textLength = 0xffd;
  box->Print(nullptr, 0x1f);
  EXPECT(box->textLength == 0xffe && uint8_t(box->textBuffer[0xffd]) == 0x1f);
  box->destroy();
  delete box;

  // A chat input with no chat window around it: Enter in a network game sends the line and clears it.
  const ChatHooks savedChat = chatHooks;
  static int sent = 0;
  sent = 0;
  chatHooks = {};
  chatHooks.sendChat = [](uint32_t, const char*) { ++sent; };
  chatHooks.smutiProcess = [](uint8_t*, aPort*, int32_t, int32_t) { return 8; };
  void* const savedMPlayer = events.MPlayer;
  events.MPlayer = &sent;
  aChatInput* input = new aChatInput;
  EXPECT(input->aObject::init(0, 0, 40, 12, nullptr) == 0);
  aToolButton* team = new aToolButton;
  EXPECT(team->init(0, 0, 8, 8, nullptr) == 0);
  input->teamButton = team;
  input->font = &dots;
  std::strcpy(input->text, "hello");
  input->length = 5;
  application->setText(input);
  e.type = EVENT_CHAR;
  e.key = 0xd;
  input->handleEvent(&e);
  EXPECT(sent == 1 && input->length == 0 && input->text[0] == 0);
  input->teamButton = nullptr;
  team->destroy();
  delete team;
  input->aObject::destroy();
  delete input;
  events.MPlayer = savedMPlayer;

  // A chat window 20 high: a line 30 high, then a message of 3000 characters (cut at the 2 KB line).
  static int32_t longest = 0;
  longest = 0;
  chatHooks.smutiProcess = [](uint8_t* text, aPort*, int32_t, int32_t) {
    longest = std::max(longest, int32_t(std::strlen(reinterpret_cast<char*>(text))));
    return 30;
  };
  aChatWindow* chat = new aChatWindow;
  EXPECT(chat->aObject::init(0, 0, 40, 20, nullptr) == 0);
  chat->processChatString(0, "hi", 6);
  chat->processChatString(0, std::string(3000, 'x').c_str(), 6);
  EXPECT(longest == 2047);
  chat->aObject::destroy();
  delete chat;
  chatHooks = savedChat;
  guiFonts = savedFonts;
}

namespace {
// An 8-bit picture as lPort::init(name) reads it: its size at +0xc, its pixels (each `color`) at +0x312; the last
// `cut` bytes left off.
void writePicture(const std::string& path, int16_t w, int16_t h, uint8_t color, size_t cut = 0) {
  std::vector<uint8_t> d(0x312 + size_t(w) * size_t(h), color);
  std::fill(d.begin(), d.begin() + 0x312, uint8_t(0));
  std::memcpy(&d[0xc], &w, 2);
  std::memcpy(&d[0xe], &h, 2);
  d.resize(d.size() - cut);
  std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(d.data()), std::streamsize(d.size()));
}

// The scroll bar's pictures in <dir>/logart (scroll.tga `tile` high).
void writeBar(const std::string& dir, int16_t tile) {
  std::filesystem::create_directories(dir + "/logart");
  writePicture(dir + "/logart/scroll.tga", 13, tile, 0x21);
  writePicture(dir + "/logart/supbup.tga", 13, 16, 0x22);
  writePicture(dir + "/logart/sdnbup.tga", 13, 15, 0x23);
  writePicture(dir + "/logart/lscsb03.tga", 13, 13, 0x24);
  writePicture(dir + "/logart/lscsb04.tga", 13, 12, 0x25);
}

// The 16 bytes of heap memory each side of a block of `size` bytes (the headers next to it).
std::vector<uint8_t> around(const uint8_t* p, size_t size) {
  std::vector<uint8_t> v(p - 16, p);
  v.insert(v.end(), p + size, p + size + 16);
  return v;
}

// The sizes of a heap's blocks in use, in memory's order.
std::vector<uint32_t> usedBlocks(UserHeap* h) {
  std::vector<uint32_t> v;
  for (uint32_t b = h->heapStart; b < h->heapEnd;) {
    const uint32_t n = h->block(b)->blockSize;
    if ((n & ~1u) == 0) break;
    if (n & 1) v.push_back(n & ~1u);
    b += n & ~1u;
  }
  return v;
}

aEvent at(int32_t type, int32_t x, int32_t y) {
  aEvent e;
  e.clear();
  e.type = type;
  e.x = x;
  e.y = y;
  return e;
}
}  // namespace

TEST(gui_logistics_damage_diagram_colors) {
  Gui g;
  const LogisticsFields savedFields = logFields;
  logFields = LogisticsFields{};
  uint8_t savedTranslation[256];
  std::memcpy(savedTranslation, VFX_shape_xlat, sizeof savedTranslation);
  UserHeap* savedHeap = logisticsHeap;
  UserHeap heap;
  EXPECT(heap.init(0x100000, "LogisticsHeap") == 0);
  logisticsHeap = &heap;
  {
    Logistics logistics;
    InitPrep prep;
    logistics.initTables(prep);

    // One pixel per frame at x = frame number. Mechs use frames 0..7 and 11..18, vehicles use 0..4.
    uint8_t shapes[8 + 19 * (8 + 27)] = {'1', '.', '1', '0', 19};
    for (uint8_t i = 0; i < 19; ++i) {
      const uint32_t offset = 8 + 19 * 8 + i * 27;
      std::memcpy(shapes + 8 + i * 8, &offset, sizeof offset);
      shapes[offset + 8] = shapes[offset + 16] = i;
      shapes[offset + 24] = 2;
      shapes[offset + 25] = i < 11 ? 0xe8 : 0xe6;
    }
    sprites::TableHold hold;
    hold.hold(shapes, sizeof shapes);
    logFields.shapes510[0] = logFields.shapes570[0] = shapes;

    LogMech mech{};
    LogVehicle vehicle{};
    const uint8_t health[] = {100, 75, 50, 25, 0};
    for (int i = 0; i < 5; ++i) {
      mech.part[1 + 2 * i] = mech.part[0x38 + 2 * i] = vehicle.maxArmor[i] = 100;
      mech.part[2 + 2 * i] = mech.part[0x39 + 2 * i] = vehicle.curArmor[i] = health[i];
    }
    MechRepairBlock mechBlock;
    mechBlock.mech = &mech;
    VehicleRepairBlock vehicleBlock;
    vehicleBlock.vehicle = &vehicle;
    lPort port;
    EXPECT(port.init(220, 112, -1) == 0);
    VFX_pane_wipe(port.frame(), 0x10);
    mechBlock.drawDamageDiagram(&port);
    vehicleBlock.drawDamageDiagram(&port);

    const uint8_t internal[] = {0xe8, 0xf2, 0xeb, 0xef, 0x13};
    const uint8_t armor[] = {0xe6, 0xf1, 0xf4, 0xed, 0x13};
    const uint8_t* pixels = port.bitmap()->buffer;
    const uint8_t* diagram = pixels + 8 * port.width() + 0x8e;
    for (int i = 0; i < 5; ++i) {
      EXPECT(diagram[i] == internal[i]);
      EXPECT(diagram[11 + i] == armor[i]);
      EXPECT(pixels[i] == internal[i]);
    }
  }
  logisticsHeap = savedHeap;
  std::memcpy(VFX_shape_xlat, savedTranslation, sizeof savedTranslation);
  logFields = savedFields;
}

TEST(gui_logistics_shape_registration) {
  Gui g;
  const LogisticsFields savedFields = logFields;
  UserHeap* const savedHeap = logisticsHeap;
  const char* const savedEmpty = EmptyFile;
  const LogHoverTip savedTip = logHoverTip;
  aObject* const savedCurrent = application->currentObject();
  logFields = LogisticsFields{};
  const auto savedDir = std::filesystem::current_path();
  const auto dir = std::filesystem::path(MCG_TEST_TMP) / "gui_logistics_shape_registration";
  std::filesystem::create_directories(dir);
  std::filesystem::current_path(dir);
  char savedArt[sizeof artPath];
  std::memcpy(savedArt, artPath, sizeof artPath);
  artPath[0] = 0;

  // One frame at offset 16, a 24-byte header, a one-pixel run and the row terminator.
  auto writeShape = [](const char* pattern, int index, uint8_t color) {
    char name[32];
    std::snprintf(name, sizeof name, pattern, index);
    uint8_t data[43] = {'1', '.', '1', '0', 1, 0, 0, 0, 16};
    data[40] = 2;
    data[41] = color;
    std::ofstream(name, std::ios::binary).write(reinterpret_cast<const char*>(data), sizeof data);
  };
  for (int i = 0; i < 24; ++i) {
    writeShape("mechrep%02d.shp", i, 11);
    writeShape("mi%02d.shp", i, 22);
  }
  writeShape("vr1%02d.shp", 0, 33);
  writeShape("vi1%02d.shp", 0, 44);
  writeShape("vr1%02d.shp", 1, 55);  // Repair only. Index 2 has neither file.

  Logistics logistics;
  InitPrep prep;
  const auto before = sprites::registeredTables();
  logisticsHeap = new UserHeap;
  EXPECT(logisticsHeap->init(0x100000, "LogisticsHeap") == 0);
  logistics.initShapes(prep);
  auto checkShape = [](void* table, uint8_t color) {
    EXPECT(table != nullptr);
    EXPECT(sprites::tableAt(table).size == 43);
    uint8_t pixel = 0xff;
    WINDOW window{&pixel, 0, 0, nullptr, nullptr};
    PANE pane{&window, 0, 0, 0, 0};
    AG_shape_draw(&pane, table, 0, 0, 0);
    EXPECT(pixel == color);
  };
  checkShape(logFields.shapes510[0], 11);
  checkShape(logFields.mechShapes[23], 22);
  checkShape(logFields.shapes570[0], 33);
  checkShape(logFields.vehicleShapes[0], 44);
  checkShape(logFields.shapes570[1], 55);
  EXPECT(logFields.vehicleShapes[1] == nullptr);
  EXPECT(logFields.shapes570[2] == nullptr && logFields.vehicleShapes[2] == nullptr);
  EXPECT(sprites::registeredTables() == before + 51);
  logistics.destroy();
  EXPECT(sprites::registeredTables() == before);

  logisticsHeap = savedHeap;
  EmptyFile = savedEmpty;
  logHoverTip = savedTip;
  application->setCurrentObject(savedCurrent);
  std::memcpy(artPath, savedArt, sizeof artPath);
  std::filesystem::current_path(savedDir);
  logFields = savedFields;
}

// The logistics objects' and the scroll pane's crashes and overruns the original has, guarded (FIX (A),
// docs/fixes.md): an lObject given a port drawn, displayed and filled; a picture file too short or its name too long;
// a pane's thumb and pressed arrows outside its bar (a pane 10 high, one resized taller); a first child 0 high; no
// parent; the logistics heap full; a bar tile 0 high; lObject::init over itself.
// MC1-345: with the panels widened by 214 columns, lPort::init(name) loads each of the four screens' pictures 854 wide
// (the new columns made from the picture's own pixels), and any other picture as it was.
TEST(gui_logistics_panel_picture_loads_widened) {
  Gui g;
  const std::string dir = std::string(MCG_TEST_TMP) + "/gui_logistics_panel_picture_loads_widened";
  std::filesystem::create_directories(dir);
  char savedArt[sizeof artPath];
  std::memcpy(savedArt, artPath, sizeof artPath);
  artPath[0] = 0;
  const std::filesystem::path savedDir = std::filesystem::current_path();
  std::filesystem::current_path(dir);
  logisticsHeap = new UserHeap;
  EXPECT(logisticsHeap->init(0x400000, "LogisticsHeap") == 0);
  writePicture(dir + "/lsbbk00.tga", 640, 480, 9);
  writePicture(dir + "/other.tga", 640, 480, 9);
  upgrades::widescreen::setPanelExtra(214);
  lPort* wide = new lPort;
  EXPECT(wide->init("lsbbk00.tga") == 0);
  EXPECT(wide->width() == 854 && wide->height() == 480);
  const uint8_t* bits = wide->bitmap()->buffer;
  EXPECT(bits != nullptr && bits[0] == 9 && bits[853] == 9 && bits[479 * 854 + 853] == 9);
  lPort* plain = new lPort;
  EXPECT(plain->init("other.tga") == 0);
  EXPECT(plain->width() == 640 && plain->height() == 480);
  upgrades::widescreen::setPanelExtra(0);
  lPort* off = new lPort;
  EXPECT(off->init("lsbbk00.tga") == 0);
  EXPECT(off->width() == 640);
  upgrades::widescreen::setPanelExtra(-1);
  delete wide;
  delete plain;
  delete off;
  std::filesystem::current_path(savedDir);
  std::memcpy(artPath, savedArt, sizeof artPath);
  delete logisticsHeap;
  logisticsHeap = nullptr;
}

TEST(gui_logistics_guards) {
  Gui g;
  const std::string dir = std::string(MCG_TEST_TMP) + "/gui_logistics_guards";
  std::filesystem::create_directories(dir);
  setWriteFolder(dir);
  writeBar(dir, 5);
  static int asserts = 0;
  asserts = 0;
  const AssertHooks savedHooks = assertHooks;
  assertHooks.showDialog = [](const char*, uint32_t) {
    ++asserts;
    assertState.errorReturn = ERROR_RETURN_IGNORE;
  };
  // From the test's folder (its path is longer than artPath's 80 characters): artPath empty, the names relative.
  char savedArt[sizeof artPath];
  std::memcpy(savedArt, artPath, sizeof artPath);
  artPath[0] = 0;
  const std::filesystem::path savedDir = std::filesystem::current_path();
  std::filesystem::current_path(dir);
  aFont blank;  // no file: 0 high
  aFont* const savedFont = guiFonts.blackFont;
  guiFonts.blackFont = &blank;
  logisticsHeap = new UserHeap;
  EXPECT(logisticsHeap->init(0x100000, "LogisticsHeap") == 0);
  const uint32_t left = logisticsHeap->totalCoreLeft();

  // An lObject given a port has none of its own: drawn, displayed and filled, nothing.
  lPort* given = new lPort;
  EXPECT(given->init(8, 8, -1) == 0);
  lObject* l = new lObject;
  EXPECT(l->init(0, 0, 8, 8, nullptr, given) == 0);
  EXPECT(l->lport() == nullptr);
  l->draw();
  l->display();
  l->FillBox(0, 0, 7, 7, 3);
  // Made again: its first frame back to the logistics heap.
  EXPECT(l->init(2, 2, 8, 8, nullptr, given) == 0);
  delete l;
  delete given;
  EXPECT(logisticsHeap->totalCoreLeft() == left);

  // A picture 20 by 20 with 50 of its pixels: those copied. One with its header and no pixels: 4 by 4. A name of
  // 300 characters: not found (Fatal's report, then -2).
  writePicture(dir + "/short.tga", 20, 20, 7, 400 - 50);
  writePicture(dir + "/bare.tga", 4, 4, 7, 16);
  lPort* p = new lPort;
  EXPECT(p->init("short.tga") == 0);
  EXPECT(p->width() == 20 && p->height() == 20);
  const uint8_t* bits = p->bitmap()->buffer;
  EXPECT(std::count(bits, bits + 50, uint8_t(7)) == 50);
  EXPECT(p->init("bare.tga") == 0);
  EXPECT(p->width() == 4 && p->height() == 4);
  EXPECT(p->init(std::string(300, 'n').c_str()) == -2);
  EXPECT(asserts == 1);
  delete p;

  // A pane 10 high, its content 200: the thumb (3 rows, its top from -5 to 16) and the pressed and let-go down arrow
  // (12 and 15 rows, from row -2 and -5) kept inside the bar's 10 rows and its clean copy. With no parent and no
  // children, let go on the bar and keys: nothing more.
  ScrollPane* s = new ScrollPane;
  s->init(60, 10, 0, 0, static_cast<lPort*>(nullptr));
  lPort* tall = new lPort;
  EXPECT(tall->init(47, 200, -1) == 0);
  s->setDisplayPort(tall, 1, 1);
  EXPECT(s->sliderHeight == 3);
  const std::vector<uint8_t> barSides = around(s->barPort->bitmap()->buffer, 130);
  const std::vector<uint8_t> cleanSides = around(s->barPixels, 130);
  s->setScrollPos(100.0f);
  EXPECT(s->sliderTop < 0);
  s->setSliderPos(1000);
  EXPECT(s->sliderTop == 16);
  aEvent e = at(EVENT_LEFT_DOWN, 55, 20);
  s->handleEvent(&e);
  EXPECT(scrollPaneDrag.arrowHeld == 2);
  e = at(EVENT_LEFT_UP, 55, 20);
  s->handleEvent(&e);
  EXPECT(scrollPaneDrag.arrowHeld == 0);
  e = at(EVENT_KEY_DOWN, 5, 5);
  s->handleEvent(&e);
  EXPECT(around(s->barPort->bitmap()->buffer, 130) == barSides);
  EXPECT(around(s->barPixels, 130) == cleanSides);
  delete s;

  // A pane resized taller than its bar (60 to 120): the bar erased and the thumb drawn only in its 60 rows. A first
  // child 0 high: the arrows and the timer don't step.
  s = new ScrollPane;
  s->init(60, 60, 0, 0, static_cast<lPort*>(nullptr));
  tall = new lPort;
  EXPECT(tall->init(47, 300, -1) == 0);
  s->setDisplayPort(tall, 1, 1);
  const std::vector<uint8_t> sides = around(s->barPort->bitmap()->buffer, 13 * 60);
  s->resize(60, 120);
  s->eraseSlider();
  s->setScrollPos(50.0f);
  EXPECT(s->sliderTop * 13 + int32_t(s->sliderBytes) > 13 * 60);
  EXPECT(around(s->barPort->bitmap()->buffer, 13 * 60) == sides);
  aObject* flat = new aObject;
  EXPECT(flat->init(0, 0, 10, 4, nullptr) == 0);
  flat->heightValue = 0;  // (an object can't be made 0 high: its port can't)
  s->addChild(flat);
  const float pos = s->scrollPos;
  e = at(EVENT_LEFT_DOWN, 55, 118);
  s->handleEvent(&e);
  e = at(EVENT_LEFT_UP, 55, 118);
  s->handleEvent(&e);
  e = at(EVENT_LEFT_DOWN, 55, 2);
  s->handleEvent(&e);
  e = at(EVENT_TIMER, 55, 2);
  s->handleEvent(&e);
  e = at(EVENT_LEFT_UP, 55, 2);
  s->handleEvent(&e);
  EXPECT(s->scrollPos == pos);
  delete s;  // flat with it (its only child)

  // The heap full: a pane gets no content (its asserts reported, then nothing), its events and display nothing; an
  // lObject's init gives 3; a taller content gets no thumb's pixels.
  ScrollPane* full = new ScrollPane;
  lObject* none = new lObject;
  ScrollPane* made = new ScrollPane;
  made->init(60, 60, 0, 0, static_cast<lPort*>(nullptr));
  tall = new lPort;
  EXPECT(tall->init(47, 300, -1) == 0);
  std::vector<void*> fill;
  for (uint32_t size = 0x10000; size >= 8; size /= 2)
    while (void* b = logisticsHeap->malloc(size)) fill.push_back(b);
  asserts = 0;
  full->init(60, 60, 0, 0, static_cast<lPort*>(nullptr));
  EXPECT(asserts >= 1 && full->fullPort == nullptr);
  e = at(EVENT_LEFT_DOWN, 55, 30);
  full->handleEvent(&e);
  full->display();
  EXPECT(none->init(0, 0, 8, 8, nullptr, nullptr) == 3);
  lPort* const old = made->fullPort;  // kept (deleting it would free room)
  made->setDisplayPort(tall, 0, 1);
  EXPECT(made->sliderHeight > 0 && made->sliderPixels == nullptr);
  made->setScrollPos(30.0f);
  for (void* b : fill) logisticsHeap->free(b);
  delete full;
  delete none;
  delete made;
  delete old;

  EXPECT(logisticsHeap->totalCoreLeft() == left);

  // A bar tile 0 high: no tiles (the original divides by it). Its port can't be made (no pixels to take), and the
  // file's memory is left (a quirk kept).
  const std::string zero = dir + "/zero";
  writeBar(zero, 0);
  std::snprintf(artPath, sizeof artPath, "zero/");
  s = new ScrollPane;
  s->init(60, 40, 0, 0, static_cast<lPort*>(nullptr));
  EXPECT(s->barPort != nullptr && s->barPixels != nullptr);
  delete s;

  logisticsHeap->walkHeap();
  EXPECT(logisticsHeap->heapState == 0);
  EXPECT(usedBlocks(logisticsHeap) == std::vector<uint32_t>{0x31c});  // the file's 0x312 bytes
  logisticsHeap->destroy();
  delete logisticsHeap;
  logisticsHeap = nullptr;
  guiFonts.blackFont = savedFont;
  std::memcpy(artPath, savedArt, sizeof artPath);
  std::filesystem::current_path(savedDir);
  assertHooks = savedHooks;
}

// The logistics controls' overruns the original has, guarded (FIX (A), docs/fixes.md): a text box whose buffer was made
// smaller than its length (backspace emptied or cut past the block), the scroll text filled past its 0x1000 bytes and
// read into a small buffer, the game list given more sessions than its lists hold, a slider as wide as its thumb or
// with no range, and the buttons, with their pictures, clicked, entered, left and deleted.
TEST(gui_logistics_controls_guards) {
  Gui g;
  const std::string dir = std::string(MCG_TEST_TMP) + "/gui_logistics_controls_guards";
  std::filesystem::create_directories(dir);
  setWriteFolder(dir);
  writePicture(dir + "/prefs_02.tga", 6, 9, 5);
  writePicture(dir + "/up.tga", 12, 8, 6);
  writePicture(dir + "/down.tga", 10, 7, 7);
  char savedArt[sizeof artPath];
  std::memcpy(savedArt, artPath, sizeof artPath);
  artPath[0] = 0;
  const std::filesystem::path savedDir = std::filesystem::current_path();
  std::filesystem::current_path(dir);
  aFont blank;
  aFont* const savedFont = guiFonts.blackFont;
  aFont* savedFonts[10][3];
  std::memcpy(savedFonts, guiFonts.fonts, sizeof savedFonts);
  guiFonts.blackFont = &blank;
  for (auto& row : guiFonts.fonts)
    for (aFont*& f : row) f = &blank;
  static int asserts = 0;
  asserts = 0;
  const AssertHooks savedHooks = assertHooks;
  assertHooks.showDialog = [](const char*, uint32_t) {
    ++asserts;
    assertState.errorReturn = ERROR_RETURN_IGNORE;
  };
  const LogGenHooks savedLog = logGenHooks;
  static int sounds = 0, updates = 0, cancels = 0;
  sounds = updates = cancels = 0;
  logGenHooks.playSample = [](uint32_t) { return int32_t(++sounds); };
  logGenHooks.updateDisplay = [] { return int32_t(++updates); };
  logGenHooks.cancel = [] { ++cancels; };
  logGenHooks.caretBlinkTime = [] { return uint32_t(530); };
  logisticsHeap = new UserHeap;
  EXPECT(logisticsHeap->init(0x100000, "LogisticsHeap") == 0);
  const uint32_t left = logisticsHeap->totalCoreLeft();
  lObject* screen = new lObject;
  EXPECT(screen->init(0, 0, 60, 40, nullptr, nullptr) == 0);
  aObject* const savedScreenWindow = events.screenWindow;
  events.screenWindow = screen;

  // The text box: 30 characters, then a buffer of 4 (initBuffer keeps the length): backspace on the equal buffers clears
  // `length` bytes and on different ones writes the byte before `length`, both kept inside the 4. The bytes each side
  // of the block as they were.
  auto* text = new lTextObject;
  EXPECT(text->lObject::init(0, 0, 40, 12, nullptr, nullptr) == 0);
  screen->addChild(text);
  text->font = &blank;
  text->initBuffer(40, 0);
  text->setStringBuffer("abcdefghijklmnopqrstuvwxyz0123");
  EXPECT(text->length == 30);
  text->initBuffer(4, 0);
  aEvent key = at(EVENT_CHAR, 0, 0);
  key.key = 8;
  const std::vector<uint32_t> blocks = usedBlocks(logisticsHeap);
  text->handleEvent(&key);
  EXPECT(text->length == 0);
  text->length = 10;
  text->buffer[0] = 'x';
  text->handleEvent(&key);
  EXPECT(text->length == 9);
  // The same on buffers ASan can see (plain new, 4 bytes): the equal case and the other, with a length past them.
  char* const heapBuffer = text->buffer;
  char* const heapOriginal = text->original;
  text->buffer = new char[4]();
  text->original = new char[4]();
  text->length = 30;
  text->cursor = 2;
  text->handleEvent(&key);
  EXPECT(text->length == 0);
  text->length = 30;
  text->cursor = 2;
  text->buffer[0] = 'x';
  text->handleEvent(&key);
  EXPECT(text->length == 29);
  delete[] text->buffer;
  delete[] text->original;
  text->buffer = heapBuffer;
  text->original = heapOriginal;
  logisticsHeap->walkHeap();  // the headers each side of the 4 bytes as they were
  EXPECT(logisticsHeap->heapState == 0);
  EXPECT(usedBlocks(logisticsHeap) == blocks);
  // A key past the buffer's room, Cancel and Enter, a focus, a timer.
  text->length = 0;
  for (uint8_t k : {uint8_t('a'), uint8_t('b'), uint8_t('c'), uint8_t('d'), uint8_t(0x1b), uint8_t(0xd)}) {
    key.key = k;
    text->handleEvent(&key);
  }
  EXPECT(cancels == 1);
  aEvent focus = at(0x1e, 0, 0);
  focus.wParam = 7;
  text->handleEvent(&focus);
  aEvent timer = at(EVENT_TIMER, 0, 0);
  text->handleEvent(&timer);
  focus.wParam = 8;
  text->handleEvent(&focus);

  // The scroll text: 120 lines of 70 characters fill its 0x1000 bytes and no more; the lines read into a buffer of 8, one
  // of 1, none, and past the last line.
  auto* scroll = new lScrollTextObject;
  EXPECT(scroll->init(0, 0, 30, 40, nullptr) == 0);
  screen->addChild(scroll);
  const std::vector<uint8_t> textSides = around(reinterpret_cast<const uint8_t*>(scroll->textBuffer), 0x1001);
  const std::string line(70, 'q');
  for (int32_t k = 0; k < 120; ++k) scroll->Print(line.c_str(), 0xc);
  EXPECT(scroll->textLength <= 0x1000);
  scroll->Print(nullptr, 0xc);
  std::string wrapped = std::string(300, 'w');
  for (size_t k = 5; k < wrapped.size(); k += 7) wrapped[k] = ' ';
  scroll->Clear();
  scroll->PrintWrapped(wrapped.data(), 0x1f, 20);
  scroll->ReceiveClick(0, 3);
  scroll->ReceiveClick(1, 3);
  scroll->ReceiveClick(-1, 3);
  scroll->CalcFirstPixel(-50);
  scroll->CalcFirstPixel(5000);
  std::vector<char> out(8, 'z');
  scroll->Clear();
  scroll->Print("one", 0x1f);
  scroll->Print("two", 0x1f);
  EXPECT(scroll->getTextLine(1, out.data(), 8) == -1);
  EXPECT(out[7] == 0);
  EXPECT(scroll->getTextLine(9, out.data(), 8) == 0);
  scroll->getTextLine(1, out.data(), 1);
  scroll->getTextLine(1, nullptr, 8);
  scroll->getTextLine(1, out.data(), 0);
  EXPECT(around(reinterpret_cast<const uint8_t*>(scroll->textBuffer), 0x1001) == textSides);
  // Its tab moved by the mouse while grabbed, with the bug-fix switch off (nothing: the original's crash) and on (the
  // box found through the parent, the text scrolled); with no box above it, nothing either way.
  scroll->scrolling = -1;
  scroll->resize(30, 100);
  for (int32_t k = 0; k < 80; ++k) scroll->Print("line", 0x1f);
  aEvent move = at(EVENT_MOUSE_MOVE, 5, 400);
  aEvent down = at(EVENT_LEFT_DOWN, 5, 5);
  aEvent up = at(EVENT_LEFT_UP, 5, 5);
  const bool savedFixes = mcfix::options().bugFixes;
  mcfix::options().bugFixes = false;
  const int32_t tabY = scroll->tab->y();
  scroll->tab->handleEvent(&down);
  scroll->tab->handleEvent(&move);
  scroll->tab->handleEvent(&up);
  EXPECT(scroll->tab->y() == tabY && scroll->firstPixel == 0);
  mcfix::options().bugFixes = true;
  scroll->tab->handleEvent(&down);
  scroll->tab->handleEvent(&move);
  scroll->tab->handleEvent(&up);
  EXPECT(scroll->tab->y() > tabY && scroll->firstPixel > 0);
  scroll->tab->parent = nullptr;
  scroll->tab->handleEvent(&down);
  scroll->tab->handleEvent(&move);
  scroll->tab->handleEvent(&up);
  scroll->tab->parent = scroll;
  mcfix::options().bugFixes = savedFixes;

  // The game list: 100 sessions each of which is empty (the deleted list holds 64) or has players (the games, 64),
  // from a SessionManager whose DirectPlay reports them.
  static int32_t sessionCount = 0;
  static int32_t withPlayers = 0;
  static int32_t roundBase = 0;
  struct Sessions : TestDirectPlay {
    int32_t EnumSessions(const DPSESSIONDESC2*, uint32_t, DPENUMSESSIONSCALLBACK2 callback, void* context,
                         uint32_t) override {
      for (int32_t k = 0; k < sessionCount; ++k) {
        DPSESSIONDESC2 d;
        d.dwSize = sizeof d;
        const uint32_t first = uint32_t(k + 1 + 1000 * withPlayers + 100000 * roundBase);
        std::memcpy(&d.guidInstance, &first, 4);
        d.dwMaxPlayers = 4;
        d.dwCurrentPlayers = uint32_t(k & 3);
        d.lpszSessionNameA = "game";
        uint32_t timeout = 0;
        if (!callback(&d, &timeout, 0, context)) break;
      }
      return DP_OK;
    }
    int32_t EnumPlayers(const LinkUpGuid*, DPENUMPLAYERSCALLBACK2 callback, void* context, uint32_t) override {
      DPNAME name;
      for (int32_t k = 0; k < withPlayers; ++k) callback(uint32_t(k + 1), DPPLAYERTYPE_PLAYER, &name, 0, context);
      return DP_OK;
    }
  };
  Sessions sessions;
  SessionManager& manager = testSessionClear();
  IDirectPlay3* const savedDirectPlay = manager.directPlay;
  manager.directPlay = &sessions;
  MultiPlayer mplayer;
  mplayer.sessionManager = &manager;
  void* const savedMPlayer = events.MPlayer;
  events.MPlayer = &mplayer;
  const int32_t savedDeleted = nextDeletedSession;
  auto* games = new GameList;
  EXPECT(games->init(0, 0, 40, 40, nullptr) == 0);
  screen->addChild(games);
  aEvent poll = at(EVENT_TIMER, 0, 0);
  sessionCount = 64;
  withPlayers = 0;
  for (int32_t round = 0; round < 3; ++round) {
    roundBase = round;
    games->handleEvent(&poll);
  }
  EXPECT(nextDeletedSession == 64);
  withPlayers = 1;
  roundBase = 9;
  games->handleEvent(&poll);
  EXPECT(games->numGames == 64);
  aEvent click = at(EVENT_LEFT_DOWN, 3, 3);
  games->handleEvent(&click);
  EXPECT(games->selected == 0);
  games->selected = -1;
  EXPECT(games->getSelectedGame() == &games->guids[0][0] - 4 || games->numGames == 0);
  games->selected = 70;
  games->getSelectedGame();
  nextDeletedSession = savedDeleted;
  events.MPlayer = savedMPlayer;
  FIDPSession::ClearList(manager.sessions);
  testSessionClear();
  manager.directPlay = savedDirectPlay;

  // The slider as wide as its thumb, a range of nothing and its ends, clicked, dragged and let go.
  auto* slider = new lSlider;
  EXPECT(slider->init(0, 0, 6, 10, nullptr) == 0);
  screen->addChild(slider);
  for (int32_t range : {0, 10, -10}) {
    slider->minValue = 0;
    slider->maxValue = range;
    for (int32_t value : {0, 5, 1000000, -1000000, 0x7fffffff, int32_t(0x80000000)}) {
      slider->setCurrentValue(value);
      slider->draw();
    }
    for (int32_t type : {EVENT_LEFT_DOWN, EVENT_MOUSE_MOVE, EVENT_LEFT_UP}) {
      aEvent e = at(type, 3, 4);
      slider->handleEvent(&e);
    }
  }
  slider->resize(60, 10);
  slider->draw();

  // The buttons: pictures bigger and smaller than the button, clicked, entered, left, disabled, and deleted.
  auto* button = new lButton;
  EXPECT(button->init(0, 0, 20, 10, nullptr) == 0);
  screen->addChild(button);
  button->draw();
  EXPECT(button->setUpPicture("up.tga") == 0);
  EXPECT(button->setDownPicture("down.tga") == 0);
  EXPECT(button->setOverPicture("up.tga") == 0);
  EXPECT(button->setGrayPicture("down.tga") == 0);
  EXPECT(button->setUpPicture("up.tga") == 0);
  EXPECT(button->setUpPicture("nowhere.tga") != 0);
  EXPECT(asserts == 1);
  button->enter();
  button->handleEvent(&click);
  button->leave();
  button->disabled = -1;
  button->handleEvent(&click);
  button->enter();
  button->draw();
  button->disabled = 0;
  button->draw();
  EXPECT(sounds >= 3 && updates == 1);
  delete button;

  events.screenWindow = savedScreenWindow;
  delete text;
  delete scroll;
  delete games;
  delete slider;
  delete screen;
  EXPECT(logisticsHeap->totalCoreLeft() == left);
  logisticsHeap->walkHeap();
  EXPECT(logisticsHeap->heapState == 0);
  logisticsHeap->destroy();
  delete logisticsHeap;
  logisticsHeap = nullptr;
  logGenHooks = savedLog;
  assertHooks = savedHooks;
  std::memcpy(guiFonts.fonts, savedFonts, sizeof savedFonts);
  guiFonts.blackFont = savedFont;
  std::memcpy(artPath, savedArt, sizeof artPath);
  std::filesystem::current_path(savedDir);
}

// The logistics dialogs (logdlg.cpp) on ASan's plain buffers and the logistics heap's walk: the texts wrapped in
// dialogs too narrow for a word, the refit text's commas, wrapText's last piece (FIX (A): the original goes on past
// the string's end), the purchase dialog's arrows to its limits, the keys and the buttons' clicks, and all deleted.
TEST(gui_logistics_dialogs_guards) {
  Gui g;
  const std::string dir = std::string(MCG_TEST_TMP) + "/gui_logistics_dialogs_guards/";
  std::filesystem::create_directories(dir + "logart");
  setWriteFolder(dir);
  for (const char* name : {"lspcb00", "lspcb01", "lspcb02", "lspcb03", "lspcb04", "lspcb05", "lspcb06", "lspcb07",
                           "lspcb09", "lspcbm00", "lspcbm01", "lspcbp00", "lspcbp01", "lspcbc00", "lspcbc01",
                           "lspcbv00", "lspcbv01"})
    writePicture(dir + "logart/" + name + ".tga", 40, 30, 9);
  writePicture(dir + "dbox_top.tga", 30, 8, 5);
  writePicture(dir + "dbox_middle.tga", 30, 4, 6);
  writePicture(dir + "dbox_bottom.tga", 30, 8, 7);
  writePicture(dir + "bh_okay.tga", 20, 10, 5);
  writePicture(dir + "bg_okay.tga", 20, 10, 6);
  for (int32_t k = 0; k <= 6; ++k) writePicture(dir + "logart/lsc_p" + std::to_string(k) + ".tga", 10, 16, uint8_t(0x40 + k));
  writePicture(dir + "logart/lsc_ph.tga", 6, 4, 0x50);
  writePicture(dir + "logart/lsc_pn.tga", 10, 16, 0x51);
  writePicture(dir + "logart/lsc_pg.tga", 6, 4, 0x52);
  writePicture(dir + "logart/lsc_pg1.tga", 6, 4, 0x53);
  char savedArt[sizeof artPath];
  std::memcpy(savedArt, artPath, sizeof artPath);
  artPath[0] = 0;
  const std::filesystem::path savedDir = std::filesystem::current_path();
  std::filesystem::current_path(dir);
  std::vector<uint8_t> fontData = dotFont();
  aFont dots;
  dots.data = fontData.data();
  for (int i = 0; i < 256; ++i) dots.colors[i] = uint8_t(i);
  aFont* const savedFonts[4] = {guiFonts.medBlackFont, guiFonts.medWhiteFont, guiFonts.medRedFont, guiFonts.medBlueFont};
  guiFonts.medBlackFont = guiFonts.medWhiteFont = guiFonts.medRedFont = guiFonts.medBlueFont = &dots;
  static int asserts = 0;
  asserts = 0;
  const AssertHooks savedHooks = assertHooks;
  assertHooks.showDialog = [](const char*, uint32_t) {
    ++asserts;
    assertState.errorReturn = ERROR_RETURN_IGNORE;
  };
  const LogGenHooks savedLog = logGenHooks;
  static int sounds = 0, updates = 0, darkens = 0, cancels = 0, results = 0, lastResult = 0, lastAmount = 0;
  sounds = updates = darkens = cancels = results = lastResult = lastAmount = 0;
  logGenHooks.playSample = [](uint32_t) { return int32_t(++sounds); };
  logGenHooks.updateDisplay = [] { return int32_t(++updates); };
  const LogDlgHooks savedDlg = logDlgHooks;
  logDlgHooks.darken = [](lPort*) { ++darkens; };
  const LogMainHooks savedMain = logMainHooks;
  logMainHooks.killTheGame = [] { ++cancels; };
  logisticsHeap = new UserHeap;
  EXPECT(logisticsHeap->init(0x100000, "LogisticsHeap") == 0);
  const uint32_t left = logisticsHeap->totalCoreLeft();
  aObject* screen = new aObject;
  EXPECT(screen->init(0, 0, 64, 48) == 0);
  aObject* const savedScreenWindow = events.screenWindow;
  events.screenWindow = screen;
  const int32_t savedPoints = ResourcePoints;
  ResourcePoints = 100;

  // The plain box: made, shown (the darkening once), the two flags drawn, its routine called, deleted.
  auto* box = new LogDialogBox;
  box->init(10, 10, 40, 30);
  screen->addChild(box);
  box->drawBackground();  // not shown yet: no backdrop to copy (FIX (A))
  EXPECT(darkens == 0 && box->backdrop == nullptr);
  box->setCallback([](int32_t r) { lastResult = r; ++results; });
  box->activate();
  EXPECT(darkens == 1 && box->backdrop != nullptr);
  box->setTwoButton(0);
  box->setSpinner(0);
  box->drawBackground();
  box->setTwoButton(-1);
  box->setSpinner(-1);
  box->drawBackground();
  box->deactivate(-1);
  EXPECT(results == 1 && lastResult == -1);
  box->activate();
  EXPECT(darkens == 2);
  delete box;

  // The purchase dialog: every picture type, the arrows to the points' limit and to zero, a click on each button, the
  // keys, the timer, a replaced port.
  auto* buy = new PurchaseDlg;
  buy->LogDialogBox::init(10, 10, 40, 30);
  screen->addChild(buy);
  lPort* given = new lPort;
  EXPECT(given->init(12, 9, -1) == 0);
  buy->init(0, 10, 5, "title", "text", given);
  buy->init(3, 10, 5, "title", "text", given);
  delete given;
  buy->setCallback([](int32_t r, int32_t amount) { lastResult = r; lastAmount = amount; ++results; });
  buy->activate();
  const int32_t gx = buy->globalX(), gy = buy->globalY();
  auto click = [&](int32_t type, int32_t x, int32_t y) {
    aEvent e = at(type, gx + x, gy + y);
    buy->handleEvent(&e);
  };
  for (int32_t type = 0; type < 8; ++type) {
    buy->type = type;
    buy->drawBackground();
    click(EVENT_LEFT_DOWN, 0x94, 0x55);
    click(EVENT_LEFT_UP, 0x94, 0x55);
    click(EVENT_LEFT_DOWN, 0x94, 0x5d);
    click(EVENT_LEFT_UP, 0x94, 0x5d);
  }
  buy->type = 0;
  buy->amount = 0;
  for (int32_t k = 0; k < 14; ++k) click(EVENT_LEFT_DOWN, 0x94, 0x55);
  EXPECT(buy->amount == 5);
  for (int32_t k = 0; k < 8; ++k) click(EVENT_LEFT_DOWN, 0x94, 0x5d);
  EXPECT(buy->amount == 0);
  aEvent tick = at(EVENT_TIMER, 0, 0);
  buy->handleEvent(&tick);
  purchaseUp = 1;
  buy->handleEvent(&tick);
  purchaseUp = 0;
  aEvent keyDown = at(EVENT_KEY_DOWN, 0, 0);
  keyDown.key = 0x41;
  buy->handleEvent(&keyDown);
  keyDown.key = 0xd;
  buy->handleEvent(&keyDown);
  EXPECT(lastResult == -1);
  buy->activate();
  keyDown.key = 0x1b;
  buy->handleEvent(&keyDown);
  EXPECT(lastResult == 0);
  buy->activate();
  click(EVENT_LEFT_DOWN, 0x80, 0x88);
  EXPECT(lastResult == 0);
  buy->activate();
  click(EVENT_LEFT_DOWN, 0x50, 0x88);
  EXPECT(lastResult == -1 && lastAmount == buy->amount);
  buy->init(1, 10, 1, nullptr, nullptr, nullptr);
  EXPECT(buy->spinner == 0);
  buy->drawBackground();
  delete buy;

  // The reusable dialog in a width of 30: a word wider than a line, spaces, nothing, the keys, the timer, the buttons.
  auto* reuse = new ReusableDialog;
  EXPECT(reuse->init(0, 0, 0, 0, nullptr) == 0);
  screen->addChild(reuse);
  const std::string wide(40, 'm');
  for (const std::string& text : {std::string("aaa bbb ccc ddd eee fff ggg hhh"), wide, wide + " " + wide, std::string(""),
                                  std::string("x"), std::string(29, 'y'), std::string(30, 'y') + " z"}) {
    reuse->setText(text.c_str());
    reuse->draw();
  }
  reuse->setText("aaa bbb ccc ddd eee fff ggg hhh");
  reuse->setTwoButton(-1);
  reuse->callbackRoutine = [](int32_t r) { lastResult = r; ++results; };
  reuse->timeout = 300;
  reuse->timeoutResult = 7;
  reuse->activate();
  reuse->draw();
  aEvent timer = at(EVENT_TIMER, 0, 0);
  reuse->handleEvent(&timer);
  EXPECT(lastResult == 7);
  reuse->callbackRoutine = [](int32_t r) { lastResult = r; ++results; };
  reuse->activate();
  keyDown.key = 0xd;
  reuse->handleEvent(&keyDown);
  EXPECT(lastResult == -1);
  EXPECT(reuse->callbackRoutine == nullptr);
  reuse->callbackRoutine = [](int32_t r) { lastResult = r; ++results; };
  reuse->activate();
  keyDown.key = 0x1b;
  reuse->handleEvent(&keyDown);
  EXPECT(lastResult == 0);
  keyDown.key = 0x20;
  reuse->handleEvent(&keyDown);
  reuse->activate();
  aEvent press = at(EVENT_LEFT_DOWN, reuse->button1->globalX() + 1, reuse->button1->globalY() + 1);
  reuse->handleEvent(&press);
  reuse->button1->draw();
  reuse->button1->held = -1;
  reuse->button1->draw();
  reuse->button1->held = 0;
  reuse->button1->disabled = -1;
  reuse->button1->draw();
  reuse->button1->handleEvent(&press);
  reuse->button1->disabled = 0;
  reuse->setTwoButton(0);
  reuse->activate();
  logLobbyFailedDialog(reuse, "the lobby failed, and then some");
  EXPECT(cancels == 0 && reuse->twoButton == 0);
  reuse->button1->callback()->exec();
  EXPECT(cancels == 1);
  delete reuse;

  // The refit dialog: the commas, the lines drawn once (the commas cut), wrapText on a string of exactly its size: its
  // last piece fits, so it stops there (FIX (A)).
  auto* refit = new RefitDialog;
  EXPECT(refit->init(0, 0, 0, 0, nullptr) == 0);
  screen->addChild(refit);
  for (const char* text : {"a,b,c", "none", "", "aaa bbb,ccc ddd eee fff,ggg"}) {
    refit->setText(text);
    refit->draw();
    refit->draw();
  }
  refit->setText("aaa bbb,ccc ddd eee fff,ggg");
  for (const std::string& text : {std::string("aaa bbb ccc ddd eee fff"), std::string("short"), std::string(""),
                                  std::string(40, 'q'), std::string("aaa bbb ccc ddd eee fff ggg hhh iii jjj")}) {
    char* exact = new char[text.size() + 1];
    std::memcpy(exact, text.c_str(), text.size() + 1);
    refit->wrapText(exact, 3);
    delete[] exact;
  }
  delete refit;
  delete screen;

  EXPECT(logisticsHeap->totalCoreLeft() == left);
  logisticsHeap->walkHeap();
  EXPECT(logisticsHeap->heapState == 0);
  logisticsHeap->destroy();
  delete logisticsHeap;
  logisticsHeap = nullptr;
  events.screenWindow = savedScreenWindow;
  ResourcePoints = savedPoints;
  logDlgHooks = savedDlg;
  logMainHooks = savedMain;
  logGenHooks = savedLog;
  assertHooks = savedHooks;
  guiFonts.medBlackFont = savedFonts[0];
  guiFonts.medWhiteFont = savedFonts[1];
  guiFonts.medRedFont = savedFonts[2];
  guiFonts.medBlueFont = savedFonts[3];
  std::memcpy(artPath, savedArt, sizeof artPath);
  std::filesystem::current_path(savedDir);
}

namespace {
void writeBytes(const std::string& path, const std::vector<uint8_t>& d);
// A master mission file: OpInfo with ScenarioNOperation and ScenarioNMission for N below `n`.
void writeMaster(const std::string& path, int32_t n) {
  FitIniFile fit;
  fit.create(path.c_str());
  fit.writeBlock("OpInfo");
  for (int32_t k = 0; k < n; ++k) {
    char name[40];
    std::snprintf(name, sizeof name, "Scenario%iOperation", k);
    fit.writeIdLong(name, k + 3);
    std::snprintf(name, sizeof name, "Scenario%iMission", k);
    fit.writeIdLong(name, k + 5);
  }
  fit.close();
}

// A save game: packet 0 is a FIT with the planet (when `withPlanet`), the mission number and the resource points.
void writeSave(const std::string& path, int32_t setting, int32_t mission, int32_t points, bool withPlanet) {
  const std::string temp = path + ".tmp";
  FitIniFile fit;
  fit.create(temp.c_str());
  if (withPlanet) {
    fit.writeBlock("Planet");
    fit.writeIdLong("Setting", setting);
  }
  fit.writeBlock("General");
  fit.writeIdLong("MissionNumber", mission);
  fit.writeBlock("ResourcePoints");
  fit.writeIdULong("numPoints", uint32_t(points));
  fit.close();
  File in;
  in.open(temp.c_str(), READ, 0x32);
  std::vector<uint8_t> bytes(in.fileSize());
  in.read(bytes.data(), int32_t(bytes.size()));
  in.close();
  PacketFile packets;
  packets.create(path.c_str());
  packets.reserve(1, 1);
  packets.writePacket(0, bytes.data(), int32_t(bytes.size()), 2);
  packets.close();
  std::filesystem::remove(temp);
}

// A generic screen's FIT: the background, `buttons` buttons (callback k % 12), then a text box and a list when asked.
void writeScreen(const std::string& path, int32_t buttons, bool list, bool palette, const char* art) {
  FitIniFile fit;
  fit.create(path.c_str());
  int32_t n = 1 + buttons + (list ? 2 : 0);
  fit.writeBlock("Elements");
  fit.writeIdLong("NumElements", n);
  int32_t at = 0;
  auto header = [&](int32_t type, int32_t w, int32_t h) {
    char name[16];
    std::snprintf(name, sizeof name, "Element%d", at++);
    fit.writeBlock(name);
    fit.writeIdLong("ElementType", type);
    fit.writeIdLong("Left", 2);
    fit.writeIdLong("Top", 3);
    fit.writeIdLong("Width", w);
    fit.writeIdLong("Height", h);
  };
  header(0, 60, 40);
  fit.writeIdString("NormalArt", art);
  fit.writeIdBoolean("UseBackPalette", palette ? 1 : 0);
  for (int32_t k = 0; k < buttons; ++k) {
    header(1, 20, 10);
    fit.writeIdString("NormalArt", k % 3 == 0 ? "NONE" : "g_up.tga");
    fit.writeIdString("GreyArt", "g_up.tga");
    fit.writeIdString("PressArt", k % 4 == 1 ? "NONE" : "g_up.tga");
    fit.writeIdString("OverArt", "g_up.tga");
    fit.writeIdLong("OverSFX", k);
    fit.writeIdLong("PressSFX", k + 1);
    fit.writeIdLong("Callback", k % 13 == 12 ? 99 : k % 12);
  }
  if (list) {
    header(1, 20, 10);
    fit.writeIdString("NormalArt", "g_up.tga");
    fit.writeIdString("GreyArt", "g_up.tga");
    fit.writeIdString("PressArt", "g_up.tga");
    fit.writeIdString("OverArt", "g_up.tga");
    fit.writeIdLong("OverSFX", 1);
    fit.writeIdLong("PressSFX", 2);
    fit.writeIdLong("Callback", 8);
    header(5, 30, 60);
    fit.writeIdString("NormalArt", "g_up.tga");
    fit.writeIdBoolean("SavePane", 1);
  }
  fit.close();
}
}  // namespace

// MC1-232: the file list and the generic screen where the original runs off its memory: a palette file shorter than
// its 0x312 bytes (FIX (A): read as zeros), a multiplayer list with a save pane and a mission (a null name: the original
// sorts it; FIX (A)), a folder with nothing in it, clicks off the rows and beyond the last one, the selection out of
// range, a list resized to the bar's size, the screens' every branch and all deleted.
TEST(gui_logistics_screens_guards) {
  Gui g;
  const std::string dir = std::string(MCG_TEST_TMP) + "/gui_logistics_screens_guards/";
  std::filesystem::remove_all(dir);
  std::filesystem::create_directories(dir + "logart");
  std::filesystem::create_directories(dir + "saves");
  std::filesystem::create_directories(dir + "empty");
  std::filesystem::create_directories(dir + "missions");
  std::filesystem::create_directories(dir + "movies");
  setWriteFolder(dir);
  writeBar(dir, 14);
  writePicture(dir + "logart/splashscroll.tga", 13, 14, 0x21);
  writePicture(dir + "logart/splashsupbup.tga", 13, 15, 0x22);
  writePicture(dir + "logart/splashsdnbup.tga", 13, 15, 0x23);
  writePicture(dir + "g_bg.tga", 60, 40, 5);
  writePicture(dir + "g_up.tga", 20, 10, 6);
  writeBytes(dir + "short.tga", std::vector<uint8_t>(40, 0x55));
  writeMaster(dir + "missions/mechcmdr1.fit", 4);
  writeMaster(dir + "missions/xmechcmdr1.fit", 4);
  writeSave(dir + "saves/b.sav", 0, 1, 700, true);
  writeSave(dir + "saves/a.sav", 1, 2, 90, true);
  writeSave(dir + "saves/c.sav", 0, 0, 5, false);
  writeBytes(dir + "saves/m.mpk", {1});
  writeBytes(dir + "saves/Z.MPK", {1});
  writeSave(dir + "saves/s.sol", 0, 3, 8, true);
  writeScreen(dir + "main.fit", 12, false, true, "g_bg.tga");
  writeScreen(dir + "fileA.fit", 3, true, false, "g_bg.tga");
  writeScreen(dir + "plain.fit", 2, false, false, "g_bg.tga");
  writeScreen(dir + "tiny.fit", 0, false, true, "g_bg.tga");
  char savedArt[sizeof artPath], savedSave[sizeof savePath], savedMissions[sizeof missionPath],
      savedMovies[sizeof CDmoviePath];
  std::memcpy(savedArt, artPath, sizeof artPath);
  std::memcpy(savedSave, savePath, sizeof savePath);
  std::memcpy(savedMissions, missionPath, sizeof missionPath);
  std::memcpy(savedMovies, CDmoviePath, sizeof CDmoviePath);
  artPath[0] = 0;
  std::snprintf(savePath, sizeof savePath, "saves/");
  std::snprintf(missionPath, sizeof missionPath, "missions/");
  std::snprintf(CDmoviePath, sizeof CDmoviePath, "movies/");
  const std::filesystem::path savedDir = std::filesystem::current_path();
  std::filesystem::current_path(dir);
  std::vector<uint8_t> fontData = dotFont();
  aFont dots;
  dots.data = fontData.data();
  for (int i = 0; i < 256; ++i) dots.colors[i] = uint8_t(i);
  aFont* const savedFonts[4] = {guiFonts.lgBlackFont, guiFonts.lgGreyFont, guiFonts.lgWhiteFont, guiFonts.blackFont};
  guiFonts.lgBlackFont = guiFonts.lgGreyFont = guiFonts.lgWhiteFont = guiFonts.blackFont = &dots;
  static int asserts = 0, plays = 0, palettes = 0, gameCalls = 0;
  asserts = plays = palettes = gameCalls = 0;
  const AssertHooks savedHooks = assertHooks;
  assertHooks.showDialog = [](const char*, uint32_t) {
    ++asserts;
    assertState.errorReturn = ERROR_RETURN_IGNORE;
  };
  const LogGenHooks savedLog = logGenHooks;
  logGenHooks.playSample = [](uint32_t) { return int32_t(++plays); };
  logGenHooks.updateDisplay = [] { return 0; };
  logGenHooks.cancel = [] { ++gameCalls; };
  logGenHooks.activatePalette = [](const uint8_t*, int32_t, int32_t) { ++palettes; };
  logGenHooks.activateGamePalette = [](int32_t, int32_t) { ++palettes; };
  const GenericScreenCallbacks savedCallbacks = genericScreenCallbacks;
  GenericScreenCallbacks& cb = genericScreenCallbacks;
  cb.newCampaign = cb.saveScreen = cb.loadScreen = cb.showPreferences = cb.connectScreen = cb.replayCinema =
      cb.returnToGame = cb.gameOverMan = cb.loadGame = cb.saveGame = cb.deleteGame = [] { ++gameCalls; };
  const LogisticsFields savedFields = logFields;
  const int32_t savedPhys = int32_t(memoryTotalPhys), savedDemo = InDemo, savedSolo = Solo, savedLoading = LoadingSolo;
  logisticsHeap = new UserHeap;
  EXPECT(logisticsHeap->init(0x100000, "LogisticsHeap") == 0);
  const uint32_t left = logisticsHeap->totalCoreLeft();
  aObject* screen = new aObject;
  EXPECT(screen->init(0, 0, 64, 48) == 0);
  aObject* const savedScreenWindow = events.screenWindow;
  events.screenWindow = screen;
  const int32_t savedPoints = ResourcePoints;
  ResourcePoints = 100;

  auto loadScreen = [&](const char* name) {
    FitIniFile fit;
    EXPECT(fit.open((dir + name).c_str(), READ, 0x32) == 0);
    auto* made = new GenericScreen;
    made->init(&fit);
    fit.close();
    return made;
  };
  auto key = [&](aObject* o, int32_t type, int32_t code) {
    aEvent e = at(type, 0, 0);
    e.key = code;
    o->handleEvent(&e);
  };

  // A palette file shorter than 0x312 bytes, and a screen with no list or buttons at all.
  GenericScreen* tiny = loadScreen("tiny.fit");
  uint8_t* oldPalette = tiny->palette;
  uint8_t* shortPalette = tiny->getPaletteFromArt("short.tga");
  EXPECT(shortPalette != nullptr && shortPalette[0] == (0x55 >> 2) && shortPalette[0x2ff] == 0);
  tiny->palette = oldPalette;
  logisticsHeap->free(shortPalette);
  logFields.missionNumber = -1;
  logFields.currentScreen = tiny;
  logFields.mainScreen = logFields.fileScreenA = logFields.fileScreenB = logFields.fileScreenC = nullptr;
  tiny->ShowGUIWindow(0);
  tiny->ShowGUIWindow(1);
  key(tiny, 9, 0x1b);
  EXPECT(gameCalls == 1);
  tiny->destroy();
  delete tiny;

  // The main screen: every button state, the movie there and missing, the demo, the low memory, solo.
  GenericScreen* mainScreen = loadScreen("main.fit");
  screen->addChild(mainScreen);
  for (int32_t k : {2, 3, 4, 5, 6, 7, 10}) EXPECT(mainScreen->numElements > k && dynamic_cast<lButton*>(mainScreen->elements[k]) != nullptr);
  logFields.mainScreen = mainScreen;
  logFields.currentScreen = mainScreen;
  logFields.fileScreenA = logFields.fileScreenB = logFields.fileScreenC = nullptr;
  for (int32_t mission : {-1, 0, 3})
    for (int32_t solo : {0, 1})
      for (int32_t demo : {0, 1}) {
        logFields.missionNumber = mission;
        Solo = solo;
        InDemo = demo;
        memoryTotalPhys = demo ? 1000u : 0x7fffffffu;
        mainScreen->ShowGUIWindow(1);
      }
  writeBytes(dir + "movies/opening.smk", {1});
  InDemo = 1;
  mainScreen->ShowGUIWindow(1);
  std::filesystem::remove(dir + "movies/opening.smk");
  InDemo = 0;
  memoryTotalPhys = 0x7fffffffu;
  Solo = 0;
  for (int32_t k = 0; k < mainScreen->numElements; ++k)
    if (auto* b = dynamic_cast<lButton*>(mainScreen->elements[k])) {
      aEvent e = at(EVENT_LEFT_DOWN, b->globalX() + 1, b->globalY() + 1);
      b->handleEvent(&e);
    }
  EXPECT(asserts == 0);
  mainScreen->destroy();
  screen->removeChild(mainScreen);
  delete mainScreen;
  logFields.mainScreen = logFields.currentScreen = nullptr;

  // A screen with a list: the saves, solo saves, multiplayer, with and without a save pane and a mission.
  GenericScreen* files = loadScreen("fileA.fit");
  screen->addChild(files);
  FileScrollPane* list = files->filePane;
  EXPECT(list != nullptr);
  logFields.fileScreenA = files;
  logFields.fileScreenB = files;
  logFields.currentScreen = files;
  for (int32_t mission : {-1, 2})
    for (int32_t pane : {0, 1})
      for (int32_t multiplayer : {0, 1})
        for (int32_t loading : {0, 1}) {
          logFields.missionNumber = mission;
          list->savePane = pane;
          list->multiplayer = multiplayer;
          LoadingSolo = loading;
          files->ShowGUIWindow(1);
          list->display();
          list->draw();
          EXPECT(list->count >= 0);
          for (int32_t k = 0; k < list->count; ++k) EXPECT(list->names[k] != nullptr);
        }
  logFields.missionNumber = 2;
  list->savePane = 1;
  list->multiplayer = 0;
  events.CurPlanet = 1;
  logisticsHeap->free(list->directory);  // (the original leaves the old folder name in the heap)
  list->setStartDirectory("saves/");
  list->getAllFiles(".sav", true);
  list->getAllFiles(".sav", false);
  list->getAllFiles(".SOL", true);
  events.CurPlanet = 0;
  for (int32_t index : {-5, 0, 1, 2, 3, 40, list->count - 1, list->count, list->count + 1}) list->setSelectedFile(index);
  for (int32_t x : {-3, 0, 5, 20, 400})
    for (int32_t y : {-3, 0, 5, 14, 40, 90, 4000}) list->getFileAtPosition(x, y);
  for (int32_t type : {1, 4, 7, 0x10, 0x13, 0x1e}) {
    aEvent e = at(type, list->globalX() + 3, list->globalY() + 3);
    list->handleEvent(&e);
    e = at(type, list->globalX() + 3, list->globalY() + 12);
    list->handleEvent(&e);
    e = at(type, list->globalX() + 3, list->globalY() + 5000);
    list->handleEvent(&e);
  }
  EXPECT(asserts == 0);
  // Multiplayer with a save pane and a mission: the extra slot has no name (FIX (A)).
  list->multiplayer = -1;
  list->setMultiplayer(1);
  for (int32_t k = 0; k < list->count; ++k) EXPECT(list->names[k] != nullptr);
  list->setMultiplayer(0);
  // A folder with nothing in it.
  logFields.missionNumber = -1;
  logisticsHeap->free(list->directory);
  list->setStartDirectory("empty/");
  list->getAllFiles(".sav", true);
  list->setSelectedFile(0);
  for (int32_t type : {1, 0x10}) {
    aEvent e = at(type, list->globalX() + 3, list->globalY() + 3);
    list->handleEvent(&e);
  }
  list->draw();
  list->display();
  key(files, 9, 0x1b);
  files->ShowGUIWindow(0);
  files->destroy();
  screen->removeChild(files);
  delete files;
  logFields.fileScreenA = logFields.fileScreenB = logFields.currentScreen = nullptr;

  // A screen with buttons and no list, as a file screen would be (no list: only the plain draw).
  GenericScreen* plain = loadScreen("plain.fit");
  screen->addChild(plain);
  logFields.fileScreenA = logFields.fileScreenB = nullptr;
  logFields.currentScreen = plain;
  plain->ShowGUIWindow(1);
  plain->ShowGUIWindow(0);
  plain->destroy();
  screen->removeChild(plain);
  delete plain;
  delete screen;

  EXPECT(logisticsHeap->totalCoreLeft() == left);
  logisticsHeap->walkHeap();
  EXPECT(logisticsHeap->heapState == 0);
  logisticsHeap->destroy();
  delete logisticsHeap;
  logisticsHeap = nullptr;
  events.screenWindow = savedScreenWindow;
  ResourcePoints = savedPoints;
  logFields = savedFields;
  genericScreenCallbacks = savedCallbacks;
  logGenHooks = savedLog;
  assertHooks = savedHooks;
  memoryTotalPhys = uint32_t(savedPhys);
  InDemo = savedDemo;
  Solo = savedSolo;
  LoadingSolo = savedLoading;
  guiFonts.lgBlackFont = savedFonts[0];
  guiFonts.lgGreyFont = savedFonts[1];
  guiFonts.lgWhiteFont = savedFonts[2];
  guiFonts.blackFont = savedFonts[3];
  std::memcpy(artPath, savedArt, sizeof artPath);
  std::memcpy(savePath, savedSave, sizeof savePath);
  std::memcpy(missionPath, savedMissions, sizeof missionPath);
  std::memcpy(CDmoviePath, savedMovies, sizeof CDmoviePath);
  std::filesystem::current_path(savedDir);
  (void)plays;
  (void)palettes;
}

// MC1-233's guards (FIX (A), docs/fixes.md): SMUTI's file under 2 bytes, a text cut short by its end, a color digit past
// the table, a line past its 256-byte buffer, and widths too small for a letter; a splash screen's blocks (a negative
// or past-the-end number) and its fourth element when it has fewer; a chat line taller than its pane.
TEST(gui_logistics_splash_chat_guards) {
  Gui g;
  const std::string dir = std::string(MCG_TEST_TMP) + "/gui_logistics_splash_chat_guards/";
  std::filesystem::remove_all(dir);
  std::filesystem::create_directories(dir + "logart");
  setWriteFolder(dir);
  writeBar(dir, 14);
  writePicture(dir + "logart/splashscroll.tga", 13, 14, 0x21);
  writePicture(dir + "logart/splashsupbup.tga", 13, 15, 0x22);
  writePicture(dir + "logart/splashsdnbup.tga", 13, 15, 0x23);
  writePicture(dir + "logart/lsbdw04.tga", 40, 10, 0x24);
  for (const char* chatPicture : {"lsbdw05", "lsbdw06", "lsbdw07"}) writePicture(dir + chatPicture + std::string(".tga"), 12, 10, 0x26);
  writePicture(dir + "g_bg.tga", 60, 40, 5);
  writePicture(dir + "g_up.tga", 20, 10, 6);
  writeBytes(dir + "none.txt", {});
  writeBytes(dir + "one.txt", {65});
  writeBytes(dir + "two.txt", {65, 66, 0x25, 0x63, 66, 0x25});
  auto writeSplash = [&](const char* name, bool blocks, int32_t extra) {
    FitIniFile fit;
    fit.create((dir + name).c_str());
    const int32_t n = 1 + 2 + extra;
    fit.writeBlock("Elements");
    fit.writeIdLong("NumElements", n);
    if (blocks) {
      fit.writeBlock("Blocks");
      fit.writeIdLong("Block Count", 2);
      for (int32_t b = 0; b < 2; ++b) {
        char key[16];
        std::snprintf(key, sizeof key, "Block%d", b);
        std::vector<uint8_t> v(static_cast<size_t>(n), static_cast<uint8_t>(b + 1));
        fit.writeIdUCharArray(key, v.data(), uint32_t(n));
      }
    }
    for (int32_t k = 0; k < n; ++k) {
      char key[16];
      std::snprintf(key, sizeof key, "Element%d", k);
      fit.writeBlock(key);
      fit.writeIdLong("ElementType", k == 0 ? 0 : 1);
      fit.writeIdLong("Left", 2);
      fit.writeIdLong("Top", 3);
      fit.writeIdLong("Width", 20);
      fit.writeIdLong("Height", 10);
      fit.writeIdString("NormalArt", k == 0 ? "g_bg.tga" : "g_up.tga");
      if (k == 0) {
        fit.writeIdBoolean("UseBackPalette", 0);
        continue;
      }
      fit.writeIdString("GreyArt", "NONE");
      fit.writeIdString("PressArt", "NONE");
      fit.writeIdString("OverArt", "NONE");
      fit.writeIdLong("OverSFX", 1);
      fit.writeIdLong("PressSFX", 2);
      fit.writeIdLong("Callback", k == 1 ? 0xc : 0x29);
    }
    fit.close();
  };
  writeSplash("big.fit", true, 3);
  writeSplash("small.fit", false, 0);
  char savedArt[sizeof artPath];
  std::memcpy(savedArt, artPath, sizeof artPath);
  artPath[0] = 0;
  const std::filesystem::path savedDir = std::filesystem::current_path();
  std::filesystem::current_path(dir);
  std::vector<uint8_t> fontData = dotFont();
  aFont dots;
  dots.data = fontData.data();
  for (int i = 0; i < 256; ++i) dots.colors[i] = uint8_t(i);
  aFont* savedTable[10][3];
  std::memcpy(savedTable, guiFonts.fonts, sizeof savedTable);
  aFont* const savedFonts[5] = {guiFonts.lgBlackFont, guiFonts.lgGreyFont, guiFonts.lgWhiteFont, guiFonts.blackFont,
                                guiFonts.greenFont};
  guiFonts.lgBlackFont = guiFonts.lgGreyFont = guiFonts.lgWhiteFont = guiFonts.blackFont = guiFonts.greenFont = &dots;
  for (auto& row : guiFonts.fonts)
    for (auto& f : row) f = &dots;
  static int asserts = 0, calls = 0;
  asserts = calls = 0;
  const AssertHooks savedHooks = assertHooks;
  assertHooks.showDialog = [](const char*, uint32_t) {
    ++asserts;
    assertState.errorReturn = ERROR_RETURN_IGNORE;
  };
  const LogGenHooks savedLog = logGenHooks;
  logGenHooks.playSample = [](uint32_t) { return int32_t(0); };
  logGenHooks.updateDisplay = [] { return 0; };
  logGenHooks.cancel = [] { ++calls; };
  logGenHooks.activatePalette = [](const uint8_t*, int32_t, int32_t) {};
  logGenHooks.activateGamePalette = [](int32_t, int32_t) {};
  const SplashHooks savedSplash = splashHooks;
  for (auto& m : splashHooks.menu) m = [] { ++calls; };
  const ChatHooks savedChat = chatHooks;
  chatHooks = ChatHooks{};
  const LogisticsFields savedFields = logFields;
  logisticsHeap = new UserHeap;
  EXPECT(logisticsHeap->init(0x100000, "LogisticsHeap") == 0);
  const uint32_t left = logisticsHeap->totalCoreLeft();
  aObject* screen = new aObject;
  EXPECT(screen->init(0, 0, 64, 48) == 0);
  aObject* const savedScreenWindow = events.screenWindow;
  events.screenWindow = screen;

  // SMUTI::init: a file of no byte and of one (the terminator at size - 2), then one of six.
  SMUTI& smuti = application->smuti;
  for (const char* file : {"none.txt", "one.txt", "two.txt"}) smuti.init(file, nullptr, 40);
  EXPECT(asserts == 0);

  // SMUTI::process: every cut-short code, digits past the table, a long line, and widths from 0.
  std::vector<std::string> texts = {"%", "%f", "%fc", "%fc9", "%fc7x", "%t", "%t40", "%c", "%cab", "%cabc%", "a%nb%%c", "%q%z",
                                    std::string(600, 'w'), std::string(300, ' ') + "x", "%fl%fs%fm%fL%fS%fM end"};
  aPort* target = new aPort;
  EXPECT(target->init(40, 30) == 0);
  for (const std::string& text : texts)
    for (int32_t width : {0, 1, 5, 40, 300})
      for (int32_t y : {-3, 0, 12, 29, 40}) {
        std::vector<uint8_t> copy(text.begin(), text.end());
        copy.resize(copy.size() + 16, 0);
        smuti.process(copy.data(), y & 1 ? target : nullptr, width, y);
      }
  {
    std::vector<uint8_t> longWord(700, 'w');
    longWord.resize(716, 0);
    smuti.process(longWord.data(), nullptr, 600, 0);
  }
  target->destroy();
  delete target;
  EXPECT(asserts == 0);

  // A splash screen: the blocks (numbers past both ends), and the timed element when there are fewer than four.
  auto load = [&](const char* name) {
    FitIniFile fit;
    EXPECT(fit.open((dir + name).c_str(), READ, 0x32) == 0);
    auto* made = new MCSplashScreen;
    made->init(&fit);
    fit.close();
    return made;
  };
  MCSplashScreen* big = load("big.fit");
  EXPECT(big->blockCount == 2 && big->numElements == 6);
  for (int32_t index : {-7, -1, 0, 1, 2, 9}) big->showBlock(index);
  logFields.missionNumber = -1;
  logFields.mainScreen = logFields.fileScreenA = logFields.fileScreenB = logFields.fileScreenC = nullptr;
  logFields.currentScreen = big;
  logFields.splashA = big;
  logFields.splashB = nullptr;
  big->ShowGUIWindow(1);
  big->ShowGUIWindow(0);
  MCSplashScreen* small = load("small.fit");
  EXPECT(small->numElements == 3 && small->blockCount == -1);
  small->showBlock(0);
  logFields.currentScreen = small;
  logFields.splashA = small;
  small->ShowGUIWindow(1);
  small->ShowGUIWindow(0);
  logFields.splashA = nullptr;
  logFields.splashB = small;
  small->ShowGUIWindow(1);
  small->ShowGUIWindow(0);
  EXPECT(asserts == 0);
  delete small;
  delete big;

  // The chat window: a line taller than its pane, no players, a narrow window, reset and resize.
  auto* chat = new LogChatWindow;
  chat->init(0, 0, 200, 60, 190 * 20);
  screen->addChild(chat);
  for (const char* line : {"a", "alpha beta gamma delta epsilon zeta eta theta iota kappa lambda mu nu xi omicron pi rho sigma",
                           "%n%n%n%n%n%n%n%n%n%n%n%n%n%n%n%n%n%n%n%n%n%n%n%n%n%n%n%n%n%n"}) {
    chat->processChatString(0, line, 4);
    chat->processChatString(5, line, -1);
  }
  const uint8_t message[] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 'h', 'i', 0};
  chat->handleNetworkMessage(0, message);
  chat->reset();
  chat->resize(90);
  chat->processChatString(0, "after", 6);
  chat->resize(60);
  chat->destroy();
  delete chat;
  EXPECT(asserts == 0);

  delete screen;
  EXPECT(logisticsHeap->totalCoreLeft() == left);
  logisticsHeap->walkHeap();
  EXPECT(logisticsHeap->heapState == 0);
  logisticsHeap->destroy();
  delete logisticsHeap;
  logisticsHeap = nullptr;
  events.screenWindow = savedScreenWindow;
  logFields = savedFields;
  chatHooks = savedChat;
  splashHooks = savedSplash;
  logGenHooks = savedLog;
  assertHooks = savedHooks;
  std::memcpy(guiFonts.fonts, savedTable, sizeof savedTable);
  guiFonts.lgBlackFont = savedFonts[0];
  guiFonts.lgGreyFont = savedFonts[1];
  guiFonts.lgWhiteFont = savedFonts[2];
  guiFonts.blackFont = savedFonts[3];
  guiFonts.greenFont = savedFonts[4];
  std::memcpy(artPath, savedArt, sizeof artPath);
  std::filesystem::current_path(savedDir);
  (void)calls;
}

// MC1-400: the connect screen's Internet button stays grayed out whatever the session manager offers, and its help shows
// while the mouse is over it and goes when it leaves; a click does nothing but the disabled sound.
TEST(gui_logistics_internet_button_is_grayed_with_help) {
  Gui g;
  const std::string dir = std::string(MCG_TEST_TMP) + "/gui_logistics_internet_button/";
  std::filesystem::remove_all(dir);
  std::filesystem::create_directories(dir + "data/tiles");
  setWriteFolder(dir);
  writeBytes(dir + "data/tiles/gtiles90.pak", {});
  writePicture(dir + "g_bg.tga", 60, 40, 5);
  writePicture(dir + "g_up.tga", 20, 10, 6);
  {
    FitIniFile fit;
    fit.create((dir + "mpscreen.fit").c_str());
    fit.writeBlock("Elements");
    fit.writeIdLong("NumElements", 6);
    for (int32_t k = 0; k < 6; ++k) {
      char key[16];
      std::snprintf(key, sizeof key, "Element%d", k);
      fit.writeBlock(key);
      fit.writeIdLong("ElementType", k == 0 ? 0 : 1);
      fit.writeIdLong("Left", k == 0 ? 0 : 390);
      fit.writeIdLong("Top", k == 0 ? 0 : 109 + 31 * k);
      fit.writeIdLong("Width", k == 0 ? 60 : 175);
      fit.writeIdLong("Height", k == 0 ? 40 : 28);
      fit.writeIdString("NormalArt", k == 0 ? "g_bg.tga" : "g_up.tga");
      if (k == 0) {
        fit.writeIdBoolean("UseBackPalette", 0);
        continue;
      }
      fit.writeIdString("GreyArt", "NONE");
      fit.writeIdString("PressArt", "NONE");
      fit.writeIdString("OverArt", "NONE");
      fit.writeIdLong("OverSFX", 1);
      fit.writeIdLong("PressSFX", 2);
      fit.writeIdLong("Callback", 0xc);
    }
    fit.close();
  }
  char savedArt[sizeof artPath];
  std::memcpy(savedArt, artPath, sizeof artPath);
  artPath[0] = 0;
  const std::filesystem::path savedDir = std::filesystem::current_path();
  std::filesystem::current_path(dir);
  std::vector<uint8_t> fontData = dotFont();
  aFont dots;
  dots.data = fontData.data();
  for (int i = 0; i < 256; ++i) dots.colors[i] = uint8_t(i);
  aFont* const savedMed = guiFonts.medWhiteFont;
  guiFonts.medWhiteFont = &dots;
  static int asserts = 0, played = 0, lastSample = 0;
  asserts = played = lastSample = 0;
  const AssertHooks savedHooks = assertHooks;
  assertHooks.showDialog = [](const char*, uint32_t) {
    ++asserts;
    assertState.errorReturn = ERROR_RETURN_IGNORE;
  };
  const LogGenHooks savedLog = logGenHooks;
  logGenHooks.playSample = [](uint32_t bite) {
    ++played;
    lastSample = int(bite);
    return int32_t(0);
  };
  logGenHooks.updateDisplay = [] { return 0; };
  logGenHooks.activatePalette = [](const uint8_t*, int32_t, int32_t) {};
  logGenHooks.activateGamePalette = [](int32_t, int32_t) {};
  const SplashHooks savedSplash = splashHooks;
  for (auto& m : splashHooks.menu) m = [] {};
  const LogisticsFields savedFields = logFields;
  const LogMainHooks savedMain = logMainHooks;
  const LogNetHooks savedNet = logNetHooks;
  const LogNetCalls savedCalls = logNetCalls;
  logNetCalls.isModemAvailable = logNetCalls.isIPXAvailable = logNetCalls.isTCPAvailable = [](SessionManager*) { return 0; };
  logNetHooks.totalPhysical = [] { return 0xffffffffu; };
  logisticsHeap = new UserHeap;
  EXPECT(logisticsHeap->init(0x100000, "LogisticsHeap") == 0);
  aObject* window = new aObject;
  EXPECT(window->init(0, 0, 64, 48) == 0);
  aObject* const savedWindow = events.screenWindow;
  events.screenWindow = window;
  const ChatHooks savedChat = chatHooks;
  chatHooks = ChatHooks{};
  void* const savedPlayer = events.MPlayer;
  guiNetwork(0, 1);
  events.MPlayer = &guiNetwork(0, 1);
  testSessionManager().connectionTypes = 0x10;  // the original would enable the Internet button here
  FitIniFile fit;
  EXPECT(fit.open((dir + "mpscreen.fit").c_str(), READ, 0x32) == 0);
  MCSplashScreen::genericPortFileName[0] = 0;
  auto* connect = new MCSplashScreen;
  connect->init(&fit);
  fit.close();
  logFields.mainScreen = nullptr;
  logFields.screen4d0 = connect;
  logFields.currentScreen = connect;
  logHoverTip = LogHoverTip();
  ConnectScreen();
  auto* internet = static_cast<lButton*>(connect->elements[5]);
  EXPECT(internet->disabled != 0);
  EXPECT(logHoverTip.button == internet);
  for (lTextObject* line : logHoverTip.lines) EXPECT(line != nullptr && line->showing == 0);
  const std::string first = logHoverTip.lines[0] != nullptr ? logHoverTip.lines[0]->buffer : "";
  EXPECT(first.find("Internet") != std::string::npos);
  const std::string last = logHoverTip.lines[4] != nullptr ? logHoverTip.lines[4]->buffer : "";
  EXPECT(last.find("directly") != std::string::npos);
  // The mouse comes over the button, then leaves it; another button's hover shows nothing.
  internet->enter();
  for (lTextObject* line : logHoverTip.lines) EXPECT(line->showing != 0);
  internet->leave();
  for (lTextObject* line : logHoverTip.lines) EXPECT(line->showing == 0);
  static_cast<lButton*>(connect->elements[4])->enter();
  for (lTextObject* line : logHoverTip.lines) EXPECT(line->showing == 0);
  // A click on it plays the disabled sound and runs nothing.
  played = 0;
  aEvent click;
  click.type = 1;
  internet->handleEvent(&click);
  EXPECT(played == 1 && lastSample == 0x33);
  EXPECT(asserts == 0);
  logFields.screen4d0 = nullptr;
  logHoverTip = LogHoverTip();
  delete connect;
  delete window;
  events.screenWindow = savedWindow;
  chatHooks = savedChat;
  events.MPlayer = savedPlayer;
  logisticsHeap->destroy();
  delete logisticsHeap;
  logisticsHeap = nullptr;
  logFields = savedFields;
  logMainHooks = savedMain;
  splashHooks = savedSplash;
  logNetHooks = savedNet;
  logNetCalls = savedCalls;
  logGenHooks = savedLog;
  assertHooks = savedHooks;
  guiFonts.medWhiteFont = savedMed;
  std::memcpy(artPath, savedArt, sizeof artPath);
  std::filesystem::current_path(savedDir);
}


namespace {
void writeBytes(const std::string& path, const std::vector<uint8_t>& d) {
  std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(d.data()), std::streamsize(d.size()));
}

// The heap filled but for one free block of `room` bytes; the blocks to give back.
std::vector<void*> fillBut(UserHeap* h, uint32_t room) {
  void* kept = h->malloc(room);
  std::vector<void*> fill;
  for (uint32_t size = 0x10000; size >= 8; size /= 2)
    while (void* b = h->malloc(size)) fill.push_back(b);
  h->free(kept);
  return fill;
}
void giveBack(UserHeap* h, std::vector<void*>& fill) {
  for (void* b : fill) h->free(b);
  fill.clear();
}
}  // namespace

// The ticker's crashes the original has, guarded (FIX (A), docs/fixes.md): text shown and events with no port to draw
// into (setPort never called) or no font; the logistics heap full (no strip, text or background port, or a text
// port with no pane). Then deleted, the logistics screens' pointer cleared.
TEST(gui_ticker_guards) {
  Gui g;
  std::vector<uint8_t> fontData = dotFont();  // each letter 1 wide, 2 high, color 0x77
  aFont dots;
  dots.data = fontData.data();
  for (int i = 0; i < 256; ++i) dots.colors[i] = uint8_t(i);
  aFont* const savedMed = guiFonts.medWhiteFont;
  guiFonts.medWhiteFont = &dots;
  logisticsHeap = new UserHeap;
  EXPECT(logisticsHeap->init(0x100000, "LogisticsHeap") == 0);
  const uint32_t left = logisticsHeap->totalCoreLeft();
  lPort* given = new lPort;
  EXPECT(given->init(8, 8, -1) == 0);
  lPort* back = new lPort;
  EXPECT(back->init(20, 2, -1) == 0);
  VFX_pane_wipe(back->frame(), 0xed);
  const std::string text(30, 'A');
  aEvent scroll = at(EVENT_TIMER, 0, 0);
  scroll.wParam = 7;
  aEvent mouse = at(EVENT_LEFT_DOWN, 0, 0);

  // No port to draw into: the text is still drawn into its strip and scrolls; nothing is drawn past it.
  Ticker* t = new Ticker;
  t->init(3, 3, 20, 1, given);
  EXPECT(t->lportValue == nullptr && t->stripPort != nullptr);
  t->setFont(&dots);
  t->setBackPane(back);
  t->setString(text.c_str());
  EXPECT(t->textWidth == 30 + 10);
  t->handleEvent(&scroll);
  t->handleEvent(&mouse);
  EXPECT(t->scroll == 2);
  const uint8_t* strip = t->stripPort->bitmap()->buffer;
  EXPECT(std::count(strip, strip + 40, uint8_t(0x77)) > 0);
  t->setMaxWidth(50);  // the text fits: drawn at every event, into no port
  t->setString("short");
  t->handleEvent(&mouse);
  t->setString("");
  delete t;

  // No font: the text measures 0 wide, so nothing is shown and events do nothing.
  logisticsTicker = t = new Ticker;
  t->init(0, 0, 20, 1, given);
  lPort* port = new lPort;
  EXPECT(port->init(40, 10, -1) == 0);
  t->setPort(port);
  t->setString(text.c_str());
  EXPECT(t->textWidth == 0 && std::strcmp(t->text, text.c_str()) == 0);
  t->handleEvent(&scroll);
  EXPECT(t->scroll == 0);
  delete t;
  EXPECT(logisticsTicker == nullptr);

  // The heap full from its init on: no frame, strip, text or background port; text and events do nothing.
  t = new Ticker;
  t->setFont(&dots);
  t->setPort(port);
  std::vector<void*> fill = fillBut(logisticsHeap, 0);
  t->init(0, 0, 20, 1, given);
  t->setBackPane(back);
  t->setString(text.c_str());
  EXPECT(t->stripPort == nullptr && t->backPane == nullptr && t->textPort == nullptr && t->textWidth == 40);
  t->handleEvent(&scroll);
  t->handleEvent(&mouse);
  giveBack(logisticsHeap, fill);
  // Room for the text port and its window but not its pixels: a port with no pane, not drawn into or from.
  t->setMaxWidth(20);
  t->setBackPane(back);
  fill = fillBut(logisticsHeap, 0x60);
  t->setString("BBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBB");
  EXPECT(t->textPort != nullptr && t->textPort->frame() == nullptr);
  t->handleEvent(&scroll);
  t->handleEvent(&mouse);
  EXPECT(t->scroll == 2);
  giveBack(logisticsHeap, fill);
  delete t;

  delete port;
  delete back;
  delete given;
  EXPECT(logisticsHeap->totalCoreLeft() == left);
  logisticsHeap->walkHeap();
  EXPECT(logisticsHeap->heapState == 0);
  logisticsHeap->destroy();
  delete logisticsHeap;
  logisticsHeap = nullptr;
  guiFonts.medWhiteFont = savedMed;
}

// The shell's leftovers (MC1-75) where the original runs off its memory, guarded (FIX (A), docs/fixes.md): a TGA
// shorter than its color map; no memory for the colors (a TGA's, a GIF's palette, a DIB's header); names too long for
// the path buffers; a GIF of fewer than 256 colors; ScrollScreen's camera with no view window.
TEST(gui_shell_leftover_guards) {
  Gui g;
  const std::string dir = std::string(MCG_TEST_TMP) + "/gui_shell_leftover_guards";
  std::filesystem::create_directories(dir);
  setWriteFolder(dir);
  static int asserts = 0;
  asserts = 0;
  const AssertHooks savedHooks = assertHooks;
  assertHooks.showDialog = [](const char*, uint32_t) {
    ++asserts;
    assertState.errorReturn = ERROR_RETURN_IGNORE;
  };
  char savedArt[sizeof artPath], savedPalettes[sizeof palettePath];
  std::memcpy(savedArt, artPath, sizeof artPath);
  std::memcpy(savedPalettes, palettePath, sizeof palettePath);
  artPath[0] = palettePath[0] = 0;
  const std::filesystem::path savedDir = std::filesystem::current_path();
  std::filesystem::current_path(dir);
  UserHeap* const savedSystem = systemHeap;
  systemHeap = new UserHeap;
  EXPECT(systemHeap->init(0x100000, "SystemHeap") == 0);
  writeBytes("AlphaPal.ini", {'#', '\n'});
  uint8_t* const savedRgb = shell.paletteRgb;
  shell.paletteRgb = nullptr;
  const uint32_t guiLeft = guiHeap->totalCoreLeft(), systemLeft = systemHeap->totalCoreLeft();

  // A TGA of 0x20 bytes (0xfc each): colors 0 to 3 whole, color 4 its green and blue (its red at 0x20 past the
  // file: 0), the rest 0.
  writeBytes("short.tga", std::vector<uint8_t>(0x20, 0xfc));
  application->activatePaletteFromTGA("short.tga");
  EXPECT(shell.paletteRgb != nullptr && shell.globalEntries == 0x100);
  std::vector<uint8_t> want(0x300, 0);
  std::fill(want.begin(), want.begin() + 12, uint8_t(0x3f));
  want[13] = want[14] = 0x3f;
  EXPECT(std::memcmp(shell.paletteRgb, want.data(), 0x300) == 0);
  VFX_RGB* art = GetPaletteFromArt("short.tga");
  EXPECT(art != nullptr && std::memcmp(art, want.data(), 0x300) == 0);
  systemHeap->free(art);
  EXPECT(asserts == 0);

  // No room for the colors once the file's read (a TGA of 0x400 in the last block): nothing more; the palette held
  // stays as it was, the file's block given back.
  writeBytes("full.tga", std::vector<uint8_t>(0x400, 0x80));
  std::vector<uint8_t> held(shell.paletteRgb, shell.paletteRgb + 0x300);
  std::vector<void*> fill = fillBut(guiHeap, 0x400);
  const uint32_t guiFull = guiHeap->totalCoreLeft();
  application->activatePaletteFromTGA("full.tga");
  EXPECT(guiHeap->totalCoreLeft() == guiFull);
  EXPECT(std::memcmp(shell.paletteRgb, held.data(), 0x300) == 0);
  // A GIF of 0x320 bytes: no room for its palette's 0x408 (nullptr); 256 colors from memory, none; a DIB's header
  // none (3).
  std::vector<uint8_t> gif(0x320, 0x40);
  gif[0xa] = 0x87;
  writeBytes("full.gif", gif);
  EXPECT(CreatePaletteFromGIF("full.gif") == nullptr);
  EXPECT(guiHeap->totalCoreLeft() == guiFull);
  EXPECT(CreatePaletteFromRAM(gif.data()) == nullptr && CreateSmackPaletteFromRAM(gif.data()) == nullptr);
  gdi::BitmapInfo* info = nullptr;
  gdi::Bitmap* bitmap = nullptr;
  uint8_t* bits = nullptr;
  EXPECT(createDIBSection(8, 8, info, bitmap, bits) == 3 && info == nullptr);
  giveBack(guiHeap, fill);
  fill = fillBut(systemHeap, 0x400);
  EXPECT(GetPaletteFromArt("full.tga") == nullptr);
  giveBack(systemHeap, fill);
  EXPECT(asserts == 0);

  // Names longer than the paths' 252 and 128 bytes: cut, not found (GeneralMsg's report each), nothing read.
  const std::string longName(300, 'n');
  application->activatePaletteFromTGA(longName.c_str());
  EXPECT(GetPaletteFromArt(longName.c_str()) == nullptr);
  EXPECT(CreatePaletteFromGIF(longName.c_str()) == nullptr);
  EXPECT(asserts == 3);

  // A GIF of 2 colors: the other 254 are 0 (each with its flag 4).
  std::vector<uint8_t> two(0x40, 0);
  two[0xa] = 0x80;
  for (int k = 0; k < 6; ++k) two[0xd + k] = uint8_t(4 * (k + 1));
  writeBytes("two.gif", two);
  gdi::Palette* pal = CreatePaletteFromGIF("two.gif");
  EXPECT(pal != nullptr && pal->count == 0x100);
  if (pal) {
    const uint8_t first[8] = {4, 8, 12, 4, 16, 20, 24, 4};
    EXPECT(std::memcmp(pal->entries.data(), first, 8) == 0);
    bool rest = true;
    for (size_t i = 2; i < 0x100; ++i)
      rest = rest && pal->entries[i * 4] == 0 && pal->entries[i * 4 + 1] == 0 && pal->entries[i * 4 + 2] == 0 &&
             pal->entries[i * 4 + 3] == 4;
    EXPECT(rest);
    gdi::DeleteObject(pal);
  }

  // ScrollScreen's camera with no view window: the camera scrolls (right), no point kept.
  static Camera camera;
  camera = Camera{};
  camera.init();
  camera.cameraScale = 1;
  InterfaceObject* const savedInterface = events.theInterface;
  Scenario* const savedScenario = events.scenario;
  static InterfaceObject interfaceStandIn;
  events.theInterface = &interfaceStandIn;
  events.scenario = nullptr;
  const float savedFrame = shell.frameLength;
  shell.frameLength = 0.1f;
  interfaceStandIn.viewDirection = 2;
  interfaceStandIn.scrollSpeed = 10;
  scrollHooks.mainCamera = [] { return &camera; };
  scrollHooks.viewPoint = [](Camera* c) -> vector_2d* { return c->window ? reinterpret_cast<vector_2d*>(1) : nullptr; };
  ScrollScreen();
  EXPECT(camera.position.x != 0.0f);
  scrollHooks = ScrollHooks{};
  shell.frameLength = savedFrame;
  events.theInterface = savedInterface;
  events.scenario = savedScenario;

  guiHeap->free(shell.paletteRgb);
  shell.paletteRgb = savedRgb;
  EXPECT(guiHeap->totalCoreLeft() == guiLeft);
  EXPECT(systemHeap->totalCoreLeft() == systemLeft);
  systemHeap->destroy();
  delete systemHeap;
  systemHeap = savedSystem;
  std::memcpy(artPath, savedArt, sizeof artPath);
  std::memcpy(palettePath, savedPalettes, sizeof palettePath);
  std::filesystem::current_path(savedDir);
  assertHooks = savedHooks;
}

// The start-up animation's crashes and overruns the original has, guarded (FIX (A), docs/fixes.md): destroyed with
// no screen window, and its static on a window bigger than the screen (rows copied past the screen's pixels). Also
// displayed and destroyed with no setup (no shape tables): nothing drawn, nothing freed.
TEST(gui_startup_guards) {
  Gui g;
  // A sound system with the sound off: its calls return at once.
  static SoundSystem* const quiet = new SoundSystem;
  SoundSystem* const savedSound = soundSystem;
  const int32_t savedUse = useSound;
  soundSystem = quiet;
  useSound = 0;
  aObject* const savedScreen = events.screenWindow;
  events.screenWindow = nullptr;

  auto* s = new aStartupWindow;
  EXPECT(s->bunkerShapes == nullptr && s->uplinkShapes == nullptr && s->staticShapes == nullptr);
  EXPECT(s->init(0, 0, 100, 100) == 0);
  // Displays with no tables: the first picture, the static's start and the static after.
  for (int32_t state : {0, 0xa9, 0xab}) {
    s->setState(state);
    for (int32_t k = 0; k < 6; ++k) s->display();
  }
  // The static on a window bigger than the screen: only the screen's rows copied.
  for (int32_t k = 0; k < 20; ++k) s->doStatic();
  s->endStatic();
  s->destroy();
  delete s;

  events.screenWindow = savedScreen;
  useSound = savedUse;
  soundSystem = savedSound;
}

// MC1-285: a chat to self in logistics, and a lost player. After initializeMultiplayer the chat callback is LogisticsChatCallback 0x006fe650
// (0x006f0a27), which sendChat calls with no check (0x0060666e): on the briefing screen, not yet planning, it starts the
// briefing's chat timer once, plays the chat sound and writes the line; planning, only the line; on the purchase or the
// lab screen, that screen's timer once (7, 8), the sound and the line; elsewhere the sound and the line; with no Logistics
// (globalLogPtr), nothing (the original reads through 0: FIX (A), docs/fixes.md). 0x006fe570 with no MPlayer, or a player
// not in the session, reads through 0 (the port names no one), then shows the dialog 0x006fe470.
TEST(gui_logistics_chat_lost_player_lights) {
  Gui g;
  const std::string dir = std::string(MCG_TEST_TMP) + "/gui_logistics_chat_lost_player_lights/";
  std::filesystem::remove_all(dir);
  std::filesystem::create_directories(dir + "logart");
  writeBar(dir, 14);
  writePicture(dir + "logart/lsbdw04.tga", 40, 10, 0x24);
  for (const char* chatPicture : {"lsbdw05", "lsbdw06", "lsbdw07"}) writePicture(dir + chatPicture + std::string(".tga"), 12, 10, 0x26);
  writeBytes(dir + "two.txt", {65, 66, 0x25, 0x63, 66, 0x25});
  writePicture(dir + "dbox_top.tga", 30, 8, 5);
  writePicture(dir + "dbox_middle.tga", 30, 4, 6);
  writePicture(dir + "dbox_bottom.tga", 30, 8, 7);
  writePicture(dir + "bh_okay.tga", 20, 10, 5);
  writePicture(dir + "bg_okay.tga", 20, 10, 6);
  for (int32_t k = 0; k <= 6; ++k) writePicture(dir + "logart/lsc_p" + std::to_string(k) + ".tga", 10, 16, uint8_t(0x40 + k));
  writePicture(dir + "logart/lsc_ph.tga", 6, 4, 0x50);
  writePicture(dir + "logart/lsc_pn.tga", 10, 16, 0x51);
  writePicture(dir + "logart/lsc_pg.tga", 6, 4, 0x52);
  writePicture(dir + "logart/lsc_pg1.tga", 6, 4, 0x53);
  char savedArt[sizeof artPath];
  std::memcpy(savedArt, artPath, sizeof artPath);
  artPath[0] = 0;
  const std::filesystem::path savedDir = std::filesystem::current_path();
  std::filesystem::current_path(dir);
  std::vector<uint8_t> fontData = dotFont();
  aFont dots;
  dots.data = fontData.data();
  for (int i = 0; i < 256; ++i) dots.colors[i] = uint8_t(i);
  const auto savedFonts = guiFonts;
  guiFonts.lgBlackFont = guiFonts.lgGreyFont = guiFonts.lgWhiteFont = guiFonts.blackFont = guiFonts.greenFont = &dots;
  guiFonts.medBlackFont = guiFonts.medWhiteFont = guiFonts.medRedFont = guiFonts.medBlueFont = &dots;
  guiFonts.redFont = guiFonts.blueFont = guiFonts.yellowDropFont = &dots;
  for (auto& row : guiFonts.fonts)
    for (auto& f : row) f = &dots;
  application->smuti.init("two.txt", nullptr, 40);
  static int32_t asserts = 0, sample = 0;
  asserts = sample = 0;
  const AssertHooks savedHooks = assertHooks;
  assertHooks.showDialog = [](const char*, uint32_t) {
    ++asserts;
    assertState.errorReturn = ERROR_RETURN_IGNORE;
  };
  const LogGenHooks savedLog = logGenHooks;
  logGenHooks.playSample = [](uint32_t bite) { return sample = int32_t(bite); };
  const LogisticsFields savedFields = logFields;
  UserHeap* const savedHeap = logisticsHeap;
  logisticsHeap = new UserHeap;
  EXPECT(logisticsHeap->init(0x100000, "LogisticsHeap") == 0);
  void* const savedGlobalLog = globalLogPtr;
  Logistics logistics;
  globalLogPtr = &logistics;
  void* const savedMPlayer = events.MPlayer;

  auto* chat = new LogChatWindow;
  chat->init(0, 0, 200, 60, 190 * 20);
  logFields.chatWindow = chat;
  auto* briefing = static_cast<BriefingScreen*>(lObject::newBlock(sizeof(BriefingScreen), 0x5c8));
  ::new (static_cast<void*>(briefing)) BriefingScreen();
  EXPECT(briefing->lObject::init(0, 0, 0x40, 0x20, nullptr, nullptr) == 0);
  logFields.briefingScreen = briefing;
  logFields.currentScreen = briefing;

  SessionManager& m = testSessionClear();
  testSessionAdd(1, 0, "P1", true);
  m.localId = 1;
  MultiPlayer p;
  uint8_t buffer[0x200] = {};
  p.sessionManager = &m;
  p.messageBuffer = buffer;
  p.sendingToSelf = 1;
  events.MPlayer = &p;
  EXPECT(missionHooks.logisticsChat == LogisticsChatCallback);
  p.chatCallback = missionHooks.logisticsChat;  // as initializeMultiplayer (0x006f0a27)

  const auto pane = [&] {
    lPort* port = chat->scroll->lport();
    const uint8_t* bits = port->bitmap()->buffer;
    return std::vector<uint8_t>(bits, bits + port->width() * port->height());
  };
  const std::vector<uint8_t> empty = pane();
  EXPECT(p.sendChat(0, "hello") == 0);
  EXPECT(briefing->field4d4 == 1 && briefing->chatTimer == 1 && sample == 0x14);
  const std::vector<uint8_t> first = pane();
  EXPECT(first != empty);
  // Planning: the line only.
  briefing->state = 1;
  briefing->chatTimer = 0;
  sample = 0;
  EXPECT(p.sendChat(0, "again") == 0);
  EXPECT(briefing->chatTimer == 0 && sample == 0 && pane() != first);
  // The purchase and lab screens: their timer once, then the sound only; elsewhere the sound only.
  auto* purchase = new LogInvScreen;
  purchase->lObject::init(0, 0, 0x40, 0x20, nullptr, nullptr);
  auto* lab = new LogInvScreen;
  lab->lObject::init(0, 0, 0x40, 0x20, nullptr, nullptr);
  logFields.purchaseScreen = purchase;
  logFields.labScreen = lab;
  for (LogInvScreen* screen : {purchase, lab}) {
    logFields.currentScreen = screen;
    for (int32_t k = 0; k < 2; ++k) {
      briefing->chatTimer = 0;
      sample = 0;
      EXPECT(p.sendChat(0, "shop") == 0);
      EXPECT(screen->timerOn == 1 && briefing->chatTimer == 1 && sample == 0x14);
    }
  }
  application->RemoveTimer(purchase, 7);
  application->RemoveTimer(lab, 8);
  logFields.currentScreen = chat;
  briefing->chatTimer = 0;
  sample = 0;
  EXPECT(p.sendChat(0, "away") == 0);
  EXPECT(briefing->chatTimer == 1 && sample == 0x14);
  logFields.currentScreen = briefing;
  briefing->chatTimer = 0;
  sample = 0;
  // No Logistics: nothing.
  const std::vector<uint8_t> second = pane();
  globalLogPtr = nullptr;
  briefing->state = 0;
  EXPECT(p.sendChat(0, "lost") == 0);
  EXPECT(briefing->chatTimer == 0 && sample == 0 && pane() == second);
  EXPECT(asserts == 0);

  // A lost player: no MPlayer, one not in the session, one in it.
  globalLogPtr = &logistics;
  aObject* const savedScreenWindow = events.screenWindow;
  auto* window = new lObject;
  window->init(0, 0, 0x380, 0x1e0, nullptr, nullptr);
  events.screenWindow = window;
  auto* dialog = new ReusableDialog;
  EXPECT(dialog->init(0, 0, 0, 0, nullptr) == 0);
  logFields.reusableDialog = dialog;
  events.MPlayer = nullptr;
  logistics.handleLostPlayer(5, 0);
  EXPECT(holdString[0] == ' ' && dialog->timeout == 5000 && dialog->timeoutResult == 1 && dialog->keepCallback == 1);
  events.MPlayer = &p;
  dialog->timeout = 0;
  logistics.handleLostPlayer(9, 1);
  EXPECT(holdString[0] == ' ' && dialog->timeout == 5000);
  testSessionAdd(2, 1, "P2");
  logistics.handleLostPlayer(2, 1);
  EXPECT(std::strncmp(holdString, "P2 ", 3) == 0 && asserts == 0);
  // MC1-326: the dialog showing with DoExit on its first button (CheckExit's) takes the lost player's handler
  // instead; leaving (result 1) is DoExit: the multiplayer set-up destroyed, the session left, the main screen.
  {
    static int32_t destroyed, left, mainScreen;
    destroyed = left = mainScreen = 0;
    const LogScreenHooks screenHooks = logScreenHooks;
    const LogMainHooks mainHooks = logMainHooks;
    const BriefingScreenHooks briefHooks = briefingScreenHooks;
    logScreenHooks.destroyMultiplayer = [] { ++destroyed; };
    logMainHooks.leaveSession = [] { ++left; };
    briefingScreenHooks.setUpMainScreen = [](int32_t) { ++mainScreen; };
    dialog->showing = 1;
    dialog->button1->callback()->setExec(DoExit);
    dialog->callbackRoutine = nullptr;
    logistics.handleLostPlayer(2, 1);
    EXPECT(dialog->callbackRoutine == LostPlayerHandler);
    dialog->showing = 0;
    launchedFromLobby = 0;
    LostPlayerHandler(1);
    EXPECT(destroyed == 1 && left == 1 && mainScreen == 1);
    logScreenHooks = screenHooks;
    logMainHooks = mainHooks;
    briefingScreenHooks = briefHooks;
  }
  dialog->destroy();
  delete dialog;

  // The players' lights (made by SessionScreen::activate, M3): the frame on the parent, a light per player, one waiting
  // (status 1), one ready (2: a timer, the green light dim and bright in turn), a player's name on the ticker.
  auto* lights = new MPPlayerLights;
  lights->init();
  EXPECT(lights->lightWidth == 10 && lights->numPlayers == 0 && lights->timerOn == 0);
  window->addChild(lights);
  lights->setNumPlayers(3);
  EXPECT(lights->width() == 30);
  lights->setPlayerID(0, 1);
  lights->setPlayerID(1, 2);
  lights->setPlayerID(2, 7);
  const auto at = [](aPort* port, int32_t x, int32_t y) { return port->bitmap()->buffer[y * port->width() + x]; };
  lights->setPlayerStatus(1, 1);
  EXPECT(lights->status[0] == 1 && at(window->lport(), 0xd3, 0) == 0x40);
  EXPECT(at(lights->lport(), 0, 0) == 0x41 && at(lights->lport(), 10, 0) == 0x42 && at(lights->lport(), 20, 0) == 0x43);
  EXPECT(at(lights->lport(), 0, 2) == 0x50 && at(lights->lport(), 10, 2) == 0x42);
  lights->setPlayerStatus(2, 2);
  EXPECT(lights->status[1] == 2 && lights->timerOn == 1 && at(lights->lport(), 10, 2) == 0x42);  // (drawn before the timer)
  aEvent tickEvent;
  tickEvent.type = 0x13;
  tickEvent.x = 0;
  lights->handleEvent(&tickEvent);
  EXPECT(lights->blink == 1 && at(lights->lport(), 10, 2) == 0x52);
  lights->handleEvent(&tickEvent);
  EXPECT(lights->blink == 0 && at(lights->lport(), 10, 2) == 0x53);
  auto* ticker = new Ticker;
  logFields.ticker = ticker;
  aEvent overEvent;
  overEvent.type = 1;
  overEvent.x = 0xd8 + 12;  // (the second light)
  lights->handleEvent(&overEvent);
  EXPECT(std::strcmp(ticker->text, "P2") == 0);
  lights->setPlayerStatus(5, 0);  // (an id not among three: status[3])
  EXPECT(lights->status[3] == 0 && lights->lightWidth == 10);
  lights->numPlayers = 6;
  lights->setPlayerStatus(5, 0);  // (not among six: the seventh, lightWidth, as the original's)
  EXPECT(lights->lightWidth == 0);
  lights->handleEvent(&overEvent);
  EXPECT(asserts == 0);
  window->removeChild(lights);
  purchase->lObject::destroy();
  delete purchase;
  lab->lObject::destroy();
  delete lab;
  lights->destroy();
  delete lights;
  logFields.ticker = nullptr;
  delete ticker;
  events.screenWindow = savedScreenWindow;
  window->destroy();
  delete window;

  events.MPlayer = savedMPlayer;
  testSessionClear();
  application->RemoveTimer(briefing, 5);
  briefing->lObject::destroy();
  lObject::operator delete(briefing);  // (BriefingScreen::destroy wants the screen's own art, never made here)
  chat->destroy();
  delete chat;
  globalLogPtr = savedGlobalLog;
  delete logisticsHeap;
  logisticsHeap = savedHeap;
  logFields = savedFields;
  logGenHooks = savedLog;
  assertHooks = savedHooks;
  guiFonts = savedFonts;
  std::filesystem::current_path(savedDir);
  std::memcpy(artPath, savedArt, sizeof artPath);
}

// The logistics lists' and drawing's overruns the original has (docs/fixes.md: InventoryList, Logistics::drawMechBodyLoc):
// an empty inventory asked for a position, a body location past the mech's or the vehicle's (nothing drawn, the vehicle's
// picture port left as the original leaves it), a location whose figure has no armor (nothing drawn).
TEST(gui_logistics_l8_guards) {
  Gui g;
  logisticsHeap = new UserHeap;
  EXPECT(logisticsHeap->init(0x100000, "LogisticsHeap") == 0);
  const uint32_t left = logisticsHeap->totalCoreLeft();
  InventoryList list;
  EXPECT(list.getMasterIDFromIndex(-1) == 0xff);
  EXPECT(list.getMasterIDFromIndex(0) == 0xff);
  EXPECT(list.getMasterID(0) == 0xff);

  lPort* port = new lPort;
  EXPECT(port->init(8, 8, 1) == 0);
  std::memset(port->frame()->window->buffer, 0x5a, 64);
  auto* mech = new LogMech{};
  auto* vehicle = new LogVehicle{};
  Logistics logistics;
  for (int32_t location : {-1, 12, 99}) logistics.drawMechBodyLoc(mech, location, port, 0, 0);
  const uint32_t used = logisticsHeap->totalCoreLeft();
  for (int32_t location : {-1, 16, 99}) logistics.drawVehicleBodyLoc(vehicle, location, port, 0, 0);
  logistics.drawVehicleBodyLoc(vehicle, 3, port, 0, 0);  // no armor: the picture port made first, left
  EXPECT(logisticsHeap->totalCoreLeft() < used);
  for (int32_t k = 0; k < 64; ++k) EXPECT(port->frame()->window->buffer[k] == 0x5a);
  delete mech;
  delete vehicle;
  port->destroy();
  delete port;
  (void)left;
}

// L7's FIX (A) guards (logwarrior.cpp, logvehicle.cpp): the lists asked for what isn't there, the binary saves (their
// buffers hold the texts too), reorder on a list it cannot sort, deleting with no block hooks.
TEST(gui_logistics_l7_guards) {
  Gui g;
  logisticsHeap = new UserHeap;
  EXPECT(logisticsHeap->init(0x100000, "LogisticsHeap") == 0);
  std::vector<MasterComponent> table(4);
  std::memset(static_cast<void*>(table.data()), 0, table.size() * sizeof(MasterComponent));
  MasterComponentList = table.data();
  NumMasterComponents = 4;
  logWarriorHooks = LogWarriorHooks();
  logVehicleHooks = LogVehicleHooks();
  logFields.warriorIdCounter = 0;

  LogWarriorList warriors;
  LogWarrior* found = reinterpret_cast<LogWarrior*>(1);
  EXPECT(warriors.getWarriorInfo(0, found) == -1 && found == nullptr);
  EXPECT(warriors.extractWarrior(0, found) == -1);
  EXPECT(warriors.removeWarriorAtIndex(0) == -1);
  EXPECT(warriors.removeWarrior(3) == -1);
  EXPECT(warriors.getID(0) == -1);
  EXPECT(warriors.getWarriorSize(1) == 0);
  EXPECT(warriors.getBinaryData(1, nullptr) == -1);
  EXPECT(warriors.getWarriorProfile(1, nullptr) == -1);
  EXPECT(warriors.getWarriorBrain(1, nullptr) == -1);
  EXPECT(warriors.getWarriorIndex(nullptr) == -1);
  EXPECT(warriors.exists("x") == 0);
  EXPECT(warriors.saveWarriorText("x", 0) == -1);
  warriors.setDeployed(2, 1);
  warriors.heal(1);
  warriors.reorder();

  auto text = [](const char* s) {
    char* copy = static_cast<char*>(logisticsHeap->malloc(uint32_t(std::strlen(s) + 1)));
    std::strcpy(copy, s);
    return copy;
  };
  std::vector<LogWarrior*> made;
  for (int32_t i = 0; i < 3; ++i) {
    auto* w = static_cast<LogWarrior*>(heapObjectNew(logisticsHeap, sizeof(LogWarrior), 300));
    std::memset(static_cast<void*>(w), 0, sizeof(LogWarrior));
    w->id = i;
    w->rank = i;
    w->name = text("A pilot with a long name");
    w->callsign = text(i == 0 ? "Zed" : (i == 1 ? "Ace" : "Bear"));
    w->picture = text("pic.tga");
    w->video = text("vid");
    w->audio = text("aud");
    w->brain = text("brain");
    w->size = int32_t(std::strlen(w->name) + std::strlen(w->callsign) + std::strlen(w->picture) + std::strlen(w->video) +
                      std::strlen(w->audio) + std::strlen(w->brain) + 6 + 300);
    EXPECT(warriors.addWarrior(w, 0) == 0);
    made.push_back(w);
  }
  EXPECT(warriors.getWarriorCount() == 3);
  std::vector<uint8_t> data(size_t(warriors.getWarriorSize(0)) + 128, 0x5a);
  EXPECT(warriors.getBinaryData(0, data.data()) == 0);
  char path[80];
  std::strcpy(path, savePath);
  savePath[0] = 0;
  EXPECT(warriors.saveWarriorBinary("l7pilot", 0) == 0);
  EXPECT(warriors.saveWarriorBinary("l7pilot", 9) == -1);
  EXPECT(warriors.saveWarriorBinary("l7pilot", -1) == 3);
  std::strcpy(savePath, path);
  std::remove("l7pilot");
  for (LogWarrior* w : made) w->block = nullptr;
  LogMechList mechs;
  logFields.mechsA = &mechs;
  warriors.reorder();
  warriors.heal(2);
  EXPECT(warriors.removeWarrior(0) == 0);
  warriors.destroy();
  EXPECT(warriors.getWarriorCount() == 0);

  auto* vehicles = new LogVehicleList;
  LogVehicle* vehicle = reinterpret_cast<LogVehicle*>(1);
  EXPECT(vehicles->removeVehicle(uint8_t(0)) == -1);
  EXPECT(vehicles->removeVehicle(nullptr) == -1);
  EXPECT(vehicles->getVehicleInfo(2, vehicle) == -1 && vehicle == nullptr);
  EXPECT(vehicles->getVehicleSize(0) == 0);
  EXPECT(vehicles->getBinaryData(0, nullptr) == -1);
  EXPECT(vehicles->getVehicleIndex(nullptr) == -1);
  EXPECT(vehicles->saveVehicleText("x", 0) == -1);
  for (int32_t i = 0; i < 2; ++i) {
    auto* v = static_cast<LogVehicle*>(heapObjectNew(logisticsHeap, sizeof(LogVehicle), 0xd0));
    std::memset(static_cast<void*>(v), 0, sizeof(LogVehicle));
    v->name = text(i == 0 ? "A vehicle" : "A vehicle with a rather longer name");
    v->icon = text("icon.tga");
    v->size = 0xd0;
    v->curTonnage = float(10 + 20 * i);
    v->inventory = new InventoryList;
    LogInventoryStat* stat = v->inventory->createStat(0, 0, 0, 0, 0, 2, 0xff);
    EXPECT(v->inventory->addItem(1, stat, -1) == 0);
    v->baseCost = 7;
    v->calcVehicleCost();
    vehicle = v;
    v->next = vehicles->head;
    vehicles->head = v;
    ++vehicles->count;
  }
  EXPECT(vehicles->getVehicleCount() == 2);
  const int32_t size = vehicles->getVehicleSize(0);
  EXPECT(size >= 0xd0);
  std::vector<uint8_t> vdata(size_t(size) + 128, 0x5a);
  EXPECT(vehicles->getBinaryData(0, vdata.data()) == 0);
  std::strcpy(path, saveTempPath);
  saveTempPath[0] = 0;
  EXPECT(vehicles->saveVehicleBinary("l7vehicle", 5) == -1);
  EXPECT(vehicles->saveVehicleBinary("l7vehicle", 1) == 1);
  EXPECT(vehicles->saveVehicleBinary("l7vehicle", -1) == 2);
  std::remove("l7vehicle.fit");
  std::strcpy(saveTempPath, path);
  vehicles->destroy();
  EXPECT(vehicles->getVehicleCount() == 0);
  delete vehicles;
}

// L9's guards (misslog.cpp): the writers on a force made by hand, under ASan: a mech's eight locations of critical
// spaces and its three kinds of items, a vehicle's crew of nine characters (the string runs on into the fields after
// it), a pilot, the starting FIT's lists, its packets and the purchase file, and a first file that fails to create.
TEST(gui_logistics_l9_guards) {
  Gui g;
  logisticsHeap = new UserHeap;
  EXPECT(logisticsHeap->init(0x100000, "LogisticsHeap") == 0);
  std::vector<MasterComponent> table(4);
  std::memset(static_cast<void*>(table.data()), 0, table.size() * sizeof(MasterComponent));
  table[1].form = 6;
  table[2].form = 10;
  MasterComponentList = table.data();
  NumMasterComponents = 4;
  logMechHooks = LogMechHooks();
  logWarriorHooks = LogWarriorHooks();
  logVehicleHooks = LogVehicleHooks();

  char savedPath[80], savedDesc[0x20];
  std::strcpy(savedPath, objectPath);
  std::strcpy(savedDesc, objectDesc);
  std::ofstream("l9desc.fit") << "FITini\r\nFITend\r\n";
  objectPath[0] = 0;
  std::strcpy(objectDesc, "l9desc.fit");
  static char text[] = "text";
  auto stock = [](InventoryList* list) {
    for (uint8_t id : {0, 1, 2}) {
      LogInventoryStat* stat = list->createStat(0, 0, 0, 0, 0, id == 2 ? 2 : 1, 0);
      EXPECT(list->addItem(id, stat, -1) >= 0);
    }
  };
  auto* mech = new LogMech{};
  mech->name = text, mech->nameCopy = text, mech->icon = text;
  mech->inventory = new InventoryList;
  stock(mech->inventory);
  for (int32_t k = 0; k < 0x170; ++k) mech->part[k] = uint8_t(k);
  auto* vehicle = new LogVehicle{};
  vehicle->name = text, vehicle->icon = text;
  std::memcpy(vehicle->crew, "abcdefghi", 9);
  vehicle->maxMoveSpeed = 5;
  vehicle->inventory = new InventoryList;
  stock(vehicle->inventory);
  auto* warrior = new LogWarrior{};
  warrior->name = warrior->callsign = warrior->picture = warrior->video = warrior->audio = warrior->brain = text;
  warrior->wounds = 300.0f;

  LogMechList mechsA, mechsB;
  LogVehicleList vehiclesA, vehiclesB;
  LogWarriorList warriorsA, warriorsB;
  mechsA.head = mech, mechsA.count = 1;
  vehiclesB.head = vehicle, vehiclesB.count = 1;
  warriorsA.head = warrior, warriorsA.count = 1;
  vehicle->assigned = 1;
  InventoryList inventory, components;
  stock(&components);
  logFields.warriorsA = &warriorsA, logFields.warriorsB = &warriorsB;
  logFields.mechsA = &mechsA, logFields.mechsB = &mechsB;
  logFields.vehiclesA = &vehiclesA, logFields.vehiclesB = &vehiclesB;
  logFields.inventory = &inventory, logFields.purchaseComponents = &components;
  std::strcpy(logFields.purchaseFile, "purchase");
  logBridgeHooks.mechCount = [] { return 1; };
  logBridgeHooks.mechInfo = [](int32_t, PurMechRow* row) {
    for (int32_t k = 0; k < 3; ++k) row->file[k] = "mechfile", row->available[k] = k;
  };
  logBridgeHooks.vehicleCount = [] { return 1; };
  logBridgeHooks.vehicleInfo = [](int32_t, PurVehicleRow* row) { row->file = "vehiclefile", row->available = 2; };
  logBridgeHooks.pilotCount = [] { return 1; };
  logBridgeHooks.pilotInfo = [](int32_t, PurPilotRow* row) { row->profile = "pilot", row->descIndex = 0, row->status = 4; };

  char temp[80], save[80];
  std::strcpy(temp, saveTempPath);
  std::strcpy(save, savePath);
  saveTempPath[0] = savePath[0] = 0;
  MissionLogisticsBridge bridge;
  EXPECT(bridge.logisticsMechProfileWriter("l9mech", mech, 1) == 0);
  EXPECT(bridge.logisticsVehicleProfileWriter("l9vehicle", vehicle, 1) == 0);
  EXPECT(bridge.logisticsWarriorProfileWriter("l9pilot", warrior) == 0);
  EXPECT(std::filesystem::exists("l9mech.fit") && std::filesystem::exists("l9vehicle.fit") &&
         std::filesystem::exists("l9pilot.fit"));
  EXPECT(bridge.logisticsStartingFitWriter("l9start", 1) == 0);
  EXPECT(std::filesystem::exists("l9start.pkk") && !std::filesystem::exists("l9start.fit"));
  EXPECT(bridge.logisticsSaveGame("l10save") == 0);
  EXPECT(std::filesystem::exists("l10save.sav") && !std::filesystem::exists("l10save.fit") &&
         !std::filesystem::exists("l10save.pur") && !std::filesystem::exists("tpak0.fit"));
  EXPECT(Logistics().saveCampaign("l10campaign") == 0 && std::filesystem::exists("l10campaign.sav"));
  EXPECT(bridge.logisticsStartingFitReader("x") == 0 && bridge.logisticsMechProfileReader("x") == 0);
  EXPECT(bridge.logisticsVehicleProfileReader("x") == 0 && bridge.logisticsWarriorProfileReader("x") == 0);
  EXPECT(bridge.logisticsLoadGame("x") == 0 && bridge.missionToLogisticsBridgeSave("x") == 0);
  std::strcpy(saveTempPath, "nowhere/");
  EXPECT(bridge.logisticsMechProfileWriter("l9mech", mech, 0) != 0);
  EXPECT(bridge.logisticsVehicleProfileWriter("l9vehicle", vehicle, 0) != 0);
  EXPECT(bridge.logisticsWarriorProfileWriter("l9pilot", warrior) != 0);
  EXPECT(bridge.logisticsStartingFitWriter("l9start", 0) != 0);
  EXPECT(bridge.logisticsSaveGame("l10save") != 0);
  for (const char* name : {"l9mech.fit", "l9vehicle.fit", "l9pilot.fit", "l9start.pkk", "l9desc.fit", "l10save.sav", "l10campaign.sav"}) std::remove(name);
  std::strcpy(objectPath, savedPath);
  std::strcpy(objectDesc, savedDesc);
  std::strcpy(saveTempPath, temp);
  std::strcpy(savePath, save);
  delete mech->inventory;
  delete vehicle->inventory;
  delete mech;
  delete vehicle;
  delete warrior;
  logFields.warriorsA = logFields.warriorsB = nullptr;
  logFields.mechsA = logFields.mechsB = nullptr;
  logFields.vehiclesA = logFields.vehiclesB = nullptr;
  logFields.inventory = logFields.purchaseComponents = nullptr;
  logBridgeHooks = LogBridgeHooks();
}

// L6's FIX (A) guards (logmech.cpp): a slot past the component table, a warrior's skill value outside the table of
// seven, the binary save of a list (its buffer holds the names too), the lists asked for what isn't there.
TEST(gui_logistics_l6_guards) {
  Gui g;
  logisticsHeap = new UserHeap;
  EXPECT(logisticsHeap->init(0x100000, "LogisticsHeap") == 0);
  std::vector<MasterComponent> table(4);
  std::memset(static_cast<void*>(table.data()), 0, table.size() * sizeof(MasterComponent));
  table[0].form = 7, table[0].weapon.damage = 5.0f, table[0].weapon.recycleTime = 2.0f, table[0].weapon.range[3] = 3.0f;
  table[1].form = 2;
  MasterComponentList = table.data();
  NumMasterComponents = 4;
  logisticsHooks = LogisticsHooks();
  logMechHooks = LogMechHooks();

  auto* list = new LogMechList;
  LogMech* found = reinterpret_cast<LogMech*>(1);
  EXPECT(list->removeMech(uint8_t(0)) == -1);
  EXPECT(list->extractMech(0, &found) == -1);
  EXPECT(list->getMechInfo(3, &found) == -1 && found == nullptr);
  EXPECT(list->getMechPilotIndex(0) == -1);
  EXPECT(list->getMechSize(0) == 0);
  EXPECT(list->getBinaryData(0, nullptr) == -1);
  EXPECT(list->saveMechText("x", 0) == -1);
  EXPECT(list->getMechIndex(nullptr) == -1);

  auto text = [](const char* s) {
    char* copy = static_cast<char*>(logisticsHeap->malloc(uint32_t(std::strlen(s) + 1)));
    std::strcpy(copy, s);
    return copy;
  };
  auto* mech = static_cast<LogMech*>(heapObjectNew(logisticsHeap, sizeof(LogMech), 600));
  std::memset(static_cast<void*>(mech), 0, sizeof(LogMech));
  mech->one = 1;
  mech->field84 = 0;
  mech->pilot = -1;
  mech->name = text("Atlas");
  mech->icon = text("atlas.tga");
  mech->size = int32_t(std::strlen(mech->icon)) + 1 + int32_t(std::strlen(mech->name)) + 1 + 600;
  mech->curTonnage = 50.0f;
  mech->inventory = new InventoryList;
  LogInventoryStat* stat = mech->inventory->createStat(0, 0, 0, 0, 0, 1, 0xff);
  EXPECT(mech->inventory->addItem(0, stat, -1) == 0);
  std::memset(&mech->part[0x110 - 0xc8], 0xff, 0xc0);
  mech->part[0x112 + 2 * 0x24 - 0xc8] = 0;
  mech->part[0x115 + 2 * 0x24 - 0xc8] = 200;
  EXPECT(mech->getSmallWeaponCount(2) == 1);
  EXPECT(mech->getSmallWeaponCount(3) == 0);
  for (int32_t i : {0xc9, 0xcb, 0xcd, 0xcf, 0xd1, 0xd3, 0xd5, 0xd7, 0xd9, 0xdb, 0xdd}) mech->part[i - 0xc8] = 10;
  for (int32_t i : {0xca, 0xcc, 0xce, 0xd0, 0xd2, 0xd4, 0xd6, 0xd8, 0xda, 0xdc, 0xde}) mech->part[i - 0xc8] = 7;
  LogWarrior warrior;
  std::memset(static_cast<void*>(&warrior), 0, sizeof warrior);
  warrior.skills[3] = 50;
  mech->warrior = &warrior;
  warrior.wounds = 3.0f;
  EXPECT(mech->calcStatus() > 0.0f);
  for (float value : {8.0f, 9.0f, 100.0f, -1.0f, -50.0f}) {
    warrior.wounds = value;
    EXPECT(mech->calcStatus() == 0.0f);
  }
  mech->warrior = nullptr;
  EXPECT(mech->calcStatus() == 0.0f);

  EXPECT(list->addMech(mech, 1) == 0);
  auto* bare = static_cast<LogMech*>(heapObjectNew(logisticsHeap, sizeof(LogMech), 600));
  std::memset(static_cast<void*>(bare), 0, sizeof(LogMech));
  bare->one = 1;
  bare->name = text("A mech with a rather long name");
  bare->icon = text("a-picture-with-a-long-name.tga");
  bare->size = int32_t(std::strlen(bare->icon)) + 1 + int32_t(std::strlen(bare->name)) + 1 + 600;
  bare->curTonnage = 90.0f;
  bare->inventory = new InventoryList;
  EXPECT(list->addMech(bare, 1) == 0);
  EXPECT(list->getMechCount() == 2);
  EXPECT(list->getMechIndex(bare) == 1);
  const int32_t size = list->getMechSize(0);
  EXPECT(size > 600);
  std::vector<uint8_t> data(size_t(size) + 32, 0x5a);
  EXPECT(list->getBinaryData(0, data.data()) == 0);
  char savedPath[80];
  std::strcpy(savedPath, saveTempPath);
  saveTempPath[0] = 0;
  EXPECT(list->saveMechBinary("l6mech", 5) == -1);
  EXPECT(list->saveMechBinary("l6mech", 0) == 0);
  EXPECT(list->saveMechBinary("l6mech", 1) == 0);
  EXPECT(list->saveMechBinary("l6mech", -1) == 2);
  std::remove("l6mech.fit");
  std::strcpy(saveTempPath, savedPath);
  list->destroy();
  EXPECT(list->getMechCount() == 0);
  delete list;
}

// L11's guards (logbri.cpp, mrblock.cpp): the briefing blocks on a force made by hand, under ASan: a mech with no item of
// form 4 (FIX (A): the original reads address 0x38), the refusal dialogs of a mech dragged out of the pane (a part byte of
// zero), the too-heavy dialog, the ticker's text, a right click with no key held (FIX (A): the scan's point is never set
// in the original), a pilot-less mech's title (FIX (A)), and everything deleted.
TEST(gui_logistics_l11_guards) {
  Gui g;
  const std::string dir = std::string(MCG_TEST_TMP) + "/gui_logistics_l11_guards/";
  std::filesystem::create_directories(dir + "logart");
  setWriteFolder(dir);
  for (const char* name : {"lspcb00", "lspcb01", "lspcb02", "lspcb03", "lspcb04", "lspcb05", "lspcb06", "lspcb07",
                           "lspcb09", "lspcbm00", "lspcbm01", "lspcbp00", "lspcbp01", "lspcbc00", "lspcbc01",
                           "lspcbv00", "lspcbv01", "lsbdf00", "lsbdf00a", "lsbdf02", "lsbdf03", "lsbdf04", "lsbdf05", "lsbdf07"})
    writePicture(dir + "logart/" + name + ".tga", 40, 30, 9);
  writePicture(dir + "dbox_top.tga", 30, 8, 5);
  writePicture(dir + "dbox_middle.tga", 30, 4, 6);
  writePicture(dir + "dbox_bottom.tga", 30, 8, 7);
  writePicture(dir + "bh_okay.tga", 20, 10, 5);
  writePicture(dir + "bg_okay.tga", 20, 10, 6);
  writePicture(dir + "face.tga", 20, 20, 7);
  writePicture(dir + "pilot-1.tga", 20, 20, 7);
  writePicture(dir + "logart/lscupm00.tga", 0x34, 0x2e, 8);
  writePicture(dir + "logart/lscupv00.tga", 0x34, 0x2e, 8);
  char savedArt[sizeof artPath];
  std::memcpy(savedArt, artPath, sizeof artPath);
  artPath[0] = 0;
  const std::filesystem::path savedDir = std::filesystem::current_path();
  std::filesystem::current_path(dir);
  std::vector<uint8_t> fontData = dotFont();
  aFont dots;
  dots.data = fontData.data();
  for (int i = 0; i < 256; ++i) dots.colors[i] = uint8_t(i);
  const GuiFonts savedFonts = guiFonts;
  for (auto& row : guiFonts.fonts)
    for (auto& f : row) f = &dots;
  guiFonts.lgBlackFont = guiFonts.lgGreyFont = guiFonts.lgWhiteFont = guiFonts.blackFont = guiFonts.greenFont = &dots;
  guiFonts.medBlackFont = guiFonts.medWhiteFont = guiFonts.medRedFont = guiFonts.medBlueFont = &dots;
  guiFonts.redFont = guiFonts.blueFont = guiFonts.yellowDropFont = &dots;
  static int asserts = 0;
  asserts = 0;
  const AssertHooks savedHooks = assertHooks;
  assertHooks.showDialog = [](const char*, uint32_t) {
    ++asserts;
    assertState.errorReturn = ERROR_RETURN_IGNORE;
  };
  const LogGenHooks savedLog = logGenHooks;
  logGenHooks.playSample = [](uint32_t) { return int32_t(0); };
  logGenHooks.updateDisplay = [] { return 0; };
  const BriefingHooks savedBriefing = briefingHooks;
  briefingHooks = BriefingHooks();
  const BriefingBoxHooks savedBox = briefingBoxHooks;
  briefingBoxHooks = BriefingBoxHooks();
  briefingBoxHooks.mechDrawBackground = [](void*, int32_t, lPort*) {};
  briefingBoxHooks.setInventory = [](void*, ScrollPane*) {};
  const LogisticsFields savedFields = logFields;
  const MechBriefDrag savedDrag = mechBriefDrag;
  mechBriefDrag = MechBriefDrag();
  logisticsHeap = new UserHeap;
  EXPECT(logisticsHeap->init(0x200000, "LogisticsHeap") == 0);
  std::vector<MasterComponent> table(4);
  std::memset(static_cast<void*>(table.data()), 0, table.size() * sizeof(MasterComponent));
  table[1].form = 6;
  MasterComponentList = table.data();
  NumMasterComponents = 4;
  logMechHooks = LogMechHooks();
  logWarriorHooks = LogWarriorHooks();
  logVehicleHooks = LogVehicleHooks();
  static uint8_t fade[256];
  for (int k = 0; k < 256; ++k) fade[k] = uint8_t(k);
  logisticFadeTable = fade;
  std::vector<uint8_t> shapes(8 + 8 * 12);
  std::memcpy(shapes.data(), "1.10", 4);
  const uint32_t count = 12;
  std::memcpy(&shapes[4], &count, 4);
  for (uint32_t k = 0; k < 12; ++k) {
    const uint32_t off = uint32_t(shapes.size());
    std::memcpy(&shapes[8 + 8 * k], &off, 4);
    std::vector<uint8_t> shape(24 + 30, 0);
    const uint32_t w = 24, h = 29;
    std::memcpy(&shape[16], &w, 4);
    std::memcpy(&shape[20], &h, 4);
    shapes.insert(shapes.end(), shape.begin(), shape.end());
  }
  for (auto& t : logFields.mechShapes) t = shapes.data();
  for (auto& t : logFields.vehicleShapes) t = shapes.data();

  auto* screen = static_cast<BriefingScreen*>(lObject::newBlock(sizeof(BriefingScreen), 0x5c8));
  ::new (static_cast<void*>(screen)) BriefingScreen();
  screen->lObject::init(0, 0, 0x380, 0x1e0, nullptr, nullptr);
  auto* slotPort = new lPort;
  slotPort->init(0x34, 0x2e, -1);
  screen->slotPort = slotPort;
  for (int32_t i = 0; i < 12; ++i) screen->slots[i] = GuiRect{10 + 60 * (i % 4), 200 + 50 * (i / 4), 60 + 60 * (i % 4), 246 + 50 * (i / 4)};
  screen->mechPane = new ScrollPane;
  screen->mechPane->init(0xd0, 0x100, 0x300, 0x20, static_cast<lPort*>(nullptr));
  screen->addChild(screen->mechPane);
  auto* paneArt = new lPort;
  paneArt->init(0xd0, 0x200, -1);
  screen->mechPane->setDisplayPort(paneArt, 1, 0);
  logFields.briefingScreen = screen;
  auto* lab = new LogInvScreen;
  lab->lObject::init(0, 0, 0x380, 0x1e0, nullptr, nullptr);
  logFields.labScreen = lab;
  logFields.ticker = new Ticker;
  logFields.reusableDialog = new ReusableDialog;
  EXPECT(logFields.reusableDialog->init(0, 0, 0, 0, nullptr) == 0);
  for (int32_t i = 0; i < 12; ++i) logFields.deploySlot[i] = 1, logFields.deployedMech[i][0] = logFields.deployedMech[i][1] = -1;
  maxDeployTonnage = 100;
  curDeployTonnage = 0;

  auto text = [](const char* s) {
    char* copy = static_cast<char*>(logisticsHeap->malloc(uint32_t(std::strlen(s) + 1)));
    std::strcpy(copy, s);
    return copy;
  };
  logFields.warriorsB = new LogWarriorList;
  logFields.mechsA = new LogMechList;
  logFields.vehiclesA = new LogVehicleList;
  logFields.mechsB = new LogMechList;
  logFields.vehiclesB = new LogVehicleList;
  auto makeMech = [&](float tons, bool zeroPart, int32_t pilot = 0, lObject* owner = nullptr) {
    auto* mech = static_cast<LogMech*>(heapObjectNew(logisticsHeap, sizeof(LogMech), 600));
    std::memset(static_cast<void*>(mech), 0, sizeof(LogMech));
    mech->one = 1;
    mech->pilot = pilot;
    mech->name = text("Atlas");
    mech->icon = text("face.tga");
    mech->size = int32_t(std::strlen(mech->icon)) + 1 + int32_t(std::strlen(mech->name)) + 1 + 600;
    mech->field84 = 1;
    mech->curTonnage = tons;
    mech->weaponTonnage = 1.0f;
    mech->freeTonnage = 2.0f;
    mech->condition = 0.5f;
    mech->inventory = new InventoryList;
    std::memset(&mech->part[0x100 - 0xc8], 1, 0x20);
    if (zeroPart) mech->part[0x103 - 0xc8] = 0;
    EXPECT(logFields.mechsB->addMech(mech, 1) == 0);
    auto* box = new BriefingBox;
    mech->briefingBox = box;
    box->init(mech, nullptr);
    auto* port = new lPort;
    port->init(0x55, 0x40, -1);
    box->pane->setDisplayPort(port, 1, 0);
    auto* block = new MechBriefBlock;
    block->init(mech, owner != nullptr ? owner : screen->mechPane, 4, 4);
    return mech;
  };
  LogMech* plain = makeMech(20.0f, false);
  LogMech* refused = makeMech(30.0f, true);
  LogMech* unknown = makeMech(std::numeric_limits<float>::quiet_NaN(), false);
  LogMech* heavy = makeMech(500.0f, false);
  LogMech* pilotless = makeMech(40.0f, false, -1, lab);
  (void)plain;

  // Presses and drags out of the pane: the plain mech (no item of form 4) is let through, the one with a zero part byte
  // gets the refusal dialog, a drop of the heavy one on a free slot gets the too-heavy dialog.
  for (LogMech* mech : {plain, refused, heavy}) {
    // setUpDeploy rebuilds the pane's blocks after a placement: each event goes to the block the mech has now.
    for (int32_t step = 0; step < 6; ++step) {
      auto* block = static_cast<MechBriefBlock*>(mech->field24c);
      if (block == nullptr) break;
      const int32_t bx = block->globalX() + 3, by = block->globalY() + 3;
      aEvent e = step == 0   ? at(1, bx, by)
                 : step == 1 ? at(7, 20, 220)
                 : step == 2 ? at(4, 20, 220)
                 : step == 3 ? at(3, bx, by)
                 : step == 4 ? at(6, 5, 5)
                             : at(7, bx, by);
      block->handleEvent(&e);
    }
    mechBriefDrag = MechBriefDrag();
    application->release();
  }
  // 0x006de686: a NaN tonnage dropped on an occupied slot is too heavy (C0 set on unordered): the slot's mech is taken
  // out and the NaN one stays in the pane.
  for (LogMech* mech : {plain, unknown}) {
    for (int32_t step = 0; step < 3; ++step) {
      auto* block = static_cast<MechBriefBlock*>(mech->field24c);
      if (block == nullptr) break;
      aEvent e = step == 0 ? at(1, block->globalX() + 3, block->globalY() + 3) : at(step == 1 ? 7 : 4, 20, 220);
      block->handleEvent(&e);
    }
    mechBriefDrag = MechBriefDrag();
    application->release();
  }
  EXPECT(plain->deployed == 0 && unknown->deployed == 0 && logFields.deployedMech[0][0] == -1 && curDeployTonnage == 0);
  EXPECT(logFields.reusableDialog != nullptr);

  for (LogMech* mech : {plain, refused, unknown, heavy, pilotless}) {
    if (mech->field24c != nullptr) delete static_cast<MechBriefBlock*>(mech->field24c);
    mech->field24c = nullptr;
    delete static_cast<BriefingBox*>(mech->briefingBox);
    mech->briefingBox = nullptr;
  }
  delete logFields.reusableDialog;
  logFields.mechsB->destroy();
  delete logFields.mechsB;
  delete logFields.mechsA;
  delete logFields.vehiclesA;
  delete logFields.warriorsB;
  delete logFields.vehiclesB;
  if (logFields.dragIcon != nullptr) delete logFields.dragIcon;
  delete logFields.ticker;
  delete lab;
  auto* missionPane = new ScrollPane;
  missionPane->init(0xb9, 0xdb, 7, 0x6b, static_cast<const char*>(nullptr));
  screen->addChild(missionPane);
  screen->missionPane = missionPane;
  auto* window = new lObject;
  aObject* savedWindow = events.screenWindow;
  events.screenWindow = window;
  delete screen;
  events.screenWindow = savedWindow;
  delete window;
  logisticsHeap->walkHeap();
  EXPECT(logisticsHeap->heapState == 0);
  logisticsHeap->destroy();
  delete logisticsHeap;
  logisticsHeap = nullptr;
  logFields = savedFields;
  mechBriefDrag = savedDrag;
  briefingHooks = savedBriefing;
  briefingBoxHooks = savedBox;
  logGenHooks = savedLog;
  assertHooks = savedHooks;
  guiFonts = savedFonts;
  std::memcpy(artPath, savedArt, sizeof artPath);
  std::filesystem::current_path(savedDir);
}

// MC1-239: the briefing screen with wild input (ASan): a deployed mech and vehicle with no block in setUpDeploy (FIX (A)), the
// drop zones' markers at positions far off the map (multiplayer), a force over the limit (the dialog), the movie of a
// mission whose file is missing (FIX (A)), and everything deleted.
TEST(gui_logistics_l12_guards) {
  Gui g;
  const std::string dir = std::string(MCG_TEST_TMP) + "/gui_logistics_l12_guards/";
  std::filesystem::create_directories(dir + "logart");
  setWriteFolder(dir);
  for (const char* name : {"lsbbk00", "lsbbk01", "lsbdw00", "lsbdw01", "lsbdw02", "lsbdw03", "lsbdw08", "lsbdf06", "lsb_op0",
                           "lsb_op6", "lsbdf00", "lsbdf00a", "lsbdf01", "lsbdf02", "lsbdf03", "lsbdf04", "lsbdf05", "lsbdf07"})
    writePicture(dir + "logart/" + name + ".tga", name == std::string("lsbbk00") ? 640 : 0x40, name == std::string("lsbbk00") ? 480 : 0x20, 9);
  writePicture(dir + "bh_okay.tga", 20, 10, 5);
  writePicture(dir + "bg_okay.tga", 20, 10, 6);
  writePicture(dir + "dbox_top.tga", 30, 8, 5);
  writePicture(dir + "dbox_middle.tga", 30, 4, 6);
  writePicture(dir + "dbox_bottom.tga", 30, 8, 7);
  writePicture(dir + "gmission.log.tga", 64, 64, 4);
  {
    std::ofstream fit(dir + "gmission.fit", std::ios::binary);
    fit << "FITini\r\n[TerrainData]\r\nl VerticesBlockSide = 20\r\nl BlocksMapSide = 8\r\nf MetersPerVertex = 5.5\r\nFITend\r\n";
  }
  char savedArt[sizeof artPath], savedTerrain[sizeof terrainPath];
  std::memcpy(savedArt, artPath, sizeof artPath);
  std::memcpy(savedTerrain, terrainPath, sizeof terrainPath);
  artPath[0] = 0;
  terrainPath[0] = 0;
  const std::filesystem::path savedDir = std::filesystem::current_path();
  std::filesystem::current_path(dir);
  std::vector<uint8_t> fontData = dotFont();
  aFont dots;
  dots.data = fontData.data();
  for (int i = 0; i < 256; ++i) dots.colors[i] = uint8_t(i);
  const GuiFonts savedFonts = guiFonts;
  for (auto& row : guiFonts.fonts)
    for (auto& f : row) f = &dots;
  guiFonts.lgBlackFont = guiFonts.lgGreyFont = guiFonts.lgWhiteFont = guiFonts.blackFont = guiFonts.greenFont = &dots;
  guiFonts.medBlackFont = guiFonts.medWhiteFont = guiFonts.medRedFont = guiFonts.medBlueFont = &dots;
  guiFonts.redFont = guiFonts.blueFont = guiFonts.yellowDropFont = &dots;
  static int asserts = 0;
  asserts = 0;
  const AssertHooks savedHooks = assertHooks;
  assertHooks.showDialog = [](const char*, uint32_t) {
    ++asserts;
    assertState.errorReturn = ERROR_RETURN_IGNORE;
  };
  const LogGenHooks savedLog = logGenHooks;
  logGenHooks.playSample = [](uint32_t) { return int32_t(0); };
  logGenHooks.updateDisplay = [] { return 0; };
  const BriefingHooks savedBriefing = briefingHooks;
  briefingHooks = BriefingHooks();
  const BriefingScreenHooks savedScreenHooks = briefingScreenHooks;
  briefingScreenHooks = BriefingScreenHooks();
  static int hooked = 0;
  hooked = 0;
  briefingScreenHooks.drawScreenButtons = [] { ++hooked; };
  briefingScreenHooks.setUpPurchaseScreen = [](int32_t) { ++hooked; };
  briefingScreenHooks.setUpRepairScreen = [](int32_t) { ++hooked; };
  briefingScreenHooks.setUpMainScreen = [](int32_t) { ++hooked; };
  briefingScreenHooks.sendReadyForBattle = [] { ++hooked; };
  briefingScreenHooks.sendChat = [](uint32_t, const char*) { ++hooked; };
  briefingScreenHooks.startScenario = [](char*) { ++hooked; };
  static char* scenarioList[1] = {const_cast<char*>("scenario")};
  static Mission guardMission;
  guardMission.scenarios = scenarioList;
  Mission* savedMission = events.mission;
  events.mission = &guardMission;
  const BriefingBoxHooks savedBox = briefingBoxHooks;
  briefingBoxHooks = BriefingBoxHooks();
  briefingBoxHooks.mechDrawBackground = [](void*, int32_t, lPort*) {};
  briefingBoxHooks.setInventory = [](void*, ScrollPane*) {};
  const LogisticsFields savedFields = logFields;
  const MechBriefDrag savedDrag = mechBriefDrag;
  mechBriefDrag = MechBriefDrag();
  logisticsHeap = new UserHeap;
  EXPECT(logisticsHeap->init(0x400000, "LogisticsHeap") == 0);
  logMechHooks = LogMechHooks();
  logWarriorHooks = LogWarriorHooks();
  logVehicleHooks = LogVehicleHooks();
  const bool hadApplication = application != nullptr;
  if (!hadApplication) application = new aSystem;
  auto* window = new lObject;
  lObject* savedWindow = static_cast<lObject*>(events.screenWindow);
  events.screenWindow = window;
  logFields.ticker = new Ticker;
  logFields.ticker->setFont(&dots);
  logFields.reusableDialog = new ReusableDialog;
  EXPECT(logFields.reusableDialog->init(0, 0, 0, 0, nullptr) == 0);
  auto* lab = new LogInvScreen;
  lab->lObject::init(0, 0, 0x380, 0x1e0, nullptr, nullptr);
  logFields.labScreen = lab;
  static const char missionName[] = "gmission";
  logFields.missionName = missionName;
  logFields.movieName = nullptr;
  for (lPort** hover : {&logFields.mainHover, &logFields.mainHoverMP, &logFields.purchaseHover, &logFields.repairHover}) {
    *hover = new lPort;
    (*hover)->init(40, 12, -1);
  }
  for (int32_t i = 0; i < 12; ++i) logFields.deploySlot[i] = 1, logFields.deployedMech[i][0] = logFields.deployedMech[i][1] = -1;
  logFields.warriorsA = new LogWarriorList;
  logFields.warriorsB = new LogWarriorList;
  logFields.mechsA = new LogMechList;
  logFields.mechsB = new LogMechList;
  logFields.vehiclesA = new LogVehicleList;
  logFields.vehiclesB = new LogVehicleList;
  maxDeployTonnage = 100;
  curDeployTonnage = 0;

  auto* screen = new BriefingScreen;
  screen->init();
  logFields.briefingScreen = screen;
  logFields.currentScreen = screen;

  // A mech and a vehicle in the pane's lists with no block: deployed ones, which the original draws without looking.
  auto* mech = static_cast<LogMech*>(heapObjectNew(logisticsHeap, sizeof(LogMech), 600));
  std::memset(static_cast<void*>(mech), 0, sizeof(LogMech));
  mech->one = 1;
  mech->pilot = 0;
  mech->deployed = 1;
  mech->inventory = new InventoryList;
  mech->name = static_cast<char*>(logisticsHeap->malloc(8));
  std::strcpy(mech->name, "Atlas");
  mech->icon = static_cast<char*>(logisticsHeap->malloc(8));
  std::strcpy(mech->icon, "face");
  mech->size = 600 + 16;
  EXPECT(logFields.mechsB->addMech(mech, 1) == 0);
  mech->deployed = 1;
  mech->field24c = nullptr;
  auto* vehicle = static_cast<LogVehicle*>(heapObjectNew(logisticsHeap, sizeof(LogVehicle), 0x130));
  std::memset(static_cast<void*>(vehicle), 0, sizeof(LogVehicle));
  vehicle->deployed = 1;
  vehicle->field0c8 = nullptr;
  logFields.vehiclesB->head = vehicle;
  logFields.vehiclesB->count = 1;
  screen->setUpDeploy();
  logFields.vehiclesB->head = nullptr;
  logFields.vehiclesB->count = 0;
  heapObjectDelete(logisticsHeap, vehicle);
  screen->setUpDeploy();
  screen->calcTonnages();
  screen->drawTonnageBar();

  // Positions far off the map: the markers are clipped, the lines too.
  events.MPlayer = &guiNetwork(1, 2);
  logFields.deploySlot[12] = logFields.deploySlot[13] = logFields.deploySlot[14] = logFields.deploySlot[15] = 0;
  const float far[] = {1e9f, -1e9f, 3e38f, -3e38f, 0.0f, 1e-30f, 700.0f, -700.0f, 1e20f, 50.0f, -1e12f, 2.5f};
  for (int32_t i = 0; i < 4; ++i) {
    const float f = far[i];
    std::memcpy(&logFields.deploySlot[12 + i], &f, sizeof f);
  }
  for (int32_t i = 0; i < 8; ++i) logFields.mpPositionTail[i] = far[4 + i];
  screen->drawBackground();
  screen->mpCalcTonnages();
  screen->setUpOperation();
  screen->setUpMission();
  aEvent launch = at(1, 0x210, 0x150);
  screen->field4c8 = 0;
  curDeployTonnage = 50;
  logFields.noTonnageLimit = 1;
  screen->handleEvent(&launch);
  events.MPlayer = nullptr;
  logFields.noTonnageLimit = 1;
  mech->deployed = 0;
  aEvent launchOffline = at(1, 0x210, 0x150);
  screen->field4c8 = 0;
  screen->handleEvent(&launchOffline);
  // A force over the limit: the dialog.
  logFields.mechsA->count = 0x40;
  screen->field4c8 = 0;
  screen->handleEvent(&launchOffline);
  logFields.mechsA->count = 0;
  EXPECT(hooked >= 2);
  // The movie of a mission whose file is missing.
  static const char movieName[] = "nomovie";
  logFields.movieName = movieName;
  screen->movieSeen = -1;
  screen->setUpOperation();
  screen->StopSmackerMovies();
  for (int32_t id : {5, 6}) {
    aEvent timer = at(0x13, 5, 5);
    timer.wParam = uint32_t(id);
    screen->handleEvent(&timer);
  }
  for (int32_t i = 0; i < 12; ++i) {
    aEvent hover = at(7, 0xe0 + 40 * (i % 2), 0x30 + 40 * (i / 2));
    screen->handleEvent(&hover);
  }
  screen->display();
  screen->ShowGUIWindow(-1);
  screen->ShowGUIWindow(0);

  mech->deployed = 0;
  delete screen;
  logFields.mechsB->destroy();
  delete logFields.mechsB;
  delete logFields.mechsA;
  delete logFields.warriorsA;
  delete logFields.warriorsB;
  delete logFields.vehiclesA;
  delete logFields.vehiclesB;
  for (lPort* hover : {logFields.mainHover, logFields.mainHoverMP, logFields.purchaseHover, logFields.repairHover}) delete hover;
  delete logFields.reusableDialog;
  delete logFields.ticker;
  delete lab;
  delete window;
  events.screenWindow = savedWindow;
  logisticsHeap->walkHeap();
  EXPECT(logisticsHeap->heapState == 0);
  logisticsHeap->destroy();
  delete logisticsHeap;
  logisticsHeap = nullptr;
  logFields = savedFields;
  mechBriefDrag = savedDrag;
  briefingHooks = savedBriefing;
  briefingScreenHooks = savedScreenHooks;
  events.mission = savedMission;
  briefingBoxHooks = savedBox;
  logGenHooks = savedLog;
  assertHooks = savedHooks;
  guiFonts = savedFonts;
  std::memcpy(artPath, savedArt, sizeof artPath);
  std::memcpy(terrainPath, savedTerrain, sizeof terrainPath);
  std::filesystem::current_path(savedDir);
}

// MC1-240: Logistics' screen switching with wild input (ASan): seven drop zones, a home team of no players, nine slots, a
// mission file that does not open, a transition onto a port of another size, every screen switched to and from in single
// player and in multiplayer, and everything deleted (FIX (A), docs/fixes.md Logistics::getCurrentMission).
TEST(gui_logistics_l13_guards) {
  Gui g;
  const std::string dir = std::string(MCG_TEST_TMP) + "/gui_logistics_l13_guards/";
  std::filesystem::create_directories(dir + "logart");
  setWriteFolder(dir);
  for (const char* name : {"lsbbk00", "lsbbk01", "lsbdw00", "lsbdw01", "lsbdw02", "lsbdw03", "lsbdw08", "lsbdf06", "lsb_op0",
                           "lsb_op6", "lsbdf00", "lsbdf00a", "lsbdf01", "lsbdf02", "lsbdf03", "lsbdf04", "lsbdf05", "lsbdf07"})
    writePicture(dir + "logart/" + name + ".tga", name == std::string("lsbbk00") ? 640 : 0x40, name == std::string("lsbbk00") ? 480 : 0x20, 9);
  writePicture(dir + "gmission.log.tga", 64, 64, 4);
  {
    std::ofstream fit(dir + "gmission.fit", std::ios::binary);
    fit << "FITini\r\n[TerrainData]\r\nl VerticesBlockSide = 20\r\nl BlocksMapSide = 8\r\nf MetersPerVertex = 5.5\r\nFITend\r\n";
  }
  {
    std::ofstream text(dir + "brief.txt", std::ios::binary);
    text << "The raiders hold the pass, strike before dawn and hold the ridge.\n";
  }
  const auto writeMission = [&](const char* name, int32_t zones, int32_t slots) {
    std::ofstream fit(dir + name + ".fit", std::ios::binary);
    fit << "FITini\r\n[Campaign]\r\nl MaxTonnage = 400\r\nst BriefingFile = \"brief.txt\"\r\nst ISBriefingFile = \"brief.txt\"\r\n"
        << "st ClanBriefingFile = \"brief.txt\"\r\nst MapFile = \"gmission\"\r\nl NumDropZones = " << zones << "\r\n";
    for (int32_t z = 0; z < zones; ++z) {
      fit << "[DropZone" << z << "]\r\nl NumSlots = " << slots << "\r\nf PositionX = " << 10.5f * float(z) << "\r\nf PositionY = -3.25\r\n";
      for (int32_t k = 0; k < 4; ++k)
        fit << "f OffsetX" << k << " = 1.5\r\nf OffsetY" << k << " = -2.5\r\nf Rotation" << k << " = 90\r\n";
    }
    fit << "FITend\r\n";
  };
  char savedArt[sizeof artPath], savedTerrain[sizeof terrainPath], savedMissionPath[sizeof missionPath];
  std::memcpy(savedArt, artPath, sizeof artPath);
  std::memcpy(savedTerrain, terrainPath, sizeof terrainPath);
  std::memcpy(savedMissionPath, missionPath, sizeof missionPath);
  artPath[0] = 0;
  terrainPath[0] = 0;
  missionPath[0] = 0;
  const std::filesystem::path savedDir = std::filesystem::current_path();
  std::filesystem::current_path(dir);
  std::vector<uint8_t> fontData = dotFont();
  aFont dots;
  dots.data = fontData.data();
  for (int i = 0; i < 256; ++i) dots.colors[i] = uint8_t(i);
  const GuiFonts savedFonts = guiFonts;
  for (auto& row : guiFonts.fonts)
    for (auto& f : row) f = &dots;
  guiFonts.lgBlackFont = guiFonts.lgGreyFont = guiFonts.lgWhiteFont = guiFonts.blackFont = guiFonts.greenFont = &dots;
  guiFonts.medBlackFont = guiFonts.medWhiteFont = guiFonts.medRedFont = guiFonts.medBlueFont = &dots;
  guiFonts.redFont = guiFonts.blueFont = guiFonts.yellowDropFont = &dots;
  static int asserts = 0;
  asserts = 0;
  const AssertHooks savedHooks = assertHooks;
  assertHooks.showDialog = [](const char*, uint32_t) {
    ++asserts;
    assertState.errorReturn = ERROR_RETURN_IGNORE;
  };
  const LogGenHooks savedLog = logGenHooks;
  logGenHooks.playSample = [](uint32_t) { return int32_t(0); };
  logGenHooks.updateDisplay = [] { return 0; };
  const BriefingHooks savedBriefing = briefingHooks;
  briefingHooks = BriefingHooks();
  const BriefingScreenHooks savedScreenHooks = briefingScreenHooks;
  briefingScreenHooks = BriefingScreenHooks();
  briefingScreenHooks.sendReadyForBattle = [] {};
  briefingScreenHooks.sendChat = [](uint32_t, const char*) {};
  briefingScreenHooks.startScenario = [](char*) {};
  briefingScreenHooks.showSessionScreen = [](int32_t show) { logFields.chatWindow->ShowGUIWindow(show); };
  const LogScreenHooks savedSwitch = logScreenHooks;
  static int32_t switched = 0;
  switched = 0;
  logScreenHooks = LogScreenHooks();
  logScreenHooks.activateTgaPalette = [](const char*) { ++switched; };
  logScreenHooks.destroyMultiplayer = [] { ++switched; };
  logScreenHooks.activateSession = [](aObject*, int32_t) { ++switched; };
  logScreenHooks.drawPurchaseBackground = [](LogInvScreen*) { ++switched; };
  logScreenHooks.drawRepairBackground = [](LogInvScreen*) { ++switched; };
  logScreenHooks.setUpInventory = [](LogInvScreen*, int32_t) { ++switched; };
  logScreenHooks.setUpPurchase = [](LogInvScreen*, int32_t) { ++switched; };
  logScreenHooks.selectMech = [](LogInvScreen*, LogMech*) { ++switched; };
  logScreenHooks.selectVehicle = [](LogInvScreen*, LogVehicle*) { ++switched; };
  static uint32_t slideClock = 0;
  slideClock = 0;
  logScreenHooks.counter = [] { return slideClock += 90; };
  logScreenHooks.frequency = [] { return 1000u; };
  const MissionHooks savedMissionHooks = missionHooks;
  const MultiPlayerHooks savedNetHooks = multiPlayerHooks;
  multiPlayerHooks.deleteMultiPlayer = [](MultiPlayer*) { ++switched; };
  static char* scenarioList[1] = {const_cast<char*>("scenario")};
  static Mission guardMission;
  guardMission.scenarios = scenarioList;
  guardMission.scenarioId = 0;
  Mission* savedMission = events.mission;
  events.mission = &guardMission;
  const BriefingBoxHooks savedBox = briefingBoxHooks;
  briefingBoxHooks = BriefingBoxHooks();
  briefingBoxHooks.mechDrawBackground = [](void*, int32_t, lPort*) {};
  briefingBoxHooks.setInventory = [](void*, ScrollPane*) {};
  const LogisticsFields savedFields = logFields;
  const MechBriefDrag savedDrag = mechBriefDrag;
  mechBriefDrag = MechBriefDrag();
  logisticsHeap = new UserHeap;
  EXPECT(logisticsHeap->init(0x400000, "LogisticsHeap") == 0);
  logMechHooks = LogMechHooks();
  logWarriorHooks = LogWarriorHooks();
  logVehicleHooks = LogVehicleHooks();
  const bool hadApplication = application != nullptr;
  if (!hadApplication) application = new aSystem;
  auto* window = new lObject;
  lObject* savedWindow = static_cast<lObject*>(events.screenWindow);
  events.screenWindow = window;
  logFields.ticker = new Ticker;
  logFields.ticker->setFont(&dots);
  auto* tickerPort = new lPort;
  tickerPort->init(0x10, 0x10, -1);
  logFields.ticker->init(3, 3, 0xcd, 1, tickerPort);
  logFields.movieName = nullptr;
  logFields.warriorsA = new LogWarriorList;
  logFields.warriorsB = new LogWarriorList;
  logFields.mechsA = new LogMechList;
  logFields.mechsB = new LogMechList;
  logFields.vehiclesA = new LogVehicleList;
  logFields.vehiclesB = new LogVehicleList;
  maxDeployTonnage = 100;
  curDeployTonnage = 0;
  static const char terrainName[] = "gmission";
  logFields.missionName = terrainName;

  auto* briefing = new BriefingScreen;
  briefing->init();
  logFields.briefingScreen = briefing;
  auto* mainScreen = new lObject;
  mainScreen->init(0, 0, 0x100, 0x80, nullptr, nullptr);
  auto* purchase = new LogInvScreen;
  purchase->lObject::init(0, 0, 0x100, 0x80, nullptr, nullptr);
  auto* lab = new LogInvScreen;
  lab->lObject::init(0, 0, 0x100, 0x80, nullptr, nullptr);
  purchase->pane = lab->pane = briefing->missionPane;
  auto* chat = new LogChatWindow;
  chat->init(0, 0, 0xe7, 0x40, 190 * 20);
  auto* network = new lObject;
  network->init(0, 0, 0x40, 0x20, nullptr, nullptr);
  mainScreen->addChild(network);
  struct Session : aObject {
    void ShowGUIWindow(int32_t show) override { showing = show; }
  } session;
  logFields.mainScreen = mainScreen;
  logFields.purchaseScreen = purchase;
  logFields.labScreen = lab;
  logFields.chatWindow = chat;
  logFields.networkWindow = network;
  logFields.sessionScreen = &session;
  logFields.lobbyScreen = &session;
  auto* from = new lPort;
  from->init(0x1ab, 0x16c, -1);
  auto* to = new lPort;
  to->init(0x1ab, 0x16c, -1);
  logFields.transitionFrom = from;
  logFields.transitionTo = to;
  lPort** pictures[] = {&logFields.mainPicture,     &logFields.mainPictureMP,   &logFields.briefingPicture, &logFields.briefingCurrent,
                        &logFields.purchasePicture, &logFields.purchaseCurrent, &logFields.repairPicture,   &logFields.repairCurrent};
  for (lPort** picture : pictures) {
    *picture = new lPort;
    (*picture)->init(40, 12, -1);
  }
  for (int32_t i = 0; i < 12; ++i) logFields.deploySlot[i] = 1, logFields.deployedMech[i][0] = logFields.deployedMech[i][1] = -1;
  logFields.currentScreen = briefing;
  Logistics log;

  // A mission that does not open, then ones with seven drop zones and nine slots, single player and multiplayer, a home team
  // of no players.
  log.getCurrentMission();
  writeMission("scenario", 7, 9);
  log.getCurrentMission();
  EXPECT(logFields.missionName != nullptr);
  writeMission("scenario", 6, 4);
  log.getCurrentMission();
  log.setUpBriefingScreen(0);
  events.MPlayer = &guiNetwork(1, 0);
  logFields.networkMission = const_cast<char*>("scenario");
  writeMission("scenario", 7, 9);
  log.getCurrentMission();
  guiNetwork(1, 2);
  log.getCurrentMission();
  log.setUpBriefingScreen(1);
  briefing->chatTimer = 1;
  log.setUpPurchaseScreen(1);
  log.setUpRepairScreen(-1);
  log.setUpBriefingScreen(-1);
  briefing->chatTimer = 0;
  log.setUpPurchaseScreen(0);
  log.setUpRepairScreen(1);
  log.setUpSessionScreen();
  log.setUpMainScreen(1);
  EXPECT(events.MPlayer == nullptr);
  logFields.networkWindow = network;
  EXPECT(asserts >= 0);

  // Single player: every screen to every other, with and without the slide.
  for (int32_t slide : {0, 1, -1}) {
    log.setUpPurchaseScreen(slide);
    log.setUpRepairScreen(slide);
    log.setUpBriefingScreen(slide);
    log.setUpRepairScreen(slide);
    log.setUpPurchaseScreen(slide);
    log.setUpBriefingScreen(slide);
    log.setUpMainScreen(0);
    log.setUpSessionScreen();
    log.drawScreenButtons();
  }
  for (aObject* screen : {static_cast<aObject*>(briefing), static_cast<aObject*>(purchase), static_cast<aObject*>(lab),
                          static_cast<aObject*>(mainScreen)}) {
    logFields.currentScreen = screen;
    log.drawScreenButtons();
    log.showLogScreen(1, 1);
    log.showLogScreen(0, 0);
  }

  // A slide onto a port of another size, both ways.
  auto* small = new lPort;
  small->init(10, 10, -1);
  logFields.currentScreen = purchase;
  log.transition(from, small, 0);
  log.transition(small, from, 1);
  log.transition(small, small, 0);
  delete small;
  EXPECT(switched > 0);

  // Everything deleted.
  if (logFields.ticker->parent != nullptr) logFields.ticker->parent->removeChild(logFields.ticker);
  if (network->parent != nullptr) network->parent->removeChild(network);
  if (chat->parent != nullptr) chat->parent->removeChild(chat);
  logFields.currentScreen = nullptr;
  delete briefing;
  delete mainScreen;
  delete purchase;
  delete lab;
  delete chat;
  delete network;
  from->destroy();
  delete from;
  to->destroy();
  delete to;
  for (lPort** picture : pictures) {
    (*picture)->destroy();
    delete *picture;
  }
  logFields.mechsB->destroy();
  delete logFields.mechsB;
  delete logFields.mechsA;
  delete logFields.warriorsA;
  delete logFields.warriorsB;
  delete logFields.vehiclesA;
  delete logFields.vehiclesB;
  delete logFields.ticker;
  tickerPort->destroy();
  delete tickerPort;
  delete window;
  events.screenWindow = savedWindow;
  if (logFields.missionName != nullptr && logFields.missionName != terrainName)
    logisticsHeap->free(const_cast<char*>(logFields.missionName));
  logisticsHeap->walkHeap();
  EXPECT(logisticsHeap->heapState == 0);
  logisticsHeap->destroy();
  delete logisticsHeap;
  logisticsHeap = nullptr;
  logFields = savedFields;
  mechBriefDrag = savedDrag;
  briefingHooks = savedBriefing;
  briefingScreenHooks = savedScreenHooks;
  logScreenHooks = savedSwitch;
  missionHooks = savedMissionHooks;
  multiPlayerHooks = savedNetHooks;
  events.mission = savedMission;
  briefingBoxHooks = savedBox;
  logGenHooks = savedLog;
  assertHooks = savedHooks;
  guiFonts = savedFonts;
  std::memcpy(artPath, savedArt, sizeof artPath);
  std::memcpy(terrainPath, savedTerrain, sizeof terrainPath);
  std::memcpy(missionPath, savedMissionPath, sizeof missionPath);
  std::filesystem::current_path(savedDir);
  if (!hadApplication) application = nullptr;
}

// L18: the mech lab's inventory screen with blocks, lists, pictures and ports missing (the original reads address 0): each guard
// (FIX (A), docs/fixes.md LogInvScreen) leaves the screen standing; run under the address sanitizer.
TEST(gui_logistics_l18_guards) {
  Gui g;
  const std::string dir = std::string(MCG_TEST_TMP) + "/gui_logistics_l18_guards/";
  writeBar(dir, 16);
  setWriteFolder(dir);
  for (const char* name : {"lsciim", "lsciip", "lsciic", "lsciiv", "lscdwm", "lscdwp", "lscdwc", "lscdwv"})
    writePicture(dir + "logart/" + name + ".tga", 0x40, 0x20, 9);
  char savedArt[sizeof artPath];
  std::memcpy(savedArt, artPath, sizeof artPath);
  artPath[0] = 0;
  const std::filesystem::path savedDir = std::filesystem::current_path();
  std::filesystem::current_path(dir);
  const LogisticsFields savedFields = logFields;
  const LogInvScreenHooks savedHooks = logInvScreenHooks;
  const AssertHooks savedAssert = assertHooks;
  assertHooks.showDialog = [](const char*, uint32_t) { assertState.errorReturn = ERROR_RETURN_IGNORE; };
  logInvScreenHooks = LogInvScreenHooks();
  logInvScreenHooks.mechRepairDraw = [](LogPaneBlock*, int32_t, lPort*) {};
  logisticsHeap = new UserHeap;
  EXPECT(logisticsHeap->init(0x400000, "LogisticsHeap") == 0);
  const bool hadApplication = application != nullptr;
  if (!hadApplication) application = new aSystem;
  logFields = LogisticsFields();

  auto* lab = new LogInvScreen;
  lab->lObject::init(0, 0, 0x280, 0x1e0, nullptr, nullptr);
  auto* purchase = new LogInvScreen;
  purchase->lObject::init(0, 0, 0x280, 0x1e0, nullptr, nullptr);
  lab->inventoryPane = new ScrollPane;
  lab->inventoryPane->init(0xb8, 0x110, 0, 0, static_cast<lPort*>(nullptr));
  purchase->inventoryPane = new ScrollPane;
  purchase->inventoryPane->init(0xb8, 0x110, 0, 0, static_cast<lPort*>(nullptr));
  lab->pane = new ScrollPane;
  lab->pane->init(0xe0, 0x120, 0, 0, static_cast<lPort*>(nullptr));
  purchase->pane = new ScrollPane;
  purchase->pane->init(0xe0, 0x120, 0, 0, static_cast<lPort*>(nullptr));
  logFields.labScreen = lab;
  logFields.purchaseScreen = purchase;
  logFields.currentScreen = purchase;

  // No lists, no pictures, no ports.
  lab->createMechInvBlock();
  lab->createVhclInvBlock();
  lab->createPilotInvBlock();
  lab->drawBlankInvInfoBlock(-1);
  lab->drawBlankInvInfoBlock(7);
  lab->setUpMechInv(0, 1);
  lab->setUpPilotInv(1, 0);
  lab->setUpVhclInv(0, 1);
  lab->createPurVehiclePane(1);

  // Lists whose nodes have no block.
  auto* mechsA = new LogMechList;
  mechsA->head = new LogMech();
  mechsA->head->next = nullptr;
  logFields.mechsA = mechsA;
  auto* mechsB = new LogMechList;
  mechsB->head = new LogMech();
  logFields.mechsB = mechsB;
  auto* vehiclesA = new LogVehicleList;
  vehiclesA->head = new LogVehicle();
  logFields.vehiclesA = vehiclesA;
  auto* vehiclesB = new LogVehicleList;
  vehiclesB->head = new LogVehicle();
  logFields.vehiclesB = vehiclesB;
  auto* warriors = new LogWarriorList;
  warriors->head = new LogWarrior();
  warriors->head->assigned = 0;
  logFields.warriorsA = warriors;
  lab->createVehiclePane();
  lab->createMechInvBlock();
  lab->createVhclInvBlock();
  lab->createPilotInvBlock();
  lab->setUpMechInv(0, 1);
  lab->setUpPilotInv(1, 1);
  lab->setUpVhclInv(1, 0);

  // Components and purchase lists with no blocks.
  logFields.inventory = new InventoryList;
  lab->createCompInvBlock();
  logFields.inventory->head = new LogInventoryItem();
  logFields.inventory->count = 1;
  logFields.purchaseComponents = new InventoryList;
  logFields.purchaseComponents->head = new LogInventoryItem();
  logFields.purchaseComponents->count = 1;
  static PurMechList purMechs;
  static PurVehicleList purVehicles;
  static PurPilotList purPilots;
  static PurMechNode mechNode;
  static PurVehicleNode vehicleNode;
  static PurPilotNode pilotNode;
  mechNode = PurMechNode();
  vehicleNode = PurVehicleNode();
  pilotNode = PurPilotNode();
  purMechs.head = &mechNode;
  purMechs.count = 1;
  purVehicles.head = &vehicleNode;
  purVehicles.count = 1;
  purPilots = {&pilotNode, 1};
  logFields.purchaseMechs = &purMechs;
  logFields.purchaseVehicles = &purVehicles;
  logFields.purchasePilots = &purPilots;
  lab->setUpCompInv(0, 1);
  purchase->createPurVehiclePane(0);
  purchase->createPurVehiclePane(1);
  purchase->setUpMechPurchase();
  purchase->setUpVehiclePurchase();
  purchase->setUpPilotPurchase();
  purchase->setUpCompPurchase();
  purchase->reIndexComponents();
  logFields.currentScreen = lab;
  purchase->setUpMechPurchase();
  purchase->setUpPilotPurchase();

  logFields = savedFields;
  logInvScreenHooks = savedHooks;
  assertHooks = savedAssert;
  std::memcpy(artPath, savedArt, sizeof artPath);
  std::filesystem::current_path(savedDir);
  logisticsHeap = nullptr;
  if (!hadApplication) application = nullptr;
}

// MC1-241: Logistics::loadCampaign with wild input (ASan): the multiplayer branch with a home team of no players and a resource
// text that is not a number, and a single-player campaign with components, pilots and a mission number the master file lacks
// (FIX (A), docs/fixes.md Logistics::loadCampaign).
// N8 (MC1-275): MultiPlayer's dialogs on the logistics screens' ReusableDialog: the connect status window (0x00601070,
// 0x00601190), a player leaving on the session screen (0x00608960: "%s %s", 15 seconds, cancelBool; a leaving player
// not found gives an empty name, docs/fixes.md MultiPlayer::playerLeftGame), and the local player removed (0x00604300:
// back to the main screen, the dialog's OK runs LostConnectionDialogExit).
TEST(gui_multiplayer_dialogs) {
  Gui g;
  const std::string dir = std::string(MCG_TEST_TMP) + "/gui_multiplayer_dialogs/";
  std::filesystem::create_directories(dir);
  setWriteFolder(dir);
  writePicture(dir + "bh_okay.tga", 20, 10, 5);
  writePicture(dir + "bg_okay.tga", 20, 10, 6);
  writePicture(dir + "dbox_top.tga", 30, 8, 5);
  writePicture(dir + "dbox_middle.tga", 30, 4, 6);
  writePicture(dir + "dbox_bottom.tga", 30, 8, 7);
  const std::filesystem::path savedDir = std::filesystem::current_path();
  std::filesystem::current_path(dir);
  std::vector<uint8_t> fontData = dotFont();
  aFont dots;
  dots.data = fontData.data();
  for (int i = 0; i < 256; ++i) dots.colors[i] = uint8_t(i);
  const GuiFonts savedFonts = guiFonts;
  for (auto& row : guiFonts.fonts)
    for (auto& f : row) f = &dots;
  guiFonts.lgBlackFont = guiFonts.lgGreyFont = guiFonts.lgWhiteFont = guiFonts.blackFont = guiFonts.greenFont = &dots;
  guiFonts.medBlackFont = guiFonts.medWhiteFont = guiFonts.medRedFont = guiFonts.medBlueFont = &dots;
  guiFonts.redFont = guiFonts.blueFont = guiFonts.yellowDropFont = &dots;
  static int asserts = 0;
  asserts = 0;
  const AssertHooks savedHooks = assertHooks;
  assertHooks.showDialog = [](const char*, uint32_t) {
    ++asserts;
    assertState.errorReturn = ERROR_RETURN_IGNORE;
  };
  const LogGenHooks savedLog = logGenHooks;
  logGenHooks.playSample = [](uint32_t) { return int32_t(0); };
  logGenHooks.updateDisplay = [] { return 0; };
  const LogScreenHooks savedScreenHooks = logScreenHooks;
  static int destroyed = 0;
  destroyed = 0;
  logScreenHooks.activateTgaPalette = [](const char*) {};
  logScreenHooks.destroyMultiplayer = [] { ++destroyed; };
  const MultiPlayerHooks savedMp = multiPlayerHooks;
  multiPlayerHooks.cancelBool = [](int32_t) {};
  const bool hadApplication = application != nullptr;
  if (!hadApplication) application = new aSystem;
  const LogisticsFields savedFields = logFields;
  void* const savedGlobalLog = globalLogPtr;
  void* const savedPlayer = events.MPlayer;
  Mission* const savedMission = events.mission;
  const int32_t savedLobby = launchedFromLobby, savedLan = NumLANPlayers, savedWhack = whackTimer;
  const int32_t savedPrepared = scenarioPrepared;
  static int logistics = 0;
  globalLogPtr = &logistics;
  const auto savedLogisticsUp = gameHooks.logisticsUp;
  gameHooks.logisticsUp = [] { return false; };  // this test's screen window has no frame to wipe
  logisticsHeap = new UserHeap;
  EXPECT(logisticsHeap->init(0x100000, "LogisticsHeap") == 0);
  events.mission = nullptr;
  launchedFromLobby = 0;
  NumLANPlayers = 2;
  whackTimer = 0;
  scenarioPrepared = 0;
  logFields.reusableDialog = new ReusableDialog;
  EXPECT(logFields.reusableDialog->init(0, 0, 0, 0, nullptr) == 0);
  ReusableDialog* dialog = logFields.reusableDialog;
  auto* window = new lObject;
  lObject* savedWindow = static_cast<lObject*>(events.screenWindow);
  events.screenWindow = window;
  auto* session = new lObject;
  session->init(0, 0, 0x280, 0x1e0, nullptr, nullptr);
  auto* main = new lObject;
  main->init(0, 0, 0x280, 0x1e0, nullptr, nullptr);
  logFields.sessionScreen = session;
  logFields.mainScreen = main;
  logFields.currentScreen = session;
  logFields.screenState = 8;
  static MultiPlayer net;
  net.sessionManager = &testSessionClear();
  testSessionAdd(1, 0, "Pilot", true);
  testSessionAdd(2, 1, "Ann");
  net.held = net.inMission = 0;
  events.MPlayer = &net;

  ShowConnectStatus();
  EXPECT(application->grabbedObject() == dialog && dialog->showing != 0 && dialog->callbackRoutine == nullptr);
  EXPECT(dialog->button1->showing == 0 && dialog->button2->showing == 0);
  DestroyConnectStatusWindow();
  EXPECT(application->grabbedObject() == nullptr && dialog->showing == 0 && dialog->twoButton == 1);
  EXPECT(dialog->button1->showing != 0 && dialog->button2->showing != 0);

  net.playerLeftGame(2);
  EXPECT(application->grabbedObject() == dialog && dialog->text != nullptr && std::strncmp(dialog->text, "Ann ", 4) == 0);
  EXPECT(dialog->timeout == 15000 && dialog->twoButton == 0 && dialog->callbackRoutine == multiPlayerHooks.cancelBool);
  EXPECT(dialog->button1->callback()->execRoutine == nullptr && dialog->button1->disabled == 0 && NumLANPlayers == 1);
  dialog->deactivate(1);
  net.playerLeftGame(9);
  EXPECT(application->grabbedObject() == dialog && dialog->text != nullptr && dialog->text[0] == ' ' && asserts == 0);
  dialog->deactivate(1);

  handleLocalPlayerRemoved(1, nullptr);
  EXPECT(destroyed == 1 && logFields.currentScreen == main && logFields.screenState == 1 && whackTimer == 1);
  EXPECT(session->showing == 0 && main->showing != 0 && net.localPlayer == -1);
  EXPECT(application->grabbedObject() == dialog && dialog->callbackRoutine == nullptr && dialog->timeout == 0);
  EXPECT(dialog->button1->callback()->execRoutine == LostConnectionDialogExit && dialog->twoButton == 0);
  dialog->deactivate(1);
  EXPECT(asserts == 0);

  testSessionClear();
  delete dialog;
  delete session;
  delete main;
  delete window;
  events.screenWindow = savedWindow;
  gameHooks.logisticsUp = savedLogisticsUp;
  logisticsHeap->walkHeap();
  EXPECT(logisticsHeap->heapState == 0);
  logisticsHeap->destroy();
  delete logisticsHeap;
  logisticsHeap = nullptr;
  logFields = savedFields;
  globalLogPtr = savedGlobalLog;
  events.MPlayer = savedPlayer;
  events.mission = savedMission;
  launchedFromLobby = savedLobby, NumLANPlayers = savedLan, whackTimer = savedWhack, scenarioPrepared = savedPrepared;
  multiPlayerHooks = savedMp;
  logScreenHooks = savedScreenHooks;
  logGenHooks = savedLog;
  assertHooks = savedHooks;
  guiFonts = savedFonts;
  if (!hadApplication) {
    delete application;
    application = nullptr;
  }
  std::filesystem::current_path(savedDir);
}

TEST(gui_logistics_l14_guards) {
  Gui g;
  const std::string dir = std::string(MCG_TEST_TMP) + "/gui_logistics_l14_guards/";
  std::filesystem::create_directories(dir);
  const std::filesystem::path savedDir = std::filesystem::current_path();
  std::filesystem::current_path(dir);
  char savedSave[sizeof savePath], savedMission[sizeof missionPath];
  std::memcpy(savedSave, savePath, sizeof savePath);
  std::memcpy(savedMission, missionPath, sizeof missionPath);
  std::snprintf(savePath, sizeof savePath, "%s", dir.c_str());
  std::snprintf(missionPath, sizeof missionPath, "%s", dir.c_str());
  {
    std::ofstream fit(dir + "purchase.fit", std::ios::binary);
    fit << "FITini\r\n[PilotCosts]\r\nl Green = 10\r\nl Regular = 20\r\nl Veteran = 30\r\nl Elite = 40\r\nFITend\r\n";
  }
  const std::string campaign =
      "FITini\r\n[General]\r\nst purchaseFile = \"pf\"\r\n[Multiplayer]\r\nst MissionName = \"net\"\r\nFITend\r\n";
  {
    PacketFile packets;
    EXPECT(packets.create((dir + "mp.pkk").c_str()) == 0);
    packets.reserve(1);
    EXPECT(packets.writePacket(0, reinterpret_cast<const uint8_t*>(campaign.data()), int32_t(campaign.size()), STORAGE_RAW) ==
           int32_t(campaign.size()));
    packets.close();
  }
  static int asserts = 0;
  asserts = 0;
  const AssertHooks savedHooks = assertHooks;
  assertHooks.showDialog = [](const char*, uint32_t) {
    ++asserts;
    assertState.errorReturn = ERROR_RETURN_IGNORE;
  };
  const CampaignHooks savedCampaign = campaignHooks;
  static int32_t calls = 0;
  calls = 0;
  campaignHooks = CampaignHooks();
  campaignHooks.setUpMPPurchasing = [](const char*) { ++calls; };
  campaignHooks.createPurVehiclePane = [](LogInvScreen*, int32_t) { ++calls; };
  campaignHooks.createMechInvBlock = [](LogInvScreen*) { ++calls; };
  campaignHooks.createPilotInvBlock = [](LogInvScreen*) { ++calls; };
  campaignHooks.createCompInvBlock = [](LogInvScreen*) { ++calls; };
  campaignHooks.createVhclInvBlock = [](LogInvScreen*) { ++calls; };
  campaignHooks.createVehiclePane = [](LogInvScreen*) { ++calls; };
  campaignHooks.mpResourceText = [](int32_t) { return "100"; };
  campaignHooks.initAgain = [](char*) { ++calls; };
  const BriefingScreenHooks savedScreenHooks = briefingScreenHooks;
  briefingScreenHooks = BriefingScreenHooks();
  const LogScreenHooks savedSwitch = logScreenHooks;
  logScreenHooks = LogScreenHooks();
  logScreenHooks.setUpInventory = [](LogInvScreen*, int32_t) { ++calls; };
  logScreenHooks.activateTgaPalette = [](const char*) { ++calls; };
  const LogisticsFields savedFields = logFields;
  static char netMission[0x80];
  logFields.networkMission = netMission;
  logFields.inventory = logFields.purchaseComponents = nullptr;
  logFields.purchaseMechs = nullptr;
  logFields.purchaseVehicles = nullptr;
  logFields.purchasePilots = nullptr;
  logisticsHeap = new UserHeap;
  EXPECT(logisticsHeap->init(0x400000, "LogisticsHeap") == 0);
  auto* briefing = new BriefingScreen;
  logFields.briefingScreen = briefing;
  const bool hadApplication = application != nullptr;
  if (!hadApplication) application = new aSystem;
  auto* window = new lObject;
  lObject* savedWindow = static_cast<lObject*>(events.screenWindow);
  events.screenWindow = window;
  auto* lab = new LogInvScreen;
  lab->lObject::init(0, 0, 0x100, 0x80, nullptr, nullptr);
  logFields.labScreen = lab;
  logFields.networkWindow = nullptr;
  logFields.warriorsA = new LogWarriorList;
  logFields.warriorsB = new LogWarriorList;
  logFields.mechsA = new LogMechList;
  logFields.mechsB = new LogMechList;
  logFields.vehiclesA = new LogVehicleList;
  logFields.vehiclesB = new LogVehicleList;
  void* const savedPlayer = events.MPlayer;
  Mission* const savedMissionPtr = events.mission;
  static Mission guardMission;
  events.mission = &guardMission;
  events.MPlayer = &guiNetwork(1, 0);
  Logistics log;
  EXPECT(log.loadCampaign(const_cast<char*>("mp"), const_cast<char*>(".pkk"), 0, 0) == 0);
  EXPECT(calls > 0);
  EXPECT(ResourcePoints == 100);
  // The file is not there: the asserts are ignored and the call ends.
  asserts = 0;
  log.loadCampaign(const_cast<char*>("absent"), const_cast<char*>(".pkk"), 0, 0);
  EXPECT(asserts > 0);

  logFields.mechsB->destroy();
  delete logFields.mechsB;
  delete logFields.mechsA;
  delete logFields.warriorsA;
  delete logFields.warriorsB;
  delete logFields.vehiclesA;
  delete logFields.vehiclesB;
  logFields.inventory->destroy();
  delete logFields.inventory;
  logFields.purchaseComponents->destroy();
  delete logFields.purchaseComponents;
  delete briefing;
  delete lab;
  delete window;
  events.screenWindow = savedWindow;
  logisticsHeap->walkHeap();
  EXPECT(logisticsHeap->heapState == 0);
  logisticsHeap->destroy();
  delete logisticsHeap;
  logisticsHeap = nullptr;
  if (!hadApplication) {
    delete application;
    application = nullptr;
  }
  events.MPlayer = savedPlayer;
  events.mission = savedMissionPtr;
  logFields = savedFields;
  logScreenHooks = savedSwitch;
  briefingScreenHooks = savedScreenHooks;
  campaignHooks = savedCampaign;
  assertHooks = savedHooks;
  std::memcpy(savePath, savedSave, sizeof savePath);
  std::memcpy(missionPath, savedMission, sizeof missionPath);
  std::filesystem::current_path(savedDir);
}

// MC1-248: the mech lab's inventory blocks made and dropped with nothing around them.
TEST(gui_logistics_l16_guards) {
  Gui g;
  const std::string dir = std::string(MCG_TEST_TMP) + "/gui_logistics_l16_guards/";
  writeBar(dir, 16);
  setWriteFolder(dir);
  const LogisticsFields savedFields = logFields;
  const AssertHooks savedAssert = assertHooks;
  const InvBlockDrag savedDrag = invBlockDrag;
  assertHooks.showDialog = [](const char*, uint32_t) { assertState.errorReturn = ERROR_RETURN_IGNORE; };
  logisticsHeap = new UserHeap;
  EXPECT(logisticsHeap->init(0x400000, "LogisticsHeap") == 0);
  const bool hadApplication = application != nullptr;
  if (!hadApplication) application = new aSystem;
  logFields = LogisticsFields();
  invBlockDrag = InvBlockDrag();

  // No purchase screen yet: the blocks are made and dropped.
  LogMech mech{};
  mech.nameIndex = 3;
  InventoryBlock* mechBlock = newMechInventoryBlock(&mech);
  EXPECT(mechBlock != nullptr);
  reinterpret_cast<MechInventoryBlock*>(mechBlock)->deleteDiagram();
  delete mechBlock;
  LogWarrior warrior{};
  InventoryBlock* pilotBlock = newPilotInventoryBlock(&warrior);
  EXPECT(pilotBlock != nullptr);
  delete pilotBlock;

  // The same with a purchase screen that has no port.
  auto* purchase = new LogInvScreen;
  purchase->lObject::init(0, 0, 0x280, 0x1e0, nullptr, nullptr);
  logFields.purchaseScreen = purchase;
  logFields.currentScreen = purchase;
  mechBlock = newMechInventoryBlock(&mech);
  delete mechBlock;
  pilotBlock = newPilotInventoryBlock(&warrior);
  delete pilotBlock;

  logFields = savedFields;
  invBlockDrag = savedDrag;
  assertHooks = savedAssert;
  logisticsHeap = nullptr;
}

// MC1-242: Logistics::destroy (ASan): every field it deletes filled with real objects and the heap deleted for real, the
// multiplayer and demo switches keeping what they keep, and the same call on empty fields (FIX (A), docs/fixes.md
// Logistics::destroy).
// Logistics::prepareScenario's first half (MC1-243) with what the original does past its own memory: a pilot's number
// past the pilots' map (and no warriors at all), more parts than the part table has entries, mates past the table. FIX (A).
TEST(gui_logistics_l27_guards) {
  const LogisticsFields savedFields = logFields;
  const CampaignHooks savedCampaign = campaignHooks;
  const AssertHooks savedAssert = assertHooks;
  const int32_t savedSolo = Solo;
  char savedMissionPath[sizeof missionPath], savedTemp[sizeof saveTempPath], savedName[sizeof ::missionName];
  std::memcpy(savedMissionPath, missionPath, sizeof missionPath);
  std::memcpy(savedTemp, saveTempPath, sizeof saveTempPath);
  std::memcpy(savedName, ::missionName, sizeof ::missionName);
  assertHooks.showDialog = [](const char*, uint32_t) { assertState.errorReturn = ERROR_RETURN_IGNORE; };
  campaignHooks = CampaignHooks();
  const std::filesystem::path dir = std::filesystem::temp_directory_path() / ("mcg-l27-" + std::to_string(getpid()));
  std::filesystem::remove_all(dir);
  std::filesystem::create_directories(dir / "mission");
  std::filesystem::create_directories(dir / "temp");
  std::snprintf(missionPath, sizeof missionPath, "%s/mission/", dir.string().c_str());
  std::snprintf(saveTempPath, sizeof saveTempPath, "%s/temp/", dir.string().c_str());
  std::snprintf(::missionName, sizeof ::missionName, "master");
  {
    std::ofstream master(dir / "mission" / "master.fit");
    master << "FITini\r\n[OpInfo]\r\nl Scenario0Operation = 1\r\nl Scenario0Mission = 2\r\nFITend\r\n";
    std::ofstream scenario(dir / "mission" / "scen.fit");
    scenario << "FITini\r\n[Warriors]\r\nul NumWarriors = 0\r\n[Parts]\r\nul NumParts = 300\r\n";
    for (int32_t part = 1; part <= 300; ++part)
      scenario << "[Part" << part << "]\r\nul Pilot = " << (part == 3 ? 7 : part == 4 ? 4000000000u : 0) << "\r\n";
    scenario << "[Teams]\r\nb AlliedTeam = 0\r\n[Commander1Group:0]\r\nl[12] Mates = 300, 1000, -5, 255, 256, 0, 0, 0, 0, 0, 0, 0\r\n"
                "FITend\r\n";
  }
  logFields = LogisticsFields();
  for (auto& slot : logFields.deployedMech) slot[0] = slot[1] = -1;
  logFields.missionNumber = 0;
  Solo = 1;
  ScenarioPrep prep;
  Logistics log;
  EXPECT(log.prepareScenarioBegin(prep) == 0);
  log.prepareScenarioForces(prep);
  log.prepareScenarioFiles(prep, "scen", "bridge");
  log.prepareScenarioBlocks(prep);
  log.prepareScenarioParts(prep);
  EXPECT(prep.numWarriors == 0 && prep.numParts == 300 && prep.nextPart == 301 && prep.nextWarrior == 1);
  EXPECT(prep.partOf[255] == 255 && prep.partOf[1] == 1);
  log.prepareScenarioObjectives(prep);
  log.prepareScenarioTeams(prep);
  prep.in->close();
  prep.out->close();
  prep.master.close();  // prepareScenarioEnd's close, not run here: Windows keeps an open file from being deleted
  std::string text;
  {
    std::ifstream written(dir / "temp" / "bridge.fit");
    text.assign(std::istreambuf_iterator<char>(written), std::istreambuf_iterator<char>());
  }
  EXPECT(text.find("-1,-1,-5,255,-1,0,0,0,0,0,0,0,") != std::string::npos);
  EXPECT(text.find("[Part300]") != std::string::npos);
  delete prep.in;
  delete prep.out;
  prep.in = prep.out = nullptr;
  std::filesystem::remove_all(dir);
  Solo = savedSolo;
  std::memcpy(missionPath, savedMissionPath, sizeof missionPath);
  std::memcpy(saveTempPath, savedTemp, sizeof saveTempPath);
  std::memcpy(::missionName, savedName, sizeof ::missionName);
  logFields = savedFields;
  campaignHooks = savedCampaign;
  assertHooks = savedAssert;
}

// Logistics::prepareScenario's second half (MC1-244) with what the original does past its own memory: no lance open for
// the inactive parts (the deployed table written before its start), and a deployed slot whose mech or vehicle the lists
// don't hold (the original reads through address 0). FIX (A).
TEST(gui_logistics_l28_guards) {
  const LogisticsFields savedFields = logFields;
  const CampaignHooks savedCampaign = campaignHooks;
  const AssertHooks savedAssert = assertHooks;
  assertHooks.showDialog = [](const char*, uint32_t) { assertState.errorReturn = ERROR_RETURN_IGNORE; };
  campaignHooks = CampaignHooks();
  const std::filesystem::path dir = std::filesystem::temp_directory_path() / ("mcg-l28-" + std::to_string(getpid()));
  std::filesystem::remove_all(dir);
  std::filesystem::create_directories(dir);
  LogMechList mechs;
  LogVehicleList vehicles;
  LogWarriorList warriors;
  std::vector<LogMech*> nodes;
  for (int32_t i = 0; i < 6; ++i) {
    nodes.push_back(new LogMech{});
    mechs.addMech(nodes.back(), 0);
  }
  logFields = LogisticsFields();
  logFields.mechsB = &mechs;
  logFields.vehiclesB = &vehicles;
  logFields.warriorsB = &warriors;
  for (auto& slot : logFields.deployedMech) slot[0] = slot[1] = -1;
  logFields.deployedMech[8][0] = 0;
  Logistics log;
  ScenarioPrep p;
  p.inactiveParts = 6;
  p.inactiveMechs = 3;
  p.inactiveVehicles = 3;
  const int32_t isMech[6] = {1, 0, 1, 0, 1, 0};
  for (int32_t i = 0; i < 6; ++i) p.inactiveIsMech[i] = isMech[i];
  p.inactivePart[0] = 3;
  log.prepareScenarioLance(p);
  EXPECT(p.openLance == -1);
  // (the fifth and sixth part land in the slots 0 and 1 as the original's index k - 4 does; the first four wrote before the table)
  for (int32_t slot = 2; slot < 12; ++slot)
    EXPECT(logFields.deployedMech[slot][0] == (slot == 8 ? 0 : -1) && logFields.deployedMech[slot][1] == -1);
  EXPECT(logFields.deployedMech[0][0] == 2 && logFields.deployedMech[1][1] == 2);
  for (float f : logFields.mpPositionTail) EXPECT(f == 0.0f);
  for (int32_t d : logFields.deploySlot) EXPECT(d == 0);
  logFields.deployedMech[0][0] = 50;
  logFields.deployedMech[1][1] = 70;
  logFields.deployedMech[9][0] = 60;
  p.out = new FitIniFile;
  EXPECT(p.out->create((dir / "out.fit").string().c_str()) == 0);
  p.openLance = -1;
  log.prepareScenarioPartsOut(p);
  p.firstLance = 0;
  log.prepareScenarioGroups(p);
  p.out->close();
  delete p.out;
  p.out = nullptr;
  std::string text;
  {
    std::ifstream written(dir / "out.fit");
    text.assign(std::istreambuf_iterator<char>(written), std::istreambuf_iterator<char>());
  }
  EXPECT(text.find("[Part1]") != std::string::npos && text.find("[Commander0Group:0]") != std::string::npos);
  for (LogMech* node : nodes) delete node;
  std::filesystem::remove_all(dir);
  logFields = savedFields;
  campaignHooks = savedCampaign;
  assertHooks = savedAssert;
}

// Logistics::init's user name (MyGetUserName 0x006edbf0): the registry's answer and the system's, as the hooks give them.
TEST(gui_logistics_l26_guards) {
  const LogInitHooks saved = logInitHooks;
  char name[32] = {};
  uint32_t size = sizeof name;
  logInitHooks = LogInitHooks();
  EXPECT(MyGetUserName(name, &size) == 0);
  logInitHooks.registryPlayerName = [](char* out, uint32_t*) {
    std::strcpy(out, "Pilot");
    return 0;
  };
  EXPECT(MyGetUserName(name, &size) == 1 && std::strcmp(name, "Pilot") == 0);
  logInitHooks.registryPlayerName = [](char*, uint32_t*) { return 2; };
  EXPECT(MyGetUserName(name, &size) == 0);
  logInitHooks.systemUserName = [](char* out, uint32_t* n) {
    std::strcpy(out, "System");
    *n = 7;
    return 1;
  };
  EXPECT(MyGetUserName(name, &size) == 1 && std::strcmp(name, "System") == 0 && size == 7);
  logInitHooks = saved;
}

// MC1-257: PurchaseScreen's hover over the inventory strip with an inventory mode outside 0 to 3 (ASan): the original hands the ticker
// an unread stack buffer (0x00706f75); the port hands it an empty one (FIX (A), docs/fixes.md PurchaseScreen::handleEvent).
TEST(gui_logistics_l25_guards) {
  Gui g;
  const std::string dir = std::string(MCG_TEST_TMP) + "/gui_logistics_l25_guards/";
  std::filesystem::create_directories(dir + "logart");
  setWriteFolder(dir);
  writePicture(dir + "logart/lspbk00.tga", 0x280, 0x1e0, 3);
  writePicture(dir + "logart/lscdwm.tga", 0xe6, 0x6b, 4);
  writePicture(dir + "logart/lsrbk01.tga", 0x1aa, 0x1cc, 5);
  for (const char* name : {"lspbim00", "lspbip00", "lspbic00", "lspbiv00"}) writePicture(dir + "logart/" + name + ".tga", 0x40, 0x20, 6);
  char savedArt[sizeof artPath];
  std::memcpy(savedArt, artPath, sizeof artPath);
  artPath[0] = 0;
  const std::filesystem::path savedDir = std::filesystem::current_path();
  std::filesystem::current_path(dir);
  const LogisticsFields savedFields = logFields;
  const PurchaseScreenHooks savedPurchase = purchaseScreenHooks;
  const BriefingScreenHooks savedBriefing = briefingScreenHooks;
  UserHeap* const savedHeap = logisticsHeap;
  aObject* const savedWindow = events.screenWindow;
  const AssertHooks savedAssert = assertHooks;
  assertHooks.showDialog = [](const char*, uint32_t) { assertState.errorReturn = ERROR_RETURN_IGNORE; };
  purchaseScreenHooks.blankInfo = [](LogInvScreen*, int32_t) {};
  briefingScreenHooks.drawScreenButtons = []() {};
  logisticsHeap = new UserHeap;
  EXPECT(logisticsHeap->init(0x400000, "LogisticsHeap") == 0);
  const bool hadApplication = application != nullptr;
  if (!hadApplication) application = new aSystem;
  logFields = LogisticsFields();
  auto* window = new lObject;
  events.screenWindow = window;
  logFields.ticker = new Ticker;
  auto* screen = new PurchaseScreen;
  screen->init();
  logFields.currentScreen = screen;
  for (int32_t mode : {-1, 4, 99}) {
    logFields.inventoryMode = mode;
    aEvent hover;
    hover.type = 7;
    hover.x = 0x20;
    hover.y = 0x80;
    screen->handleEvent(&hover);
    EXPECT(logFields.ticker->text[0] == 0);
  }
  delete screen;
  logFields.currentScreen = nullptr;
  delete logFields.ticker;

  logFields = savedFields;
  purchaseScreenHooks = savedPurchase;
  briefingScreenHooks = savedBriefing;
  events.screenWindow = savedWindow;
  assertHooks = savedAssert;
  std::memcpy(artPath, savedArt, sizeof artPath);
  std::filesystem::current_path(savedDir);
  logisticsHeap = savedHeap;
  if (!hadApplication) application = nullptr;
}


TEST(gui_logistics_l15_guards) {
  Gui g;
  const LogisticsFields savedFields = logFields;
  UserHeap* const savedHeap = logisticsHeap;
  void* const savedPlayer = events.MPlayer;
  aObject* const savedWindow = events.screenWindow;
  const int32_t savedDemo = InDemo;
  const char* const savedEmpty = EmptyFile;
  const CampaignHooks savedCampaign = campaignHooks;
  const LogScreenHooks savedSwitch = logScreenHooks;
  const bool hadApplication = application != nullptr;
  if (!hadApplication) application = new aSystem;
  const AssertHooks savedAssert = assertHooks;
  assertHooks.showDialog = [](const char*, uint32_t) { assertState.errorReturn = ERROR_RETURN_IGNORE; };
  static int32_t lists = 0, multiplayer = 0;
  campaignHooks = CampaignHooks();
  campaignHooks.deleteMechList = [](PurMechList*) { ++lists; };
  campaignHooks.deleteVehicleList = [](PurVehicleList*) { ++lists; };
  campaignHooks.destroyPilotList = [](PurPilotList*) { ++lists; };
  logScreenHooks = LogScreenHooks();
  logScreenHooks.destroyMultiplayer = [] { ++multiplayer; };
  aObject window;
  events.screenWindow = &window;
  static char player;
  static int32_t dummyMech, dummyVehicle;
  auto object = [] {
    auto* o = new lObject;
    o->lObject::init(0, 0, 8, 8, nullptr, nullptr);
    return o;
  };
  auto port = [] {
    auto* p = new lPort;
    p->init(8, 8, -1);
    return p;
  };
  auto fill = [&] {
    logFields = LogisticsFields();
    logisticsHeap = new UserHeap;
    EXPECT(logisticsHeap->init(0x400000, "LogisticsHeap") == 0);
    logFields.networkWindow = object();
    logFields.ticker = new Ticker;
    logFields.chatWindow = new LogChatWindow;
    logFields.requiredAssigned = 1;
    logFields.campaignBriefing = static_cast<char*>(logisticsHeap->malloc(16));
    logFields.movieName = static_cast<char*>(logisticsHeap->malloc(16));
    logFields.missionName = static_cast<char*>(logisticsHeap->malloc(16));
    for (lPort** p : {&logFields.transitionFrom, &logFields.transitionTo, &logFields.mainPicture, &logFields.mainHover,
                      &logFields.mainPictureMP, &logFields.mainHoverMP, &logFields.briefingPicture, &logFields.briefingCurrent,
                      &logFields.purchasePicture, &logFields.purchaseHover, &logFields.purchaseCurrent, &logFields.repairPicture,
                      &logFields.repairHover, &logFields.repairCurrent})
      *p = port();
    for (lPort*& p : logFields.unnamedPorts) p = port();
    for (lPort*& p : logFields.inventoryPort) p = port();
    for (lPort*& p : logFields.blankInfo) p = port();
    for (void*& b : logFields.shapes510) b = logisticsHeap->malloc(24);
    for (void*& b : logFields.shapes570) b = logisticsHeap->malloc(24);
    for (void*& b : logFields.mechShapes) b = logisticsHeap->malloc(24);
    for (void*& b : logFields.vehicleShapes) b = logisticsHeap->malloc(24);
    logFields.lobbyScreen = object();
    logFields.reusableDialog = new ReusableDialog;
    logFields.dialog18ac = object();
    logFields.dialog18b0 = object();
    logFields.vehiclesA = new LogVehicleList;
    logFields.vehiclesB = new LogVehicleList;
    logFields.mechsA = new LogMechList;
    logFields.mechsB = new LogMechList;
    logFields.warriorsA = new LogWarriorList;
    logFields.warriorsB = new LogWarriorList;
    logFields.inventory = new InventoryList;
    logFields.purchaseComponents = new InventoryList;
    logFields.purchaseMechs = reinterpret_cast<PurMechList*>(&dummyMech);
    logFields.purchaseVehicles = reinterpret_cast<PurVehicleList*>(&dummyVehicle);
    logFields.purchasePilots = new PurPilotList{};
    logFields.idTable = static_cast<const uint32_t*>(::operator new(16));
    logFields.briefingScreen = new BriefingScreen;
    logFields.purchaseScreen = new LogInvScreen;
    logFields.purchaseScreen->lObject::init(0, 0, 8, 8, nullptr, nullptr);
    auto* lab = new LogInvScreen;
    lab->lObject::init(0, 0, 8, 8, nullptr, nullptr);
    logFields.labScreen = lab;
    logFields.mainScreen = object();
    logFields.screen4bc = object();
    logFields.screen4c4 = object();
    logFields.screen4d0 = object();
    logFields.splashA = object();
    logFields.splashB = object();
    logFields.sessionScreen = object();
    logFields.fileScreenA = object();
    logFields.fileScreenB = object();
    logFields.fileScreenC = object();
  };
  auto all = [&] {
    int32_t left = 0;
    for (const void* p : std::initializer_list<const void*>{
             logFields.networkWindow, logFields.ticker, logFields.chatWindow, logFields.campaignBriefing, logFields.movieName,
             logFields.missionName, logFields.lobbyScreen, logFields.reusableDialog, logFields.dialog18ac, logFields.dialog18b0,
             logFields.vehiclesA, logFields.mechsA, logFields.warriorsA, logFields.warriorsB, logFields.inventory,
             logFields.purchaseComponents, logFields.purchaseMechs, logFields.purchaseVehicles, logFields.purchasePilots,
             logFields.idTable, logFields.briefingScreen, logFields.purchaseScreen, logFields.labScreen, logFields.mainScreen,
             logFields.fileScreenA, logFields.fileScreenB, logFields.transitionFrom, logFields.mainPicture,
             logFields.repairCurrent, logFields.unnamedPorts[0], logFields.unnamedPorts[16], logFields.inventoryPort[3],
             logFields.blankInfo[0], logFields.shapes510[0], logFields.shapes570[34], logFields.mechShapes[23],
             logFields.vehicleShapes[34]})
      if (p != nullptr) ++left;
    return left;
  };
  // Everything filled: everything deleted, the heap too.
  fill();
  lists = multiplayer = 0;
  InDemo = 0;
  events.MPlayer = nullptr;
  Logistics().destroy();
  EXPECT(all() == 0);
  EXPECT(logFields.vehiclesB == nullptr && logFields.mechsB == nullptr && logFields.sessionScreen == nullptr);
  EXPECT(logisticsHeap == nullptr && EmptyFile == nullptr);
  EXPECT(lists == 3 && multiplayer == 1);
  // The multiplayer game keeps the second lists, the demo keeps seven screens.
  fill();
  lists = multiplayer = 0;
  InDemo = 1;
  events.MPlayer = &player;
  Logistics().destroy();
  EXPECT(all() == 0);
  EXPECT(logFields.vehiclesB != nullptr && logFields.mechsB != nullptr && logFields.sessionScreen != nullptr);
  EXPECT(logFields.splashA != nullptr && logFields.splashB != nullptr && logFields.fileScreenC != nullptr);
  EXPECT(logFields.screen4bc != nullptr && logFields.screen4c4 != nullptr && logFields.screen4d0 != nullptr);
  EXPECT(logFields.fileScreenA == nullptr && logFields.fileScreenB == nullptr);
  EXPECT(logisticsHeap == nullptr);
  // Nothing filled: a heap and nothing to delete.
  logFields = LogisticsFields();
  logisticsHeap = new UserHeap;
  EXPECT(logisticsHeap->init(0x400000, "LogisticsHeap") == 0);
  InDemo = 0;
  events.MPlayer = nullptr;
  lists = multiplayer = 0;
  Logistics().destroy();
  EXPECT(all() == 0 && logisticsHeap == nullptr && lists == 0 && multiplayer == 0);
  events.screenWindow = savedWindow;
  events.MPlayer = savedPlayer;
  InDemo = savedDemo;
  EmptyFile = savedEmpty;
  logFields = savedFields;
  logisticsHeap = savedHeap;
  campaignHooks = savedCampaign;
  logScreenHooks = savedSwitch;
  assertHooks = savedAssert;
  if (!hadApplication) application = nullptr;
}

// MC1-249: the vehicle and component inventory blocks made, drawn and dropped with nothing around them.
// MC1-250: the mech repair block on wild input (ASan): a mech with no engine item (FIX (A): the original stops on a null
// pointer), all-zero part bytes, an inventory of items with no stats, a slider number that is not 0 to 2 (FIX (A)).
TEST(gui_logistics_l19_guards) {
  Gui g;
  const std::string dir = std::string(MCG_TEST_TMP) + "/gui_logistics_l19_guards/";
  writeBar(dir, 19);
  for (const char* name : {"lsrupm05", "lsrupm09", "lsrupm11", "lsrupm12", "lsrupm13"}) writePicture(dir + "/logart/" + name + ".tga", 0x10, 0x10, 0x41);
  setWriteFolder(dir);
  const LogisticsFields savedFields = logFields;
  const AssertHooks savedAssert = assertHooks;
  const MechRepairHooks savedHooks = mechRepairHooks;
  assertHooks.showDialog = [](const char*, uint32_t) { assertState.errorReturn = ERROR_RETURN_IGNORE; };
  char savedArt[sizeof artPath];
  std::memcpy(savedArt, artPath, sizeof artPath);
  artPath[0] = 0;
  const std::filesystem::path savedDir = std::filesystem::current_path();
  std::filesystem::current_path(dir);
  logisticsHeap = new UserHeap;
  EXPECT(logisticsHeap->init(0x400000, "LogisticsHeap") == 0);
  const bool hadApplication = application != nullptr;
  if (!hadApplication) application = new aSystem;
  logFields = LogisticsFields();
  MasterComponent* const savedMasters = MasterComponentList;
  const int32_t savedCount = NumMasterComponents;
  static MasterComponent masters[2];
  std::memset(static_cast<void*>(masters), 0, sizeof masters);
  masters[0].form = 7;
  masters[1].form = 2;
  MasterComponentList = masters;
  NumMasterComponents = 2;
  mechRepairHooks = MechRepairHooks();
  mechRepairHooks.setEngineSlider = [](MechRepairBlock*, int32_t) {};
  mechRepairHooks.setArmorSlider = [](MechRepairBlock*, int32_t) {};
  mechRepairHooks.setInternalSlider = [](MechRepairBlock*, int32_t) {};

  auto* lab = new LogInvScreen;
  lab->lObject::init(0, 0, 0x280, 0x1e0, nullptr, nullptr);
  lab->pane = new ScrollPane;
  lab->pane->init(0xe0, 0x120, 0, 0, static_cast<lPort*>(nullptr));
  logFields.labScreen = lab;
  logFields.currentScreen = lab;
  for (int32_t slot : {int32_t(P10e8), int32_t(P110c), int32_t(P1114), int32_t(P1118), int32_t(P111c)}) {
    logFields.unnamedPorts[slot] = new lPort;
    logFields.unnamedPorts[slot]->init(0x40, 0x20, -1);
  }

  auto* mech = new LogMech();
  mech->inventory = new InventoryList;
  mech->nameIndex = 1;
  auto* item = static_cast<LogInventoryItem*>(heapObjectNew(logisticsHeap, sizeof(LogInventoryItem), 0x48));
  std::memset(static_cast<void*>(item), 0, sizeof(LogInventoryItem));
  item->masterId = 0;
  item->count = 1;
  mech->inventory->head = item;
  mech->inventory->count = 1;
  auto* block = new MechRepairBlock;
  block->init(mech);
  EXPECT(block->engineStats == nullptr);
  lPort* standalone = new lPort;
  standalone->init(0x19a, 0x70, -1);
  block->drawButtons(standalone);
  block->drawButtons(nullptr);
  block->drawSlider(standalone, 3);
  block->drawSlider(standalone, -1);
  block->drawSlider(nullptr, 7);
  block->drawArmorSlider(standalone);
  block->drawInternalSlider(nullptr);
  block->drawEngineSlider(standalone);
  block->drawInventory(standalone);
  block->drawInventory(nullptr);
  mech->assigned = 1;
  block->drawInventory(nullptr);
  mech->inventory->head = nullptr;
  mech->inventory->count = 0;
  auto* empty = new MechRepairBlock;
  empty->init(mech);
  EXPECT(empty->engineStats == nullptr);

  mechRepairHooks = savedHooks;
  MasterComponentList = savedMasters;
  NumMasterComponents = savedCount;
  logFields = savedFields;
  assertHooks = savedAssert;
  std::memcpy(artPath, savedArt, sizeof artPath);
  std::filesystem::current_path(savedDir);
  logisticsHeap = nullptr;
  if (!hadApplication) application = nullptr;
}

// MC1-251: the mech repair block's set-up and repair routines on wild input (ASan): no engine item, no warrior for the pilot,
// parts at zero, a long item name, lines past the lists, a list of one, points far past what a part holds.
TEST(gui_logistics_l20_guards) {
  Gui g;
  const std::string dir = std::string(MCG_TEST_TMP) + "/gui_logistics_l20_guards/";
  writeBar(dir, 20);
  for (const char* name : {"lsrupm05", "lsrupm09", "lsrupm10", "lsrupm11", "lsrupm12", "lsrupm13"})
    writePicture(dir + "/logart/" + name + ".tga", 0x10, 0x10, 0x41);
  writePicture(dir + "/logart/pilot00.tga", 0x30, 0x30, 0x42);
  writePicture(dir + "/logart/lscicc00.tga", 0x1e, 0x1e, 0x43);
  setWriteFolder(dir);
  const LogisticsFields savedFields = logFields;
  const AssertHooks savedAssert = assertHooks;
  const MechRepairHooks savedHooks = mechRepairHooks;
  const GuiFonts savedFonts = guiFonts;
  assertHooks.showDialog = [](const char*, uint32_t) { assertState.errorReturn = ERROR_RETURN_IGNORE; };
  char savedArt[sizeof artPath];
  std::memcpy(savedArt, artPath, sizeof artPath);
  artPath[0] = 0;
  const std::filesystem::path savedDir = std::filesystem::current_path();
  std::filesystem::current_path(dir);
  logisticsHeap = new UserHeap;
  EXPECT(logisticsHeap->init(0x400000, "LogisticsHeap") == 0);
  const bool hadApplication = application != nullptr;
  if (!hadApplication) application = new aSystem;
  logFields = LogisticsFields();
  static aFont font;
  aFont** slots = &guiFonts.systemFont;
  for (int32_t k = 0; k < 27; ++k) slots[k] = &font;
  MasterComponent* const savedMasters = MasterComponentList;
  const int32_t savedCount = NumMasterComponents;
  static MasterComponent masters[3];
  std::memset(static_cast<void*>(masters), 0, sizeof masters);
  masters[0].form = 7;
  masters[0].weapon.range[3] = 200.0f;
  masters[0].tonnage = 2.0f;
  std::memset(masters[0].name, 'W', sizeof masters[0].name - 1);
  masters[1].form = 2;
  masters[1].tonnage = 1.0f;
  masters[2].form = 3;
  MasterComponentList = masters;
  NumMasterComponents = 3;
  mechRepairHooks = MechRepairHooks();

  auto* lab = new LogInvScreen;
  lab->lObject::init(0, 0, 0x280, 0x1e0, nullptr, nullptr);
  lab->pane = new ScrollPane;
  lab->pane->init(0xe0, 0x120, 0, 0, static_cast<lPort*>(nullptr));
  logFields.labScreen = lab;
  logFields.currentScreen = lab;
  for (int32_t slot : {int32_t(P10e8), int32_t(P110c), int32_t(P1114), int32_t(P1118), int32_t(P111c)}) {
    logFields.unnamedPorts[slot] = new lPort;
    logFields.unnamedPorts[slot]->init(0x40, 0x20, -1);
  }
  logFields.warriorsB = new LogWarriorList;
  auto* briefing = new BriefingScreen;
  briefing->lObject::init(0, 0, 0x280, 0x1e0, nullptr, nullptr);
  logFields.briefingScreen = briefing;

  auto* mech = new LogMech();
  mech->inventory = new InventoryList;
  mech->nameIndex = 1;
  mech->pilot = 0;
  mech->field84 = 1;
  for (int32_t id = 0; id < 2; ++id) {
    auto* item = static_cast<LogInventoryItem*>(heapObjectNew(logisticsHeap, sizeof(LogInventoryItem), 0x48));
    std::memset(static_cast<void*>(item), 0, sizeof(LogInventoryItem));
    item->masterId = uint8_t(id);
    item->count = 2;
    for (int32_t k = 0; k < 2; ++k) {
      auto* stat = static_cast<LogInventoryStat*>(heapObjectNew(logisticsHeap, sizeof(LogInventoryStat), 0x1c));
      std::memset(static_cast<void*>(stat), 0, sizeof(LogInventoryStat));
      stat->id = uint8_t(k);
      stat->field14 = uint32_t(k + 1);
      stat->next = item->stats;
      item->stats = stat;
    }
    item->next = mech->inventory->head;
    mech->inventory->head = item;
  }
  mech->inventory->count = 2;
  auto* block = new MechRepairBlock;
  block->init(mech);
  lPort* standalone = new lPort;
  standalone->init(0x19a, 0x70, -1);

  block->setEngineSlider(-1);
  block->setEngineSlider(0);
  block->setArmorSlider(-1);
  block->setInternalSlider(-1);
  block->clearPilot();
  block->setPilotStats(nullptr);
  block->setPilotStats(standalone);
  block->setPilotHealth(nullptr);
  block->setPilotHealth(standalone);
  block->setMechStats(nullptr);
  block->setBar(nullptr);
  block->setBar(standalone);
  block->setWeaponLists();
  block->setInventory(nullptr);
  block->setInventory(lab->pane);
  uint8_t order = 0;
  for (int32_t index : {0, 1, 2, 3, 7})
    if (block->longCount > index) block->getInvItem(block->longWeapons, index, &order);
  block->sortWeaponList(block->longWeapons, block->longCount);
  block->sortWeaponList(nullptr, 0);
  for (int32_t line : {0, 1, 2, 3, 4, 5, 6, 9, 40}) block->getItemFromScrollPane(block->pane, line, &order);
  for (int32_t points : {-1, 0, 1, 7, 255, 100000, int32_t(0x80000000)}) {
    block->repairArmor(points);
    block->repairInternal(points);
  }
  mech->field84 = 0;
  mech->pilot = -1;
  block->setPilotStats(standalone);
  block->draw();
  block->destroy();

  mechRepairHooks = savedHooks;
  guiFonts = savedFonts;
  MasterComponentList = savedMasters;
  NumMasterComponents = savedCount;
  logFields = savedFields;
  assertHooks = savedAssert;
  std::memcpy(artPath, savedArt, sizeof artPath);
  std::filesystem::current_path(savedDir);
  logisticsHeap = nullptr;
  if (!hadApplication) application = nullptr;
}

// MC1-405: the mech bay card's weapons' tonnage bar (MechRepairBlock::setInventory, 0x0071c8b0) at 16:9 (extra 214) and 4:3:
// its fill is the tonnage ratio times the bar's length, 53 + extra/2, so half the tonnage fills half the longer bar
// (docs/widescreen-screens.md); at 4:3 the length is the original's 53 (0x0071d243).
TEST(gui_logistics_l20_wide_bar) {
  Gui g;
  const std::string dir = std::string(MCG_TEST_TMP) + "/gui_logistics_l20_wide_bar/";
  writeBar(dir, 20);
  setWriteFolder(dir);
  const LogisticsFields savedFields = logFields;
  const AssertHooks savedAssert = assertHooks;
  const MechRepairHooks savedHooks = mechRepairHooks;
  const GuiFonts savedFonts = guiFonts;
  assertHooks.showDialog = [](const char*, uint32_t) { assertState.errorReturn = ERROR_RETURN_IGNORE; };
  char savedArt[sizeof artPath];
  std::memcpy(savedArt, artPath, sizeof artPath);
  artPath[0] = 0;
  const std::filesystem::path savedDir = std::filesystem::current_path();
  std::filesystem::current_path(dir);
  logisticsHeap = new UserHeap;
  EXPECT(logisticsHeap->init(0x400000, "LogisticsHeap") == 0);
  const bool hadApplication = application != nullptr;
  if (!hadApplication) application = new aSystem;
  logFields = LogisticsFields();
  static aFont font;
  aFont** slots = &guiFonts.systemFont;
  for (int32_t k = 0; k < 27; ++k) slots[k] = &font;
  MasterComponent* const savedMasters = MasterComponentList;
  const int32_t savedCount = NumMasterComponents;
  static MasterComponent masters[1];
  std::memset(static_cast<void*>(masters), 0, sizeof masters);
  masters[0].form = 2;
  MasterComponentList = masters;
  NumMasterComponents = 1;
  mechRepairHooks = MechRepairHooks();

  auto* lab = new LogInvScreen;
  lab->lObject::init(0, 0, 0x280, 0x1e0, nullptr, nullptr);
  lab->pane = new ScrollPane;
  lab->pane->init(0xe0, 0x120, 0, 0, static_cast<lPort*>(nullptr));
  logFields.labScreen = lab;
  logFields.currentScreen = lab;
  logFields.warriorsB = new LogWarriorList;

  auto* mech = new LogMech();
  mech->inventory = new InventoryList;
  mech->nameIndex = 1;
  mech->pilot = -1;
  mech->weaponTonnage = 1.0f;
  mech->freeTonnage = 2.0f;
  for (const int32_t extra : {214, 0}) {
    upgrades::widescreen::setPanelExtra(extra);
    auto* block = new MechRepairBlock;
    block->init(mech);
    block->row = 0;
    auto* shown = new lPort;
    shown->init(0x19a + extra + 8, 0x80, -1);
    VFX_pane_wipe(shown->frame(), 0x77);
    lab->pane->setDisplayPort(shown, 0, 0);
    block->setInventory(nullptr);
    const int32_t barX = 0x15e + extra / 2;
    const int32_t fill = (0x35 + extra / 2) / 2;
    const uint8_t* at = shown->bitmap()->buffer + 10 * shown->width();
    EXPECT(at[barX + fill] == 0xe4);
    EXPECT(at[barX + fill + 2] == 0x10);
    EXPECT(at[barX + fill + 3] == 0xce);
  }
  upgrades::widescreen::setPanelExtra(-1);

  mechRepairHooks = savedHooks;
  guiFonts = savedFonts;
  MasterComponentList = savedMasters;
  NumMasterComponents = savedCount;
  logFields = savedFields;
  assertHooks = savedAssert;
  std::memcpy(artPath, savedArt, sizeof artPath);
  std::filesystem::current_path(savedDir);
  logisticsHeap = nullptr;
  if (!hadApplication) application = nullptr;
}

// MC1-253: the vehicle repair block and the repair screen on wild input (ASan): armor above its maximum and with a maximum of
// 0, inventory items with no stats and with more hits than stats, a block drawn on its own port and in the list, the lists
// grown and shrunk and the selection moved with nothing selected.
TEST(gui_logistics_l22_guards) {
  Gui g;
  const std::string dir = std::string(MCG_TEST_TMP) + "/gui_logistics_l22_guards/";
  writeBar(dir, 22);
  for (const char* name : {"lsrupv00", "lsbbkv00", "lscflv00", "lscflv01", "vmask00", "vmask01"})
    writePicture(dir + "/logart/" + name + ".tga", 0x40, 0x40, 0x51);
  for (const char* name : {"redinv", "blueinv", "greeninv"}) writePicture(dir + "/logart/" + name + ".tga", 0xab, 0x2b, 0x31);
  writePicture(dir + "/logart/lscicc00.tga", 0x1c, 0x1c, 0x32);
  setWriteFolder(dir);
  const LogisticsFields savedFields = logFields;
  const AssertHooks savedAssert = assertHooks;
  const GuiFonts savedFonts = guiFonts;
  assertHooks.showDialog = [](const char*, uint32_t) { assertState.errorReturn = ERROR_RETURN_IGNORE; };
  char savedArt[sizeof artPath];
  std::memcpy(savedArt, artPath, sizeof artPath);
  artPath[0] = 0;
  const std::filesystem::path savedDir = std::filesystem::current_path();
  std::filesystem::current_path(dir);
  logisticsHeap = new UserHeap;
  EXPECT(logisticsHeap->init(0x400000, "LogisticsHeap") == 0);
  const bool hadApplication = application != nullptr;
  if (!hadApplication) application = new aSystem;
  logFields = LogisticsFields();
  static aFont font;
  aFont** slots = &guiFonts.systemFont;
  for (int32_t k = 0; k < 27; ++k) slots[k] = &font;
  MasterComponent* const savedMasters = MasterComponentList;
  const int32_t savedCount = NumMasterComponents;
  static MasterComponent masters[3];
  std::memset(static_cast<void*>(masters), 0, sizeof masters);
  masters[0].form = 7;
  masters[0].weapon.range[3] = 200.0f;
  masters[0].tonnage = 2.0f;
  masters[1].form = 2;
  masters[1].tonnage = 1.0f;
  masters[2].form = 3;
  MasterComponentList = masters;
  NumMasterComponents = 3;

  static uint8_t fade[256];
  for (int32_t k = 0; k < 256; ++k) fade[k] = uint8_t(k);
  const uint8_t* const savedFade = logisticFadeTable;
  logisticFadeTable = fade;
  static std::vector<uint8_t> shapes(8 + 8 * 5);
  std::memcpy(shapes.data(), "1.10", 4);
  const uint32_t shapeCount = 5;
  std::memcpy(&shapes[4], &shapeCount, 4);
  for (uint32_t k = 0; k < 5; ++k) {
    const uint32_t off = uint32_t(shapes.size());
    std::memcpy(&shapes[8 + 8 * k], &off, 4);
    std::vector<uint8_t> shape(24 + 30, 0);
    const uint32_t w = 24, h = 29;
    std::memcpy(&shape[16], &w, 4);
    std::memcpy(&shape[20], &h, 4);
    shapes.insert(shapes.end(), shape.begin(), shape.end());
  }
  for (auto& t : logFields.shapes570) t = shapes.data();
  for (int32_t k = 0; k < 5; ++k)
    for (int32_t c = 0; c < 256; ++c) logFields.lookasideInternal[k][c] = uint8_t(c);

  auto* lab = new RepairScreen;
  lab->lObject::init(0, 0, 0x280, 0x1e0, nullptr, nullptr);
  lab->pane = new ScrollPane;
  lab->pane->init(0xe0, 0x120, 0, 0, static_cast<lPort*>(nullptr));
  lPort* labPort = new lPort;
  labPort->init(0x19a, 0x70 * 4, -1);
  lab->pane->setDisplayPort(labPort, 0, 0);
  logFields.mechsB = new LogMechList;
  logFields.vehiclesB = new LogVehicleList;
  logFields.labScreen = lab;
  logFields.currentScreen = lab;

  auto* vehicle = new LogVehicle();
  vehicle->inventory = new InventoryList;
  vehicle->nameIndex = 1;
  for (int32_t id = 0; id < 3; ++id) {
    auto* item = static_cast<LogInventoryItem*>(heapObjectNew(logisticsHeap, sizeof(LogInventoryItem), 0x48));
    std::memset(static_cast<void*>(item), 0, sizeof(LogInventoryItem));
    item->masterId = uint8_t(id);
    item->count = id == 0 ? 3 : 2;
    if (id == 0) {
      auto* stat = static_cast<LogInventoryStat*>(heapObjectNew(logisticsHeap, sizeof(LogInventoryStat), 0x1c));
      std::memset(static_cast<void*>(stat), 0, sizeof(LogInventoryStat));
      stat->hit = 9;
      item->stats = stat;
    }
    item->next = vehicle->inventory->head;
    vehicle->inventory->head = item;
  }
  vehicle->inventory->count = 3;
  vehicle->block = newVehicleInventoryBlock(vehicle);
  auto* block = new VehicleRepairBlock;
  block->init(vehicle);
  block->row = 0;
  vehicle->repairBlock = block;
  lPort* standalone = new lPort;
  standalone->init(0x19a, 0x70, -1);

  const uint8_t maxima[3][5] = {{0, 0, 0, 0, 0}, {10, 10, 10, 10, 0}, {255, 255, 255, 255, 255}};
  const uint8_t currents[3][5] = {{0, 0, 0, 0, 0}, {255, 0, 5, 10, 3}, {255, 128, 1, 0, 255}};
  for (int32_t set = 0; set < 3; ++set) {
    std::memcpy(vehicle->maxArmor, maxima[set], 5);
    std::memcpy(vehicle->curArmor, currents[set], 5);
    block->drawBackground(-1, standalone);
    block->drawBackground(0, nullptr);
    block->drawDamageDiagram(standalone);
    for (int32_t x : {0, 0x11d, 0x124, 0x7fff}) block->setBar(standalone, x);
  }
  vehicle->nameIndex = 0;
  block->drawBackground(-1, standalone);

  lab->selectVehicle(vehicle);
  lab->selectVehicle(nullptr);
  lab->selectMech(nullptr);
  lab->addVehicleToList(vehicle);
  lab->removeVehicleFromList(vehicle);
  lab->selectVehicle(vehicle);
  block->destroy();

  logisticFadeTable = savedFade;
  guiFonts = savedFonts;
  MasterComponentList = savedMasters;
  NumMasterComponents = savedCount;
  logFields = savedFields;
  assertHooks = savedAssert;
  std::memcpy(artPath, savedArt, sizeof artPath);
  std::filesystem::current_path(savedDir);
  logisticsHeap = nullptr;
  if (!hadApplication) application = nullptr;
}

TEST(gui_logistics_l21_guards) {
  Gui g;
  const std::string dir = std::string(MCG_TEST_TMP) + "/gui_logistics_l21_guards/";
  writeBar(dir, 21);
  for (const char* name : {"lsrupm05", "lsrupm09", "lsrupm10", "lsrupm11", "lsrupm12", "lsrupm13"})
    writePicture(dir + "/logart/" + name + ".tga", 0x10, 0x10, 0x41);
  writePicture(dir + "/logart/pilot00.tga", 0x30, 0x30, 0x42);
  writePicture(dir + "/logart/lscicc00.tga", 0x1e, 0x1e, 0x43);
  setWriteFolder(dir);
  const LogisticsFields savedFields = logFields;
  const AssertHooks savedAssert = assertHooks;
  const MechRepairHooks savedHooks = mechRepairHooks;
  const GuiFonts savedFonts = guiFonts;
  const MechRepairDrag savedDrag = mechRepairDrag;
  const auto savedUpdate = logGenHooks.updateDisplay;
  assertHooks.showDialog = [](const char*, uint32_t) { assertState.errorReturn = ERROR_RETURN_IGNORE; };
  char savedArt[sizeof artPath];
  std::memcpy(savedArt, artPath, sizeof artPath);
  artPath[0] = 0;
  const std::filesystem::path savedDir = std::filesystem::current_path();
  std::filesystem::current_path(dir);
  logisticsHeap = new UserHeap;
  EXPECT(logisticsHeap->init(0x400000, "LogisticsHeap") == 0);
  const bool hadApplication = application != nullptr;
  if (!hadApplication) application = new aSystem;
  logFields = LogisticsFields();
  static aFont font;
  aFont** slots = &guiFonts.systemFont;
  for (int32_t k = 0; k < 27; ++k) slots[k] = &font;
  MasterComponent* const savedMasters = MasterComponentList;
  const int32_t savedCount = NumMasterComponents;
  static MasterComponent masters[3];
  std::memset(static_cast<void*>(masters), 0, sizeof masters);
  masters[0].form = 7;
  masters[0].weapon.range[3] = 200.0f;
  masters[0].tonnage = 2.0f;
  std::memset(masters[0].name, 'W', sizeof masters[0].name - 1);
  masters[1].form = 2;
  masters[1].tonnage = 1.0f;
  masters[2].form = 3;
  MasterComponentList = masters;
  NumMasterComponents = 3;
  mechRepairHooks = MechRepairHooks();
  mechRepairHooks.dialog = [](int32_t, int32_t, const char*) {};
  logGenHooks.updateDisplay = []() { return int32_t(0); };
  const auto savedSample = logGenHooks.playSample;
  const auto savedSpeech = invBlockHooks.playPilotSpeech;
  logGenHooks.playSample = [](uint32_t) { return int32_t(0); };
  invBlockHooks.playPilotSpeech = [](const char*, int32_t) { return int32_t(0); };

  auto* lab = new LogInvScreen;
  lab->lObject::init(0, 0, 0x280, 0x1e0, nullptr, nullptr);
  lab->pane = new ScrollPane;
  lab->pane->init(0xe0, 0x120, 0, 0, static_cast<lPort*>(nullptr));
  logFields.labScreen = lab;
  logFields.currentScreen = lab;
  for (int32_t slot : {int32_t(P10e8), int32_t(P1108), int32_t(P110c), int32_t(P1114), int32_t(P1118), int32_t(P111c)}) {
    logFields.unnamedPorts[slot] = new lPort;
    logFields.unnamedPorts[slot]->init(0x40, 0x20, -1);
  }
  logFields.warriorsB = new LogWarriorList;
  logFields.inventory = new InventoryList;
  auto* briefing = new BriefingScreen;
  briefing->lObject::init(0, 0, 0x280, 0x1e0, nullptr, nullptr);
  logFields.briefingScreen = briefing;

  auto* mech = new LogMech();
  mech->inventory = new InventoryList;
  mech->nameIndex = 1;
  mech->pilot = 0;
  mech->field84 = 1;
  auto* item = static_cast<LogInventoryItem*>(heapObjectNew(logisticsHeap, sizeof(LogInventoryItem), 0x48));
  std::memset(static_cast<void*>(item), 0, sizeof(LogInventoryItem));
  item->masterId = 0;
  item->count = 1;
  auto* stat = static_cast<LogInventoryStat*>(heapObjectNew(logisticsHeap, sizeof(LogInventoryStat), 0x1c));
  std::memset(static_cast<void*>(stat), 0, sizeof(LogInventoryStat));
  stat->hit = 1;
  item->stats = stat;
  mech->inventory->head = item;
  mech->inventory->count = 1;
  lab->selectedMech = mech;
  auto* block = new MechRepairBlock;
  block->init(mech);
  mech->repairBlock = block;

  auto event = [&](int32_t type, int32_t x, int32_t y) {
    aEvent e;
    e.type = type;
    e.key = 1;
    e.x = x;
    e.y = y;
    block->handleEvent(&e);
  };
  // the pilot's picture pressed, the pilot not in the list (the original reads the null warrior)
  mechRepairDrag = MechRepairDrag();
  event(1, 10, 0x30);
  event(4, 10, 0x30);
  // the refit button pressed, the part not in the shop's list (the original reads the null shop item)
  mechRepairDrag = MechRepairDrag();
  block->hurt = 1;
  event(3, 0xf0, 5);
  block->destroy();

  mechRepairDrag = savedDrag;
  logGenHooks.updateDisplay = savedUpdate;
  logGenHooks.playSample = savedSample;
  invBlockHooks.playPilotSpeech = savedSpeech;
  mechRepairHooks = savedHooks;
  guiFonts = savedFonts;
  MasterComponentList = savedMasters;
  NumMasterComponents = savedCount;
  logFields = savedFields;
  assertHooks = savedAssert;
  std::memcpy(artPath, savedArt, sizeof artPath);
  std::filesystem::current_path(savedDir);
  logisticsHeap = nullptr;
  if (!hadApplication) application = nullptr;
}

TEST(gui_logistics_l23_guards) {
  Gui g;
  const std::string dir = std::string(MCG_TEST_TMP) + "/gui_logistics_l23_guards/";
  writeBar(dir, 23);
  for (const char* name : {"lspbim01", "lspbim02", "lspbim03", "lspbim04", "lspbim05", "lspbim06", "lspbim07", "lspbim08", "lspbim09"})
    writePicture(dir + "/logart/" + name + ".tga", 0x20, 0x10, 0x31);
  for (const char* name : {"lspflma01", "lspflmw01", "lspflmj01", "lscdsm01", "lspfdma01", "lspfdmw01", "lspfdmj01"})
    writePicture(dir + "/logart/" + name + ".tga", 0x40, 0x30, 0x32);
  setWriteFolder(dir);
  const LogisticsFields savedFields = logFields;
  const AssertHooks savedAssert = assertHooks;
  const GuiFonts savedFonts = guiFonts;
  assertHooks.showDialog = [](const char*, uint32_t) { assertState.errorReturn = ERROR_RETURN_IGNORE; };
  char savedArt[sizeof artPath];
  std::memcpy(savedArt, artPath, sizeof artPath);
  artPath[0] = 0;
  const std::filesystem::path savedDir = std::filesystem::current_path();
  std::filesystem::current_path(dir);
  logisticsHeap = new UserHeap;
  EXPECT(logisticsHeap->init(0x400000, "LogisticsHeap") == 0);
  const bool hadApplication = application != nullptr;
  if (!hadApplication) application = new aSystem;
  logFields = LogisticsFields();
  static aFont font;
  aFont** slots = &guiFonts.systemFont;
  for (int32_t k = 0; k < 27; ++k) slots[k] = &font;
  MasterComponent* const savedMasters = MasterComponentList;
  const int32_t savedCount = NumMasterComponents;
  static MasterComponent masters[3];
  std::memset(static_cast<void*>(masters), 0, sizeof masters);
  masters[0].form = 7;
  masters[0].weapon.range[3] = 10.0f;
  masters[1].form = 8;
  masters[1].weapon.range[3] = 100.0f;
  masters[2].form = 9;
  masters[2].weapon.range[3] = 200.0f;
  MasterComponentList = masters;
  NumMasterComponents = 3;
  static std::vector<uint8_t> shapes(8 + 8 * 8);
  std::memcpy(shapes.data(), "1.10", 4);
  const uint32_t shapeCount = 8;
  std::memcpy(&shapes[4], &shapeCount, 4);
  for (uint32_t k = 0; k < 8; ++k) {
    const uint32_t off = uint32_t(shapes.size());
    std::memcpy(&shapes[8 + 8 * k], &off, 4);
    std::vector<uint8_t> shape(24 + 30, 0);
    const uint32_t w = 24, h = 29;
    std::memcpy(&shape[16], &w, 4);
    std::memcpy(&shape[20], &h, 4);
    shapes.insert(shapes.end(), shape.begin(), shape.end());
  }
  for (auto& t : logFields.shapes510) t = shapes.data();
  for (int32_t k = 0; k < 5; ++k)
    for (int32_t c = 0; c < 256; ++c) logFields.lookasideInternal[k][c] = logFields.lookasideArmor[k][c] = uint8_t(c);

  auto* purchase = new LogInvScreen;
  purchase->lObject::init(0, 0, 0x280, 0x1e0, nullptr, nullptr);
  purchase->pane = new ScrollPane;
  purchase->pane->init(0xe0, 0x120, 0, 0, static_cast<lPort*>(nullptr));
  lPort* paneDisplay = new lPort;
  paneDisplay->init(0x19a, 0x70 * 4, -1);
  purchase->pane->setDisplayPort(paneDisplay, 0, 0);
  purchase->infoPort[0] = new lPort;
  purchase->infoPort[0]->init(0x19a, 0x70, -1);
  logFields.purchaseScreen = purchase;

  // 300 weapons of every range and a few ammo and equipment lines: the three index arrays hold 49 in the original.
  auto* node = new PurMechNode{};
  for (int32_t k = 0; k < 3; ++k) {
    auto* data = static_cast<PurMechData*>(heapObjectNew(logisticsHeap, sizeof(PurMechData), 0x148));
    std::memset(static_cast<void*>(data), 0, sizeof(PurMechData));
    data->nameIndex = 1;
    data->tonnage = 55.0f;
    data->armorTonnage = 9.0f;
    data->battleValue = k == 0 ? 0 : (k == 1 ? 9000 : 200000);
    data->inventory = new InventoryList;
    for (int32_t i = 0; i < 300; ++i) {
      auto* item = static_cast<LogInventoryItem*>(heapObjectNew(logisticsHeap, sizeof(LogInventoryItem), 0x48));
      std::memset(static_cast<void*>(item), 0, sizeof(LogInventoryItem));
      item->masterId = k == 0 ? 0 : uint8_t(i % 3);
      item->count = 1 + i % 4;
      std::snprintf(item->name, sizeof item->name, "W%d", i);
      item->next = data->inventory->head;
      data->inventory->head = item;
      ++data->inventory->count;
    }
    node->variant[k] = data;
  }
  auto* block = new MechPurchaseBlock;
  block->state = 0;
  block->row = 0;
  block->init(node);
  node->block = block;
  for (int32_t state = 0; state < 3; ++state) {
    block->state = state;
    block->drawBackground(0);
    block->drawBackground(1);
  }
  block->destroy();

  guiFonts = savedFonts;
  MasterComponentList = savedMasters;
  NumMasterComponents = savedCount;
  logFields = savedFields;
  assertHooks = savedAssert;
  std::memcpy(artPath, savedArt, sizeof artPath);
  std::filesystem::current_path(savedDir);
  logisticsHeap = nullptr;
  if (!hadApplication) application = nullptr;
}

TEST(gui_logistics_l24_guards) {
  Gui g;
  const std::string dir = std::string(MCG_TEST_TMP) + "/gui_logistics_l24_guards/";
  writeBar(dir, 24);
  for (const char* name : {"lspbiv00", "lspbiv01"}) writePicture(dir + "/logart/" + name + ".tga", 0x20, 0x10, 0x31);
  for (const char* name : {"lspflv01", "lspfdv01", "lspflv02", "lspfdv02"})
    writePicture(dir + "/logart/" + name + ".tga", 0x40, 0x30, 0x32);
  setWriteFolder(dir);
  const LogisticsFields savedFields = logFields;
  const AssertHooks savedAssert = assertHooks;
  const GuiFonts savedFonts = guiFonts;
  assertHooks.showDialog = [](const char*, uint32_t) { assertState.errorReturn = ERROR_RETURN_IGNORE; };
  char savedArt[sizeof artPath];
  std::memcpy(savedArt, artPath, sizeof artPath);
  artPath[0] = 0;
  const std::filesystem::path savedDir = std::filesystem::current_path();
  std::filesystem::current_path(dir);
  logisticsHeap = new UserHeap;
  EXPECT(logisticsHeap->init(0x400000, "LogisticsHeap") == 0);
  const bool hadApplication = application != nullptr;
  if (!hadApplication) application = new aSystem;
  logFields = LogisticsFields();
  static aFont font;
  aFont** slots = &guiFonts.systemFont;
  for (int32_t k = 0; k < 27; ++k) slots[k] = &font;
  MasterComponent* const savedMasters = MasterComponentList;
  const int32_t savedCount = NumMasterComponents;
  static MasterComponent masters[4];
  std::memset(static_cast<void*>(masters), 0, sizeof masters);
  masters[0].form = 7;
  masters[0].weapon.range[3] = 10.0f;
  masters[1].form = 8;
  masters[1].weapon.range[3] = 100.0f;
  masters[2].form = 9;
  masters[2].weapon.range[3] = 200.0f;
  masters[3].form = 2;
  MasterComponentList = masters;
  NumMasterComponents = 4;
  static std::vector<uint8_t> shapes(8 + 8 * 8);
  std::memcpy(shapes.data(), "1.10", 4);
  const uint32_t shapeCount = 8;
  std::memcpy(&shapes[4], &shapeCount, 4);
  for (uint32_t k = 0; k < 8; ++k) {
    const uint32_t off = uint32_t(shapes.size());
    std::memcpy(&shapes[8 + 8 * k], &off, 4);
    std::vector<uint8_t> shape(24 + 30, 0);
    const uint32_t w = 24, h = 29;
    std::memcpy(&shape[16], &w, 4);
    std::memcpy(&shape[20], &h, 4);
    shapes.insert(shapes.end(), shape.begin(), shape.end());
  }
  for (auto& t : logFields.shapes570) t = shapes.data();
  for (auto& t : logFields.vehicleShapes) t = shapes.data();
  for (int32_t k = 0; k < 5; ++k)
    for (int32_t c = 0; c < 256; ++c) logFields.lookasideInternal[k][c] = logFields.lookasideArmor[k][c] = uint8_t(c);

  auto* purchase = new LogInvScreen;
  purchase->lObject::init(0, 0, 0x280, 0x1e0, nullptr, nullptr);
  purchase->infoPort[3] = new lPort;
  purchase->infoPort[3]->init(0x19a, 0x70, -1);
  purchase->vehiclePort = new lPort;
  purchase->vehiclePort->init(0x19a, 0x70 * 4, -1);
  logFields.purchaseScreen = purchase;

  // 300 weapons of every range and equipment lines: the three index arrays hold 49 in the original.
  for (int32_t stock : {0, 1, -1}) {
    auto* node = new PurVehicleNode{};
    auto* data = new PurVehicleData{};
    data->nameIndex = 1;
    data->tonnage = 55.0f;
    data->armorTonnage = 9.0f;
    data->stock = stock;
    data->name = static_cast<char*>(logisticsHeap->malloc(8));
    std::strcpy(data->name, "Tank");
    data->inventory = new InventoryList;
    for (int32_t i = 0; i < 300; ++i) {
      auto* item = static_cast<LogInventoryItem*>(heapObjectNew(logisticsHeap, sizeof(LogInventoryItem), 0x48));
      std::memset(static_cast<void*>(item), 0, sizeof(LogInventoryItem));
      item->masterId = uint8_t(i % 4);
      item->count = 1 + i % 4;
      std::snprintf(item->name, sizeof item->name, "W%d", i);
      item->next = data->inventory->head;
      data->inventory->head = item;
      ++data->inventory->count;
    }
    node->data = data;
    auto* block = new VehiclePurchaseBlock;
    block->row = 0;
    block->init(node);
    node->block = block;
    block->drawBackground(0);
    block->drawBackground(1);
    block->drawBackground(2);
    block->destroy();
  }

  // A vehicle file with no General block: the binary-format read stays inside its buffers and ends with the file.
  {
    std::ofstream(dir + "binary.fit", std::ios::binary) << "FITini\r\n[Header]\r\nst FileType = \"x\"\r\nFITend\r\n";
    char savedProfile[sizeof profilePath];
    std::memcpy(savedProfile, profilePath, sizeof profilePath);
    profilePath[0] = 0;
    PurVehicleList list;
    list.addVehicle("binary", 1);
    EXPECT(list.getVehicleCount() == 0);
    list.destroy();
    std::memcpy(profilePath, savedProfile, sizeof profilePath);
  }

  guiFonts = savedFonts;
  MasterComponentList = savedMasters;
  NumMasterComponents = savedCount;
  logFields = savedFields;
  assertHooks = savedAssert;
  std::memcpy(artPath, savedArt, sizeof artPath);
  std::filesystem::current_path(savedDir);
  logisticsHeap = nullptr;
  if (!hadApplication) application = nullptr;
}

TEST(gui_logistics_l24b_guards) {
  Gui g;
  const std::string dir = std::string(MCG_TEST_TMP) + "/gui_logistics_l24b_guards/";
  writeBar(dir, 24);
  for (const char* name : {"lscicc00", "lspilc00", "lspflc00", "lspidc00", "lspfdc00"})
    writePicture(dir + "/logart/" + name + ".tga", 0x40, 0x30, 0x33);
  setWriteFolder(dir);
  const LogisticsFields savedFields = logFields;
  const AssertHooks savedAssert = assertHooks;
  const GuiFonts savedFonts = guiFonts;
  assertHooks.showDialog = [](const char*, uint32_t) { assertState.errorReturn = ERROR_RETURN_IGNORE; };
  char savedArt[sizeof artPath];
  std::memcpy(savedArt, artPath, sizeof artPath);
  artPath[0] = 0;
  const std::filesystem::path savedDir = std::filesystem::current_path();
  std::filesystem::current_path(dir);
  logisticsHeap = new UserHeap;
  EXPECT(logisticsHeap->init(0x400000, "LogisticsHeap") == 0);
  const bool hadApplication = application != nullptr;
  if (!hadApplication) application = new aSystem;
  logFields = LogisticsFields();
  static aFont font;
  aFont** slots = &guiFonts.systemFont;
  for (int32_t k = 0; k < 27; ++k) slots[k] = &font;
  MasterComponent* const savedMasters = MasterComponentList;
  const int32_t savedCount = NumMasterComponents;
  static MasterComponent masters[24];
  std::memset(static_cast<void*>(masters), 0, sizeof masters);
  // every form, with figures that print longer than the block's 0x33-byte text lines (the original runs them over the item pointer)
  const float huge[] = {1e38f, -1e38f, 0.0f, 1e30f, 123456789.0f, 4.5f, 76.0f, 151.0f};
  for (int32_t k = 0; k < 24; ++k) {
    masters[k].form = k % 24;
    masters[k].tonnage = huge[k % 8];
    masters[k].sensor.range = huge[(k + 3) % 8];
    masters[k].weapon.range[3] = huge[(k + 1) % 8];
    masters[k].weapon.damage = huge[(k + 2) % 8];
    masters[k].weapon.recycleTime = huge[(k + 5) % 8];
    masters[k].weapon.flags = k % 5;
  }
  for (int32_t k : {7, 8}) {
    masters[k].weapon.damage = 3.0e38f;
    masters[k].weapon.flags = 0;
  }
  MasterComponentList = masters;
  NumMasterComponents = 24;
  auto* purchase = new LogInvScreen;
  purchase->lObject::init(0, 0, 0x280, 0x1e0, nullptr, nullptr);
  purchase->infoPort[2] = new lPort;
  purchase->infoPort[2]->init(0x19a, 0x70, -1);
  purchase->componentPort = new lPort;
  purchase->componentPort->init(0x19a, 0x70 * 24, -1);
  logFields.purchaseScreen = purchase;
  for (int32_t k = 0; k < 24; ++k) {
    auto* item = static_cast<LogInventoryItem*>(heapObjectNew(logisticsHeap, sizeof(LogInventoryItem), 0x48));
    std::memset(static_cast<void*>(item), 0, sizeof(LogInventoryItem));
    item->masterId = uint8_t(k);
    item->count = k % 3 == 0 ? -1000000 : (k % 3 == 1 ? 0 : 5);
    auto* memory = new unsigned char[sizeof(CompPurchaseBlock)];  // exactly the block's size, so ASan sees a write past its texts
    auto* block = ::new (memory) CompPurchaseBlock;
    block->init(item);
    EXPECT(block->item == item);
    block->drawBackground(k, 0);
    EXPECT(block->item == item);
    block->destroy();
    delete[] memory;
  }
  guiFonts = savedFonts;
  MasterComponentList = savedMasters;
  NumMasterComponents = savedCount;
  logFields = savedFields;
  assertHooks = savedAssert;
  std::memcpy(artPath, savedArt, sizeof artPath);
  std::filesystem::current_path(savedDir);
  logisticsHeap = nullptr;
  if (!hadApplication) application = nullptr;
}

TEST(gui_logistics_l17_guards) {
  Gui g;
  const std::string dir = std::string(MCG_TEST_TMP) + "/gui_logistics_l17_guards/";
  writeBar(dir, 17);
  for (const char* name : {"redinv", "blueinv", "greeninv"}) writePicture(dir + "/logart/" + name + ".tga", 0xab, 0x2b, 0x31);
  writePicture(dir + "/logart/lscicc00.tga", 0x1c, 0x1c, 0x32);
  setWriteFolder(dir);
  const LogisticsFields savedFields = logFields;
  const AssertHooks savedAssert = assertHooks;
  const InvBlockDrag savedDrag = invBlockDrag;
  assertHooks.showDialog = [](const char*, uint32_t) { assertState.errorReturn = ERROR_RETURN_IGNORE; };
  char savedArt[sizeof artPath];
  std::memcpy(savedArt, artPath, sizeof artPath);
  artPath[0] = 0;
  const std::filesystem::path savedDir = std::filesystem::current_path();
  std::filesystem::current_path(dir);
  logisticsHeap = new UserHeap;
  EXPECT(logisticsHeap->init(0x400000, "LogisticsHeap") == 0);
  const bool hadApplication = application != nullptr;
  if (!hadApplication) application = new aSystem;
  logFields = LogisticsFields();
  invBlockDrag = InvBlockDrag();
  MasterComponent* const savedMasters = MasterComponentList;
  const int32_t savedCount = NumMasterComponents;
  static MasterComponent masters[4];
  std::memset(static_cast<void*>(masters), 0, sizeof masters);
  const int32_t forms[4] = {7, 8, 0x11, 2};
  for (int32_t i = 0; i < 4; ++i) {
    masters[i].form = forms[i];
    masters[i].tonnage = 1.5f;
    masters[i].name[0] = char('A' + i);
  }
  MasterComponentList = masters;
  NumMasterComponents = 4;

  // No purchase screen yet: a vehicle's block is made, destroyed and dropped.
  LogVehicle vehicle{};
  vehicle.curTonnage = 45.0f;
  vehicle.armorTonnage = 9.0f;
  vehicle.nameIndex = 2;
  InventoryBlock* vehicleBlock = newVehicleInventoryBlock(&vehicle);
  EXPECT(vehicleBlock != nullptr);
  vehicleBlock->draw();
  delete vehicleBlock;
  vehicle.armorTonnage = 1.0f;
  vehicle.curTonnage = 90.0f;
  delete newVehicleInventoryBlock(&vehicle);

  // A component's blocks: each form, with no purchase screen and then with one that has no port.
  LogInventoryItem item{};
  item.field30 = 0;
  for (uint8_t id = 0; id < 4; ++id) {
    item.masterId = id;
    item.count = 2;
    auto* block = new CompInventoryBlock;
    block->init(&item);
    delete block;
  }
  auto* purchase = new LogInvScreen;
  purchase->lObject::init(0, 0, 0x280, 0x1e0, nullptr, nullptr);
  logFields.purchaseScreen = purchase;
  logFields.currentScreen = purchase;
  delete newVehicleInventoryBlock(&vehicle);
  item.masterId = 0;
  auto* block = new CompInventoryBlock;
  block->init(&item);
  block->index = -1;
  block->drawBackground();
  delete block;

  MasterComponentList = savedMasters;
  NumMasterComponents = savedCount;
  std::filesystem::current_path(savedDir);
  std::memcpy(artPath, savedArt, sizeof artPath);
  logFields = savedFields;
  invBlockDrag = savedDrag;
  assertHooks = savedAssert;
  logisticsHeap = nullptr;
  if (!hadApplication) application = nullptr;
}

// MC1-298: a network briefing's pages show and hide the chat window (Logistics +0x50c, vtable +0xfc) and the operation
// page clears the purchase and lab screens' lobby timers (+0x4e4, +0x4e8: RemoveTimer 7 and 8, +0x4c0), through
// briefingScreenHooks' defaults; with none of the three, nothing is called (FIX (A)).
TEST(gui_logistics_briefing_chat_and_lobby_timers) {
  Gui gui;
  const BriefingScreenHooks saved = briefingScreenHooks;
  briefingScreenHooks = BriefingScreenHooks();
  LogChatWindow* const savedChat = logFields.chatWindow;
  LogInvScreen* const savedPurchase = logFields.purchaseScreen;
  lObject* const savedLab = logFields.labScreen;
  LogChatWindow chat;
  LogInvScreen purchase, lab;
  logFields.chatWindow = &chat, logFields.purchaseScreen = &purchase, logFields.labScreen = &lab;
  application->AddTimer(&purchase, 7, 500, 0, 0, 0);
  application->AddTimer(&lab, 8, 500, 0, 0, 0);
  purchase.timerOn = lab.timerOn = 1;
  EXPECT(briefingScreenHooks.showSessionScreen != nullptr && briefingScreenHooks.removeLobbyTimers != nullptr);
  if (briefingScreenHooks.showSessionScreen == nullptr || briefingScreenHooks.removeLobbyTimers == nullptr) return;
  briefingScreenHooks.showSessionScreen(-1);
  EXPECT(chat.showing == -1);
  briefingScreenHooks.showSessionScreen(0);
  EXPECT(chat.showing == 0);
  briefingScreenHooks.removeLobbyTimers();
  EXPECT(purchase.timerOn == 0 && lab.timerOn == 0);
  lab.timerOn = 1;
  logFields.purchaseScreen = nullptr;
  briefingScreenHooks.removeLobbyTimers();
  EXPECT(lab.timerOn == 0);
  logFields.chatWindow = nullptr, logFields.labScreen = nullptr;
  briefingScreenHooks.showSessionScreen(-1);
  briefingScreenHooks.removeLobbyTimers();
  logFields.chatWindow = savedChat, logFields.purchaseScreen = savedPurchase, logFields.labScreen = savedLab;
  briefingScreenHooks = saved;
}
