#include "objects.h"
#include "players.h"
#include "policy.h"
#include "outline.h"
#include <cmath>
#include <algorithm>
#include <unordered_set>

namespace coop {
FRotator toRot(const FQuat& q) {                                              // same maths as FQuat::Rotator
    double s = q.z * q.x - q.w * q.y, yawY = 2 * (q.w * q.z + q.x * q.y), yawX = 1 - 2 * (q.y * q.y + q.z * q.z);
    constexpr double D = 180 / 3.14159265358979323846; FRotator r;
    if (s < -0.4999995) { r.pitch = -90; r.yaw = std::atan2(yawY, yawX) * D; r.roll = std::fmod(-r.yaw - 2 * std::atan2(q.x, q.w) * D, 360.0); }
    else if (s > 0.4999995) { r.pitch = 90; r.yaw = std::atan2(yawY, yawX) * D; r.roll = std::fmod(r.yaw - 2 * std::atan2(q.x, q.w) * D, 360.0); }
    else { r.pitch = std::asin(2 * s) * D; r.yaw = std::atan2(yawY, yawX) * D; r.roll = std::atan2(-2 * (q.w * q.x + q.y * q.z), 1 - 2 * (q.x * q.x + q.y * q.y)) * D; }
    return r;
}
FQuat toQuat(const FRotator& r) {
    constexpr double H = 3.14159265358979323846 / 360;
    double sp = std::sin(r.pitch * H), cp = std::cos(r.pitch * H), sy = std::sin(r.yaw * H), cy = std::cos(r.yaw * H), sr = std::sin(r.roll * H), cr = std::cos(r.roll * H);
    return {cr * sp * sy - sr * cp * cy, -cr * sp * cy - sr * cp * sy, cr * cp * sy - sr * sp * cy, cr * cp * cy + sr * sp * sy};
}
double dist2(const FVector& a, const FVector& b) { double x = a.x - b.x, y = a.y - b.y, z = a.z - b.z; return x * x + y * y + z * z; }
static double qdot(const FQuat& a, const FQuat& b) { return std::fabs(a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w); }
FQuat nlerp(const FQuat& a, FQuat b, double t) {
    if (a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w < 0) b = {-b.x, -b.y, -b.z, -b.w};
    FQuat q{a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t};
    double n = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w); if (n < 1e-9) return a;
    return {q.x / n, q.y / n, q.z / n, q.w / n};
}
static bool differs(const FVector& p, const FQuat& q, const FTransform& b, double eps, double dot = 0.999998) { return dist2(p, b.pos) > eps * eps || qdot(q, b.rot) < dot; }

namespace objects {
Stats stats{};
static std::unordered_map<UObject*, Obj*> g_ptr;
static std::unordered_map<FGuid, Obj*, GuidHash> g_id;
static std::vector<Obj*> g_all;
static std::unordered_map<UClass*, ClassInfo> g_cls;
static std::unordered_map<FGuid, u64, GuidHash> g_bankSent;                    // stored states the other side has (hash)
static std::unordered_map<FGuid, u8, GuidHash> g_limbo;                        // host: objects a client has put away (its inventory)
static std::vector<std::pair<u8, FGuid>> g_fix;                                // host: corrections to send at the end of the tick
static std::unordered_map<FGuid, double, GuidHash> g_kept;                      // host: things that a client thought it had put away, and when. They stay in the world
static std::vector<std::pair<FGuid, FGuid>> g_into;                             // host: (thing, what a client has put it into) of the batch that is being worked off
static std::vector<FGuid> g_mend;                                                // things with stickers that the game cannot draw, see mendStickers
static u32 g_stamp = 0; static size_t g_cursor = 0; static i32 g_bankCursor = 0;
struct Change { u64 h = 0; double tSeen = 0, tSent = 0; };                     // a stored thing whose latest state the others do not have yet
static std::unordered_map<FGuid, Change, GuidHash> g_changing; static std::vector<FGuid> g_queue; static size_t g_queuePos = 0;
struct Picture { double first = 0, last = 0; }; static std::unordered_set<FGuid, GuidHash> g_washed; static std::unordered_map<FGuid, Picture, GuidHash> g_redraw;      // stored things that look different by now, and what they are in
static u32 g_moveSeq = 0; static std::unordered_map<int, u32> g_lastSeq;          // movement is sent unreliably: number the batches so that late ones are ignored
static bool g_ready = false;                                                   // client: the host's table has been applied
static void scanNowAll(); static void scanList(); static void outOwn(Obj& r, int except = -1);

const std::vector<Obj*>& all() { return g_all; }

// ---- fast access to component fields
static i32 offOf(const char* n) { FProperty* p = prop(G.IO, n); return p ? p->offset : -1; }
#define COMP(o, n) ([](UObject* x_) -> UObject* { static const i32 off = offOf(n); return off < 0 ? nullptr : *reinterpret_cast<UObject**>(reinterpret_cast<u8*>(x_) + off); }(o))
#define PROP(c, n) ([](UObject* x_) -> FProperty* { static FProperty* p = prop(x_->cls, n); return p; }(c))
UObject* comp(UObject* o, const char* n) { i32 off = offOf(n); return off < 0 ? nullptr : *reinterpret_cast<UObject**>(reinterpret_cast<u8*>(o) + off); }
TArr<FGuid>* innerOf(UObject* o) { UObject* c = COMP(o, "CompositionComponent"); if (!c) return nullptr; return &PROP(c, "InnerStates")->at<TArr<FGuid>>(c); }

static bool isHeavy(UClass* c) {                                               // the game says so itself; what a player shoves along by walking is left out
    static const FName heavy = name("Object.Property.Heavy"), massive = name("Object.Property.Massive"); UObject* t = c->cdo ? COMP(c->cdo, "GameplayTags") : nullptr; if (!t || func(c, "CalculatePushForceMultipliers")) return false;
    auto& s = PROP(t, "StaticTags")->at<TArr<FName>>(t); for (i32 i = 0; i < s.num; i++) if (s.data[i] == heavy || s.data[i] == massive) return true; return false;
}

// A stack with one thing left turns into that thing, an empty one disappears. The PC where it happens tells the others, so here it must not happen a second time.
static int g_applying = 0; struct Applying { Applying() { g_applying++; } ~Applying() { g_applying--; } };
static void onTakenOut(HookCall& c) { if (g_applying) c.block = true; }
ClassInfo* classInfo(UClass* c) {
    auto it = g_cls.find(c); if (it != g_cls.end()) return &it->second;
    ClassInfo& i = g_cls[c]; i.cls = c; i.name = objName(c);
    if (c->cdo && getBool(c->cdo, "bSaveProperties"))
        for (const UStruct* s = c; s && s != G.IO; s = s->super) for (FField* f = s->childProps; f; f = f->next) {
            auto* p = static_cast<FProperty*>(f); if (!(p->pflags & CPF_SaveGame)) continue; PT t = ptype(p);
            if (t == PT::Struct && objName(p->strct) == "LucidTimerId") { i.timerIds.push_back(p->offset); continue; }
            if (t == PT::Delegate || t == PT::Multicast) continue;
            i.save.push_back(p);
        }
    for (const char* n : {"BP_MoneyBlock_C", "BP_CoinBlock_C", "BP_GoldIngotBlock_C", "BP_MoneyStack_C"}) if (i.name == n) i.flags |= CF_InHand;
    for (const char* n : {"BP_MoneyPile_C", "BP_CoinPile_C", "BP_MoneyPackPile_C", "BP_MoneyStack_C", "BP_MoneyCoinStack_C", "BP_MoneyBlock_C", "BP_CoinBlock_C", "BP_GoldIngotBlock_C", "BP_MoneyPack_C", "BP_MoneyCoinRoll_C", "BP_CoinWrappedBlock_C", "BP_MoneyWrappedBlock_C"}) if (i.name == n) i.flags |= CF_Loose;
    if (prop(c, "PhysicsAttachObject")) i.flags |= CF_Push; else if (isHeavy(c)) i.flags |= CF_Heavy;
    if (UFunction* f = func(c, "BndEvt__BP_MoneyStack_CompositionObject_K2Node_ComponentBoundEvent_4_InnerStatesDelegate__DelegateSignature")) hook(f, onTakenOut);
    policy::setupClass(i); return &i;
}

// ---- fingerprints: equal content gives equal values on every PC
// Tags that describe the moment on one PC (picked up, attached, pickup allowed ...), not the object itself. Pinned (the freeze gun) is one of them although it is called a property: SetFrozen does nothing
// when the tag is there already, so a tag that came with the state left the thing pinned but falling, or free but hanging in the air. X_Frozen and SetFrozen itself pass it on.
static bool isStatusTag(FName n) { static std::unordered_map<u64, bool> m; auto it = m.find(n.key()); if (it == m.end()) it = m.emplace(n.key(), str(n).rfind("Object.Status", 0) == 0 || str(n).rfind("Object.Availability", 0) == 0 || str(n) == "Object.Property.Frozen").first; return it->second; }
static bool hasTag(const TArr<FName>& t, FName n) { for (i32 i = 0; i < t.num; i++) if (t.data[i] == n) return true; return false; }
static u64 tagsHash(const TArr<FName>& t, const TArr<FName>& fixed) {          // `fixed` = tags every object of the class has; a loaded object may or may not repeat them
    u64 h = 21; for (i32 i = 0; i < t.num; i++) if (!isStatusTag(t.data[i]) && !hasTag(fixed, t.data[i])) h += hashStr(t.data[i]) * 0x9E3779B97F4A7C15ull; return h;
}
static u64 innerHash(const FGuid* d, i32 n) { return hashBytes(d, size_t(n) * 16, 31); }
static void fingerprint(const Obj& r, u64* p) {
    UObject* o = r.o; memset(p, 0, sizeof(u64) * P_COUNT); const u32 fl = r.ci->flags; if (fl & CF_NoState) return;
    if (!(fl & CF_NoProps)) { u64 h = 40; for (auto* q : r.ci->save) h = mix(h, deepHashProp(q, o)); p[P_Props] = h; }
    if (UObject* t = COMP(o, "GameplayTags")) p[P_Tags] = tagsHash(PROP(t, "GameplayTags")->at<TArr<FName>>(t), PROP(t, "StaticTags")->at<TArr<FName>>(t));
    if (!(fl & CF_NoInner)) if (auto* in = innerOf(o)) p[P_Inner] = innerHash(in->data, in->num);
    if (UObject* c = COMP(o, "ContainerComponent")) p[P_Closed] = 50 + (PROP(c, "bClosed")->at<u8>(c) != 0);
    if (UObject* c = COMP(o, "ModifierComponent")) p[P_Mods] = deepHashProp(PROP(c, "SelfModifiers"), c);
    if (UObject* c = COMP(o, "ConsumableComponent")) p[P_Uses] = 60 + u64(u32(PROP(c, "usesLeft")->at<i32>(c)));
    if (UObject* c = COMP(o, "StickerReceiverComponent")) { FProperty* q = PROP(c, "StickerStates"); u64 h = 70; eachSetSlot(&q->at<u8>(c), q->mapLayout[3], [&](u8* e, i32) { h += hashBytes(e, 16, 71); }); p[P_Stickers] = h; }
    if (UObject* c = COMP(o, "StickerManagerComponent")) p[P_Stickers] = mix(p[P_Stickers], hashStr(PROP(c, "AppliedStickerTag")->at<FName>(c)));
}
static u64 whole(const u64* p) { u64 h = 80; for (int i = 0; i < P_COUNT; i++) h = mix(h, p[i]); return h; }

// ---- records
Obj* get(const FGuid& g) { auto it = g_id.find(g); return it == g_id.end() ? nullptr : it->second; }
Obj* get(UObject* o) { auto it = g_ptr.find(o); return it != g_ptr.end() && it->second->g == guidOf(o) ? it->second : nullptr; }
bool valid(const Obj& r) { return alive(r.o, r.idx) && serialOf(r.o) == r.serial && guidOf(r.o) == r.g; }
static void copyInner(Obj& r) { if (auto* in = innerOf(r.o)) r.inner.assign(in->data, in->data + in->num); else r.inner.clear(); }
static bool simulating(const Obj& r);
// A sticker without the part of the thing that it is on: the game draws it at the origin of the world. Versions before 1.2.4 lost the name of that part on the way, and the host's save has it like that.
static bool stickersLost(UObject* o, UObject* give) {
    UObject* c = COMP(o, "StickerReceiverComponent"); if (!c) return false; FProperty* q = PROP(c, "StickerStates"); if (!q || !q->c || !q->c->strct) return false;
    u8* m = &q->at<u8>(c); if (!setCount(m)) return false;
    static const FProperty* part = prop(q->c->strct, "ParentComponent"); if (!part || ptype(part) != PT::Object) return false;
    const i32 at = part->offset; bool lost = false;
    eachSetSlot(m, q->mapLayout[3], [&](u8* e, i32) { auto*& p = *reinterpret_cast<UObject**>(e + q->mapLayout[0] + at); if (!p) { lost = true; if (give) p = give; } }); return lost;
}
static Obj* make(UObject* o) {
    auto* r = new Obj; r->o = o; r->idx = o->index; r->serial = ensureSerial(o); r->g = guidOf(o); r->ci = classInfo(o->cls); r->root = rootOf(o); r->seen = g_stamp; r->born = S.now;
    if (r->root) r->last = r->auth = r->anchor = worldXf(r->root); r->body = simulating(*r);
    fingerprint(*r, r->part); copyInner(*r); g_ptr[o] = r; g_id[r->g] = r; g_all.push_back(r); if (stickersLost(o, nullptr)) g_mend.push_back(r->g); return r;
}
static void forget(Obj* r) {
    auto a = g_ptr.find(r->o); if (a != g_ptr.end() && a->second == r) g_ptr.erase(a);
    auto b = g_id.find(r->g); if (b != g_id.end() && b->second == r) g_id.erase(b);
    g_all.erase(std::remove(g_all.begin(), g_all.end(), r), g_all.end()); delete r;
}
// The game has given the body of a thing that is gone to another one before the scan could notice. The others still have to hear of it (scanList), or they keep a thing that is inside something else here.
static std::vector<std::pair<FGuid, u8>> g_vanished;
static void reused(UObject* o) { auto it = g_ptr.find(o); if (it == g_ptr.end()) return; Obj* r = it->second; if (!(r->ci->flags & CF_LocalOnly)) g_vanished.push_back({r->g, r->owner}); forget(r); }
void reset() {
    for (auto* r : g_all) delete r;
    g_vanished.clear(); g_kept.clear(); g_mend.clear(); g_all.clear(); g_ptr.clear(); g_id.clear(); g_cls.clear(); g_bankSent.clear(); g_changing.clear(); g_queue.clear(); g_queuePos = 0; g_limbo.clear(); g_fix.clear(); g_into.clear(); g_washed.clear(); g_redraw.clear(); g_ready = false; g_cursor = 0; g_bankCursor = 0; g_lastSeq.clear();
}
Obj* adopt(UObject* o) {
    if (!o || !G.IO || !isA(o, G.IO) || !guidOf(o).valid()) return nullptr;
    if (Obj* r = get(o)) return r;
    reused(o); Obj* r = make(o); r->news = true; return r;
}
// The game may have made an object a moment ago that the next scan has not seen yet, for example a stack that fell apart on both PCs.
static Obj* known(const FGuid& g) { Obj* r = get(g); if (r && valid(*r)) return r; UObject* o = objByGuid(g); if (!o || !alive(o) || getBool(o, "bVisual")) return r; r = adopt(o); if (r) r->news = false; return r; }
void refreshBase(Obj& r) { fingerprint(r, r.part); copyInner(r); }
void touch(Obj& r) { r.tTouch = S.now; }

// ---- small object operations
static UClass* primClass() { static UClass* c = static_cast<UClass*>(find("/Script/Engine.PrimitiveComponent")); return c; }
static void simulate(UObject* o, bool on) { Call c(o, "SetSimulatePhysics"); c.setBool("Simulate", on); c.run(); }
static bool simulating(const Obj& r) { if (!r.root || !isA(r.root, primClass())) return false; Call c(r.root, "IsSimulatingPhysics"); c.run(); return c.retBool(); }
static void sleep(const Obj& r) { if (r.root && isA(r.root, primClass())) { Call c(r.root, "PutRigidBodyToSleep"); c.run(); } }
static void wake(const Obj& r) { if (r.root && isA(r.root, primClass())) { Call c(r.root, "WakeRigidBody"); c.run(); } }
static bool frozen(UObject* o) { Call c(o, "IsFrozen"); c.run(); return c.retBool(); }
static void collide(UObject* o, bool on) { Call c(o, "SetEnableCollision"); c.setBool("Enabled", on); c.run(); }
static void place(UObject* o, const FVector& p, const FQuat& q) { Call c(o, "K2_SetActorLocationAndRotation"); c.set("NewLocation", p); c.set("NewRotation", toRot(q)); c.setBool("bTeleport", true); c.run(); }
void teleport(Obj& r, const FVector& p, const FQuat& q) { place(r.o, p, q); if (r.root) r.last = worldXf(r.root); r.interp = false; }
static void pickable(Obj& r, bool on) {
    UObject* c = COMP(r.o, "PickupComponent"); if (!c) return;
    if (!on) r.blockedBefore = getBool(c, "bPickUpBlocked"); else if (r.blockedBefore) return;
    Call k(c, "SetPickupBlocked"); k.setBool("blocked", !on); k.run();
}
static void setPuppet(Obj& r, bool on) { r.parked = false; if (r.puppet == on) return; r.puppet = on; r.interp = false; if (on) { if (!r.body) r.body = simulating(r); simulate(r.o, false); } }
static void heldTag(UObject* o, bool on) {                                     // the game treats it as picked up: no grouping, no machine takes it
    static const FName tag = name("Object.Status.PickedUp"); UObject* h = COMP(o, "GameplayTags"); if (!h) return;
    Call c(h, on ? "AddTag" : "RemoveTag"); c.set("Tag", tag); if (!on) c.setBool("exact", true); c.setBool("silent", false); c.run();
}
static void remoteHeld(Obj& r, bool on) { if (r.held == on) return; r.held = on; if (on) { heldTag(r.o, true); outline::taken(r.o); } else if (!(r.ci->flags & CF_InHand)) heldTag(r.o, false); collide(r.o, !on); pickable(r, !on); if (r.ci->flags & CF_Carrier) policy::carrier::afterHeld(r, on); }      // the tag goes first: the game works out again whether it can be taken when the block goes. A pile block must fall apart only on the PC of whoever let go of it
static void ourTurn(Obj& r) { remoteHeld(r, false); if (r.ci->flags & CF_InHand) heldTag(r.o, false); }      // nobody else decides about it any more
static bool mine(UObject* o) { return players::localHolds(o); }
static UObject* hangsOn(const Obj& r) { static i32 off = -1; if (off < 0) { auto* p = prop(static_cast<UClass*>(find("/Script/Engine.SceneComponent")), "AttachParent"); off = p ? p->offset : 0; } return off && r.root ? *reinterpret_cast<UObject**>(reinterpret_cast<u8*>(r.root) + off) : nullptr; }
static Obj* carrierOf(const Obj& r) {                                          // the load of a sack truck, a drawer in its shelf
    UObject* p = hangsOn(r); Obj* q = p && p->outer && p->outer != r.o ? get(p->outer) : nullptr; return q && (q->ci->flags & CF_Carrier) ? q : nullptr;
}
// The mod switches the physics off for what another PC moves, so it has to switch them on again as well: without them a thing hangs in the air for good.
// It must do so for everything that can fall, unless the game itself keeps it where it is: frozen, or attached to a hand, a dryer, a sack truck.
static bool shouldFall(const Obj& r) { return r.body && r.root && !hangsOn(r) && !frozen(r.o); }
static bool bodyOn(Obj& r) { if (!shouldFall(r) || simulating(r)) return false; simulate(r.o, true); return true; }
static bool fastened(const Obj& r) { return carrierOf(r) != nullptr; }
void fasten(Obj& r) { if (r.held && r.owner != S.me) remoteHeld(r, false); r.puppet = r.parked = r.interp = r.restPending = r.moving = r.dirtyXf = r.held = false; r.owner = 0; }
void loosen(Obj& r) { if (!valid(r)) return; if (r.root) r.last = r.auth = worldXf(r.root); if (r.puppet || r.held) simulate(r.o, false); else { r.moving = true; r.tMove = S.now; } }

// ---- bank: states of things that are inside other things
static FProperty* bankProp() { return PROP(G.bank, "StoredStates"); }
static u8* bankMap() { return reinterpret_cast<u8*>(G.bank) + bankProp()->offset; }
static u8* bankFind(const FGuid& g) { return static_cast<u8*>(mapFind(bankMap(), bankProp(), &g)); }
struct StateL { i32 guid = 0, cls = 0, loaded = 0, data = 0; const FProperty *pData = nullptr, *pCls = nullptr; };
static const StateL& SL() {
    static StateL l; if (!l.pData) { l.pData = prop(G.State, "Data"); l.pCls = prop(G.State, "objectClass"); l.data = l.pData->offset; l.cls = l.pCls->offset; l.loaded = prop(G.State, "LoadedObjectClass")->offset; l.guid = prop(G.State, "UniqueID")->offset; }
    return l;
}
static u64 stateHash(const u8* s) { return mix(deepHashProp(SL().pCls, s), deepHashProp(SL().pData, s)); }
static void writeState(Writer& w, const u8* s) { w.pod(*reinterpret_cast<const FGuid*>(s + SL().guid)); w.prop(SL().pCls, s); w.prop(SL().pData, s); }
static void readState(Reader& r, u8* s) {
    *reinterpret_cast<FGuid*>(s + SL().guid) = r.pod<FGuid>(); r.prop(SL().pCls, s); r.prop(SL().pData, s);
    auto* sp = reinterpret_cast<FName*>(s + SL().cls + 8); auto& loaded = *reinterpret_cast<UObject**>(s + SL().loaded); loaded = nullptr;
    if (!r.bad && !sp[1].none()) {                                             // never trust the other side: it must be a class of interactive objects
        static UClass* meta = static_cast<UClass*>(find("/Script/CoreUObject.Class")); UObject* c = findOrLoad(str(sp[0]) + "." + str(sp[1]));
        if (c && isA(c, meta) && classIs(static_cast<UStruct*>(c), G.IO)) loaded = c; else { logf("unknown object class %s", str(sp[1]).c_str()); r.bad = true; }
    }
}
static FGuid& idOf(u8* s) { return *reinterpret_cast<FGuid*>(s + SL().guid); }
static TArr<FInstancedStruct>& dataOf(u8* s) { return *reinterpret_cast<TArr<FInstancedStruct>*>(s + SL().data); }
static FInstancedStruct* entry(u8* s, const char* type) { auto& d = dataOf(s); FName n = name(type); for (i32 i = 0; i < d.num; i++) if (d[i].type && d[i].type->name == n) return &d[i]; return nullptr; }
static TArr<FGuid>* innerOfState(u8* s) { auto* c = entry(s, "InteractiveObjectData_Composition"); return c ? reinterpret_cast<TArr<FGuid>*>(c->mem) : nullptr; }
struct TmpState { alignas(16) u8 b[0x80]; TmpState() { memset(b, 0, sizeof b); initStruct(G.State, b); } ~TmpState() { destroyStruct(G.State, b); } TmpState(const TmpState&) = delete; };
static void bankStore(u8* st) { Call c(G.bank, "SerializeState"); c.setCopy("State", st); c.run(); }

// ---- outgoing batches. One list per tick so the order on the other side is always: stored states, contents, new objects, removed objects
struct Out { Writer bank, spawn, state, gone; u32 nBank = 0, nSpawn = 0, nState = 0, nGone = 0; };
static Out O; static int g_batch = 0;                                          // > 0: a batch of somebody else is being worked off, what comes of it is sent when all of it is done
// Everything in one message: if a new stack arrived a frame before the bills it was made of are gone, those bills would exist twice for that frame.
static void flush(int except = -1, Peer* only = nullptr) {
    if (g_batch && !only) return; Writer m;
    auto put = [&](Msg t, Writer& w, u32& n) { if (!n) return; Writer b; b.var(n); b.raw(w.b.data(), w.b.size()); m.u8_(t); m.pod(u32(b.b.size())); m.raw(b.b.data(), b.b.size()); w = Writer{}; n = 0; };
    put(M_Bank, O.bank, O.nBank); put(M_State, O.state, O.nState); put(M_Spawn, O.spawn, O.nSpawn); put(M_Despawn, O.gone, O.nGone);
    if (m.b.empty()) return; if (only) send(*only, M_Batch, m); else broadcast(M_Batch, m, true, except);
}
// Before the next scan. What has just gone from the world belongs in the same message as what it has gone into: if the host hears of the full workbench first, the bills are in two places for it. It took them off
// the bench again, and when it heard a moment later that they are gone from the world as well, they were nowhere.
void flushNow() { if (g_batch) return; scanList(); flush(); }
static void needBank(const FGuid* ids, i32 count, int depth = 0) {             // states of everything inside, that the other side does not have yet
    if (depth > 6) return;
    for (i32 i = 0; i < count; i++) {
        if (g_bankSent.count(ids[i])) continue; u8* s = bankFind(ids[i]); if (!s) continue;
        g_bankSent[ids[i]] = stateHash(s); if (auto* in = innerOfState(s)) needBank(in->data, in->num, depth + 1);
        writeState(O.bank, s); O.nBank++;
    }
}
void ensureBank(const FGuid* ids, i32 n) { needBank(ids, n); }
void renewBank(const FGuid* ids, size_t n) {                                    // the same, and those that have changed since
    for (size_t i = 0; i < n; i++) {
        u8* s = bankFind(ids[i]); if (!s) continue; u64 h = stateHash(s); auto it = g_bankSent.find(ids[i]); if (it != g_bankSent.end() && it->second == h) continue;
        g_bankSent[ids[i]] = h; if (auto* in = innerOfState(s)) needBank(in->data, in->num, 1); writeState(O.bank, s); O.nBank++;
    }
}
void allInside(const FGuid* ids, i32 n, std::vector<FGuid>& out, int depth) {   // everything inside, also inside of what is inside
    if (depth > 6) return; for (i32 i = 0; i < n && out.size() < 200000; i++) { out.push_back(ids[i]); if (u8* s = bankFind(ids[i])) if (auto* in = innerOfState(s)) allInside(in->data, in->num, out, depth + 1); }
}
u64 storedHash(const FGuid& g) { u8* s = bankFind(g); return s ? stateHash(s) | 1 : 0; }
TArr<FGuid>* storedInner(const FGuid& g) { u8* s = bankFind(g); return s ? innerOfState(s) : nullptr; }
static void wXf(Writer& w, const FTransform& t) { float p[3] = {float(t.pos.x), float(t.pos.y), float(t.pos.z)}, q[4] = {float(t.rot.x), float(t.rot.y), float(t.rot.z), float(t.rot.w)}; w.raw(p, 12); w.raw(q, 16); }
static bool rXf(Reader& r, FVector& p, FQuat& q) {
    float a[3], b[4]; r.raw(a, 12); r.raw(b, 16); p = {a[0], a[1], a[2]}; q = {b[0], b[1], b[2], b[3]}; double n = q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w;
    bool ok = !r.bad && std::isfinite(p.x + p.y + p.z) && std::isfinite(n) && n > 0.5 && n < 2 && std::fabs(p.x) + std::fabs(p.y) + std::fabs(p.z) < 1e7; if (!ok) r.bad = true; return ok;
}
static void filterStatusTags(u8* st, bool keepLocal, UObject* o) {             // status tags (picked up, attached, ...) belong to one PC
    auto* g = entry(st, "InteractiveObjectData_Generic"); if (!g) return; static FProperty* p = nullptr; if (!p) p = prop(g->type, "GameplayTags");
    auto& t = p->at<TArr<FName>>(g->mem); i32 k = 0; for (i32 i = 0; i < t.num; i++) if (!isStatusTag(t[i])) t[k++] = t[i]; t.num = k;
    if (!keepLocal || !o) return; UObject* h = COMP(o, "GameplayTags"); if (!h) return;
    auto& cur = PROP(h, "GameplayTags")->at<TArr<FName>>(h); std::vector<FName> v(t.data, t.data + t.num); for (i32 i = 0; i < cur.num; i++) if (isStatusTag(cur[i])) v.push_back(cur[i]);
    if (i32(v.size()) > t.num) { t.data = static_cast<FName*>(resize(t.data, v.size() * sizeof(FName))); t.max = t.num = i32(v.size()); memcpy(t.data, v.data(), v.size() * sizeof(FName)); }
}
static u8 flagsOf(const Obj& r) { bool sim = r.puppet || r.owner != S.me ? (r.restFlags & X_Sim) != 0 : simulating(r) || r.held || r.parked; return u8((sim ? X_Sim : 0) | (frozen(r.o) ? X_Frozen : 0) | (r.held ? X_Held : 0) | (r.moving || r.puppet ? X_Moving : 0)); }
static void outSpawn(Obj& r) {
    Call c(r.o, "SerializeState"); c.run(); u8* st = static_cast<u8*>(c.ptr("State")); if (!st) return; filterStatusTags(st, false, nullptr);
    if (auto* in = innerOf(r.o)) needBank(in->data, in->num);
    O.spawn.self = r.g; writeState(O.spawn, st); O.spawn.self = {}; wXf(O.spawn, r.last); O.spawn.pod(float(r.last.scale.x)); O.spawn.u8_(r.owner); O.spawn.u8_(flagsOf(r));
    u64 p[P_COUNT]; fingerprint(r, p); O.spawn.pod(whole(p)); O.nSpawn++; g_bankSent.erase(r.g); stats.spawns++;
}
static void outGone(const FGuid& g, u8 owner) {
    u8* s = bankFind(g); if (s) if (auto* in = innerOfState(s)) needBank(in->data, in->num);
    O.gone.pod(g); O.gone.u8_(s != nullptr); O.gone.u8_(owner); O.nGone++; stats.despawns++;
    if (s) { writeState(O.gone, s); g_bankSent[g] = stateHash(s); }
}
struct Diff { bool full = false; std::vector<FGuid> add, del; };               // contents: last synchronised list -> now
static Diff diffInner(const std::vector<FGuid>& a, const FGuid* b, i32 n) {
    Diff d; std::unordered_set<FGuid, GuidHash> A(a.begin(), a.end()), B(b, b + n); if (A.size() != a.size() || i32(B.size()) != n) { d.full = true; return d; }
    for (auto& g : a) if (!B.count(g)) d.del.push_back(g);
    size_t k = 0; i32 i = 0;
    for (; i < n && A.count(b[i]); i++) { while (k < a.size() && !B.count(a[k])) k++; if (k >= a.size() || a[k] != b[i]) { d.full = true; return d; } k++; }
    for (; i < n; i++) { if (A.count(b[i])) { d.full = true; return d; } d.add.push_back(b[i]); }
    if (d.add.size() + d.del.size() > size_t(n)) d.full = true;
    return d;
}
static void outState(Obj& r, u32 mask, const u64* now, bool forceFull = false) {
    auto* in = innerOf(r.o); if ((mask & (1u << P_Inner)) && in) needBank(in->data, in->num);
    Writer& w = O.state; w.pod(r.g); w.pod(u16(mask)); w.pod(whole(now));
    if (mask & (1u << P_Inner)) {
        Diff d; if (forceFull || !in) d.full = true; else d = diffInner(r.inner, in->data, in->num);
        w.u8_(d.full); w.pod(now[P_Inner]);
        if (S.client() && in && !forceFull) { if (d.full) renewBank(in->data, size_t(in->num)); else renewBank(d.add.data(), d.add.size()); }      // the host notices changed states by itself (bankScan)
        if (d.full) { w.var(in ? u64(in->num) : 0); if (in) w.raw(in->data, size_t(in->num) * 16); }
        else { w.var(d.del.size()); w.raw(d.del.data(), d.del.size() * 16); w.var(d.add.size()); w.raw(d.add.data(), d.add.size() * 16); }
        copyInner(r);
    }
    if (mask & ~(1u << P_Inner)) {
        Call c(r.o, "SerializeState"); c.run(); u8* st = static_cast<u8*>(c.ptr("State")); filterStatusTags(st, false, nullptr);
        static const struct { u32 parts; const char* type; } E[] = {{(1u << P_Props) | (1u << P_Tags), "InteractiveObjectData_Generic"}, {1u << P_Closed, "InteractiveObjectData_Container"}, {1u << P_Mods, "InteractiveObjectData_Modifier"},
            {~0u, "InteractiveObjectData_Consumable"}, {1u << P_Stickers, "InteractiveObjectData_StickerReceiver"}, {~0u, "InteractiveObjectData_StickerManager"}, {1u << P_Props, "S_ObjectState_UVLamp"}};      // ~0: the game resets these two when a state leaves them out
        FInstancedStruct* e[8]; u32 n = 0; for (auto& x : E) if (mask & x.parts) if (auto* i = entry(st, x.type)) e[n++] = i;
        w.var(n); w.self = r.g; for (u32 i = 0; i < n; i++) w.inst(*e[i]); w.self = {};
    }
    O.nState++; r.tSent = S.now; memcpy(r.part, now, sizeof r.part); stats.sentState++;
}
static bool talking() { return S.client() ? g_ready : S.anyLive(); }
// Pooled bills can keep the old wet effect even when their saved modifiers already
// match. Repair the display from the game data without changing the bill itself.
static bool dryBill(UObject* o) {
    UObject* m = COMP(o, "ModifierComponent");
    FProperty* p = m ? PROP(m, "SelfModifiers") : nullptr; if (!p) return false;
    static const FName wet = name("Object.Modifier.Wet");
    auto* value = static_cast<float*>(mapFind(&p->at<u8>(m), p, &wet));
    return !value || *value <= 0;
}
bool scanNow(Obj& r, u32 also) {
    if (r.news || !valid(r) || (r.ci->flags & (CF_LocalOnly | CF_NoState))) return false;
    const bool bill = r.ci->name == "BP_MoneyBill_C";
    if (bill && S.client() && (getBool(r.o, "bWetFxEnabledByModifier") || ref<float>(r.o, "Wetness") > 0 || alive(ref<UObject*>(r.o, "WetFX"))) && dryBill(r.o)) {
        Call refresh(r.o, "HandleModifiers"); refresh.run();
    }
    u64 p[P_COUNT]; fingerprint(r, p); u32 mask = also; for (int i = 0; i < P_COUNT; i++) if (p[i] != r.part[i]) mask |= 1u << i;
    if (!mask) return false;
    if (S.client() && S.now < r.quiet) {                                        // after-effects of something the host sent; contents are always real changes
        for (int i = 0; i < P_COUNT; i++) if (i != P_Inner) r.part[i] = p[i];
        mask &= 1u << P_Inner; if (!mask) return false;
    }
    // Rate-limit gradual drying, but send the last change at the normal rate.
    const double interval = r.busy < 12 || (r.ci->flags & CF_Fast) ? 0.08 : r.busy < 25 || mask != (1u << P_Mods) ? 0.5 : 2.5;
    const double elapsed = S.now - r.tSent;
    if (elapsed < 0.08 || (elapsed < interval && !(bill && S.host() && mask == (1u << P_Mods) && dryBill(r.o)))) return false;
    r.busy = std::max(0.0f, r.busy - float(S.now - r.tSent)) + 1;
    if (talking()) outState(r, mask, p); else { memcpy(r.part, p, sizeof p); copyInner(r); }
    return true;
}

void commit(UObject* o) { if (!talking()) return; Obj* r = adopt(o); if (!r || r->o != o) return; r->quiet = 0; r->tSent = 0; scanNow(*r); }

// ---- applying what others send
// The game decides whether the contents of a box can be seen in SetClosed, when somebody moves its lid. Loading a state moves the lid alone: the box would
// look empty for everybody but the player who has opened it, until they close and open it themselves.
static void moveLid(Obj& r, TArr<FInstancedStruct>& data) {
    static const FName lid = name("InteractiveObjectData_Container"); UObject* c = COMP(r.o, "ContainerComponent"); if (!c) return;
    for (i32 i = 0; i < data.num; i++) if (data[i].type && data[i].type->name == lid) {
        bool closed = prop(data[i].type, "bClosed")->at<u8>(data[i].mem) != 0; if ((PROP(c, "bClosed")->at<u8>(c) != 0) == closed) return;
        Call k(c, "SetClosed"); k.setBool("closed", closed); k.setBool("countOpening", false); k.run(); return;
    }
}
static void overrideData(Obj& r, TArr<FInstancedStruct>& data) {
    if (!data.num) return; moveLid(r, data); if (!valid(r)) return; u8* o = reinterpret_cast<u8*>(r.o); std::vector<u64> keep; for (i32 off : r.ci->timerIds) keep.push_back(*reinterpret_cast<u64*>(o + off));
    Call c(r.o, "OverrideData"); if (!c.fn) return; std::swap(*static_cast<TArr<FInstancedStruct>*>(c.ptr("Data")), data); c.setBool("notify", true); c.run();
    for (size_t i = 0; i < keep.size(); i++) *reinterpret_cast<u64*>(o + r.ci->timerIds[i]) = keep[i];
    if (valid(r) && stickersLost(r.o, nullptr)) g_mend.push_back(r.g);
}
static void mendStickers() {                                                    // they go to the thing itself, and the game draws them anew
    auto v = std::move(g_mend); g_mend.clear();
    for (auto& g : v) {
        Obj* r = get(g); if (!r || !valid(*r) || !r->root || r->noMend || !stickersLost(r->o, r->root)) continue; Call c(r->o, "SerializeState"); c.run(); auto* st = static_cast<u8*>(c.ptr("State")); if (!st) continue; auto& d = dataOf(st); TmpState few; auto& f = dataOf(few.b);
        f.data = static_cast<FInstancedStruct*>(alloc(sizeof(FInstancedStruct) * 3, 16)); memset(f.data, 0, sizeof(FInstancedStruct) * 3); f.max = 3;
        for (const char* t : {"InteractiveObjectData_StickerReceiver", "InteractiveObjectData_Consumable", "InteractiveObjectData_StickerManager"}) for (i32 i = 0; i < d.num; i++) if (d[i].type && d[i].type->name == name(t)) { std::swap(f.data[f.num++], d[i]); break; }
        logf("stickers on a %s are back in their place", r->ci->name.c_str()); overrideData(*r, f); if (valid(*r)) r->noMend = stickersLost(r->o, nullptr);
    }
}
static bool stickersGone(TmpState& st) { return !entry(st.b, "InteractiveObjectData_StickerReceiver"); }
static void clearStickers(Obj& r) { UObject* c = COMP(r.o, "StickerReceiverComponent"); if (!c) return; FProperty* q = PROP(c, "StickerStates"); if (!setCount(&q->at<u8>(c))) return; Call k(c, "RemoveAllStickers"); k.setBool("Update", true); k.run(); }
static void setInner(Obj& r, const std::vector<FGuid>& ids) {
    UObject* c = COMP(r.o, "CompositionComponent"); if (!c) return; auto* cur = innerOf(r.o); Diff d = diffInner(std::vector<FGuid>(cur->data, cur->data + cur->num), ids.data(), i32(ids.size()));
    if (!d.full && d.add.empty() && d.del.empty()) return;
    auto call = [&](const char* f, const std::vector<FGuid>& v) { Call k(c, f); TArr<FGuid> t; t.data = const_cast<FGuid*>(v.data()); t.num = t.max = i32(v.size()); k.setCopy("uniqueIds", &t); k.run(); };
    if (!d.full && d.add.empty()) call("RemoveInnerStateByIDs", d.del); else if (!d.full && d.del.empty()) call("AddInnerStates", d.add); else call("SetInnerStates", ids);
}
void setContents(Obj& r, const std::vector<FGuid>& ids) { setInner(r, ids); }
void applyData(Obj& r, TArr<FInstancedStruct>& data) { overrideData(r, data); }
static void changeInner(Obj& r, const std::vector<FGuid>& next) {
    Applying quiet;
    std::vector<FGuid> del, add; auto* in = innerOf(r.o); if (!in) return; std::unordered_set<FGuid, GuidHash> A(in->data, in->data + in->num), B(next.begin(), next.end());
    for (i32 i = 0; i < in->num; i++) if (!B.count(in->data[i])) del.push_back(in->data[i]);
    for (auto& g : next) if (!A.count(g)) add.push_back(g);
    if (!policy::customInner(r, next, del, add)) setInner(r, next);
}
static void takeOut(const FGuid& g) {                                           // an object that is out in the world cannot also be inside something
    for (size_t k = 0; k < g_all.size(); k++) {
        Obj* r = g_all[k]; if (r->inner.empty() || (r->ci->flags & CF_Counter) || !valid(*r)) continue; auto* in = innerOf(r->o); if (!in) continue;
        bool hit = false; std::vector<FGuid> v; v.reserve(size_t(in->num)); for (i32 i = 0; i < in->num; i++) if (in->data[i] == g) hit = true; else v.push_back(in->data[i]);
        if (hit) { changeInner(*r, v); touch(*r); if (S.client()) { r->inner.erase(std::remove(r->inner.begin(), r->inner.end(), g), r->inner.end()); if (valid(*r)) { u64 p[P_COUNT]; fingerprint(*r, p); if (in->num == i32(r->inner.size())) r->part[P_Inner] = p[P_Inner]; } } }
    }
}
void despawn(const FGuid& g, bool toBank) {
    Obj* r = known(g); if (!r) return; UObject* o = r->o; bool ok = valid(*r); if (ok && mine(o)) players::dropLocal(o);
    if (ok && r->owner != S.me) remoteHeld(*r, false);                          // a block keeps its tag: it still ticks once on its way out and would fall apart there
    forget(r); if (ok) { Call c(o, "ReturnToPool"); c.set("stateHandling", u8(toBank ? 1 : 2)); c.run(); }
}
UObject* spawnFromBank(const FGuid& g, const FVector& p, const FQuat& q) { Call c(G.pool, "GetObjectFromId"); c.set("UniqueID", g); c.set("Location", p); c.set("Rotation", toRot(q)); c.run(); return c.ret<UObject*>(); }
static void freeze(Obj& r, bool on) { if (frozen(r.o) == on) return; Applying quiet; Call c(r.o, "SetFrozen"); c.setBool("frozen", on); c.run(); }
// At rest: a normal physics body again. Not so a client's table, rack, washer or counter. As a loose body it stood between things that do not give way (what another PC moves, what is held still):
// they pressed it into the floor and shook it, and everything on it with it. It is held still exactly where the host has it, until somebody picks it up or drives off with the cart it lies in.
static void settle(Obj& r, u8 flags) {
    if (S.host()) ourTurn(r); else remoteHeld(r, false);
    freeze(r, (flags & X_Frozen) != 0); const bool falls = (flags & X_Sim) != 0, sim = falls && !(S.client() && r.ci->flags & CF_Heavy); r.puppet = r.interp = false; r.parked = falls && !sim; if (falls) r.body = true; if (simulating(r) != sim) simulate(r.o, sim);
    if (sim && S.client()) sleep(r);                                            // the host has nobody who could tell it that something falls
    r.moving = false; r.restFlags = flags; if (r.root) r.last = r.auth = r.anchor = worldXf(r.root); r.tFix = S.now;
}
// Host: what a client moved is ours again. It may be in the middle of the air, so it must not go to sleep where it is.
static void takeBack(Obj& r, u8 flags) { r.owner = 0; r.restPending = false; settle(r, flags); if (flags & X_Sim) wake(r); r.moving = true; r.tMove = r.tAnchor = S.now; r.anchor = r.last; outOwn(r); }
struct SpawnInfo { FVector p; FQuat q; float scale; u8 owner, flags; u64 hash; };
static Obj* applySpawn(TmpState& st, const SpawnInfo& i) {
    FGuid g = idOf(st.b); Obj* r = known(g); if (r && !valid(*r)) { forget(r); r = nullptr; }
    if (r && r->o->cls != *reinterpret_cast<UClass**>(st.b + SL().loaded)) { despawn(g, false); r = nullptr; }
    if (!r) {
        Call c(G.pool, "GetObjectFromState"); c.setCopy("State", st.b); c.set("Location", i.p); c.set("Rotation", toRot(i.q)); c.run(); UObject* o = c.ret<UObject*>();
        if (!o) { logf("could not create %s", str(reinterpret_cast<FName*>(st.b + SL().cls + 8)[1]).c_str()); return nullptr; }
        if (!(guidOf(o) == g)) { Call k(o, "OverrideUniqueId"); k.set("UniqueID", g); k.run(); }
        reused(o); if (Obj* q = get(g)) forget(q);
        r = make(o);
    } else {
        u64 a0[P_COUNT], a1[P_COUNT]; fingerprint(*r, a0);
        if (whole(a0) != i.hash) {
            filterStatusTags(st.b, true, r->o); std::vector<FGuid> in; if (auto* a = innerOfState(st.b)) in.assign(a->data, a->data + a->num);
            if (!(r->ci->flags & CF_NoInner)) changeInner(*r, in); if (!valid(*r)) return nullptr; if (stickersGone(st)) clearStickers(*r);
            if (!policy::customData(*r, 0xFFFF, dataOf(st.b))) overrideData(*r, dataOf(st.b)); if (!valid(*r)) return nullptr;
            fingerprint(*r, a1); u32 ch = 0; for (int k = 0; k < P_COUNT; k++) if (a0[k] != a1[k]) ch |= 1u << k; if (ch) policy::afterState(*r, ch); if (!valid(*r)) return nullptr;
        }
        refreshBase(*r);
    }
    r->quiet = S.now + 0.35; r->hostHash = i.hash; r->restFlags = i.flags & (X_Sim | X_Frozen); if (i.flags & X_Sim) r->body = true; if (S.client() && mine(r->o)) { r->tClaim = -100; return r; }      // we have just taken it, and say so once more. If the host does not agree, we will hear
    r->owner = i.owner; if (!(i.flags & X_Held) && fastened(*r)) return r;
    if ((i.flags & (X_Held | X_Moving)) && r->owner != S.me) {
        setPuppet(*r, true); remoteHeld(*r, (i.flags & X_Held) != 0); teleport(*r, i.p, i.q); r->tMove = S.now;
    } else if ((i.flags & X_Moving) && r->owner == 0 && S.client()) { setPuppet(*r, true); teleport(*r, i.p, i.q); r->tMove = S.now; }
    else if (!mine(r->o)) { if (S.client() && r->owner == S.me) r->owner = 0; if (r->root && differs(i.p, i.q, r->last, 0.3)) teleport(*r, i.p, i.q); settle(*r, i.flags); }
    if (r->root) r->auth = r->last;
    return r;
}
static void correct(Peer& p, const FGuid& g) { stats.rejects++; for (auto& f : g_fix) if (f.first == p.id && f.second == g) return; g_fix.push_back({p.id, g}); }
static void sendCorrections() {                                                 // host -> one client: this is how it really is
    auto v = std::move(g_fix); g_fix.clear();
    for (auto& f : v) {
        Peer* p = peer(f.first); if (!p || p->st != Phase::Live) continue; Obj* r = get(f.second); if (r && !valid(*r)) r = nullptr;
        Writer w; w.pod(f.second); w.u8_(r != nullptr); send(*p, M_Reject, w); if (r) { outSpawn(*r); flush(-1, p); }
    }
}
static void hBank(Peer& from, Reader& r) {
    u64 n = r.var(); Writer fwd; u32 nf = 0;
    for (u64 i = 0; i < n && !r.bad; i++) {
        TmpState st; readState(r, st.b); if (r.bad) break; FGuid g = idOf(st.b); u64 was = storedHash(g); bankStore(st.b); u8* s = bankFind(g); if (!s) continue; g_bankSent[g] = stateHash(s); if (was && was != storedHash(g)) g_washed.insert(g);
        if (S.host() && S.peers.size() > 1) { writeState(fwd, s); nf++; }
    }
    if (nf && g_batch) { O.bank.raw(fwd.b.data(), fwd.b.size()); O.nBank += nf; }
    else if (nf) { Writer m; m.var(nf); m.raw(fwd.b.data(), fwd.b.size()); broadcast(M_Bank, m, true, from.id); }
}
static void hSpawn(Peer& from, Reader& r) {
    u64 n = r.var(); std::vector<FGuid> again;
    for (u64 k = 0; k < n && !r.bad; k++) {
        bool newer = false; TmpState st; readState(r, st.b); SpawnInfo i; rXf(r, i.p, i.q); i.scale = r.pod<float>(); i.owner = r.u8_(); i.flags = r.u8_(); i.hash = r.pod<u64>(); if (r.bad) return; FGuid g = idOf(st.b);
        if (S.host()) {
            Obj* e = get(g); const bool had = e && valid(*e); e = known(g); if (e && valid(*e) && !had) { e->news = true; e->tMade = S.now; }
            if (e && valid(*e) && e->owner == 0 && S.now - e->tMade < 2) continue;      // both have just made it: ours counts, and the other PC hears of it
            if (e && valid(*e) && e->owner != from.id && (e->held || mine(e->o) || e->owner != 0)) { logf("host: %s wanted %s, but someone else has it", from.name.c_str(), e->ci->name.c_str()); correct(from, g); continue; }
            i.owner = from.id; i.flags |= X_Moving; g_limbo.erase(g);
            if (!e) { u8* s = bankFind(g); auto sent = g_bankSent.find(g); if (s && sent != g_bankSent.end() && stateHash(s) != sent->second) { Writer w; writeState(w, s); Reader c(w.b.data(), w.b.size()); readState(c, st.b); newer = !c.bad; } }
        }
        std::vector<FGuid> in; if (S.host()) if (auto* a = innerOfState(st.b)) in.assign(a->data, a->data + a->num);
        takeOut(g); Obj* o = applySpawn(st, i); if (!o) continue; for (auto& x : in) g_into.push_back({x, g});
        if (newer) { logf("%s took out a %s before its last changes had arrived", from.name.c_str(), o->ci->name.c_str()); again.push_back(g); }
        if (S.host() && S.peers.size() > 1) outSpawn(*o);
    }
    if (S.host()) flush(from.id);
    for (auto& g : again) if (Obj* o = get(g)) { for (int q = 0; q < P_COUNT; q++) if (q != P_Inner) o->part[q] ^= 1; o->tSent = -100; o->quiet = 0; touch(*o); }      // the next scan tells everybody
}
static void hDespawn(Peer& from, Reader& r) {
    u64 n = r.var();
    for (u64 k = 0; k < n && !r.bad; k++) {
        FGuid g = r.pod<FGuid>(); bool bank = r.u8_(); u8 owner = r.u8_(); TmpState st; if (bank) readState(r, st.b); if (r.bad) return;
        if (S.host()) { Obj* e = get(g); auto k = g_kept.find(g); if (e && valid(*e) && e->owner != from.id && (e->held || mine(e->o) || (k != g_kept.end() && S.now - k->second < 3))) { correct(from, g); continue; } }
        despawn(g, bank); if (bank) { bankStore(st.b); if (u8* s = bankFind(g)) g_bankSent[g] = stateHash(s); }
        if (S.host()) { if (bank) g_limbo[g] = from.id; if (S.peers.size() > 1) outGone(g, owner); }
    }
    if (S.host()) flush(from.id);
}
static void askFor(const FGuid& g) { static std::unordered_map<FGuid, double, GuidHash> last; double& t = last[g]; if (S.now - t < 1.0) return; t = S.now; Writer w; w.var(1); w.pod(g); broadcast(M_Want, w); }
static std::vector<std::pair<FGuid, u32>> g_conflicts;                         // host: contents that changed on both sides at the same time
static void hState(Peer& from, Reader& r) {
    u64 n = r.var();
    for (u64 k = 0; k < n && !r.bad; k++) {
        FGuid g = r.pod<FGuid>(); u16 mask = r.pod<u16>(); u64 hash = r.pod<u64>(); Obj* o = get(g); if (o && !valid(*o)) o = nullptr; if (!o) if (UObject* q = objByGuid(g)) if (alive(q) && !getBool(q, "bVisual")) o = adopt(q);
        bool conflict = false, inner = (mask >> P_Inner) & 1; u64 wantInner = 0; std::vector<FGuid> del, add; bool full = false;
        if (inner) {
            full = r.u8_(); wantInner = r.pod<u64>();
            auto rd = [&](std::vector<FGuid>& v) { u64 c = r.var(); if (r.bad || c > r.left() / 16) { r.bad = true; return; } v.resize(c); r.raw(v.data(), c * 16); };
            if (!full) rd(del); rd(add); if (r.bad) return;
        }
        TmpState tmp; auto& data = dataOf(tmp.b);
        if (mask & ~(1u << P_Inner)) {
            u64 e = r.var(); if (r.bad || e > 16) { r.bad = true; return; }
            data.data = static_cast<FInstancedStruct*>(alloc(sizeof(FInstancedStruct) * 16, 16)); memset(data.data, 0, sizeof(FInstancedStruct) * 16); data.max = 16; for (u64 i = 0; i < e && !r.bad; i++) { data.num++; r.inst(data[data.num - 1]); } if (r.bad) return;
        }
        if (!o) { if (S.client()) askFor(g); else correct(from, g); continue; }
        u64 before[P_COUNT]; fingerprint(*o, before); bool same = whole(before) == hash;
        if (inner) {
            auto* in = innerOf(o->o); std::vector<FGuid> cur, next; if (in) cur.assign(in->data, in->data + in->num);
            if (full) {
                next = add;
                if (S.client()) { Diff m = diffInner(o->inner, cur.data(), i32(cur.size())); if (!m.full) { for (auto& d : m.del) next.erase(std::remove(next.begin(), next.end(), d), next.end()); for (auto& a : m.add) if (std::find(next.begin(), next.end(), a) == next.end()) next.push_back(a); } }
                o->inner = add;
            } else {
                std::unordered_set<FGuid, GuidHash> D(del.begin(), del.end()), C(cur.begin(), cur.end()); for (auto& x : cur) if (!D.count(x)) next.push_back(x);
                if (S.host()) for (auto& x : del) if (!C.count(x)) { conflict = true; Obj* e = get(x); if (!e || e->owner != from.id) correct(from, x); }
                for (auto& a : add) if (!C.count(a)) next.push_back(a);
                std::vector<FGuid> b; std::unordered_set<FGuid, GuidHash> B; for (auto& x : o->inner) if (!D.count(x)) { b.push_back(x); B.insert(x); } for (auto& a : add) if (!B.count(a)) b.push_back(a); o->inner = b;
            }
            if (S.host()) for (auto& a : add) { g_limbo.erase(a); g_into.push_back({a, g}); }
            if (!policy::customInner(*o, next, del, add)) setInner(*o, next);
        }
        if ((mask >> P_Stickers & 1) && !same && valid(*o) && stickersGone(tmp)) clearStickers(*o);
        if (data.num && !same && valid(*o)) { filterStatusTags(tmp.b, true, o->o); if (!policy::customData(*o, mask, dataOf(tmp.b))) overrideData(*o, dataOf(tmp.b)); }
        if (!valid(*o)) continue;                                               // it reacted by turning into something else; the next scan reports that
        u64 now[P_COUNT]; fingerprint(*o, now); u32 changed = 0; for (int i = 0; i < P_COUNT; i++) if (now[i] != before[i]) changed |= 1u << i;
        if (changed) { policy::afterState(*o, changed); if (!valid(*o)) continue; fingerprint(*o, now); }
        if (S.client()) {
            for (int i = 0; i < P_COUNT; i++) if (i != P_Inner) o->part[i] = now[i]; else if (inner) o->part[i] = innerHash(o->inner.data(), i32(o->inner.size()));
            o->quiet = S.now + 0.35; o->hostHash = hash;
            if (inner && o->part[P_Inner] != wantInner) { if (++o->fixes < 6) askFor(g); } else if (inner) o->fixes = 0;
        } else {
            if (inner && now[P_Inner] != wantInner) conflict = true;
            if (g_batch) { if (S.peers.size() > 1) outState(*o, mask, now, true); if (conflict) g_conflicts.push_back({g, mask | (1u << P_Inner)}); }
            else if (S.peers.size() > 1 || conflict) { outState(*o, conflict ? mask | (1u << P_Inner) : mask, now, true); flush(conflict ? -1 : int(from.id)); }
            for (int i = 0; i < P_COUNT; i++) if (mask >> i & 1) o->part[i] = now[i]; if (inner) copyInner(*o);
        }
    }
}
// Here it still lies in the world, but the client that looks after it has put it into something. That it is gone from the world is told a moment later by versions before 1.2.4. Its state is the one that the client has stored.
static void putAway(const FGuid& g, u8 client) {
    Writer w; if (u8* s = bankFind(g)) writeState(w, s); despawn(g, true);
    if (!w.b.empty()) { TmpState st; Reader r(w.b.data(), w.b.size()); readState(r, st.b); if (!r.bad) bankStore(st.b); if (u8* s = bankFind(g)) g_bankSent[g] = stateHash(s); }
    if (S.peers.size() > 1) outGone(g, client);
}
// Host: what a client has put into something must not be anywhere else as well. Two players may have reached into one pile at the same moment, or the host has poured
// that pile into another one meanwhile. What somebody else holds keeps what is in it, and what lies about by itself stays. Otherwise the client is right.
static void noDoubles(Peer& from) {
    if (g_into.empty()) return; scanList();                                     // what our own player has just taken counts too
    for (auto it = g_kept.begin(); it != g_kept.end();) if (S.now - it->second > 5) it = g_kept.erase(it); else ++it;
    std::unordered_map<FGuid, FGuid, GuidHash> to; for (auto& p : g_into) if (Obj* t = get(p.second)) if (valid(*t)) to[p.first] = p.second; g_into.clear();
    std::unordered_map<FGuid, std::unordered_set<FGuid, GuidHash>, GuidHash> lost; std::vector<FGuid> away;
    for (auto& t : to) if (Obj* w = get(t.first)) if (valid(*w)) { if (w->owner == from.id && !mine(w->o) && !(t.first == t.second)) away.push_back(t.first); else { lost[t.second].insert(t.first); g_kept[t.first] = S.now; } }
    for (auto& g : away) putAway(g, from.id);
    for (size_t k = 0; k < g_all.size(); k++) {
        Obj* q = g_all[k]; if ((q->ci->flags & CF_Counter) || !valid(*q)) continue; auto* in = innerOf(q->o); if (!in || !in->num) continue; std::vector<FGuid> twice, rest;
        for (i32 i = 0; i < in->num; i++) { auto it = to.find(in->data[i]); (it != to.end() && !(it->second == q->g) ? twice : rest).push_back(in->data[i]); }
        if (twice.empty()) continue;
        if (mine(q->o) || (q->owner != from.id && (q->held || q->owner != 0))) for (auto& g : twice) lost[to[g]].insert(g); else { changeInner(*q, rest); touch(*q); }
    }
    for (auto& l : lost) {
        Obj* t = get(l.first); auto* in = t && valid(*t) ? innerOf(t->o) : nullptr; if (!in) continue; std::vector<FGuid> rest; for (i32 i = 0; i < in->num; i++) if (!l.second.count(in->data[i])) rest.push_back(in->data[i]);
        logf("%s took %zu things that somebody else has already: %zu stay in the %s", from.name.c_str(), l.second.size(), rest.size(), t->ci->name.c_str());
        if (rest.empty() && (t->ci->flags & CF_Loose)) { outGone(l.first, 0); despawn(l.first, false); continue; }
        changeInner(*t, rest); if (!valid(*t)) continue; u64 now[P_COUNT]; fingerprint(*t, now); outState(*t, 1u << P_Inner, now, true);
    }
    flush();
}
static void hBatch(Peer& from, Reader& r) {
    g_batch++; g_conflicts.clear();
    while (r.left() && !r.bad) {
        u8 t = r.u8_(); u32 n = r.pod<u32>(); if (r.bad || n > r.left()) { r.bad = true; break; } Reader q(r.p, n); r.p += n;
        if (t == M_Bank) hBank(from, q); else if (t == M_State) hState(from, q); else if (t == M_Spawn) hSpawn(from, q); else if (t == M_Despawn) hDespawn(from, q); else q.bad = true; if (q.bad) r.bad = true;
    }
    g_batch--; if (!S.host()) return; flush(from.id); noDoubles(from);
    for (auto& c : g_conflicts) if (Obj* o = get(c.first)) if (valid(*o)) { u64 now[P_COUNT]; fingerprint(*o, now); outState(*o, c.second, now, true); }
    if (!g_conflicts.empty()) flush();
}
static void queueInterp(Obj& r, const FVector& p, const FQuat& q) {
    if (dist2(p, r.last.pos) > 400.0 * 400.0) { teleport(r, p, q); r.t0 = r.t1 = S.now; return; }
    double gap = std::clamp(S.now - r.t0, 0.02, 0.26); r.p0 = r.last.pos; r.q0 = r.last.rot; r.p1 = p; r.q1 = q; r.t0 = S.now; r.t1 = S.now + gap * 1.15; r.interp = true;
}
static void hMove(Peer& from, Reader& r) {
    u32 seq = r.pod<u32>(), n = r.pod<u16>(), m = 0; Writer relay; u32& last = g_lastSeq[from.id]; if (seq <= last) return; last = seq;
    for (u32 k = 0; k < n && !r.bad; k++) {
        FGuid g = r.pod<FGuid>(); float f[3]; i16 h[4]; r.raw(f, 12); r.raw(h, 8); if (r.bad) return;
        FVector p{f[0], f[1], f[2]}; FQuat q{h[0] / 32767.0, h[1] / 32767.0, h[2] / 32767.0, h[3] / 32767.0}; double l = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w); if (!std::isfinite(p.x + p.y + p.z) || l < 0.5) continue; q = {q.x / l, q.y / l, q.z / l, q.w / l};
        Obj* o = get(g); if (!o || !valid(*o) || (S.host() ? o->owner != from.id : o->owner == S.me) || (!o->held && fastened(*o))) continue;
        if (seq <= o->restSeq && from.id == o->restFrom) continue;               // older than the resting place we already know
        if (!o->puppet) setPuppet(*o, true);
        o->restPending = false; queueInterp(*o, p, q); o->tMove = S.now;
        if (S.host()) { relay.pod(g); relay.raw(f, 12); relay.raw(h, 8); m++; }
    }
    if (m && S.peers.size() > 1) { Writer w; w.pod(++g_moveSeq); w.pod(u16(m)); w.raw(relay.b.data(), relay.b.size()); broadcast(M_Move, w, false, from.id); }
}
static void outRest(Obj& r, int except = -1) { u8 fl = flagsOf(r) & (X_Sim | X_Frozen); Writer w; w.pod(r.g); wXf(w, r.last); w.u8_(fl); w.pod(g_moveSeq); broadcast(M_Rest, w, true, except); r.auth = r.last; r.restFlags = fl; }
void sayRest(Obj& r) { if (r.puppet && !r.held) { r.puppet = r.interp = r.restPending = false; r.owner = 0; outOwn(r); } if (r.root) r.last = worldXf(r.root); r.moving = r.dirtyXf = false; outRest(r); }      // also what a client has just thrown: our player has pinned it in the air
bool applying() { return g_applying > 0; }
bool inCharge(UObject* o) { Obj* r = get(o); return !r || r->news || r->owner == S.me; }      // no record: made here a moment ago
static void vel(const Obj& r, FVector& v, FVector& a) {
    if (!r.root || !isA(r.root, primClass())) return;
    { Call c(r.root, "GetPhysicsLinearVelocity"); c.run(); v = c.ret<FVector>(); } { Call c(r.root, "GetPhysicsAngularVelocityInDegrees"); c.run(); a = c.ret<FVector>(); }
}
static void setVel(const Obj& r, const FVector& v, const FVector& a) {
    if (!r.root || !isA(r.root, primClass())) return;
    { Call c(r.root, "SetPhysicsLinearVelocity"); c.set("NewVel", v); c.run(); } { Call c(r.root, "SetPhysicsAngularVelocityInDegrees"); c.set("NewAngVel", a); c.run(); }
}
// Client: the host finishes every movement. If two PCs simulate parts of one pile, they push each other's frozen copies around forever.
static void handOver(Obj& r) {
    FVector v{}, a{}; vel(r, v, a); Writer w; w.pod(r.g); wXf(w, r.last); w.u8_(X_Sim | X_Moving); w.pod(g_moveSeq); w.pod(v); w.pod(a); broadcast(M_Rest, w);
    r.owner = 0; r.moving = r.dirtyXf = false; r.auth = r.last; r.restFlags = X_Sim; setPuppet(r, true); r.tMove = S.now;
}
static void hRest(Peer& from, Reader& r) {
    FGuid g = r.pod<FGuid>(); FVector p; FQuat q; if (!rXf(r, p, q)) return; u8 fl = r.u8_(); u32 seq = r.pod<u32>(); if (r.bad) return;
    Obj* o = get(g); if (!o || !valid(*o) || (!o->held && fastened(*o))) return; o->restSeq = seq; o->restFrom = from.id;
    if (S.host() ? o->owner != from.id : (mine(o->o) || (o->owner == S.me && S.now - o->tClaim < 1.0))) return;
    if (o->held) remoteHeld(*o, false);
    if (fl & X_Moving || (S.host() && !(fl & X_Frozen) && o->body && !hangsOn(*o))) {      // the client let go of something that still moves a little: go on from there. Also when it says that the thing has no physics: here it has, and it may be in the air
        FVector v{}, a{}; if (fl & X_Moving) { v = r.pod<FVector>(); a = r.pod<FVector>(); } if (r.bad || !S.host() || !std::isfinite(v.x + v.y + v.z + a.x + a.y + a.z)) return;
        freeze(*o, false); place(o->o, p, q); o->puppet = o->interp = o->restPending = false; o->owner = 0; simulate(o->o, true); setVel(*o, v, a); wake(*o); o->last = o->anchor = worldXf(o->root); o->tAnchor = S.now; o->moving = o->dirtyXf = true; o->tMove = S.now; outOwn(*o, from.id); return;      // not to that client: it knows, and may have taken the thing again meanwhile
    }
    if (!o->puppet) setPuppet(*o, true);
    queueInterp(*o, p, q); o->restPending = true; o->restFlags = fl; o->tRest = std::max(o->t1, S.now); o->owner = 0; o->tMove = S.now;
    if (S.host() && S.peers.size() > 1) { Writer w; w.pod(g); FTransform t; t.pos = p; t.rot = q; wXf(w, t); w.u8_(fl); w.pod(g_moveSeq); broadcast(M_Rest, w, true, from.id); }
}
// who controls an object: [guid][owner][held]
static void outOwn(Obj& r, int except) { Writer w; w.pod(r.g); w.u8_(r.owner); w.u8_(r.held); broadcast(M_Own, w, true, except); }
static void hOwn(Peer& from, Reader& r) {
    FGuid g = r.pod<FGuid>(); u8 owner = r.u8_(); bool held = r.u8_(); if (r.bad) return; Obj* o = get(g); if (o && !valid(*o)) o = nullptr;
    if (!o) { if (S.host()) correct(from, g); else askFor(g); return; }
    if (S.host()) {
        if (o->owner != from.id && (o->held || mine(o->o))) { correct(from, g); return; }
        if (o->owner != from.id) o->restFlags = flagsOf(*o) & X_Sim ? X_Sim : 0;
        if (held) o->restFlags = X_Sim;
        o->owner = from.id; setPuppet(*o, true); remoteHeld(*o, held); o->restPending = false; o->tMove = S.now; if (S.peers.size() > 1) outOwn(*o, from.id); return;
    }
    if (owner == S.me) { o->owner = S.me; return; }
    if (mine(o->o)) { if (!held) { o->tClaim = -100; return; } players::dropLocal(o->o); }      // in our hands, but the host has not heard of that yet, or has forgotten it: tell it again
    if (o->owner == S.me && !o->puppet) o->held = false;
    o->owner = owner; o->restPending = false; if (owner || held) setPuppet(*o, true); remoteHeld(*o, held); o->tMove = S.now;
}
static void hReject(Peer&, Reader& r) {
    if (!S.client()) return; FGuid g = r.pod<FGuid>(); bool exists = r.u8_(); if (r.bad) return; Obj* o = get(g); if (!o) return;
    logf("host corrected %s (exists there: %d)", o->ci->name.c_str(), exists); if (valid(*o) && mine(o->o)) players::dropLocal(o->o);
    if (!exists) { despawn(g, false); return; }
    if (o->held && o->owner != S.me) remoteHeld(*o, false);                     // undo the blocking too, not only the flag
    o->owner = 0; o->held = false;
}
void claimLocal(Obj& r, bool held) {
    bool fresh = r.owner != S.me; if (!fresh && r.held == held && S.now - r.tClaim < 5) return;
    if (r.puppet || (r.held && fresh)) { bool was = r.held; r.puppet = false; r.interp = false; r.restPending = false; if (was && fresh) { if (!held) heldTag(r.o, false); collide(r.o, true); pickable(r, true); } if (!held) simulate(r.o, true); }
    if (r.parked) { r.parked = false; if (!held) simulate(r.o, true); }          // held: one thing alone hangs on the hand, and the game switches it on itself when it is put down. For several see grabbed()
    r.owner = S.me; r.held = held; r.tClaim = r.tFree = r.tFast = r.tMove = S.now; r.moving = true; touch(r); if (talking() && !r.news) outOwn(r);
}
void releaseLocal(Obj& r) { r.held = false; r.owner = S.me; r.moving = true; r.tMove = r.tClaim = r.tFree = r.tFast = S.now; touch(r); if (talking() && !r.news) outOwn(r); }
// Several things in both hands are pulled along by their physics, and the game takes it for granted that these are on. If they are off, because it lay parked or somebody else moved it,
// the thing is put in front of the player once and stays there: it does not follow the hands, and it goes on hanging in the air when they let go.
void grabbed(Obj& r) { if (S.now - r.tBody < 0.5 && r.tBody >= r.tClaim) return; r.tBody = S.now; if (!hangsOn(r) && !simulating(r)) simulate(r.o, true); r.body = true; }
void giveHeld(u8 id, const std::vector<FGuid>& ids) {
    Peer* p = peer(id); if (!p) return; scanNowAll(); flush();
    for (auto& g : ids) if (Obj* r = get(g)) { r->owner = id; r->restFlags = X_Sim; setPuppet(*r, true); remoteHeld(*r, true); if (S.peers.size() > 1) outOwn(*r, id); }
    Writer w; w.var(ids.size()); for (auto& g : ids) w.pod(g); send(*p, M_Grant, w);
}

// ---- full comparison with the host, after joining and every now and then
static void sendTable(Peer* only) {
    Writer w; w.var(g_all.size());
    for (auto* r : g_all) { u64 p[P_COUNT]; fingerprint(*r, p); w.pod(r->g); w.pod(whole(p)); wXf(w, r->last); w.u8_(r->owner); w.u8_(flagsOf(*r)); }
    if (only) send(*only, M_Table, w); else broadcast(M_Table, w);
}
static void sendBankTable(Peer& p) {
    std::vector<std::pair<FGuid, u64>> v; i32 vo = bankProp()->mapLayout[0];
    eachSetSlot(bankMap(), bankProp()->mapLayout[3], [&](u8* e, i32) { u64 h = stateHash(e + vo); FGuid g = *reinterpret_cast<FGuid*>(e); v.push_back({g, h}); g_bankSent[g] = h; });
    Writer w; w.var(v.size()); for (auto& x : v) { w.pod(x.first); w.pod(x.second); } send(p, M_BankTable, w);
}
static void hBankTable(Peer&, Reader& r) {
    if (!S.client()) return; u64 n = r.var(); std::vector<FGuid> want; g_bankSent.clear(); size_t same = 0;
    for (u64 i = 0; i < n && !r.bad; i++) { FGuid g = r.pod<FGuid>(); u64 h = r.pod<u64>(); u8* s = bankFind(g); if (s && stateHash(s) == h) { same++; g_bankSent[g] = h; } else want.push_back(g); }
    logf("bank: %zu of %llu stored items match, asking for %zu", same, (unsigned long long)n, want.size()); if (want.empty()) return;
    Writer w; w.var(want.size()); for (auto& g : want) w.pod(g); broadcast(M_BankWant, w);
}
static void hBankWant(Peer& p, Reader& r) {
    if (!S.host()) return; u64 n = r.var(); Writer w; u32 c = 0; for (u64 i = 0; i < n && !r.bad; i++) if (u8* s = bankFind(r.pod<FGuid>())) { writeState(w, s); c++; }
    if (c) { Writer m; m.var(c); m.raw(w.b.data(), w.b.size()); send(p, M_Bank, m); }
}
static void hTable(Peer&, Reader& r) {
    if (!S.client()) return; u64 n = r.var(); std::unordered_set<FGuid, GuidHash> have; Writer want; u32 nw = 0, moved = 0; bool first = !g_ready; g_ready = true; std::string why;
    for (u64 i = 0; i < n && !r.bad; i++) {
        FGuid g = r.pod<FGuid>(); u64 h = r.pod<u64>(); FVector p; FQuat q; if (!rXf(r, p, q)) return; u8 owner = r.u8_(), fl = r.u8_(); have.insert(g); Obj* o = get(g); if (o && !valid(*o)) o = nullptr;
        if (!o) { want.pod(g); nw++; why += " +new"; continue; }
        if (mine(o->o) || (o->owner == S.me && S.now - o->tClaim < 10)) continue;
        u64 m[P_COUNT]; fingerprint(*o, m); if (whole(m) != h && o->hostHash != h) { want.pod(g); nw++; if (why.size() < 400) why += " " + o->ci->name; } else o->hostHash = h;
        if (!(fl & X_Held) && fastened(*o)) continue;
        if (owner == S.me) continue;                                             // it is ours, or the host had not heard yet that we have given it back
        if (fl & (X_Held | X_Moving)) { o->owner = owner; o->restFlags = fl & (X_Sim | X_Frozen); if (!o->puppet) { setPuppet(*o, true); teleport(*o, p, q); o->tMove = S.now; } remoteHeld(*o, (fl & X_Held) != 0); continue; }
        const bool ghost = o->held; if (o->puppet && !ghost && !first) continue;      // ghost: the host says that nobody holds it
        o->owner = 0; if (!o->root) continue; o->last = worldXf(o->root); const bool still = o->ci->flags & CF_Heavy && fl & X_Sim; bool off = still ? differs(p, q, o->last, 0.02, 0.9999995) : first ? differs(p, q, o->last, 0.5) : differs(p, q, o->last, 1.2, 0.9998);      // later on no stricter than motion(), or it would shake every heap each time
        if (off) { teleport(*o, p, q); moved++; } if (off || first || ghost || frozen(o->o) != ((fl & X_Frozen) != 0)) settle(*o, fl); o->auth = o->last; o->auth.pos = p; o->auth.rot = q;
    }
    if (r.bad) return;
    std::vector<FGuid> extra; for (auto* o : g_all) if (!have.count(o->g) && o->owner == 0 && (first || S.now - o->born > 2) && !(o->ci->flags & CF_LocalOnly)) extra.push_back(o->g); for (auto& g : extra) despawn(g, true);
    if (first || nw || moved || !extra.empty()) logf("table: %llu objects, %u to fetch, %u moved, %zu removed;%s", (unsigned long long)n, nw, moved, extra.size(), why.c_str());
    if (nw) { Writer w; w.var(nw); w.raw(want.b.data(), want.b.size()); broadcast(M_Want, w); }
}
static void hWant(Peer& p, Reader& r) { if (!S.host()) return; u64 n = r.var(); for (u64 i = 0; i < n && !r.bad; i++) { FGuid g = r.pod<FGuid>(); if (Obj* o = get(g)) outSpawn(*o); else correct(p, g); } flush(-1, &p); }

void onPeerLive(Peer& p) { g_lastSeq.erase(p.id); for (auto* r : g_all) if (r->restFrom == p.id) r->restFrom = 255; flush(); sendBankTable(p); sendTable(&p); }
void onLive() { g_ready = false; scanList(); }                                  // know our own objects before the host's table arrives
static UObject* layDown(const FGuid& g, FVector at, int i) { at.x += (i % 5) * 12 - 24; at.y += (i / 5 % 5) * 12 - 24; at.z += 20 + i / 25 * 12; return spawnFromBank(g, at, FQuat{}); }
void onPeerGone(const Peer& p) {                                                // everything the player controlled goes back to the world
    for (auto* r : g_all) if (r->owner == p.id && valid(*r)) takeBack(*r, r->restFlags | X_Sim);
    std::vector<FGuid> v; for (auto& k : g_limbo) if (k.second == p.id) v.push_back(k.first);
    FVector at; int i = 0; bool known = players::lastPosition(p.id, at);
    for (auto& g : v) { g_limbo.erase(g); if (known && players::inInventory(p.id, g) && !get(g)) layDown(g, at, i++); }
    if (i) notice(p.name + "'s things were left where they stood");
}
// What the others have put away exists only in the host's store of states, and nothing in a save would point to it. So while the game collects the
// world for a save these things lie at their owners' feet; before anybody can see it they are gone again.
static std::vector<FGuid> g_laid;
void beforeSave() {
    if (!S.host() || !g_laid.empty()) return; std::unordered_map<int, int> n; FVector at;
    for (auto& k : g_limbo) if (!get(k.first) && players::inInventory(k.second, k.first) && players::lastPosition(k.second, at) && layDown(k.first, at, n[k.second]++)) g_laid.push_back(k.first);
}
void afterSave() { for (auto& g : g_laid) if (UObject* o = objByGuid(g)) { Call c(o, "ReturnToPool"); c.set("stateHandling", u8(1)); c.run(); } g_laid.clear(); }
void shutdown() { for (auto* r : g_all) if (valid(*r) && (r->parked || (r->owner != S.me && (r->puppet || r->held)))) { ourTurn(*r); r->puppet = r->parked = false; simulate(r->o, true); } policy::shutdown(); reset(); }

// ---- per tick
static void scanList() {
    g_stamp++; auto& l = objectsList(); std::vector<Obj*> fresh, dead;
    for (i32 i = 0; i < l.num; i++) {
        UObject* o = l[i]; if (!alive(o)) continue; auto it = g_ptr.find(o);
        if (it != g_ptr.end()) { Obj* r = it->second; if (r->g == guidOf(o)) { r->seen = g_stamp; if (r->news) { r->news = false; fresh.push_back(r); } continue; } dead.push_back(r); g_ptr.erase(it); }
        if (!guidOf(o).valid() || getBool(o, "bVisual")) continue;
        if (Obj* prev = get(guidOf(o))) {
            if (prev->o != o && valid(*prev) && objByGuid(prev->g) == prev->o) {         // two actors with one id: the game's own table decides which one counts
                static std::unordered_map<UObject*, FGuid> told; if (!(told[o] == guidOf(o))) { told[o] = guidOf(o); logf("two objects with one id: %s", prev->ci->name.c_str()); } continue;
            }
            dead.push_back(prev); prev->seen = g_stamp;
        }
        fresh.push_back(make(o));
    }
    for (auto* r : g_all) if (r->seen != g_stamp) dead.push_back(r);
    std::sort(dead.begin(), dead.end()); dead.erase(std::unique(dead.begin(), dead.end()), dead.end()); std::vector<std::pair<FGuid, u8>> gone;
    for (auto* r : dead) {
        bool same = false; for (auto* f : fresh) if (f->g == r->g) { f->owner = r->owner; f->held = r->held; same = true; }
        if (!same && !(r->ci->flags & CF_LocalOnly)) gone.push_back({r->g, r->owner});
        forget(r);
    }
    for (auto* f : fresh) g_id[f->g] = f;
    for (auto& v : g_vanished) if (!get(v.first)) gone.push_back(v); g_vanished.clear();
    if (!talking() || (fresh.empty() && gone.empty())) return;
    // whatever things came out of or went into changes in the same batch
    for (auto* c : g_all) { auto* in = innerOf(c->o); if (in && (in->num != i32(c->inner.size()))) { c->tSent = -1; scanNow(*c); } }
    for (auto* r : fresh) {
        if (r->ci->flags & CF_LocalOnly) continue; r->moving = true; r->tMove = r->tMade = S.now; touch(*r);
        if (S.client()) { r->owner = S.me; r->tClaim = r->tFree = r->tFast = S.now; r->held = mine(r->o); }      // the first moments of its fall are ours
        refreshBase(*r); outSpawn(*r);
    }
    for (auto& g : gone) outGone(g.first, g.second);
}
constexpr double FREE_TIME = 4;                                                // how long a client may simulate something it has let go of or bumped into
static std::vector<FGuid> g_inHands, g_carts; const std::vector<FGuid>& inHands() { return g_inHands; } const std::vector<FGuid>& carts() { return g_carts; }
static void bounds(UObject* o, FVector& lo, FVector& hi) { Call k(o, "GetActorBounds"); k.setBool("bOnlyCollidingComponents", false); k.setBool("bIncludeFromChildActors", false); k.run(); const FVector m = k.get<FVector>("Origin"), e = k.get<FVector>("BoxExtent"); lo = {m.x - e.x, m.y - e.y, m.z - e.z}; hi = {m.x + e.x, m.y + e.y, m.z + e.z}; }
struct Box { FVector lo, hi; };
static Box boxOf(UObject* o, double m) { Box b; bounds(o, b.lo, b.hi); return {{b.lo.x - m, b.lo.y - m, b.lo.z - m}, {b.hi.x + m, b.hi.y + m, b.hi.z + m}}; }
static bool meet(const Box& a, const Box& b) { return a.lo.x < b.hi.x && a.hi.x > b.lo.x && a.lo.y < b.hi.y && a.hi.y > b.lo.y && a.lo.z < b.hi.z && a.hi.z > b.lo.z; }
static Box along(Box b, const FVector& d) { (d.x < 0 ? b.lo.x : b.hi.x) += d.x; (d.y < 0 ? b.lo.y : b.hi.y) += d.y; (d.z < 0 ? b.lo.z : b.hi.z) += d.z; return b; }      // and where it is about to go
// Loose things on a cart that a client pushes stay that client's for as long as it rolls, and what it shoves along as well. On the host the cart is only moved, not simulated:
// it would leave its load behind, and the load coming back from there, always a little late, would stand in the way of the cart here.
struct Bed { FVector lo, hi; Obj* cart; }; static std::vector<Bed> g_beds;
static FVector g_body; static double g_walk = -100;                              // our own body, and when it last walked, jumped or fell
static void findBeds() {
    g_beds.clear(); if (!S.client() || !talking()) return;
    if (UObject *mv = G.pawn ? ref<UObject*>(G.pawn, "CharacterMovement") : nullptr, *root = mv ? rootOf(G.pawn) : nullptr; root) { g_body = worldXf(root).pos; const FVector &v = ref<FVector>(mv, "Velocity"), &a = ref<FVector>(mv, "Acceleration"), none{}; if (dist2(v, none) > 25 || dist2(a, none) > 25) g_walk = S.now; }
    for (auto& g : g_carts) {
        Obj* c = get(g); if (!c || !valid(*c) || c->owner != S.me || (S.now - c->tAnchor > 1 && !(S.now - g_walk < 0.3 && mine(c->o)))) continue; Bed b{{1e9, 1e9, 1e9}, {-1e9, -1e9, -1e9}, c};
        auto add = [&](UObject* o) { FVector l, h; bounds(o, l, h); b.lo = {std::min(b.lo.x, l.x), std::min(b.lo.y, l.y), std::min(b.lo.z, l.z)}; b.hi = {std::max(b.hi.x, h.x), std::max(b.hi.y, h.y), std::max(b.hi.z, h.z + 60)}; };
        add(c->o); if (c->ci->flags & CF_Carrier) for (auto* q : g_all) if (valid(*q) && carrierOf(*q) == c) add(q->o); g_beds.push_back(b);
    }
}
static Obj* bedOf(const Obj& r, double far = 0) { if (!(r.ci->flags & CF_Push)) for (auto& b : g_beds) { const FVector& p = r.last.pos; if (p.x > b.lo.x - far && p.x < b.hi.x + far && p.y > b.lo.y - far && p.y < b.hi.y + far && p.z > b.lo.z - far && p.z < b.hi.z) return b.cart; } return nullptr; }
// What a client runs into. Not while it stands still: things under its feet would go to and fro between two PCs for ever. And not what has just been put back
// although nobody was near: it rests inside something, and here it would be pushed out.
static bool byOurBody(const Obj& r) {
    if (S.now - g_walk > 0.3 || (r.stubborn && S.now - r.tFix < 3) || dist2(r.last.pos, g_body) > 400.0 * 400.0) return false; FVector lo, hi; bounds(r.o, lo, hi); constexpr double R = 20 + 45, H = 100;      // the capsule and some room: a kicked thing is already on its way
    return g_body.x > lo.x - R && g_body.x < hi.x + R && g_body.y > lo.y - R && g_body.y < hi.y + R && g_body.z > lo.z - H && g_body.z < hi.z + H;
}
// What a client holds or pushes moves only what it touches. A heap it merely stands beside always settles a little differently here than on the host:
// if that made it ours, the heap would go to and fro between two PCs for as long as something is in our hands.
static bool touched(const Obj& r) {
    static std::vector<Box> hands; static double at = -1;
    if (at != S.now) {
        at = S.now; hands.clear();
        for (auto* q : g_all) if (q->owner == S.me && valid(*q) && (q->held || (q->ci->flags & CF_Push && q->moving && S.now - q->tFree < 0.1))) {
            FVector v{}, a{}; vel(*q, v, a); hands.push_back(boxOf(q->o, 20 + 0.1 * std::min(1000.0, std::max(std::sqrt(dist2(v, {})), q->speed))));
        }
    }
    if (hands.empty()) return false; const Box b = boxOf(r.o, 0); for (auto& h : hands) if (meet(b, h)) return true; return false;
}
// Whatever switched the physics of a thing off and forgot about it: nothing hangs in the air for longer than a few seconds. Only the host decides that, what lies still at a guest lies where the host has it.
static int g_lost = 0;
static void watchBodies() {
    static size_t at = 0; static double told = 0; static int all = 0; static std::string what;
    if (S.host()) for (size_t n = g_all.size(), k = std::min(n, std::max<size_t>(8, n / 60)); k-- > 0;) {
        if (at >= g_all.size()) at = 0; Obj& r = *g_all[at++]; if (!r.root || (r.ci->flags & CF_NoMove) || !valid(r)) continue; if (simulating(r)) { r.body = true; r.tOff = 0; continue; }
        if (r.owner || r.held || r.puppet || r.parked || r.moving || mine(r.o) || !shouldFall(r)) { r.tOff = 0; continue; } if (!r.tOff) r.tOff = S.now; if (S.now - r.tOff < 2 || r.lost > 5) continue;
        bodyOn(r); wake(r); r.tOff = 0; r.lost++; g_lost++; r.moving = true; r.tMove = S.now; if (what.size() < 200 && what.find(r.ci->name) == std::string::npos) what += " " + r.ci->name;
    }
    all += g_lost; g_lost = 0; if (all && S.now - told > 5) { logf("%d things had no physics and would have stayed in the air:%s", all, what.empty() ? " just let go of" : what.c_str()); all = 0; what.clear(); told = S.now; }
}
// Heavy things (CF_Heavy) and what pushes them. A client holds them still while they rest (settle), the host while something of a client's presses on them.
static std::vector<Box> g_press; static std::vector<Obj*> g_heavy;
template <class F> static void spread(F touch) {                                // from what presses to what it touches, and on from there wherever touch() says so
    for (size_t at = 0; at < g_press.size() && !g_heavy.empty();) {
        const size_t end = g_press.size();
        for (auto*& r : g_heavy) {
            if (!r) continue; const FVector& p = r->last.pos; bool hit = false; Box b; bool known = false;
            for (size_t i = at; i < end && !hit; i++) { const Box& q = g_press[i]; if (p.x < q.lo.x - 300 || p.x > q.hi.x + 300 || p.y < q.lo.y - 300 || p.y > q.hi.y + 300) continue; if (!known) { b = boxOf(r->o, 1); known = true; } hit = meet(b, q); }
            if (!hit) continue; Obj& o = *r; r = nullptr; if (touch(o)) g_press.push_back(b);
        }
        at = end;
    }
}
// Host: what a client has let go of is moved by its PC for a moment longer, and here nothing can stop it. It pressed the table that it was put on into the floor and tilted it, and the table jumped when the pressure was gone.
// So a heavy thing that lies still is held still for as long as something like that touches it, and so is the heavy thing it stands on. Right after that it is a normal body again: its support may be gone.
static void holdStill() {
    g_press.clear(); g_heavy.clear(); static std::vector<Obj*> held; held.clear();
    for (auto* r : g_all) {
        if (r->owner && r->puppet && !r->held && !(r->ci->flags & CF_Push) && valid(*r)) {      // the way it goes until the next news of it counts as well
            const FVector &a = r->last.pos, &e = r->interp ? r->p1 : a; g_press.push_back(along(boxOf(r->o, 3), {e.x - a.x, e.y - a.y, e.z - a.z}));
        } else if (r->ci->flags & CF_Heavy && !(r->ci->flags & (CF_Carrier | CF_NoMove)) && !r->owner && !r->held && !r->puppet && r->root && (r->parked || S.now - r->tAnchor > 0.3) && valid(*r)) { g_heavy.push_back(r); if (r->parked) held.push_back(r); }
    }
    spread([](Obj& r) { if (!r.parked) { if (mine(r.o) || !simulating(r)) return false; r.parked = r.body = true; simulate(r.o, false); } r.tStill = S.now; return true; });
    for (auto* r : held) if (S.now - r->tStill > 0.6) { r->parked = false; simulate(r->o, true); wake(*r); }
}
// Client: a cart that we push shoves aside what stands in its way, also a washer that nobody can pick up, and carries off what lies in it. Both would stand like a wall if they were held still.
static void giveWay() {
    g_press.clear(); g_heavy.clear(); if (g_beds.empty()) return;
    for (auto& b : g_beds) { FVector v{}, a{}; vel(*b.cart, v, a); g_press.push_back(along({{b.lo.x - 3, b.lo.y - 3, b.lo.z - 3}, {b.hi.x + 3, b.hi.y + 3, b.hi.z - 57}}, {v.x * 0.12, v.y * 0.12, v.z * 0.12})); }      // the bed reaches 60 cm above the cart
    for (auto* r : g_all) if (r->ci->flags & CF_Heavy && !r->held && !r->puppet && r->root && (r->parked ? !r->owner : r->owner == S.me) && valid(*r)) g_heavy.push_back(r);
    spread([](Obj& r) { if (r.parked) claimLocal(r, false); r.tFree = S.now; return S.now - r.tAnchor < 0.3; });      // it goes on from what really moves
}
static void motion() {
    static double hitch = -100, was = S.now; if (S.now - was > 1) hitch = S.now; was = S.now; int lost = 0;       // after a long pause the news of the others are only just coming in
    findBeds(); if (S.host()) holdStill(); else if (S.client()) giveWay(); static double tSend = 0, every = 0.033; static u32 count = 0; bool sendNow = S.now - tSend >= every, talk = talking(), myStuff = false; Writer w; u32 n = 0; std::vector<Obj*> rest; stats.moving = stats.puppets = stats.held = 0; g_inHands.clear(); g_carts.clear();
    if (S.client()) for (auto* r : g_all) if (r->owner == S.me && (r->held || r->moving)) { myStuff = true; break; }
    auto put = [&] { if (!n) return; Writer m; m.pod(++g_moveSeq); m.pod(u16(n)); m.raw(w.b.data(), w.b.size()); broadcast(M_Move, m, false); stats.sentMove += int(n); count += n; w = Writer{}; n = 0; };
    for (size_t k = 0; k < g_all.size(); k++) {
        Obj& r = *g_all[k]; if (!r.root || (r.ci->flags & CF_NoMove) || !alive(r.o, r.idx) || !(guidOf(r.o) == r.g)) continue; if (r.held) { stats.held++; g_inHands.push_back(r.g); } if (r.ci->flags & CF_Push) g_carts.push_back(r.g);
        if (!r.held && fastened(r)) { r.last = worldXf(r.root); r.puppet = r.interp = r.restPending = r.moving = r.dirtyXf = false; r.owner = 0; continue; }
        if (r.puppet && r.owner == 0 && !r.held && !g_beds.empty()) if (Obj* c = bedOf(r)) { FVector v{}, a{}; vel(*c, v, a); claimLocal(r, false); setVel(r, v, {}); }
        if (r.puppet) {                                                          // driven by someone else
            stats.puppets++;
            if (r.interp) {
                double t = r.t1 > r.t0 ? std::clamp((S.now + std::min(S.dt, 0.1) - r.t0) / (r.t1 - r.t0), 0.0, 1.0) : 1;      // where it is at the end of this frame. With S.now alone it would never move when every frame brings a new position
                place(r.o, {r.p0.x + (r.p1.x - r.p0.x) * t, r.p0.y + (r.p1.y - r.p0.y) * t, r.p0.z + (r.p1.z - r.p0.z) * t}, nlerp(r.q0, r.q1, t)); r.last = worldXf(r.root); if (t >= 1) r.interp = false;
            } else if (const double quiet = S.now - std::max(r.tMove, hitch); !r.restPending && quiet > (r.held ? 10 : 4)) {      // lost track. Who holds something says so four times a second
                if (S.host()) { takeBack(r, r.restFlags); lost++; continue; } if (!r.held) { r.restPending = true; r.tRest = S.now; }
            }
            if (r.restPending && !r.interp && S.now >= r.tRest) { r.restPending = false; settle(r, r.restFlags); }
            continue;
        }
        if (r.held && r.owner == S.me && S.now - r.tClaim > 6 && !mine(r.o)) releaseLocal(r);       // it left our hands and nobody noticed
        const FTransform x = worldXf(r.root); bool mv = differs(x.pos, x.rot, r.last, 0.02);
        if (S.client() && r.owner != S.me) {                                      // resting here; the host simulates it
            if (!talk) { r.last = x; continue; }
            if (!mv && !r.moving) continue;
            r.last = x; if (!differs(x.pos, x.rot, r.auth, 1.0, 0.9999)) { r.moving = false; continue; }
            double cause = 0; if (myStuff) for (auto* q : g_all) if (q->owner == S.me && !q->held && q->moving && !(q->ci->flags & CF_Push && S.now - q->tFree < 0.1) && dist2(q->last.pos, x.pos) < 250.0 * 250.0) cause = std::max(cause, q->tFree); if (S.now - cause > 0.2 && (byOurBody(r) || (myStuff && touched(r)))) cause = S.now;
            if (S.now - cause < FREE_TIME) { claimLocal(r, false); r.tFree = cause; continue; }     // we bumped into it: ours as long as what hit it
            r.moving = true; if (S.now - r.tFix < 0.5) continue;
            r.stubborn = S.now - r.tFix < 3 ? u8(r.stubborn + 1) : u8(0); r.tFix = S.now; r.moving = false;
            if (r.stubborn >= 3) { r.stubborn = 0; r.parked = true; simulate(r.o, false); }       // our physics keep pushing it away (it rests inside something): hold it still
            teleport(r, r.auth.pos, r.auth.rot); if (!r.parked && (r.restFlags & X_Sim)) sleep(r);
            continue;
        }
        if (S.client() && talk && r.moving && !r.held && !mine(r.o)) {
            if (bedOf(r, 60) || byOurBody(r)) { claimLocal(r, false); r.tFree = r.tFast = S.now; }
            double dt = std::max(S.dt, 0.004), turn = 2 * std::acos(std::min(1.0, qdot(x.rot, r.last.rot))); if (dist2(x.pos, r.last.pos) > 25 * dt * 25 * dt || turn > 1.5 * dt) r.tFast = S.now;
            if ((S.now - r.tFree > FREE_TIME || (S.now - r.tFree > 0.25 && S.now - r.tFast > 0.2)) && simulating(r)) { r.last = x; handOver(r); continue; }
        }
        if (mv && !r.held) { if (differs(x.pos, x.rot, r.anchor, 0.5, 0.9999)) { r.anchor = x; r.tAnchor = S.now; } else if (S.now - r.tAnchor > 1.5) mv = false; }      // piles tremble for ever: that is not moving
        if (mv && !r.held && S.host()) {                                          // it has been shaking on the spot for 6 s without a pause: let it rest. What lay still until now has just begun to fall, and asleep it would stay in the air
            if (S.now - r.tShake > 0.5 || dist2(x.pos, r.home) > 3.0 * 3.0) { r.home = x.pos; r.tHome = S.now; } else if (S.now - r.tHome > 6) { r.tHome = S.now; sleep(r); } r.tShake = S.now;
        }
        if (r.held && S.client()) r.speed = std::max(r.speed * 0.9, std::sqrt(dist2(x.pos, r.last.pos)) / std::max(S.dt, 0.004));      // what is in the hands has no velocity of its own
        if (mv) { r.last = x; r.tMove = S.now; r.moving = r.dirtyXf = true; }
        else if (r.moving && !r.held && S.now - r.tMove > 0.3) { if (!r.parked && S.now - r.tBody > 2 && bodyOn(r)) { r.tBody = r.tMove = S.now; r.lost++; g_lost++; } else { r.last = x; r.moving = r.dirtyXf = false; rest.push_back(&r); } }
        if (r.moving) stats.moving++;
        if (sendNow && talk && (r.dirtyXf || ((r.held || r.moving) && S.now - r.tXf > 0.25))) {     // repeat now and then: the last packet may have been lost
            r.dirtyXf = false; r.tXf = S.now; float p[3] = {float(x.pos.x), float(x.pos.y), float(x.pos.z)}; auto Q = [](double v) { return i16(std::lround(std::clamp(v, -1.0, 1.0) * 32767)); }; i16 q[4] = {Q(x.rot.x), Q(x.rot.y), Q(x.rot.z), Q(x.rot.w)};
            w.pod(r.g); w.raw(p, 12); w.raw(q, 8); if (++n == 32) put();
        }
    }
    if (sendNow) { tSend = S.now; put(); every = std::clamp(count / 3000.0, 0.033, 0.25); count = 0; }      // at most about 3000 positions a second = 110 KB
    if (talk) for (auto* r : rest) { outRest(*r); if (S.client()) r->owner = 0; }
    if (lost) logf("no news about %d things any more: they are ours again", lost);
    watchBodies();
}
// A running washer or dryer changes everything inside it many times a second. The others need the new state only when something is taken out, so a
// thing is sent when it has stopped changing, or every ten seconds, and never too much at once. hSpawn sorts out what is taken out before that.
static void sendChanged() {
    static double budget = 0; budget = std::min(40000.0, budget + S.dt * 160000);
    for (int k = 0; k < 150 && !g_queue.empty() && budget > 0; k++) {
        if (g_queuePos >= g_queue.size()) g_queuePos = 0; FGuid g = g_queue[g_queuePos]; Change& c = g_changing[g]; u8* s = get(g) ? nullptr : bankFind(g); u64 h = s ? stateHash(s) : 0; auto it = g_bankSent.find(g);
        if (!s || (it != g_bankSent.end() && it->second == h)) { g_changing.erase(g); g_queue[g_queuePos] = g_queue.back(); g_queue.pop_back(); continue; }
        g_queuePos++; if (h != c.h) { c.h = h; c.tSeen = S.now; } if (S.now - c.tSeen < 1.5 && S.now - c.tSent < 10) continue;
        size_t b = O.bank.b.size(); g_bankSent[g] = h; writeState(O.bank, s); O.nBank++; c.tSent = S.now; budget -= double(O.bank.b.size() - b);
    }
}
static void bankScan() {                                                        // host: notice changes to stored items (washing, burning, ...)
    if (!S.host() || !S.anyLive()) return; u8* m = bankMap(); i32 num = *reinterpret_cast<i32*>(m + 8); const FProperty* bp = bankProp(); stats.bank = setCount(m); if (!num) return;
    u32* sec = *reinterpret_cast<u32**>(m + 0x20); u32* bits = sec ? sec : reinterpret_cast<u32*>(m + 0x10); u8* data = *reinterpret_cast<u8**>(m); sendChanged();
    for (int k = 0; k < 150; k++) {
        if (g_bankCursor >= num) { g_bankCursor = 0; break; } i32 i = g_bankCursor++; if (!(bits[i >> 5] >> (i & 31) & 1)) continue;
        u8* e = data + i64(i) * bp->mapLayout[3]; FGuid g = *reinterpret_cast<FGuid*>(e); if (get(g)) continue; u8* s = e + bp->mapLayout[0]; u64 h = stateHash(s);
        auto it = g_bankSent.find(g); if (it != g_bankSent.end() && it->second == h) continue;
        if (g_changing.emplace(g, Change{h, S.now, S.now}).second) g_queue.push_back(g);
    }
}
// While a washer runs, the game draws what is inside anew all the time, but only on the PC that washes. The others do it when the new states have arrived.
static bool holds(const TArr<FGuid>& in, const std::unordered_set<FGuid, GuidHash>& ids, int& looked, int depth = 0) {
    for (i32 i = 0; i < in.num; i++) { looked++; if (ids.count(in.data[i])) return true; if (depth < 3) if (auto* q = storedInner(in.data[i])) if (q->num && holds(*q, ids, looked, depth + 1)) return true; }
    return false;
}
static void redraw() {
    static std::vector<FGuid> todo; static std::unordered_set<FGuid, GuidHash> ids;
    if (todo.empty() && !g_washed.empty()) { ids.swap(g_washed); g_washed.clear(); for (auto* r : g_all) if (!r->inner.empty()) todo.push_back(r->g); }
    for (int looked = 0; looked < 2000 && !todo.empty(); todo.pop_back()) {
        Obj* r = get(todo.back()); if (!r || !valid(*r) || !COMP(r->o, "ContainerComponent")) continue;
        if (auto* in = innerOf(r->o)) if (holds(*in, ids, looked)) { auto& p = g_redraw.emplace(r->g, Picture{S.now, 0}).first->second; p.last = S.now; }
    }
    for (auto it = g_redraw.begin(); it != g_redraw.end();) {
        if (S.now - it->second.last < 1 && S.now - it->second.first < 10) { ++it; continue; }
        if (Obj* r = get(it->first)) if (valid(*r)) if (UObject* c = COMP(r->o, "ContainerComponent")) { Call k(c, "OnInnerStatesProcessed"); k.set("Component", COMP(r->o, "CompositionComponent")); k.run(); }
        it = g_redraw.erase(it);
    }
}
static void scanNowAll() { scanList(); for (auto* r : g_all) if (S.now - r->tTouch < 3.0 || r->held) scanNow(*r); }
void tick() {
    if (!G.ok()) return; double t = now_ms(); scanList(); if (!g_mend.empty()) mendStickers();
    if (talking()) {                                                            // first what there is, then where it is and who has it: whoever does not know a thing yet ignores news about it
        for (size_t i = 0; i < g_all.size(); i++) if (S.now - g_all[i]->tTouch < 3.0 || g_all[i]->held) scanNow(*g_all[i]);
        size_t n = g_all.size(), step = std::min(n, std::max<size_t>(40, n / 6)); for (size_t i = 0; i < step; i++) { if (g_cursor >= g_all.size()) g_cursor = 0; scanNow(*g_all[g_cursor++]); }
        bankScan(); redraw(); flush();
    }
    motion();
    if (talking()) {
        if (S.host()) sendCorrections();
        static double tTable = 0; if (S.host() && S.now - tTable > 20) { tTable = S.now; sendTable(nullptr); }
    }
    stats.objects = int(g_all.size()); stats.msTick = stats.msTick * 0.95 + (now_ms() - t) * 0.05;
}
void init() { on(M_Bank, hBank); on(M_Spawn, hSpawn); on(M_Despawn, hDespawn); on(M_State, hState); on(M_Move, hMove); on(M_Rest, hRest); on(M_Own, hOwn); on(M_Table, hTable); on(M_Want, hWant); on(M_BankTable, hBankTable); on(M_BankWant, hBankWant); on(M_Reject, hReject); on(M_Batch, hBatch); }

std::string debug(UObject* o) {
    Obj* r = get(o); if (!r) return "no record"; char b[300];
    snprintf(b, sizeof b, "%s owner=%d held=%d puppet=%d moving=%d interp=%d pos=%.1f %.1f %.1f inner=%zu sim=%d", r->ci->name.c_str(), r->owner, r->held, r->puppet, r->moving, r->interp, r->last.pos.x, r->last.pos.y, r->last.pos.z, r->inner.size(), simulating(*r)); return b;
}
std::string debugBank() {                                                       // stored things: how many have changes that were not sent yet
    if (!G.bank) return "no bank"; int all = 0, out = 0, fresh = 0, other = 0; const FProperty* bp = bankProp(); std::string first;
    eachSetSlot(bankMap(), bp->mapLayout[3], [&](u8* e, i32) { all++; FGuid g = *reinterpret_cast<FGuid*>(e); if (get(g)) { out++; return; } auto it = g_bankSent.find(g); if (it == g_bankSent.end()) fresh++; else if (it->second != stateHash(e + bp->mapLayout[0])) { if (!other++) { char b[40]; snprintf(b, sizeof b, " %08X%08X%08X%08X", g.a, g.b, g.c, g.d); first = b; } } });
    char b[200]; snprintf(b, sizeof b, "stored=%d out=%d never sent=%d changed=%d queue=%zu cursor=%d", all, out, fresh, other, g_queue.size(), g_bankCursor); return b + first;
}
std::string debugState(const FGuid& g) {                                       // a stored state as text
    u8* s = bankFind(g); if (!s) return "not stored"; std::u16string t; exportText(SL().pCls, s + SL().cls, t); std::string r = toU8(t.data(), t.size()); t.clear(); exportText(SL().pData, s + SL().data, t); return r + "\n" + toU8(t.data(), t.size());
}
std::string debugProps(UObject* o) {                                          // every saved value as text, to find out what differs between two PCs
    Obj* r = get(o); if (!r) return "no record"; std::string s;
    auto put = [&](const FProperty* q, void* at) { std::u16string t; exportText(q, static_cast<u8*>(at) + q->offset, t); char b[40]; snprintf(b, sizeof b, " %08x ", unsigned(deepHashProp(q, at))); s += str(q->name) + b + toU8(t.data(), std::min<size_t>(t.size(), 700)) + "\n"; };
    for (auto* q : r->ci->save) put(q, o); if (UObject* c = COMP(o, "ModifierComponent")) put(PROP(c, "SelfModifiers"), c); if (UObject* c = COMP(o, "GameplayTags")) put(PROP(c, "GameplayTags"), c);
    { Call c(o, "SerializeState"); c.run(); auto& d = dataOf(static_cast<u8*>(c.ptr("State"))); s += "parts"; for (i32 i = 0; i < d.num; i++) s += " " + (d[i].type ? str(d[i].type->name) : std::string("?")); s += "\n"; } return s;
}
std::string debugPartial() {                                                   // which parts does the game reset when a state does not mention them?
    std::string s; std::unordered_map<std::string, int> seen;
    for (size_t k = 0; k < g_all.size(); k++) {
        Obj* r = g_all[k]; if (!valid(*r) || seen[r->ci->name]++ > 3) continue; std::unordered_map<std::string, u64> a, b;
        auto read = [&](std::unordered_map<std::string, u64>& m) { Call c(r->o, "SerializeState"); c.run(); auto& d = dataOf(static_cast<u8*>(c.ptr("State"))); for (i32 i = 0; i < d.num; i++) if (d[i].type) m[str(d[i].type->name)] = deepHashInst(d[i]); };
        read(a); { Call c(r->o, "SerializeState"); c.run(); auto& d = dataOf(static_cast<u8*>(c.ptr("State"))); TArr<FInstancedStruct> one; one.data = static_cast<FInstancedStruct*>(alloc(sizeof(FInstancedStruct), 16)); one.num = one.max = 1; one.data[0] = {};
            for (i32 i = 0; i < d.num; i++) if (d[i].type && str(d[i].type->name) == "InteractiveObjectData_Generic") std::swap(one.data[0], d[i]);
            Call o(r->o, "OverrideData"); std::swap(*static_cast<TArr<FInstancedStruct>*>(o.ptr("Data")), one); o.setBool("notify", true); o.run(); }
        if (!valid(*r)) { s += r->ci->name + " is gone\n"; continue; } read(b); std::string w; for (auto& e : a) if (!b.count(e.first)) w += " -" + e.first; else if (b[e.first] != e.second) w += " ~" + e.first; for (auto& e : b) if (!a.count(e.first)) w += " +" + e.first; if (!w.empty()) s += r->ci->name + w + "\n";
    }
    return s;
}
u64 worldHash(std::string* d) {
    u64 h = 0; std::vector<std::string> v; char b[400];
    for (auto* r : g_all) {
        if (!valid(*r)) continue; u64 p[P_COUNT]; fingerprint(*r, p); u64 w = whole(p); h += mix(hashBytes(&r->g, 16, 1), w); if (!d) continue; auto* in = innerOf(r->o); if (r->root) r->last = worldXf(r->root);
        std::string parts; for (int i = 0; i < P_COUNT; i++) { snprintf(b, sizeof b, " %04x", unsigned(p[i] & 0xFFFF)); parts += b; }
        snprintf(b, sizeof b, "%08X%08X%08X%08X %-30s%s in=%d pos=%.0f,%.0f,%.0f own=%d", r->g.a, r->g.b, r->g.c, r->g.d, r->ci->name.c_str(), parts.c_str(), in ? in->num : 0, r->last.pos.x, r->last.pos.y, r->last.pos.z, r->owner); v.push_back(b);
    }
    if (d) { std::sort(v.begin(), v.end()); for (auto& s : v) *d += s + "\n"; }
    return h;
}
}
}
