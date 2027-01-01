// What each kind of object does in a co-op session: which button presses are sent to the host, which machines run
// on every PC, which run only on the host, and how their look is refreshed after a remote change.
//
// ---- HOW TO DESCRIBE A CLASS (for everybody who owns some classes, for example the counting machines) ----
// When a class shows up for the first time, policy.cpp looks up every event its components can trigger and hooks it:
//   presses  OnInteractionRequestedEvent (pinpoint buttons, areas), OnButtonPushedEvent (button components, levers)
//   sensors  On...Overlap...Started/Ended, OnComponentBegin/EndOverlap, OnComponentHit
// It also watches the class's timers (LucidTimeSubsystem.SetTimer). You only fill in the Rule of the class in setup():
//
//   Run::Host    Only the host runs it. A press on a client is sent to the host, which runs the same handler with the same
//                parameters on its copy of the object. Sensors and timers simply do nothing on a client. The result comes
//                back through the object layer. This is the default.
//   Run::Mirror  Every PC runs it. A press runs at once where it happened and is passed on to everybody else.
//                Sensors and timers run on every PC, each for itself. Only for logic that gives the same result
//                everywhere: no random numbers, no new objects.
//   Run::Local   Only the PC where it happened. Changes of saved state, tags and contents are replicated as usual.
//                Sensors: only for objects that this client holds or has just thrown.
//   Run::Off     Does nothing on a client, and nobody is asked.
//
//   void setup(ClassInfo& i) {
//       Rule& r = rule(i);                                     // presses, sensors and timers: Host
//       r.except["door"] = Run::Mirror;                        // one interaction id ...
//       r.except["PickupSensor"] = Run::Local;                 // ... or everything of one component (property name) ...
//       r.except["LandCoin"] = Run::Mirror;                    // ... or one timer callback / handler function
//       r.hostOnly = {"VisualTick"};                           // more functions that must not run on a client (any Blueprint function)
//       r.refresh = {"UpdateDisplay"};                         // functions without parameters that redraw something: run after a remote state was applied
//       r.ask = {"PickupOutgoing"};                            // functions that a client does not run but sends to the host, with their parameters
//       r.commit = {"EmptyRoll"};                              // the local player's doing: what it changed is sent at once (HandleCombination, HandlePartialPickup and Local handlers always are)
//       r.owned = {"CheckComposition"};                       // what it does by itself all the time, in the class's tick: only on the PC that moves it, otherwise two PCs do it at once
//       r.echo = {"ShakeButton", "UpdateScreen"};              // when the host runs one of these, all clients run it too with
//   }                                                          // the same parameters (rarely needed, see the next paragraph)
//
// Host classes look and sound right on clients without extra work: while the host runs a press, a sensor or a timer of a Host
// class, the engine calls it makes for that (sounds, timelines, particles on/off, mesh, material, visibility, light) are
// repeated on the clients. Their timers exist on clients too, with the right remaining time, but call nothing.
//
// While the host runs something for a client, actor() is that player's id, and the player functions of the game answer
// for that player: PickupCharacterComponent.Pickup/Grab put the objects into the client's hands (objects::giveHeld),
// GetPickedUpObjectsList, GetFirstPickedUpObject, GetPickedUpObjectsCount, PickedUpAnything ... tell what the client holds.
// Anything else can go through askHost (client -> host) and tellAll (host -> clients): they run a function of an
// interactive object, of one of its components or of an actor of the map on the other side. The function must be in
// Rule::callable (askHost) or Rule::echo (tellAll), a press or a sensor handler of the class.
#pragma once
#include "objects.h"

namespace coop::policy {
enum class Run : u8 { Host, Mirror, Local, Off };
struct Rule {
    std::string cls;
    Run press = Run::Host, sensor = Run::Host, timer = Run::Host;
    std::unordered_map<std::string, Run> except;
    std::vector<std::string> hostOnly, echo, callable, refresh, ask, commit, owned;
};
Rule& rule(ClassInfo& i);                                      // of one class; to be changed inside setupClass / money::setup
Rule* ruleOf(UObject* o);                                      // of the object or of the actor a component belongs to; null = unknown class
u8 actor();                                                    // host: the player a handler runs for right now, 0 = the host's own player
void replay(Call& c);                                          // draw a remote action without sending another press back to the host
bool remote();                                                 // something another PC asked for is running right now
void askHost(UObject* self, UFunction* fn, const void* parms); // client: the host runs self.fn(parms)
void tellAll(UObject* self, UFunction* fn, const void* parms, int except = -1);   // host: every client runs self.fn(parms)
Writer machineMsg();                                           // start of an M_Machine message that ends in money::hMachine; add your data, then send/broadcast it
FVector actorEye(FRotator* look = nullptr);                    // host: eyes of actor()
void again(const FGuid& g);                                    // host: tell everybody the state of this object once more, in a moment

void init();                                                   // once per process: message handlers (M_Interact, M_Machine, M_Call)
void reset();                                                  // the map changed: every UObject pointer and hook is gone
void shutdown();                                               // the session ended: undo everything that changed the local game
void onHost(); void onLive();                                  // host: the session starts now / client: in the session now (install hooks here)
void onPeerLive(Peer& p);                                      // host: a client finished loading
void tick();                                                   // every frame while S.live(), after objects::tick()
void onPeerGone(u8 id);                                        // host: a player left
void setupClass(ClassInfo& i);                                 // called once for each object class that shows up: set i.flags (CF_...)
void afterState(Obj& r, u32 mask);                             // a remote state was applied (mask = 1<<P_...): refresh what the game itself does not
bool customInner(Obj& r, const std::vector<FGuid>& next, const std::vector<FGuid>& del, const std::vector<FGuid>& add);   // apply new contents; false = default way
bool customData(Obj& r, u32 mask, TArr<FInstancedStruct>& data);                                                          // apply other state; false = OverrideData

void hookDeep(UFunction* f, HookFn pre, HookFn post = nullptr);   // also catches calls from Blueprint code
void deep(UFunction* f);                                       // the same for a function that is hooked already
bool visual(UObject* o);                                       // previews and ghosts belong to one PC

// Money counters, coin sorters and other counting machines live in their own file. policy.cpp calls these for their classes.
namespace money {
bool owns(const std::string& cls);                             // class name -> handled by this file
void setup(ClassInfo& i); void reset(); void shutdown(); void onStart(); void tick(); void onPeerLive(Peer& p);
void afterState(Obj& r, u32 mask);
bool customInner(Obj& r, const std::vector<FGuid>& next, const std::vector<FGuid>& del, const std::vector<FGuid>& add);
bool customData(Obj& r, u32 mask, TArr<FInstancedStruct>& data);
void hMachine(Peer& from, Reader& r);                          // M_Machine messages made with machineMsg()
}
// Everything else: machines*.cpp
namespace machines {
bool setupOther(Rule& r);                                      // rules of component classes and actors of the map (r.cls = class name); false = none
void setup(ClassInfo& i); void reset(); void shutdown(); void onStart(); void tick(); void onPeerLive(Peer& p);
void afterState(Obj& r, u32 mask);
bool customInner(Obj& r, const std::vector<FGuid>& next, const std::vector<FGuid>& del, const std::vector<FGuid>& add);
bool customData(Obj& r, u32 mask, TArr<FInstancedStruct>& data);
void hMachine(Peer& from, Reader& r);                          // M_Machine messages that start with 5: the lights on the conveyor
}
// Sack truck and shelf units: policy_carrier.cpp
namespace carrier {
void setup(ClassInfo& i); void reset(); void tick(); void onPeerLive(Peer& p);
void afterHeld(Obj& r, bool on);                               // another player has picked it up / let go of it
void hMachine(Peer& from, Reader& r);                          // M_Machine messages that start with 4
}
// The collection boards: policy_boards.cpp. Called from machines.cpp.
namespace boards {
void show(Obj& r, u32 mask); void reset();
bool customData(Obj& r, TArr<FInstancedStruct>& data);
}
// The workbench: policy_bench.cpp. Called from machines.cpp.
namespace bench {
void setup(ClassInfo& i); void reset(); void shutdown(); void onStart(); void tick(); void onPeerLive(Peer& p); void onPeerGone(u8 id);
bool customInner(Obj& r, const std::vector<FGuid>& next);
bool customData(Obj& r, TArr<FInstancedStruct>& data);
void hMachine(Peer& from, Reader& r);                          // M_Machine messages that start with 3
}
}
