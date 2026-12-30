// The running game world: current map, subsystems, interactive objects by GUID.
#pragma once
#include "serial.h"

namespace ue {
struct Game {
    UClass *IO = nullptr, *PickupC = nullptr;                        // native classes
    UScriptStruct* State = nullptr;                                  // InteractiveObjectState
    UObject *engine = nullptr, *world = nullptr;
    UObject *objects = nullptr, *bank = nullptr, *pool = nullptr, *time = nullptr, *save = nullptr;   // subsystems of the current world
    UObject *pc = nullptr, *pawn = nullptr;                          // local player
    i32 offGuid = 0, offRoot = 0, offC2W = 0;                        // AInteractiveObject.UniqueID, AActor.RootComponent, USceneComponent.ComponentToWorld
    bool ok() const { return objects && bank && pool; }
};
extern Game G;
bool refreshWorld();                                                 // true when the current world changed (or first call)
UObject* instanceOf(UClass* c, UObject* world);                      // live, non-template object of a class that belongs to the world (or to the game instance)
bool objGuid(const UObject* o, FGuid& g);
UObject* objByGuid(const FGuid& g);
inline FGuid& guidOf(UObject* o) { return *reinterpret_cast<FGuid*>(reinterpret_cast<u8*>(o) + G.offGuid); }
inline UObject* rootOf(UObject* a) { return *reinterpret_cast<UObject**>(reinterpret_cast<u8*>(a) + G.offRoot); }
inline FTransform& worldXf(UObject* comp) { return *reinterpret_cast<FTransform*>(reinterpret_cast<u8*>(comp) + G.offC2W); }
TArr<UObject*>& objectsList();
bool findTransformOffset();                                          // fills G.offC2W by comparing memory with known positions; true when known
}
