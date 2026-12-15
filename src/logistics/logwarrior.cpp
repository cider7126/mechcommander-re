#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "Lib/Cident.h"
#include "crt/x87cmp.h"
#include "Lib/File.h"
#include "Lib/Heap.h"
#include "Lib/Inifile.h"
#include "Lib/Packet.h"
#include "Lib/aError.h"
#include "crt/ftol.h"
#include "crt/splitpath.h"
#include "gui/asystem.h"
#include "logistics/invblock.h"
#include "logistics/loggen.h"
#include "logistics/logistics.h"
#include "logistics/misslog.h"
#include "main.h"
#include "Object/objtype.h"
#include "Object/warrior.h"
#include "mission/scenario.h"

LogWarriorHooks logWarriorHooks;

namespace {
char* copyText(const char* text) {
  const size_t length = std::strlen(text) + 1;
  char* copy = static_cast<char*>(logisticsHeap->malloc(uint32_t(length)));
  std::memcpy(copy, text, length);
  return copy;
}

void freeText(char*& text) {
  if (text != nullptr) {
    logisticsHeap->free(text);
    text = nullptr;
  }
}

int32_t compareBytes(const char* a, const char* b) {
  const auto* x = reinterpret_cast<const uint8_t*>(a);
  const auto* y = reinterpret_cast<const uint8_t*>(b);
  for (;; ++x, ++y) {
    if (*x != *y) return *x < *y ? -1 : 1;
    if (*x == 0) return 0;
  }
}

LogWarrior* nodeAt(LogWarrior* head, int32_t index) {
  for (; 0 < index; --index) head = head->next;
  return head;
}

// FIX (A): docs/fixes.md (LogWarrior)
struct Slot {
  size_t offset;
  size_t at;
  size_t size;
};
#define SLOT(field, original) {offsetof(LogWarrior, field), original, sizeof(LogWarrior::field)}
const Slot slots[] = {
    SLOT(fileName, 0x00),   SLOT(size, 0x10),         SLOT(id, 0x18),         SLOT(paintScheme, 0x30),
    SLOT(rank, 0x34),       SLOT(nameIndex, 0x38),    SLOT(descIndex, 0x3c),  SLOT(field44, 0x44),
    SLOT(personality, 0x48), SLOT(skills, 0x4c),      SLOT(skillPoints, 0x58), SLOT(mechClass, 0x68),
    SLOT(mechType, 0x69),   SLOT(weaponClass, 0x6a),  SLOT(weaponTypes, 0x6b), SLOT(wounds, 0x70),
    SLOT(health, 0x74),     SLOT(status, 0x78),       SLOT(field7c, 0x7c),    SLOT(field80, 0x80),
    SLOT(field84, 0x84),    SLOT(field88, 0x88),      SLOT(assigned, 0x8c),   SLOT(deployed, 0x90),
    SLOT(sold, 0x94),       SLOT(notMineYet, 0x98),   SLOT(ejected, 0x9c),
};
#undef SLOT

void unpackWarrior(LogWarrior* warrior, const uint8_t* raw) {
  for (const Slot& s : slots) std::memcpy(reinterpret_cast<uint8_t*>(warrior) + s.offset, raw + s.at, s.size);
}

void packWarrior(const LogWarrior* warrior, uint8_t* raw) {
  std::memset(raw, 0, 300);
  for (const Slot& s : slots) std::memcpy(raw + s.at, reinterpret_cast<const uint8_t*>(warrior) + s.offset, s.size);
}

char* readBinaryText(FitIniFile* file) {
  char text[256];
  uint32_t length = 0;
  do {
    text[length] = char(file->readByte());
    if (text[length] == 0) break;
    ++length;
  } while (int32_t(length) < 0x100);
  // FIX (A): docs/fixes.md (LogWarrior)
  text[length < 0xff ? length : 0xff] = 0;
  return copyText(text);
}
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x006fd290 ?calcRank@LogWarrior@@QAEXXZ
void LogWarrior::calcRank() {
  float weighted = 0.0f;
  float total = 0.0f;
  for (int32_t i = 0; i < 4; ++i) {
    weighted = float(double(float(int32_t(skills[i]))) * double(SkillWeightings[i]) + double(weighted));
    total = float(double(total) + double(SkillWeightings[i]));
  }
  for (int32_t i = 0; i < 4; ++i) {
    if (x87Below(double(float(double(weighted) / double(total))), double(WarriorRankScale[i]))) {  // 0x6fd2da
      rank = i;
      return;
    }
  }
}

// MCX.EXE 2.99.7.2601 @ 0x006fd300 ?loadDescription@LogWarrior@@QAEXJ@Z
void LogWarrior::loadDescription(int32_t index) {
  if (-1 < index && description == nullptr) {
    auto* file = new FitIniFile;
    char buffer[1024];
    std::snprintf(buffer, sizeof buffer, "%s%s", objectPath, objectDesc);
    uint32_t result = uint32_t(file->open(buffer, READ, 0x32));
    Assert(result == 0, result, "Could not open description file", nullptr);
    std::snprintf(buffer, sizeof buffer, "Desc%d", descIndex);
    if (file->seekBlock(buffer) == 0) {
      result = uint32_t(file->readIdString("DescString", buffer, 0x3ff));
      Assert(result == 0 || result == 0xfada0003, result, "Could not read description string", nullptr);
      const size_t length = std::strlen(buffer);
      char* text = static_cast<char*>(logisticsHeap->malloc(uint32_t(length + 5)));
      description = text;
      std::snprintf(text, length + 5, "%%fc4%s", buffer);
      text[length + 4] = 0;
    }
    delete file;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x006e8fd0 ?destroy@LogWarriorList@@QAEXXZ
void LogWarriorList::destroy() {
  while (count != 0) removeWarriorAtIndex(0);
  head = nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x006e9000 ?addWarrior@LogWarriorList@@QAEJPADH@Z
int32_t LogWarriorList::addWarrior(const char* name, int32_t sorted) {
  FitIniFile file;
  FullPathFileName path;
  path.init(warriorPath, name, ".fit");
  const uint32_t result = uint32_t(file.open(path.fullName, READ, 0x32));
  Assert(result == 0, result, " could not open scenario file ", nullptr);
  return addWarrior(&file, sorted);
}

// MCX.EXE 2.99.7.2601 @ 0x006e9080 ?replaceWarrior@LogWarriorList@@QAEJPAVPacketFile@@J@Z
int32_t LogWarriorList::replaceWarrior(PacketFile* packets, int32_t packet) {
  FitIniFile file;
  int32_t result = packets->seekPacket(packet);
  Assert(result == 0, 0, " Unable to find warrior file ", nullptr);
  const uint32_t size = uint32_t(packets->getPacketSize());
  result = file.open(packets, size, 0x32);
  Assert(result == 0, 0, " Unable to open warrior file ", nullptr);
  uint32_t found = uint32_t(file.seekBlock("General"));
  Assert(found == 0, found, " Bad Saved pilot file ", nullptr);
  char callsign[256];
  found = uint32_t(file.readIdString("Callsign", callsign, 0xff));
  Assert(found == 0, found, " Could not find CallSign in General Block ", nullptr);
  LogWarrior* warrior = head;
  for (;; warrior = warrior->next) {
    if (warrior == nullptr) return 5;
    if (compareBytes(warrior->callsign, callsign) == 0) break;
  }
  warrior->id = logFields.warriorIdCounter++;
  if (file.readIdBoolean("Assigned", warrior->assigned) != 0) warrior->assigned = 0;
  if (file.readIdBoolean("Sold", warrior->sold) != 0) warrior->sold = 0;
  if (file.readIdBoolean("NotMineYet", warrior->notMineYet) != 0) warrior->notMineYet = 0;
  if (file.readIdBoolean("Ejected", warrior->ejected) != 0) warrior->ejected = 0;
  result = file.seekBlock("PersonalityTraits");
  Assert(result == 0, 0, " Could not find PersonalityTraits Block ", nullptr);
  found = uint32_t(file.readIdChar("Professionalism", reinterpret_cast<char&>(warrior->personality[0])));
  Assert(found == 0, found, " Could not find professionalism in PersonalityTraits Block ", nullptr);
  found = uint32_t(file.readIdChar("Decorum", reinterpret_cast<char&>(warrior->personality[1])));
  Assert(found == 0, found, " Could not find decorum in PersonalityTraits Block ", nullptr);
  found = uint32_t(file.readIdChar("Aggressiveness", reinterpret_cast<char&>(warrior->personality[2])));
  Assert(found == 0, found, " Could not find aggressiveness in PersonalityTraits Block ", nullptr);
  found = uint32_t(file.readIdChar("Courage", reinterpret_cast<char&>(warrior->personality[3])));
  Assert(found == 0, found, " Could not find courage in PersonalityTraits Block ", nullptr);
  result = file.seekBlock("Skills");
  Assert(result == 0, 0, " Could not find Skills Block ", nullptr);
  static const char* const skillNames[4] = {"Piloting", "Jumping", "Sensors", "Gunnery"};
  static const char* const skillMessages[4] = {" Could not find Piloting in Skills Block ", " Could not find Jumping in Skills Block ",
                                               " Could not find Sensors in Skills Block ", " Could not find Gunnery in Skills Block "};
  for (int32_t i = 0; i < 4; ++i) {
    found = uint32_t(file.readIdChar(skillNames[i], reinterpret_cast<char&>(warrior->skills[i])));
    Assert(found == 0, found, skillMessages[i], nullptr);
  }
  for (int32_t group = 1; group < 3; ++group) {
    if (file.seekBlock(group == 1 ? "OriginalSkills" : "StartingSkills") == 0) {
      for (int32_t i = 0; i < 4; ++i)
        if (file.readIdChar(skillNames[i], reinterpret_cast<char&>(warrior->skills[group * 4 + i])) != 0)
          warrior->skills[group * 4 + i] = warrior->skills[i];
    } else {
      for (int32_t i = 0; i < 4; ++i) warrior->skills[group * 4 + i] = warrior->skills[i];
    }
  }
  if (file.seekBlock("SkillPoints") == 0) {
    for (int32_t i = 0; i < 4; ++i)
      if (file.readIdFloat(skillNames[i], warrior->skillPoints[i]) != 0) warrior->skillPoints[i] = 0.0f;
  } else {
    for (int32_t i = 0; i < 4; ++i) warrior->skillPoints[i] = 0.0f;
  }
  warrior->calcRank();
  warrior->deployed = 0;
  result = file.seekBlock("Status");
  Assert(result == 0, 0, " Could not find Status Block ", nullptr);
  char wounds;
  found = uint32_t(file.readIdChar("Wounds", wounds));
  Assert(found == 0, found, " Could not find Wounds in Skills Block ", nullptr);
  warrior->wounds = float(int32_t(wounds));
  warrior->health = float(6.0 - double(float(int32_t(wounds))));
  if (!(double(warrior->health) > 0.0)) {  // 0x6e95e5
    warrior->status = 4;
    warrior->sold = 1;
    warrior->health = 0.0f;
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006e9620 ?addWarrior@LogWarriorList@@QAEJPAVPacketFile@@JH@Z
int32_t LogWarriorList::addWarrior(PacketFile* packets, int32_t packet, int32_t sorted) {
  FitIniFile file;
  const int32_t result = packets->seekPacket(packet);
  Assert(result == 0, 0, " Unable to find warrior file ", nullptr);
  const uint32_t size = uint32_t(packets->getPacketSize());
  Assert(file.open(packets, size, 0x32) == 0, 0, " Unable to open warrior file ", nullptr);
  return addWarrior(&file, sorted);
}

// MCX.EXE 2.99.7.2601 @ 0x006e96b0 ?addWarrior@LogWarriorList@@QAEJPAVFitIniFile@@H@Z
int32_t LogWarriorList::addWarrior(FitIniFile* file, int32_t sorted) {
  auto* warrior = static_cast<LogWarrior*>(heapObjectNew(logisticsHeap, sizeof(LogWarrior), 300));
  Assert(warrior != nullptr, 0, "Not enough memory for LogWarrior", nullptr);
  // FIX (A): docs/fixes.md (LogWarrior)
  std::memset(static_cast<void*>(warrior), 0, sizeof(LogWarrior));
  warrior->field44 = 0;
  warrior->id = logFields.warriorIdCounter++;
  warrior->nameIndex = 0;
  if (file->seekBlock("General") != 0) {
    // 0x006e9a69 (saved pilots; never called; preserved)
    file->seek(0, 0);
    int32_t left = file->readLong();
    if (left < 1) return 0;
    for (;;) {
      uint8_t raw[300];
      file->read(raw, 300);
      unpackWarrior(warrior, raw);
      warrior->name = readBinaryText(file);
      Assert(warrior->name != nullptr, 0, "Not enough memory for LogWarrior", nullptr);
      warrior->callsign = readBinaryText(file);
      Assert(warrior->callsign != nullptr, 0, "Not enough memory for LogWarrior", nullptr);
      warrior->picture = readBinaryText(file);
      Assert(warrior->picture != nullptr, 0, "Not enough memory for LogWarrior", nullptr);
      warrior->video = readBinaryText(file);
      Assert(warrior->video != nullptr, 0, "Not enough memory for LogWarrior", nullptr);
      warrior->audio = readBinaryText(file);
      Assert(warrior->audio != nullptr, 0, "Not enough memory for LogWarrior", nullptr);
      warrior->brain = readBinaryText(file);
      Assert(warrior->brain != nullptr, 0, "Not enough memory for LogWarrior", nullptr);
      if (--left == 0) return 0;
    }
  }
  char name[256];
  char callsign[256];
  char brain[256];
  char picture[256];
  char video[256];
  char audio[256];
  uint32_t found = uint32_t(file->readIdString("Name", name, 0xff));
  Assert(found == 0, found, " Could not find Name in General Block ", nullptr);
  found = uint32_t(file->readIdLong("NameIndex", warrior->nameIndex));
  Assert(found == 0, found, " Could not find NameIndex in Pilot General Block ", nullptr);
  found = uint32_t(file->readIdString("Callsign", callsign, 0xff));
  Assert(found == 0, found, " Could not find NameIndex in Pilot General Block ", nullptr);
  found = uint32_t(file->readIdString("Picture", picture, 0xff));
  Assert(found == 0, found, " Could not find Picture in Pilot General Block ", nullptr);
  found = uint32_t(file->readIdString("pilotVideo", video, 0xff));
  Assert(found == 0, found, " Could not find Pilotvideo in Pilot General Block ", nullptr);
  found = uint32_t(file->readIdString("pilotAudio", audio, 0xff));
  Assert(found == 0, found, " Could not find Pilotaudio in Pilot General Block ", nullptr);
  found = uint32_t(file->readIdString("Brain", brain, 0xff));
  Assert(found == 0, found, " Could not find Brain in Pilot General Block ", nullptr);
  warrior->size = int32_t(std::strlen(brain) + 1 + std::strlen(audio) + 1 + std::strlen(video) + 1 + std::strlen(picture) + 1 +
                          std::strlen(callsign) + 1 + std::strlen(name) + 1 + 300);
  warrior->name = copyText(name);
  Assert(warrior->name != nullptr, 0, "Not enough memory for LogWarrior name", nullptr);
  warrior->callsign = copyText(callsign);
  Assert(warrior->callsign != nullptr, 0, "Not enough memory for LogWarrior callsign", nullptr);
  warrior->picture = copyText(picture);
  Assert(warrior->picture != nullptr, 0, "Not enough memory for LogWarrior photoFile", nullptr);
  warrior->video = copyText(video);
  Assert(warrior->video != nullptr, 0, "Not enough memory for LogWarrior videoFile", nullptr);
  warrior->audio = copyText(audio);
  Assert(warrior->audio != nullptr, 0, "Not enough memory for LogWarrior audioFile", nullptr);
  warrior->brain = copyText(brain);
  Assert(warrior->brain != nullptr, 0, "Not enough memory for LogWarrior brainFile", nullptr);
  warrior->description = nullptr;
  warrior->descIndex = -1;
  file->readIdLong("DescIndex", warrior->descIndex);
  warrior->loadDescription(warrior->descIndex);
  found = uint32_t(file->readIdLong("paintScheme", warrior->paintScheme));
  Assert(found == 0, found, " Could not find paintScheme in General Block ", nullptr);
  if (file->readIdBoolean("Assigned", warrior->assigned) != 0) warrior->assigned = 0;
  if (file->readIdBoolean("Sold", warrior->sold) != 0) warrior->sold = 0;
  if (file->readIdBoolean("NotMineYet", warrior->notMineYet) != 0) warrior->notMineYet = 0;
  if (file->readIdBoolean("Ejected", warrior->ejected) != 0) warrior->ejected = 0;
  int32_t result = file->seekBlock("PersonalityTraits");
  Assert(result == 0, 0, " Could not find PersonalityTraits Block ", nullptr);
  found = uint32_t(file->readIdChar("Professionalism", reinterpret_cast<char&>(warrior->personality[0])));
  Assert(found == 0, found, " Could not find professionalism in PersonalityTraits Block ", nullptr);
  found = uint32_t(file->readIdChar("Decorum", reinterpret_cast<char&>(warrior->personality[1])));
  Assert(found == 0, found, " Could not find decorum in PersonalityTraits Block ", nullptr);
  found = uint32_t(file->readIdChar("Aggressiveness", reinterpret_cast<char&>(warrior->personality[2])));
  Assert(found == 0, found, " Could not find aggressiveness in PersonalityTraits Block ", nullptr);
  found = uint32_t(file->readIdChar("Courage", reinterpret_cast<char&>(warrior->personality[3])));
  Assert(found == 0, found, " Could not find courage in PersonalityTraits Block ", nullptr);
  result = file->seekBlock("Skills");
  Assert(result == 0, 0, " Could not find Skills Block ", nullptr);
  static const char* const skillNames[4] = {"Piloting", "Jumping", "Sensors", "Gunnery"};
  static const char* const skillMessages[4] = {" Could not find Piloting in Skills Block ", " Could not find Jumping in Skills Block ",
                                               " Could not find Sensors in Skills Block ", " Could not find Gunnery in Skills Block "};
  for (int32_t i = 0; i < 4; ++i) {
    found = uint32_t(file->readIdChar(skillNames[i], reinterpret_cast<char&>(warrior->skills[i])));
    Assert(found == 0, found, skillMessages[i], nullptr);
  }
  for (int32_t group = 1; group < 3; ++group) {
    if (file->seekBlock(group == 1 ? "OriginalSkills" : "StartingSkills") == 0) {
      for (int32_t i = 0; i < 4; ++i)
        if (file->readIdChar(skillNames[i], reinterpret_cast<char&>(warrior->skills[group * 4 + i])) != 0)
          warrior->skills[group * 4 + i] = warrior->skills[i];
    } else {
      for (int32_t i = 0; i < 4; ++i) warrior->skills[group * 4 + i] = warrior->skills[i];
    }
  }
  if (file->seekBlock("SkillPoints") == 0) {
    for (int32_t i = 0; i < 4; ++i)
      if (file->readIdFloat(skillNames[i], warrior->skillPoints[i]) != 0) warrior->skillPoints[i] = 0.0f;
  } else {
    for (int32_t i = 0; i < 4; ++i) warrior->skillPoints[i] = 0.0f;
  }
  warrior->calcRank();
  if (file->seekBlock("Affinities") == 0) {
    found = uint32_t(file->readIdChar("MechClass", reinterpret_cast<char&>(warrior->mechClass)));
    Assert(found == 0, found, " Could not find MechClass in Affinities Block ", nullptr);
    found = uint32_t(file->readIdChar("MechType", reinterpret_cast<char&>(warrior->mechType)));
    Assert(found == 0, found, " Could not find MechType in Affinities Block ", nullptr);
    found = uint32_t(file->readIdChar("WeaponClass", reinterpret_cast<char&>(warrior->weaponClass)));
    Assert(found == 0, found, " Could not find WeaponClass in Affinities Block ", nullptr);
    found = uint32_t(file->readIdUCharArray("WeaponTypes", warrior->weaponTypes, 2));
    Assert(found == 0, found, " Could not find WeaponTypes in Affinities Block ", nullptr);
  } else {
    warrior->mechClass = 0;
    warrior->mechType = 0;
    warrior->weaponClass = 0;
    warrior->weaponTypes[0] = 0;
    warrior->weaponTypes[1] = 0;
  }
  result = file->seekBlock("Status");
  Assert(result == 0, 0, " Could not find Status Block ", nullptr);
  char wounds;
  found = uint32_t(file->readIdChar("Wounds", wounds));
  warrior->wounds = float(int32_t(wounds));
  Assert(found == 0, found, " Could not find Wounds in Skills Block ", nullptr);
  warrior->status = 0;
  warrior->health = float(6.0 - double(warrior->wounds));
  if (!(double(warrior->health) > 0.0)) {  // 0x6ea34e
    warrior->status = 4;
    warrior->sold = 1;
    warrior->health = 0.0f;
  }
  warrior->field7c = 0;
  warrior->field80 = -1;
  warrior->field84 = -1;
  warrior->field88 = 0;
  if (file->parent == nullptr) {
    char path[256];
    std::strncpy(path, file->getFilename(), sizeof path - 1);
    path[sizeof path - 1] = 0;
    char base[256];
    crt_splitpath(path, nullptr, nullptr, base, nullptr);
    // FIX (A): docs/fixes.md (LogWarrior)
    std::strncpy(warrior->fileName, base, sizeof warrior->fileName - 1);
  }
  addWarrior(warrior, sorted);
  warrior->block = logWarriorHooks.newPilotBlock != nullptr ? logWarriorHooks.newPilotBlock(warrior) : newPilotInventoryBlock(warrior);
  Assert(warrior->block != nullptr, 0, " Not enough memory for inventory block ", nullptr);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006ea4a0 ?addWarrior@LogWarriorList@@QAEJPAVLogWarrior@@H@Z
int32_t LogWarriorList::addWarrior(LogWarrior* warrior, int32_t sorted) {
  if (sorted == 0) {
    warrior->next = head;
  } else {
    LogWarrior* node = head;
    LogWarrior* previous = nullptr;
    if (node != nullptr) {
      LogWarrior* walk = node;
      for (;;) {
        if (warrior->rank <= walk->rank) {
          node = walk;
          while (compareBytes(walk->callsign, warrior->callsign) < 0 && walk->rank == warrior->rank) {
            node = walk->next;
            previous = walk;
            walk = node;
            if (node == nullptr) break;
          }
          break;
        }
        node = walk->next;
        previous = walk;
        walk = node;
        if (node == nullptr) break;
      }
    }
    warrior->next = node;
    if (previous != nullptr) {
      previous->next = warrior;
      ++count;
      return 0;
    }
  }
  head = warrior;
  ++count;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006ea570 ?extractWarrior@LogWarriorList@@QAEJJAAPAVLogWarrior@@@Z
int32_t LogWarriorList::extractWarrior(int32_t index, LogWarrior*& out) {
  if (count <= index) return -1;
  LogWarrior* first = head;
  LogWarrior* previous = nullptr;
  LogWarrior* node = first;
  for (; 0 < index; --index) {
    previous = node;
    node = previous->next;
  }
  if (node == first) {
    head = node->next;
    --count;
    out = node;
    return 0;
  }
  previous->next = node->next;
  --count;
  out = node;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006ea5d0 ?heal@LogWarriorList@@QAEXJ@Z
void LogWarriorList::heal(int32_t amount) {
  for (LogWarrior* node = head; node != nullptr; node = node->next) {
    if (node->status != 4 && node->sold == 0) {
      if (double(node->wounds) < double(float(amount))) {
        node->wounds = 0.0f;
        node->health = 6.0f;
      } else {
        const float left = float(double(node->wounds) - double(float(amount)));
        node->wounds = left;
        node->health = float(6.0 - double(left));
      }
    }
  }
}

// MCX.EXE 2.99.7.2601 @ 0x006ea630 ?removeWarriorAtIndex@LogWarriorList@@QAEJJ@Z
int32_t LogWarriorList::removeWarriorAtIndex(int32_t index) {
  LogWarrior* node = head;
  LogWarrior* previous = nullptr;
  for (; 0 < index; --index) {
    previous = node;
    node = previous->next;
  }
  return deleteWarrior(node, previous);
}

// MCX.EXE 2.99.7.2601 @ 0x006ea660 ?removeWarrior@LogWarriorList@@QAEJE@Z
int32_t LogWarriorList::removeWarrior(uint8_t id) {
  LogWarrior* node = head;
  LogWarrior* previous = nullptr;
  while (node != nullptr) {
    if (uint32_t(node->id) == uint32_t(id)) break;
    previous = node;
    node = node->next;
  }
  return deleteWarrior(node, previous);
}

// MCX.EXE 2.99.7.2601 @ 0x006ea690 ?deleteWarrior@LogWarriorList@@QAEJPAVLogWarrior@@0@Z
int32_t LogWarriorList::deleteWarrior(LogWarrior* warrior, LogWarrior* previous) {
  if (warrior == nullptr) return -1;
  freeText(warrior->name);
  freeText(warrior->callsign);
  freeText(warrior->picture);
  freeText(warrior->video);
  freeText(warrior->audio);
  freeText(warrior->brain);
  freeText(warrior->description);
  if (warrior->block != nullptr) {
    if (logWarriorHooks.destroyBlock != nullptr)
      logWarriorHooks.destroyBlock(warrior->block);
    else
      delete warrior->block;
    warrior->block = nullptr;
  }
  if (warrior == head)
    head = warrior->next;
  else if (previous != nullptr)
    previous->next = warrior->next;
  heapObjectDelete(logisticsHeap, warrior);
  --count;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006ea7c0 ?getWarriorCount@LogWarriorList@@QAEJXZ
int32_t LogWarriorList::getWarriorCount() { return count; }

// MCX.EXE 2.99.7.2601 @ 0x006ea7d0 ?getWarriorSize@LogWarriorList@@QAEJK@Z (never called; preserved)
int32_t LogWarriorList::getWarriorSize(uint32_t id) {
  for (LogWarrior* node = head; node != nullptr; node = node->next)
    if (uint32_t(node->id) == id) return node->size;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006ea800 ?getWarriorProfile@LogWarriorList@@QAEJKPAD@Z
int32_t LogWarriorList::getWarriorProfile(uint32_t id, char* out) {
  LogWarrior* node = head;
  while (node != nullptr && uint32_t(node->id) != id) node = node->next;
  if (node == nullptr) return -1;
  std::memcpy(out, node->fileName, std::strlen(node->fileName) + 1);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006ea850 ?getWarriorBrain@LogWarriorList@@QAEJKPAD@Z
int32_t LogWarriorList::getWarriorBrain(uint32_t id, char* out) {
  LogWarrior* node = head;
  while (node != nullptr && uint32_t(node->id) != id) node = node->next;
  if (node == nullptr) return -1;
  std::memcpy(out, node->brain, std::strlen(node->brain) + 1);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006ea8a0 ?getID@LogWarriorList@@QAEJJ@Z
int32_t LogWarriorList::getID(int32_t index) {
  if (count <= index) return -1;
  return nodeAt(head, index)->id;
}

// MCX.EXE 2.99.7.2601 @ 0x006ea8d0 ?getBinaryData@LogWarriorList@@QAEJKPAX@Z (never called; preserved)
int32_t LogWarriorList::getBinaryData(uint32_t id, void* buffer) {
  LogWarrior* node = head;
  while (node != nullptr && uint32_t(node->id) != id) node = node->next;
  if (node == nullptr) return -1;
  auto* out = static_cast<uint8_t*>(buffer);
  // FIX (A): docs/fixes.md (LogWarrior)
  uint8_t raw[300];
  packWarrior(node, raw);
  const size_t size = size_t(node->size);
  std::memcpy(out, raw, size < 300 ? size : 300);
  if (size > 300) std::memset(out + 300, 0, size - 300);
  char* cursor = reinterpret_cast<char*>(out) + size;
  const char* const texts[6] = {node->name, node->callsign, node->picture, node->video, node->audio, node->brain};
  for (const char* text : texts) {
    const size_t length = std::strlen(text) + 1;
    std::memcpy(cursor, text, length);
    cursor += length;
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006ea9f0 ?saveWarriorText@LogWarriorList@@QAEJPADJ@Z
int32_t LogWarriorList::saveWarriorText(const char* name, int32_t index) {
  if (count <= index) return -1;
  MissionLogisticsBridge bridge;
  return bridge.logisticsWarriorProfileWriter(name, nodeAt(head, index));
}

// MCX.EXE 2.99.7.2601 @ 0x006eaa30 ?getWarriorInfo@LogWarriorList@@QAEJJAAPAVLogWarrior@@@Z
int32_t LogWarriorList::getWarriorInfo(int32_t index, LogWarrior*& out) {
  out = nullptr;
  if (index < count) {
    LogWarrior* node = nodeAt(head, index);
    if (node != nullptr) {
      out = node;
      return 0;
    }
  }
  return -1;
}

// MCX.EXE 2.99.7.2601 @ 0x006eaa70 ?getWarriorIndex@LogWarriorList@@QAEJPAVLogWarrior@@@Z
int32_t LogWarriorList::getWarriorIndex(LogWarrior* warrior) {
  int32_t index = 0;
  for (LogWarrior* node = head; node != nullptr; node = node->next, ++index)
    if (node == warrior) return index;
  return -1;
}

// MCX.EXE 2.99.7.2601 @ 0x006eaaa0 ?exists@LogWarriorList@@QAEHPAD@Z
int32_t LogWarriorList::exists(const char* callsign) {
  for (LogWarrior* node = head; node != nullptr; node = node->next)
    if (compareBytes(node->callsign, callsign) == 0) return 1;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006eab00 ?saveWarriorBinary@LogWarriorList@@QAEJPADJ@Z (never called; preserved)
int32_t LogWarriorList::saveWarriorBinary(const char* name, int32_t index) {
  File file;
  char path[256];
  std::snprintf(path, sizeof path, "%s%s", savePath, name);
  file.create(path);
  // FIX (A): docs/fixes.md (LogWarrior)
  auto bufferExtra = [&](uint32_t id) {
    size_t extra = 0;
    for (LogWarrior* node = head; node != nullptr; node = node->next)
      if (uint32_t(node->id) == id)
        extra = std::strlen(node->name) + 1 + std::strlen(node->callsign) + 1 + std::strlen(node->picture) + 1 +
                std::strlen(node->video) + 1 + std::strlen(node->audio) + 1 + std::strlen(node->brain) + 1;
    return extra;
  };
  const int32_t warriors = count;
  file.writeLong(warriors);
  if (index == -1) {
    for (int32_t i = 0; i < count; ++i) {
      const uint32_t id = uint32_t(getID(i));
      const int32_t size = getWarriorSize(id);
      auto* data = static_cast<uint8_t*>(std::malloc(size_t(size) + bufferExtra(id)));
      getBinaryData(id, data);
      file.write(data, uint32_t(size));
      std::free(data);
    }
    file.close();
    return count;
  }
  const uint32_t id = uint32_t(getID(index));
  const int32_t size = getWarriorSize(id);
  if (size == 0) return -1;
  auto* data = static_cast<uint8_t*>(std::malloc(size_t(size) + bufferExtra(id)));
  getBinaryData(id, data);
  file.write(data, uint32_t(size));
  std::free(data);
  file.close();
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006eac50 ?setDeployed@LogWarriorList@@QAEXJH@Z
void LogWarriorList::setDeployed(int32_t index, int32_t deployed) {
  LogWarrior* node = head;
  for (int32_t i = 0; node != nullptr && i != index; ++i) node = node->next;
  if (node != nullptr) node->deployed = deployed;
}

// MCX.EXE 2.99.7.2601 @ 0x006eac90 ?reorder@LogWarriorList@@QAEXXZ
void LogWarriorList::reorder() {
  if (count != 1 && -1 < count - 1) {
    int32_t outer = 1;
    int32_t outerPrevious;
    do {
      outerPrevious = outer;
      LogWarrior* first = nullptr;
      getWarriorInfo(outer - 1, first);
      // FIX (A): docs/fixes.md (LogWarriorList::reorder)
      if (first == nullptr) break;
      int32_t before = outer - 2;
      int32_t j = outer;
      if (outer < count) {
        do {
          LogWarrior* second = nullptr;
          getWarriorInfo(j, second);
          // FIX (A): docs/fixes.md (LogWarriorList::reorder)
          if (second == nullptr) break;
          if (first->assigned != 0 || first->rank < second->rank) {
            LogMech* moved = nullptr;
            int32_t k = 0;
            int32_t mechs = logFields.mechsA->getMechCount();
            LogMech* kept = nullptr;
            if (0 < mechs) {
              LogMech* mech = nullptr;
              LogMech* current;
              do {
                logFields.mechsA->getMechInfo(k, &mech);
                current = mech;
                if (mech->pilot != before + 1 && (current = kept, mech->pilot == j)) moved = mech;
                if (current != nullptr && moved != nullptr) break;
                ++k;
                mechs = logFields.mechsA->getMechCount();
                kept = current;
              } while (k < mechs);
              if (current != nullptr) current->pilot = j;
              if (moved != nullptr) moved->pilot = before + 1;
            }
            first->next = second->next;
            second->next = first;
            if (first == head) {
              head = second;
            } else {
              LogWarrior* beforeNode = nullptr;
              getWarriorInfo(before, beforeNode);
              // FIX (A): docs/fixes.md (LogWarriorList::reorder)
              if (beforeNode != nullptr) beforeNode->next = second;
            }
            before = j - 1;
          }
          ++j;
        } while (j < count);
      }
      outer = outerPrevious + 1;
    } while (outerPrevious < count - 1);
  }
  for (int32_t i = 0; i < count; ++i) {
    LogWarrior* node = nullptr;
    getWarriorInfo(i, node);
    // FIX (A): docs/fixes.md (LogWarriorList::reorder)
    if (node != nullptr && node->block != nullptr) node->block->index = i;
  }
}
