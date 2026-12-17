#pragma once
#include <cstdint>
#include <string>

namespace sdlfe {
void useSdlDisplay();
// UPGRADE (widescreen): docs/widescreen.md
void requestOutputShot(const std::string& path);
void requestOutputSurface(int32_t w, int32_t h);  // UPGRADE (pixel filter): docs/pixel-filter.md
int32_t mouseFromWindow(float wx, float wy, int32_t* x, int32_t* y);

int16_t asyncKeyState(int32_t vk);
// FIX (A): docs/fixes.md (display: the pointer and the present queue).
bool pointerHiddenOverGame();
// UPGRADE (screen): docs/screen.md
bool pointerHeldToScreen();
// UPGRADE (hardware cursor): docs/hardware-cursor.md
bool hardwareCursorShown();
bool windowsKey(int32_t sdlScancode, uint8_t* vk, uint8_t* scan, bool* extended);
}
