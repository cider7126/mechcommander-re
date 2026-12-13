#pragma once
// UPGRADE (widescreen): docs/widescreen.md
#include <cstdint>

#include "Camera/camera.h"
#include "Camera/camlist.h"
#include "upgrades/widescreen/widescreen.h"

namespace upgrades::widescreen {

template <class Test>
int32_t originalView(Test test) {
  Camera* const camera = cameraList != nullptr ? cameraList->findCameraFromIDNumber(1) : nullptr;
  if (camera == nullptr) return test();
  const float width = camera->width, height = camera->height;
  const float halfWidth = camera->halfWidth, halfHeight = camera->halfHeight;
  camera->width = 640.0f, camera->height = 480.0f, camera->halfWidth = 320.0f, camera->halfHeight = 240.0f;
  const int32_t answer = test();
  camera->width = width, camera->height = height, camera->halfWidth = halfWidth, camera->halfHeight = halfHeight;
  return answer;
}

int32_t ownRollDice(int32_t percent);
int32_t ownRandomNumber(int32_t range);

}  // namespace upgrades::widescreen
