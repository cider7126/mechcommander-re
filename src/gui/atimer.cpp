#include "gui/atimer.h"

#include "Lib/Heap.h"
#include "Lib/aError.h"
#include "crt/ftol.h"
#include "crt/x87cmp.h"
#include "gui/aobject.h"
#include "gui/asystem.h"
#include "gui/display.h"
#include "gui/events.h"
#include "gui/mouse.h"

namespace {
// FIX (A): docs/fixes.md (aTimer).
aTimer* spareTimer = nullptr;
void* spareObject = nullptr;
int32_t spareId = 0;

struct MouseLock {
  MouseLock() {
    if (mouse.mouseThreadStarted != 0) mouseCritSec().lock();
  }
  ~MouseLock() {
    if (mouse.mouseThreadStarted != 0) mouseCritSec().unlock();
  }
};
}

// FIX (A): docs/fixes.md (new).
void* aTimerManager::operator new(size_t size) { return heapObjectNew(guiHeap, size, 0x4b8); }
void aTimerManager::operator delete(void* p) { heapObjectDelete(guiHeap, p); }

aTimer*& aTimerManager::slot(int32_t i) {
  if (i >= 0 && i < 99) return timers[i];
  if (i == 99) return reinterpret_cast<aTimer*&>(timersToWhack[0].object);
  spareTimer = nullptr;
  return spareTimer;
}

void*& aTimerManager::whackObject(int32_t k) {
  if (k >= 0 && k < 99) return timersToWhack[k].object;
  if (k == 99) return reinterpret_cast<void*&>(callback);
  spareObject = nullptr;
  return spareObject;
}

int32_t& aTimerManager::whackId(int32_t k) {
  if (k >= 0 && k < 99) return timersToWhack[k].id;
  if (k == 99) return locked;
  spareId = 0;
  return spareId;
}

// FIX (A): docs/fixes.md (aTimerManager::waitRemoval).
void aTimerManager::waitRemoval(void* object, int32_t id) {
  if (whackCount == 0 && count == 100) {
    heapObjectDelete(guiHeap, slot(99));
    slot(99) = nullptr;
    count = 99;
  }
  whackObject(whackCount) = object;
  whackId(whackCount) = id;
  ++whackCount;
}

aTimerManager::~aTimerManager() {
  for (int16_t i = 0; i < count; ++i) heapObjectDelete(guiHeap, slot(i));
}

int32_t aTimerManager::Init() {
  callback = new aCallback;
  if (!callback) return -1;
  callback->setExec(TimerCallback);
  return 0;
}

void aTimerManager::destroy() {
  while (count > 0) {
    heapObjectDelete(guiHeap, slot(count - 1));
    slot(count - 1) = nullptr;
    --count;
  }
  aCallback* c = callback;
  application->removeCallback(c);
  if (c) {
    c->destroy();
    freeCallback(c);
  }
  callback = nullptr;
}

int32_t aTimerManager::AddUniqueTimer(aObject* object, int16_t id, uint32_t interval, int32_t eventType,
                                      int32_t param, int32_t scenarioTimed) {
  for (int16_t i = 0; i < count; ++i) {
    const aTimer* t = slot(i);
    if (t && t->object == object && t->id == id && t->interval == interval && t->eventType == eventType &&
        t->param == param)
      return -1;
  }
  return AddTimer(object, id, interval, eventType, param, scenarioTimed);
}

int32_t aTimerManager::AddTimer(aObject* object, int16_t id, uint32_t interval, int32_t eventType, int32_t param,
                                int32_t scenarioTimed) {
  if (count > 99) return -1;
  slot(count) = static_cast<aTimer*>(heapObjectNew(guiHeap, sizeof(aTimer), 0x1c));
  const int32_t n = count;
  aTimer* t = slot(n);
  if (!t) return -1;
  if (n == 0) application->addCallback(callback);
  const uint32_t now = scenarioTimed == 0 ? display.tickCount() : uint32_t(crt_ftol(double(events.scenarioTime)));
  t->object = object;
  t->id = id;
  t->interval = interval;
  t->last = now;
  t->eventType = eventType;
  t->param = param;
  count = n + 1;
  t->scenarioTimed = scenarioTimed;
  return 0;
}

void aTimerManager::RemoveTimers(aObject* object) {
  for (int32_t i = 0; i < count; ++i) {
    aTimer* t = slot(i);
    if (object != t->object) continue;
    if (locked == 0 || t == except) {
      heapObjectDelete(guiHeap, t);
      const int32_t n = --count;
      for (int32_t j = i; j < n; ++j) slot(j) = slot(j + 1);
      --i;
      slot(count) = nullptr;
      if (count == 0) application->removeCallback(callback);
    } else {
      waitRemoval(object, -1);
    }
  }
}

void aTimerManager::RemoveTimer(aObject* object, int16_t id) {
  const int32_t n = count;
  int32_t i = 0;
  for (; i < n; ++i)
    if (slot(i)->id == id && slot(i)->object == object) break;
  if (i >= n) return;
  if (locked != 0 && slot(i) != except) {
    waitRemoval(object, id);
    return;
  }
  heapObjectDelete(guiHeap, slot(i));
  count = n - 1;
  for (; i < count; ++i) slot(i) = slot(i + 1);
  slot(count) = nullptr;
  if (count == 0) application->removeCallback(callback);
}

void aTimerManager::RemoveTimer(int32_t index) {
  if (index >= count) return;
  // FIX (A): docs/fixes.md (aTimerManager::RemoveTimer).
  if (index < 0) return;
  if (locked != 0 && slot(index) != except) {
    waitRemoval(nullptr, index);
    return;
  }
  heapObjectDelete(guiHeap, slot(index));
  const int32_t n = count;
  count = n - 1;
  for (; index < n - 1; ++index) slot(index) = slot(index + 1);
  slot(count) = nullptr;
  if (count == 0) application->removeCallback(callback);
}

aTimer* aTimerManager::GetTimer(int16_t index) {
  // FIX (A): docs/fixes.md (aTimerManager::GetTimer).
  if (index < 0) return nullptr;
  if (index < count) return slot(index);
  return nullptr;
}

bool aTimerManager::listed(const aTimer* timer) {
  for (int32_t i = 0; i < count; ++i)
    if (slot(i) == timer) return true;
  return false;
}

aTimer* aTimerManager::GetTimer(aObject* object, int16_t id) {
  int32_t i = 0;
  for (; i < count; ++i)
    if (slot(i)->id == id && slot(i)->object == object) break;
  if (i >= count) return nullptr;
  return slot(i);
}

void aTimerManager::UnlockTimers() {
  int32_t k = whackCount;
  locked = 0;
  while (k - 1 >= 0) {
    void* object = whackObject(k - 1);
    const int32_t id = whackId(k - 1);
    if (!object) {
      if (id != -1) {
        MouseLock lock;
        RemoveTimer(id);
      } else {
        Fatal(uint32_t(whackCount), " Illegal timersToWhack structure ", nullptr);
      }
    } else if (id == -1) {
      MouseLock lock;
      RemoveTimers(static_cast<aObject*>(object));
    } else {
      MouseLock lock;
      RemoveTimer(static_cast<aObject*>(object), int16_t(id));
    }
    --k;
    --whackCount;
  }
}

void TimerCallback() {
  const uint32_t now = display.tickCount();
  aTimerManager* m = application->timerManager;
  int32_t i = 0;
  int32_t n = m->count;
  if (n > 0) {
    do {
      aTimer* t = m->GetTimer(int16_t(i));
      if (t) {
        bool due;
        if (t->scenarioTimed != 0)
          due = x87Below(double(uint32_t(t->interval + t->last)), double(events.scenarioTime) * 1000.0);  // 0x00615956: C0
        else
          due = now > t->interval + t->last;
        if (due) {
          int32_t cx, cy;
          GetMessageCursorLoc(&cx, &cy);
          aEvent e;
          e.clear();
          e.x = cx;
          e.y = cy;
          if (t->eventType == 0) {
            e.wParam = uint32_t(int32_t(t->id));
            e.type = EVENT_TIMER;
            m = application->timerManager;
            m->LockTimersExcept(m->GetTimer(int16_t(i)));
            t->object->handleEvent(&e);
            application->timerManager->UnlockTimers();
            aTimerManager* after = application->timerManager;
            const int32_t left = after->count;
            if (n == left) {
              t->last = now;
            } else {
              // FIX (A): docs/fixes.md (TimerCallback).
              if (n - 1 != left && after->listed(t)) t->last = now;
              n = left;
            }
          } else {
            e.wParam = uint32_t(t->param);
            e.type = t->eventType;
            m = application->timerManager;
            m->LockTimersExcept(m->GetTimer(int16_t(i)));
            t->object->handleEvent(&e);
            application->timerManager->UnlockTimers();
            if (n == application->timerManager->count) {
              MouseLock lock;
              application->timerManager->RemoveTimer(i);
            } else {
              n = application->timerManager->count;
            }
          }
        }
      }
      ++i;
      m = application->timerManager;
    } while (i < m->count);
  }
}
