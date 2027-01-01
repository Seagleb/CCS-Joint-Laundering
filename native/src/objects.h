// Replicates interactive objects: existence, movement, state, contents, who holds what.
#pragma once
#include "session.h"

namespace coop {
enum Part : u8 { P_Props, P_Tags, P_Inner, P_Closed, P_Mods, P_Uses, P_Stickers, P_COUNT };
enum ClassFlag : u32 { CF_Counter = 1, CF_NoProps = 2, CF_LocalOnly = 4, CF_NoInner = 8, CF_NoState = 16, CF_NoMove = 32, CF_Fast = 64, CF_InHand = 128, CF_Carrier = 256, CF_Push = 512, CF_Loose = 1024, CF_Heavy = 2048 };      // InHand: a block of packs, falls apart as soon as nobody holds it. Carrier: other objects are fastened to it. Push: a cart with a handle. Loose: nothing but what is inside it (a pile, a stack, a pack): it does not exist empty. Heavy: a table, a rack, a washer, a counter: nobody moves it by walking into it
struct ClassInfo {
    UClass* cls = nullptr; std::string name; u32 flags = 0;
    std::vector<FProperty*> save;                 // SaveGame properties without timer ids
    std::vector<i32> timerIds;                    // offsets of timer ids: only meaningful inside one process
};
enum XfFlag : u8 { X_Sim = 1, X_Frozen = 2, X_Held = 4, X_Moving = 8 };
struct Obj {
    UObject* o = nullptr; i32 idx = 0, serial = 0; FGuid g; ClassInfo* ci = nullptr; UObject* root = nullptr;
    u32 seen = 0; u8 owner = 0; bool held = false; bool puppet = false; bool moving = false; bool dirtyXf = false; bool blockedBefore = false; bool news = false;       // news: found between two scans, the next one tells the others. Until then nothing may be sent about it: the host would not know it and have it deleted
    FTransform last, auth, anchor; FVector home; double tHome = 0, tShake = -100, tAnchor = -100, tMove = -100, tTouch = -100, tClaim = -100, tFree = -100, tFast = -100, tFix = -100, tXf = -100, tMade = -100, born = 0;       // tMade: when it came into being on this PC, not through a message
    bool interp = false; FVector p0, p1; FQuat q0, q1; double t0 = 0, t1 = 0;
    bool restPending = false; u8 restFlags = X_Sim; double tRest = 0; u32 restSeq = 0; u8 restFrom = 255;
    u64 part[P_COUNT] = {}; std::vector<FGuid> inner; double tSent = -100, quiet = -100; u64 hostHash = 0; u32 fixes = 0;
    float busy = 0; double speed = 0; u8 stubborn = 0; bool parked = false;                       // parked: held still at the host's position without physics
    bool body = false; double tBody = -100, tOff = 0, tStill = -100; u8 lost = 0; bool noMend = false;     // body: it has had physics here, so it can fall (what belongs to the building never has any) / last looked at in the hands / without physics since / host: last held still because of something that a client moves / how often it had to be switched on / putting its stickers back did not help
};
namespace objects {
void init(); void reset(); void shutdown(); void tick(); void onPeerLive(Peer& p); void onPeerGone(const Peer& p); void beforeSave(); void afterSave(); void onLive();
Obj* get(UObject* o); Obj* get(const FGuid& g);
Obj* adopt(UObject* o);                           // record for an object right now, without waiting for the next scan
bool valid(const Obj& r);
const std::vector<Obj*>& all();
const std::vector<FGuid>& inHands();              // everything that somebody holds, as of this frame
const std::vector<FGuid>& carts();                // everything that can be pushed
void claimLocal(Obj& r, bool held);               // the local player takes / keeps control
void releaseLocal(Obj& r);                        // let go: still ours until it rests
void grabbed(Obj& r);                             // both hands hold it: that works by its physics, see there
bool applying();                                  // the mod itself is changing something right now
bool inCharge(UObject* o);                        // this PC moves it, so what it does by itself (fall apart, take in what lies near it) happens here
void sayRest(Obj& r);                             // host: tell everybody how it lies there now
void fasten(Obj& r); void loosen(Obj& r);         // it hangs on another object from now on and moves with it / it is on its own again
void touch(Obj& r);                               // scan it with priority for a while
void teleport(Obj& r, const FVector& p, const FQuat& q);
bool scanNow(Obj& r, u32 also = 0);                // detect and queue state changes immediately; also: parts to send even if they have not changed
void flushNow();                                  // send what is queued
void refreshBase(Obj& r);                         // treat the present state as already synchronised
void despawn(const FGuid& g, bool toBank);        // locally, without telling anyone
void giveHeld(u8 peer, const std::vector<FGuid>& ids);   // host: a client now holds these objects
void ensureBank(const FGuid* ids, i32 n);         // queue stored states the other side does not have
void renewBank(const FGuid* ids, size_t n);       // also those that have changed since they were sent
void allInside(const FGuid* ids, i32 n, std::vector<FGuid>& out, int depth = 0);
u64 storedHash(const FGuid& g);                   // of a stored state, 0 = not stored
TArr<FGuid>* storedInner(const FGuid& g);         // contents of something that is stored
void setContents(Obj& r, const std::vector<FGuid>& ids);           // for customInner: the default way
void applyData(Obj& r, TArr<FInstancedStruct>& data);              // for customData: the default way
UObject* spawnFromBank(const FGuid& g, const FVector& p, const FQuat& q);
ClassInfo* classInfo(UClass* c);
UObject* comp(UObject* o, const char* n);         // component pointer of an interactive object by property name
TArr<FGuid>* innerOf(UObject* o);
struct Stats { int objects, bank, moving, held, puppets, sentState, sentMove, spawns, despawns, rejects; double msTick; }; extern Stats stats;
std::string debug(UObject* o); std::string debugProps(UObject* o); std::string debugPartial(); std::string debugBank(); std::string debugState(const FGuid& g);
void commit(UObject* o);                               // the local player has just changed this object: tell the others now, even while the host keeps sending states of it
u64 worldHash(std::string* detail);               // for tests: same value on every peer when everything matches
}
FRotator toRot(const FQuat& q); FQuat toQuat(const FRotator& r);
double dist2(const FVector& a, const FVector& b);
FQuat nlerp(const FQuat& a, FQuat b, double t);
}
