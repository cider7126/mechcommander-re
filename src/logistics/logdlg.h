#pragma once
#include <cstddef>
#include <cstdint>

#include "logistics/loggen.h"
#include "logistics/lport.h"

// Stand-ins for functions of other stories; docs/logistics.md, L3. FIX (A): docs/fixes.md (LogDlgHooks).
// Logistics::darken 0x006fd090 on globalLogPtr with row 0 and g_logistic_dlgfade 0x00794740.
void logDialogDarken(lPort* port);

struct LogDlgHooks {
  void (*darken)(lPort* port) = logDialogDarken;  // stands for Logistics::darken 0x006fd090 (globalLogPtr, 0, g_logistic_dlgfade, port)
};
extern LogDlgHooks logDlgHooks;

extern int32_t purchaseUp;  // 0x008080cc: 1 while the up arrow is held, 0 for the down arrow

// vtable 0x007833e4
class LogDialogBox : public lObject {
 public:
  // lObject::operator new 0x00710d40 (0x4d8: never allocated alone)
  static void* operator new(size_t size) noexcept { return newBlock(size, 0x4d8); }
  // MCX.EXE 2.99.7.2601 @ 0x006f04b0 ??_ELogDialogBox@@UAEPAXI@Z (LogDialogBox::`scalar deleting destructor')
  ~LogDialogBox() override { LogDialogBox::destroy(); }

  // MCX.EXE 2.99.7.2601 @ 0x006df240 ?init@LogDialogBox@@QAEXJJJJ@Z (LogDialogBox::init)
  void init(int32_t atX, int32_t atY, int32_t w, int32_t h);
  // MCX.EXE 2.99.7.2601 @ 0x006df330 ?destroy@LogDialogBox@@UAEXXZ (LogDialogBox::destroy)
  void destroy() override;
  // MCX.EXE 2.99.7.2601 @ 0x006df3d0 ?drawBackground@LogDialogBox@@QAEXXZ (LogDialogBox::drawBackground)
  void drawBackground();
  // MCX.EXE 2.99.7.2601 @ 0x006df730 ?setTwoButton@LogDialogBox@@QAEXH@Z (LogDialogBox::setTwoButton)
  void setTwoButton(int32_t on) { twoButton = on; }
  // MCX.EXE 2.99.7.2601 @ 0x006df740 ?setSpinner@LogDialogBox@@QAEXH@Z (LogDialogBox::setSpinner)
  void setSpinner(int32_t on) { spinner = on; }
  // MCX.EXE 2.99.7.2601 @ 0x006df750 ?activate@LogDialogBox@@QAEXXZ (LogDialogBox::activate)
  void activate();
  // MCX.EXE 2.99.7.2601 @ 0x006df7c0 ?deactivate@LogDialogBox@@QAEXH@Z (LogDialogBox::deactivate)
  void deactivate(int32_t result);
  // MCX.EXE 2.99.7.2601 @ 0x006e0400 ?setCallback@LogDialogBox@@QAEXP6AXH@Z@Z (LogDialogBox::setCallback)
  void setCallback(void (*routine)(int32_t)) { callbackRoutine = routine; }
  // MCX.EXE 2.99.7.2601 @ 0x006e0410 ?setPort@LogDialogBox@@QAEXPAVlPort@@@Z (LogDialogBox::setPort)
  void setPort(lPort* port) { displayPort = port; }

  int32_t twoButton = 0;                   // +0x4bc
  int32_t spinner = 0;                     // +0x4c0
  int32_t field4c4 = 0;                    // +0x4c4
  void (*callbackRoutine)(int32_t) = nullptr;  // +0x4c8
  lPort* overlay = nullptr;                // +0x4cc
  lPort* backdrop = nullptr;               // +0x4d0
  int32_t redraw = 0;                      // +0x4d4
};

// vtable 0x00782b78
class PurchaseDlg : public LogDialogBox {
 public:
  static void* operator new(size_t size) noexcept { return newBlock(size, 0x4f4); }
  // MCX.EXE 2.99.7.2601 @ 0x006ef0e9 (inline in Logistics::init) PurchaseDlg::PurchaseDlg
  PurchaseDlg() {
    title = nullptr;
    text = nullptr;
  }
  // MCX.EXE 2.99.7.2601 @ 0x006f0460 ??_EPurchaseDlg@@UAEPAXI@Z (PurchaseDlg::`scalar deleting destructor')
  ~PurchaseDlg() override { PurchaseDlg::destroy(); }

  // MCX.EXE 2.99.7.2601 @ 0x006df800 ?init@PurchaseDlg@@QAEXJJJPAD0PAVlPort@@@Z (PurchaseDlg::init)
  void init(int32_t type, int32_t price, int32_t max, const char* titleText, const char* bodyText, lPort* port);
  // MCX.EXE 2.99.7.2601 @ 0x006df9a0 ?destroy@PurchaseDlg@@UAEXXZ (PurchaseDlg::destroy)
  void destroy() override;
  // MCX.EXE 2.99.7.2601 @ 0x006df9f0 ?handleEvent@PurchaseDlg@@UAEXPAVaEvent@@@Z (PurchaseDlg::handleEvent)
  void handleEvent(aEvent* event) override;
  // MCX.EXE 2.99.7.2601 @ 0x006dfef0 ?drawBackground@PurchaseDlg@@QAEXXZ (PurchaseDlg::drawBackground)
  void drawBackground();
  // MCX.EXE 2.99.7.2601 @ 0x006e0330 ?activate@PurchaseDlg@@QAEXXZ (PurchaseDlg::activate)
  void activate();
  // MCX.EXE 2.99.7.2601 @ 0x006e03a0 ?deactivate@PurchaseDlg@@QAEXH@Z (PurchaseDlg::deactivate)
  void deactivate(int32_t result);
  // MCX.EXE 2.99.7.2601 @ 0x006e03f0 ?setCallback@PurchaseDlg@@QAEXP6AXHJ@Z@Z (PurchaseDlg::setCallback)
  void setCallback(void (*routine)(int32_t, int32_t)) { purchaseCallback = routine; }

  int32_t maxAmount = 0;     // +0x4d8
  int32_t type = 0;          // +0x4dc
  int32_t amount = 0;        // +0x4e0
  char* title = nullptr;     // +0x4e4
  char* text = nullptr;      // +0x4e8
  void (*purchaseCallback)(int32_t, int32_t) = nullptr;  // +0x4ec
  int32_t price = 0;         // +0x4f0
};

// vtable 0x007815a8
class lDialogButton : public lButton {
 public:
  static void* operator new(size_t size) noexcept { return newBlock(size, 0x4ec); }
  // MCX.EXE 2.99.7.2601 @ 0x006e0700 ??_ElDialogButton@@UAEPAXI@Z (lDialogButton::`scalar deleting destructor')
  ~lDialogButton() override = default;
  // MCX.EXE 2.99.7.2601 @ 0x006e0e20 ?init@lDialogButton@@UAEJJJJJPAD@Z (lDialogButton::init)
  int32_t init(int32_t atX, int32_t atY, int32_t w, int32_t h, const char* name = nullptr) override;
  // MCX.EXE 2.99.7.2601 @ 0x006e0e50 ?draw@lDialogButton@@UAEXXZ (lDialogButton::draw)
  void draw() override;
  // MCX.EXE 2.99.7.2601 @ 0x006e0f30 ?handleEvent@lDialogButton@@UAEXPAVaEvent@@@Z (lDialogButton::handleEvent)
  void handleEvent(aEvent* event) override;

  int32_t held = 0;    // +0x4e4
  int32_t result = 0;  // +0x4e8
};

// vtable 0x00782a44
class ReusableDialog : public lObject {
 public:
  static void* operator new(size_t size) noexcept { return newBlock(size, 0x4ec); }
  // MCX.EXE 2.99.7.2601 @ 0x006ef144 (inline in Logistics::init; also 0x006ef1ca) ReusableDialog::ReusableDialog
  ReusableDialog() = default;
  // MCX.EXE 2.99.7.2601 @ 0x006f0420 ??_EReusableDialog@@UAEPAXI@Z (ReusableDialog::`scalar deleting destructor')
  ~ReusableDialog() override { ReusableDialog::destroy(); }

  // MCX.EXE 2.99.7.2601 @ 0x006e0420 ?init@ReusableDialog@@UAEJJJJJPAD@Z (ReusableDialog::init)
  int32_t init(int32_t atX, int32_t atY, int32_t w, int32_t h, const char* name = nullptr) override;
  // MCX.EXE 2.99.7.2601 @ 0x006e0790 ?destroy@ReusableDialog@@UAEXXZ (ReusableDialog::destroy)
  void destroy() override;
  // MCX.EXE 2.99.7.2601 @ 0x006e0880 ?draw@ReusableDialog@@UAEXXZ (ReusableDialog::draw)
  void draw() override;
  // MCX.EXE 2.99.7.2601 @ 0x006e0a70 ?handleEvent@ReusableDialog@@UAEXPAVaEvent@@@Z (ReusableDialog::handleEvent)
  void handleEvent(aEvent* event) override;
  // MCX.EXE 2.99.7.2601 @ 0x006e0b20 ?activate@ReusableDialog@@QAEXXZ (ReusableDialog::activate)
  void activate();
  // MCX.EXE 2.99.7.2601 @ 0x006e0ba0 ?deactivate@ReusableDialog@@QAEXJ@Z (ReusableDialog::deactivate)
  void deactivate(int32_t result);
  // MCX.EXE 2.99.7.2601 @ 0x006e0c50 ?setText@ReusableDialog@@QAEXPAD@Z (ReusableDialog::setText)
  void setText(const char* newText);
  // MCX.EXE 2.99.7.2601 @ 0x006e0d90 ?setTwoButton@ReusableDialog@@QAEXH@Z (ReusableDialog::setTwoButton)
  void setTwoButton(int32_t on);

  int32_t twoButton = 0;                       // +0x4bc
  int32_t middleRows = 0;                      // +0x4c0
  char* text = nullptr;                        // +0x4c4
  void (*callbackRoutine)(int32_t) = nullptr;  // +0x4c8
  int32_t timeout = 0;                         // +0x4cc
  int32_t timeoutResult = 0;                   // +0x4d0
  int32_t keepCallback = 0;                    // +0x4d4
  lDialogButton* button1 = nullptr;            // +0x4d8
  lDialogButton* button2 = nullptr;            // +0x4dc
  lPort* top = nullptr;                        // +0x4e0
  lPort* middle = nullptr;                     // +0x4e4
  lPort* bottom = nullptr;                     // +0x4e8
};

// vtable 0x00782910
class RefitDialog : public ReusableDialog {
 public:
  static void* operator new(size_t size) noexcept { return newBlock(size, 0x4f4); }
  // MCX.EXE 2.99.7.2601 @ 0x006ef250 (inline in Logistics::init) RefitDialog::RefitDialog
  RefitDialog() = default;
  // MCX.EXE 2.99.7.2601 @ 0x006f0560 ??_ERefitDialog@@UAEPAXI@Z (RefitDialog::`scalar deleting destructor')
  ~RefitDialog() override = default;
  // MCX.EXE 2.99.7.2601 @ 0x006e13d0 ?init@RefitDialog@@UAEJJJJJPAD@Z (RefitDialog::init)
  int32_t init(int32_t atX, int32_t atY, int32_t w, int32_t h, const char* name = nullptr) override;
  // MCX.EXE 2.99.7.2601 @ 0x006e1100 ?draw@RefitDialog@@UAEXXZ (RefitDialog::draw)
  void draw() override;
  // MCX.EXE 2.99.7.2601 @ 0x006e0fd0 ?setText@RefitDialog@@QAEXPAD@Z (RefitDialog::setText)
  void setText(const char* newText);
  // MCX.EXE 2.99.7.2601 @ 0x006e12f0 ?wrapText@RefitDialog@@QAEJPADJ@Z (RefitDialog::wrapText)
  int32_t wrapText(char* line, int32_t y);

  int32_t lineCount = 0;   // +0x4ec
  int32_t drawn = 0;       // +0x4f0
};

// MCX.EXE 2.99.7.2601 @ 0x0072a310 (Mission::init's lobby-failed dialog, to 0x0072a3c7), on Logistics +0x18a8
void logLobbyFailedDialog(ReusableDialog* dialog, const char* text);
