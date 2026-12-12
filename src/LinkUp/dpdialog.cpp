#include "LinkUp/dpdialog.h"

#include "LinkUp/session.h"
#include "LinkUp/sessionmanager.h"
#include "gui/events.h"
#include "network/multplyr.h"

SessionManager* dialogManager = nullptr;  // 0x0080a410
int32_t dialog_x80a414 = 0;              // 0x0080a414

// MCX.EXE 2.99.7.2601 @ 0x0074a0b0 ?ConnectUsingDialog@@YAJPAUHINSTANCE__@@@Z (ConnectUsingDialog): never called; preserved.
int32_t ConnectUsingDialog(void* instance) {
  dialogManager = SessionManager::GetGlobalPointer(nullptr);
  // FIX (A): docs/fixes.md (dpdialog): DialogBoxParamA 0x0074a0cc, dialog 0xc9.
  if (winstub::DialogBoxParamA(instance, reinterpret_cast<const char*>(uintptr_t(0xc9)), nullptr, ConnectWndProc, 0) == 0)
    return static_cast<int32_t>(0x88770118u);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0074a0f0 ?ConnectWndProc@@YGHPAUHWND__@@IIJ@Z (ConnectWndProc)
intptr_t WINSTUB_STDCALL ConnectWndProc(winstub::HWND window, winstub::UINT message, winstub::WPARAM wParam,
                                        winstub::LPARAM) {
  auto* player = static_cast<MultiPlayer*>(events.MPlayer);
  if (message == 0x110) {
    FLinkedList<FIDPNetworkProtocol>* list = dialogManager->GetConnections();
    list->Head();
    for (int32_t i = 0; i < list->Size(); ++i) {
      FIDPNetworkProtocol* protocol = list->ReadAndNext();
      const winstub::LRESULT at = winstub::SendDlgItemMessageA(
          window, 0x3ec, 0x180, 0, reinterpret_cast<winstub::LPARAM>(protocol->GetShortName()));
      if (int32_t(at) > -1)
        winstub::SendDlgItemMessageA(window, 0x3ec, 0x19a, winstub::WPARAM(at), protocol->GetProtocolType());
    }
    EnableDlgButton(window, 0x3ee, 0);
    EnableDlgButton(window, 0x3f1, 0);
  } else if (message == 0x111) {
    const uint32_t id = uint32_t(wParam) & 0xffff;
    if (id < 0x3ef) {
      if (id == 0x3ee) {
        if (player->createSession(nullptr, nullptr, 6) < 0)
          winstub::MessageBoxA(nullptr, "Not able to host session", "Connection Error", 0x10);
        else
          winstub::EndDialog(window, 1);
      } else if (id == 2) {
        winstub::EndDialog(window, 0);
      } else if (id == 0x3ec && (uint32_t(wParam) >> 16) == 1) {
        if (int32_t(winstub::SendDlgItemMessageA(window, 0x3ec, 0x188, 0, 0)) < 0) {
          EnableDlgButton(window, 0x3ee, 0);
          EnableDlgButton(window, 0x3f1, 0);
        } else if (player->isServer == 0) {
          EnableDlgButton(window, 0x3f1, 1);
        } else {
          EnableDlgButton(window, 0x3ee, 1);
        }
      }
    } else if (id == 0x3f1) {
      if (player->joinSession(nullptr, nullptr) < 0) {
        if (dialog_x80a414 == 0) {
          winstub::MessageBoxA(nullptr, "There is no session available for the selected protocol",
                               "Connection Error", 0x10);
        } else if (winstub::MessageBoxA(nullptr, "Join the game?", "Connection Error", 0x21) == 1 &&
                   player->joinSession(nullptr, nullptr) > -1) {
          winstub::EndDialog(window, 1);
        }
      } else {
        winstub::EndDialog(window, 1);
      }
    }
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0074a3e0 ?ConnectToSelectedService@@YAJPAUHWND__@@@Z (ConnectToSelectedService): never called;
// preserved.
int32_t ConnectToSelectedService(winstub::HWND) {
  dialogManager->SetCurrentConnection(2);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0074a400 ?EnableDlgButton@@YAXPAUHWND__@@HH@Z (EnableDlgButton)
void EnableDlgButton(winstub::HWND window, int32_t id, int32_t enable) {
  winstub::EnableWindow(winstub::GetDlgItem(window, id), enable);
}
