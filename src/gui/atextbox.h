#pragma once
#include <cstdint>

#include "gui/aobject.h"

class aFont;
class aPort;
class aToolButton;
class FIDPMessage;

// MCX.EXE 2.99.7.2601 @ 0x00616bd0 ?PaintScrollTab@@YAXPAVaObject@@@Z (PaintScrollTab)
void PaintScrollTab(aObject* tab);
// MCX.EXE 2.99.7.2601 @ 0x00616c60 ?ScrollTabEventHandler@@YAXPAVaObject@@PAVaEvent@@@Z (ScrollTabEventHandler)
void ScrollTabEventHandler(aObject* tab, aEvent* event);

// vtable 0x0077a7a4
class aTextObject : public aObject {
 public:
  static void* operator new(size_t size) noexcept { return newBlock(size, 0x5b8); }
  // MCX.EXE 2.99.7.2601 @ 0x0060c150 ??_EaTextObject@@UAEPAXI@Z (aTextObject::`vector deleting destructor')
  ~aTextObject() override = default;
  // MCX.EXE 2.99.7.2601 @ 0x00616860 ?init@aTextObject@@UAEJJJJJPAD@Z (aTextObject::init)
  int32_t init(int32_t x, int32_t y, int32_t w, int32_t h, const char* text = nullptr) override;
  // MCX.EXE 2.99.7.2601 @ 0x00616a70 ?draw@aTextObject@@UAEXXZ (aTextObject::draw)
  void draw() override;
  // MCX.EXE 2.99.7.2601 @ 0x00616920 ?handleEvent@aTextObject@@UAEXPAVaEvent@@@Z (aTextObject::handleEvent)
  void handleEvent(aEvent* event) override;
  // MCX.EXE 2.99.7.2601 @ 0x00616b80 ?setText@aTextObject@@QAEXPAD@Z (aTextObject::setText)
  void setText(const char* text);

  aFont* font = nullptr;     // +0x4ac
  char text[0xff] = {};      // +0x4b0
  uint8_t pad5af = 0;        // +0x5af
  int16_t length = 0;        // +0x5b0
  int32_t disabled = 0;      // +0x5b4
};

// vtable 0x007843b4
class aScrollTextObject : public aObject {
 public:
  static void* operator new(size_t size) noexcept { return newBlock(size, 0x4e8); }
  // MCX.EXE 2.99.7.2601 @ 0x00742030 ??_EaScrollTextObject@@UAEPAXI@Z (aScrollTextObject::`vector deleting destructor')
  ~aScrollTextObject() override = default;
  // MCX.EXE 2.99.7.2601 @ 0x00616db0 ?init@aScrollTextObject@@UAEJJJJJPAD@Z (aScrollTextObject::init)
  int32_t init(int32_t x, int32_t y, int32_t w, int32_t h, const char* text = nullptr) override;
  // MCX.EXE 2.99.7.2601 @ 0x006170b0 ?destroy@aScrollTextObject@@UAEXXZ (aScrollTextObject::destroy)
  void destroy() override;
  // MCX.EXE 2.99.7.2601 @ 0x006174a0 ?resize@aScrollTextObject@@UAEXJJ@Z (aScrollTextObject::resize)
  void resize(int32_t w, int32_t h) override;
  // MCX.EXE 2.99.7.2601 @ 0x00617110 ?draw@aScrollTextObject@@UAEXXZ (aScrollTextObject::draw)
  void draw() override;
  // MCX.EXE 2.99.7.2601 @ 0x00617420 ?display@aScrollTextObject@@UAEXXZ (aScrollTextObject::display)
  void display() override;
  // MCX.EXE 2.99.7.2601 @ 0x006175e0 ?Print@aScrollTextObject@@UAEXPADE@Z (aScrollTextObject::Print)
  virtual void Print(const char* line, uint8_t color);
  // MCX.EXE 2.99.7.2601 @ 0x00617740 ?PrintWrapped@aScrollTextObject@@UAEXPADEJ@Z (aScrollTextObject::PrintWrapped)
  virtual void PrintWrapped(char* text, uint8_t color, int32_t maxWidth);
  // MCX.EXE 2.99.7.2601 @ 0x00617810 ?Clear@aScrollTextObject@@UAEXXZ (aScrollTextObject::Clear)
  virtual void Clear();

  // MCX.EXE 2.99.7.2601 @ 0x00617550 ?ResetPortSize@aScrollTextObject@@QAEXXZ (aScrollTextObject::ResetPortSize)
  void ResetPortSize();
  // MCX.EXE 2.99.7.2601 @ 0x00617860 ?CalcFirstPixel@aScrollTextObject@@QAEXJ@Z (aScrollTextObject::CalcFirstPixel)
  void CalcFirstPixel(int32_t tabY);
  // MCX.EXE 2.99.7.2601 @ 0x006178d0 ?PositionScrollTab@aScrollTextObject@@QAEXXZ (aScrollTextObject::PositionScrollTab)
  void PositionScrollTab();
  // MCX.EXE 2.99.7.2601 @ 0x006179f0 ?ReceiveClick@aScrollTextObject@@QAEXJJ@Z (aScrollTextObject::ReceiveClick)
  void ReceiveClick(int32_t which, int32_t y);

  int32_t firstPixel = 0;               // +0x4ac
  uint8_t highlightColor[4] = {};       // +0x4b0
  int32_t highlightLine[4] = {};        // +0x4b4
  char* textBuffer = nullptr;           // +0x4c4
  aObject* tab = nullptr;               // +0x4c8
  int16_t lines = 0;                    // +0x4cc
  int32_t textLength = 0;               // +0x4d0
  int32_t unused4d4 = 0;                // +0x4d4
  int32_t unused4d8 = 0;                // +0x4d8
  int32_t failed = 0;                   // +0x4dc
  int32_t tabColumn = 0;                // +0x4e0
  int32_t fontSize = 0;                 // +0x4e4
};

class aTransparentTextObject : public aObject {
 public:
  static void* operator new(size_t size) noexcept { return newBlock(size, 0x5b0); }
  // MCX.EXE 2.99.7.2601 @ 0x00617b20 ?init@aTransparentTextObject@@UAEJJJJJPAD@Z (aTransparentTextObject::init)
  int32_t init(int32_t x, int32_t y, int32_t w, int32_t h, const char* text = nullptr) override;
  // MCX.EXE 2.99.7.2601 @ 0x00617b90 ?draw@aTransparentTextObject@@UAEXXZ (aTransparentTextObject::draw)
  void draw() override;
  // MCX.EXE 2.99.7.2601 @ 0x00617c40 ?display@aTransparentTextObject@@UAEXXZ (aTransparentTextObject::display)
  void display() override;
  // MCX.EXE 2.99.7.2601 @ 0x00617cb0 ?setText@aTransparentTextObject@@QAEXPAD@Z (aTransparentTextObject::setText)
  void setText(const char* text);

  char text[0x100] = {};  // +0x4ac
  int16_t length = 0;     // +0x5ac
  uint8_t color = 0;      // +0x5ae
};

// vtable 0x0077b30c
class aChatInput : public aObject {
 public:
  static void* operator new(size_t size) noexcept { return newBlock(size, 0x5c4); }
  // MCX.EXE 2.99.7.2601 @ 0x00618690 ??_EaChatInput@@UAEPAXI@Z (aChatInput::`vector deleting destructor')
  ~aChatInput() override { aChatInput::destroy(); }
  // MCX.EXE 2.99.7.2601 @ 0x00617da0 ?init@aChatInput@@UAEJJJJJPAD@Z (aChatInput::init)
  int32_t init(int32_t x, int32_t y, int32_t w, int32_t h, const char* text = nullptr) override;
  // MCX.EXE 2.99.7.2601 @ 0x00617f00 ?destroy@aChatInput@@UAEXXZ (aChatInput::destroy)
  void destroy() override;
  // MCX.EXE 2.99.7.2601 @ 0x00617f40 ?draw@aChatInput@@UAEXXZ (aChatInput::draw)
  void draw() override;
  // MCX.EXE 2.99.7.2601 @ 0x00618130 ?handleEvent@aChatInput@@UAEXPAVaEvent@@@Z (aChatInput::handleEvent)
  void handleEvent(aEvent* event) override;
  // MCX.EXE 2.99.7.2601 @ 0x006180d0 ?display@aChatInput@@UAEXXZ (aChatInput::display)
  void display() override;
  // MCX.EXE 2.99.7.2601 @ 0x00617f60 ?drawAndCheck@aChatInput@@QAEHJ@Z (aChatInput::drawAndCheck)
  int32_t drawAndCheck(int32_t maxLines);
  // MCX.EXE 2.99.7.2601 @ 0x00618480 ?setCursorPos@aChatInput@@QAEXJ@Z (aChatInput::setCursorPos)
  void setCursorPos(int32_t position);

  aToolButton* teamButton = nullptr;  // +0x4ac
  char text[0x100] = {};              // +0x4b0
  int32_t length = 0;                 // +0x5b0
  int32_t cursorX = 0;                // +0x5b4
  int32_t cursorY = 0;                // +0x5b8
  int32_t cursorOff = 0;              // +0x5bc
  aFont* font = nullptr;              // +0x5c0
};

// vtable 0x007848b8
class aChatWindow : public aObject {
 public:
  static void* operator new(size_t size) noexcept { return newBlock(size, 0x4b0); }
  // MCX.EXE 2.99.7.2601 @ 0x00742060 ??_EaChatWindow@@UAEPAXI@Z (aChatWindow::`vector deleting destructor')
  ~aChatWindow() override = default;
  // MCX.EXE 2.99.7.2601 @ 0x00618590 ?init@aChatWindow@@UAEJJJJJPAD@Z (aChatWindow::init)
  int32_t init(int32_t x, int32_t y, int32_t w, int32_t h, const char* name = nullptr) override;
  // MCX.EXE 2.99.7.2601 @ 0x006186c0 ?destroy@aChatWindow@@UAEXXZ (aChatWindow::destroy)
  void destroy() override;
  // MCX.EXE 2.99.7.2601 @ 0x00618700 ?handleNetworkMessage@aChatWindow@@QAEXKPBX@Z (aChatWindow::handleNetworkMessage)
  void handleNetworkMessage(uint32_t from, const void* message);
  // MCX.EXE 2.99.7.2601 @ 0x00618730 ?processChatString@aChatWindow@@QAEXKPADJ@Z (aChatWindow::processChatString)
  void processChatString(uint32_t from, const char* text, int32_t kind);

  aChatInput* input = nullptr;  // +0x4ac
};

// MCX.EXE 2.99.7.2601 @ 0x00617d80 ?ScenarioChatCallback@@YAXPAVFIDPMessage@@PAX@Z (ScenarioChatCallback)
void ScenarioChatCallback(FIDPMessage* message, void* data);

void networkSendChat(uint32_t to, const char* text);
int32_t chatSmutiProcess(uint8_t* text, aPort* port, int32_t x, int32_t y);  // application->smuti.process 0x00728ed0
void chatScenarioChat(FIDPMessage* message);  // the body of 0x00617d80: Terrain::terrainTacticalMap->handleChatMessage
struct ChatHooks {
  void (*sendChat)(uint32_t to, const char* text) = networkSendChat;  // MultiPlayer::sendChat 0x00606690; a test seam
  int32_t (*smutiProcess)(uint8_t* text, aPort* port, int32_t x, int32_t y) = chatSmutiProcess;  // stands for SMUTI::process 0x00728ed0
  void (*scenarioChat)(FIDPMessage* message) = chatScenarioChat;  // stands for ScenarioChatCallback 0x00617d80
  void (*lineShown)(const char* line) = nullptr;  // test observer (MC1-350, docs/testing.md): each line the window draws
};
extern ChatHooks chatHooks;

extern const int32_t playerColor[6];  // 0x0078a7b4
extern const int16_t rOffset;         // 0x0078a7b0
