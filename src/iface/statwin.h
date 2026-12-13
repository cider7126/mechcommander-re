#pragma once
#include "gui/awindow.h"

// InfoWindow: 0x4c8 bytes
class InfoWindow : public aTitleWindow {
 public:
  static void* operator new(size_t size) noexcept { return newBlock(size, 0x4c8); }
  ~InfoWindow() override = default;
  using aTitleWindow::init;
  // MCX.EXE 2.99.7.2601 @ 0x00694d00 ?init@InfoWindow@@QAEJJJJJJ@Z (InfoWindow::init)
  int32_t init(int32_t x, int32_t y, int32_t w, int32_t h, int32_t forPart);
  // MCX.EXE 2.99.7.2601 @ 0x00694d80 ?display@InfoWindow@@UAEXXZ (InfoWindow::display)
  void display() override;

  int32_t partId = 0;     // +0x4c0 the object it describes
  uint32_t lastTick = 0;  // +0x4c4 when it last drew
};

// MCX.EXE 2.99.7.2601 @ 0x00694de0 ?DrawMechInfo@@YAXPAVaObject@@@Z (DrawMechInfo): an InfoWindow's paint routine.
// Never called; preserved.
void DrawMechInfo(aObject* object);
