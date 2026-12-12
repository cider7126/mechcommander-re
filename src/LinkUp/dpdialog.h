#pragma once
// FIX (A): docs/fixes.md (dpdialog).
#include <cstdint>

#include "win32stub.h"

class SessionManager;

extern SessionManager* dialogManager;  // 0x0080a410
extern int32_t dialog_x80a414;        // 0x0080a414

// MCX.EXE 2.99.7.2601 @ 0x0074a0b0 ?ConnectUsingDialog@@YAJPAUHINSTANCE__@@@Z (ConnectUsingDialog): never called; preserved.
int32_t ConnectUsingDialog(void* instance);
// MCX.EXE 2.99.7.2601 @ 0x0074a0f0 ?ConnectWndProc@@YGHPAUHWND__@@IIJ@Z (ConnectWndProc)
intptr_t WINSTUB_STDCALL ConnectWndProc(winstub::HWND window, winstub::UINT message, winstub::WPARAM wParam,
                                        winstub::LPARAM lParam);
// MCX.EXE 2.99.7.2601 @ 0x0074a3e0 ?ConnectToSelectedService@@YAJPAUHWND__@@@Z (ConnectToSelectedService): never called;
// preserved.
int32_t ConnectToSelectedService(winstub::HWND window);
// MCX.EXE 2.99.7.2601 @ 0x0074a400 ?EnableDlgButton@@YAXPAUHWND__@@HH@Z (EnableDlgButton)
void EnableDlgButton(winstub::HWND window, int32_t id, int32_t enable);
