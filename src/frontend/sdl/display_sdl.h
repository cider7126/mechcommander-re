#pragma once
#include <cstdint>
#include <string>

namespace sdlfe {
void useSdlDisplay();
// UPGRADE (widescreen): docs/widescreen.md
void requestOutputShot(const std::string& path);
int32_t mouseFromWindow(float wx, float wy, int32_t* x, int32_t* y);

int16_t asyncKeyState(int32_t vk);
bool windowsKey(int32_t sdlScancode, uint8_t* vk, uint8_t* scan, bool* extended);
}
