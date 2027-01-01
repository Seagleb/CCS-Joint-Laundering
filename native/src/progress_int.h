// Shared by the progress_*.cpp files: subsystem lookup, blocking of functions on a client, requests to the host.
#pragma once
#include "progress.h"

namespace coop::progress {
enum Sub : u8 { SQuest, SMarket, SPhone, SDialogue, SWorld, STime, SGenerator, SPlayerState, SGameMode, SWorkbench, SCat, S_COUNT };
UObject* sub(Sub s);                                           // instance in the current world (cached), null when there is none

// What a function may do on a client. Everything runs normally on the host and without a session.
enum Gate : u8 {
    Never,                                                     // game logic, timers, rewards: only the host runs it
    Applying,                                                  // only while host state is being applied, otherwise ignored
    Ask,                                                       // the host is asked to run it; the result comes back as mirrored state
};
struct GateDef {
    Sub sub; const char* fn; Gate gate;
    void (*answer)(HookCall&) = nullptr;                       // client: fills return and out values of a call that was not executed
    bool (*check)(Peer&, Call&) = nullptr;                     // host: is this request allowed? may also do the work itself and return false
    const char* cls = nullptr;                                 // class path when it is not a function of sub(...)
};
void gates(const GateDef* d, int n);                           // registers a table (from init, same order on every PC: the position is the request number)
bool ask(const char* fn, HookCall& c);                         // sends the request by hand
void run(Call& c);                                             // client: runs a gated function as "applying", even one that is Never; calls that it makes itself stay blocked if they are Ask/Never
void writeParams(Writer& w, UFunction* fn, const void* parms); void readParams(Reader& r, Call& c);      // everything the caller passes in
extern int applying;                                           // > 0 while host state is applied on a client
extern int actor;                                              // host: id of the player whose request is running, 0 = nobody's
struct Guard { Guard() { applying++; } ~Guard() { applying--; } };
bool gated(UObject* o, const char* fn, HookFn pre, HookFn post = nullptr);        // own hook on an instance's function, removed at the end of the session

// Host -> client messages of type M_Progress start with one of these.
enum Topic : u8 { T_Money, T_Stats, T_Prop, T_Note, T_Call, T_Dialogue, T_World, T_Missed };
using TopicFn = void (*)(Reader&); void topic(Topic t, TopicFn f);

// Property mirror: the host watches properties of a subsystem and sends the ones that changed.
struct MirrorDef { Sub sub; const char* prop; void (*applied)(UObject* o, const void* old, FProperty* p) = nullptr; bool (*apply)(UObject* o, Reader& r, FProperty* p) = nullptr; };
void mirrors(const MirrorDef* d, int n);
void mirrorNow(const char* prop);                              // host: send it now if it has changed, because something that needs it follows
void mirrorAgain(const char* prop);                            // host: send it once more soon, changed or not
void* mapPut(void* map, const FProperty* m, const void* key, const void* val);                          // adds or replaces an entry, returns the address of its value

void fire(UObject* o, const char* event, void (*fill)(Call&) = nullptr);        // calls everything that is bound to an event dispatcher
struct Part { void (*init)(), (*reset)(), (*shutdown)(), (*start)(), (*tick)(), (*peerLive)(Peer&); };
extern const Part quests, market, phone, story;

struct Tags { std::vector<FName> v; bool has(FName n) const { for (auto& t : v) if (t == n) return true; return false; } };
Tags tagsOf(const void* container);                            // of an FGameplayTagContainer
Tags readTags(Reader& r, const FProperty* p);                  // a sent one

inline i32 paramI32(HookCall& c, const char* n) { void* p = c.arg(n); return p ? *static_cast<i32*>(p) : 0; }
std::string hex(const FGuid& g);
std::string questReport(const std::string& detail);            // for the tests
}
