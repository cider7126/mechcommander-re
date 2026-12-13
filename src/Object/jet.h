#pragma once
#include "Object/gameobj.h"
#include "Object/objtype.h"

class ArmAppearance;
class Smoke;

class JetType : public ObjectType {
 public:
  uint32_t soundEffectId = -1;  // +0x30
  uint32_t smokeObjectId = -1;  // +0x34
  int32_t field38 = -1;         // +0x38 (set by the constructor only)

  int32_t init(File* objFile, uint32_t fileSize) override;
  // MCX.EXE 2.99.7.2601 @ 0x00690960 ??_EJetType@@UAEPAXI@Z (JetType::`vector deleting destructor')
  ~JetType() override { JetType::destroy(); }
  // MCX.EXE 2.99.7.2601 @ 0x00672980 ?destroy@JetType@@UAEXXZ (JetType::destroy)
  void destroy() override {}
  GameObject* createInstance() override;
  // MCX.EXE 2.99.7.2601 @ 0x00672a50 ?handleCollision@JetType@@UAEHPAVGameObject@@0@Z (JetType::handleCollision)
  int32_t handleCollision(GameObject*, GameObject*) override { return 0; }
  // MCX.EXE 2.99.7.2601 @ 0x00672a60 ?handleDestruction@JetType@@UAEHPAVGameObject@@0@Z (JetType::handleDestruction)
  int32_t handleDestruction(GameObject*, GameObject*) override { return 0; }
};

// ---- Jet: 0xa8 bytes, vtable 0x0077e728. Class 0x19. A mech's jump jet (two a mech, BattleMech::createJumpFX).
class Jet : public BigGameObject {
 public:
  int32_t justCreated = 1;             // +0x84 its first update still to run
  BaseObject* owner = nullptr;         // +0x88 the mech it burns from (setOwner)
  int32_t jetIndex = 0;                // +0x8c which of the mech's two jump points
  ArmAppearance* appearance = nullptr; // +0x90
  Smoke* smoke = nullptr;              // +0x94 its type's smoke object, or none
  float lastHeight = 0;                // +0x98 its height at the last update
  int32_t falling = 0;                 // +0x9c 1 once the mech is airborne and sinking
  GameObject* light = nullptr;         // +0xa0 its type's light, or none
  int32_t depth = 0;                   // +0xa4 150, or -150 when the mech faces back (more than 90 degrees)

  // MCX.EXE 2.99.7.2601 @ 0x00672930 ??_EJet@@UAEPAXI@Z (Jet's vector deleting destructor)
  ~Jet() override { Jet::destroy(); }

  int32_t init(ObjectType* type) override;
  // MCX.EXE 2.99.7.2601 @ 0x00672900 ?init@Jet@@UAEXXZ (Jet::init)
  void init() override {}
  void destroy() override;
  // MCX.EXE 2.99.7.2601 @ 0x00672910 ?kill@Jet@@UAEJXZ (Jet::kill)
  int32_t kill() override { return 0; }
  int32_t update() override;
  void render() override;
  // MCX.EXE 2.99.7.2601 @ 0x00672920 ?getAppearancePtr@Jet@@UAEPAVAppearance@@XZ (Jet::getAppearancePtr)
  virtual void* getAppearancePtr() { return nullptr; }  // +0x1d0

  int32_t isVisible();
  // MCX.EXE 2.99.7.2601 @ 0x00672f60 ?setOwner@Jet@@QAEXPAVBaseObject@@@Z (Jet::setOwner)
  void setOwner(BaseObject* newOwner) { owner = newOwner; }
};
