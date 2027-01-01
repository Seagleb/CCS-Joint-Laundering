#include "players.h"
#include "avatar.h"
#include "progress_int.h"
#include <algorithm>
#include <cmath>
namespace coop::progress { void fire(ue::UObject* o, const char* event, void (*fill)(ue::Call&)); }      // calls the listeners of an event

namespace coop::players {

void findLocal() {
    S.inGame = false; G.pc = G.pawn = nullptr; if (!G.ok() || !G.engine) return;
    UObject* gi = ref<UObject*>(G.engine, "GameInstance"); if (!gi) return; auto& l = ref<TArr<UObject*>>(gi, "LocalPlayers"); if (!l.num || !l[0]) return;
    UObject* pc = ref<UObject*>(l[0], "PlayerController"); if (!alive(pc)) return; UObject* pawn = ref<UObject*>(pc, "Pawn"); if (!alive(pawn)) return;
    static UClass* cls = static_cast<UClass*>(find("/Script/CashCleanerSim.PlayerCharacter")); if (!isA(pawn, cls) || !findTransformOffset()) return;
    G.pc = pc; G.pawn = pawn; S.inGame = true;
}

// ---- hands
struct Held { UObject* o; FGuid g; bool both; }; struct Left { FGuid g; double t; };
static std::vector<Held> g_hands;                              // what the others were told we hold
static std::vector<Left> g_left;                               // left the hands a moment ago
static int g_quiet = 0;                                        // > 0: the mod itself changes the hands, nothing is announced
struct Quiet { Quiet() { g_quiet++; } ~Quiet() { g_quiet--; } };

static UObject* pawnComp(const char* n) { return G.pawn ? ref<UObject*>(G.pawn, n) : nullptr; }
static UObject* pickup() { return pawnComp("PickupComponent"); }
template <class F> static void eachHeld(F f) {
    UObject* c = pickup(); if (!c) return; static const FProperty* p = prop(c->cls, "PickedUpObjects"); if (!p) return;
    u8* m = reinterpret_cast<u8*>(c) + p->offset; if (*reinterpret_cast<i32*>(m + 8) <= 0) return;
    eachSetSlot(m, p->mapLayout[3], [&](u8* e, i32) { if (UObject* o = *reinterpret_cast<UObject**>(e)) f(o, e + p->mapLayout[0]); });
}
static UObject* attached() { UObject* c = pawnComp("PhysicsAttachComponent"); return c ? ref<UObject*>(c, "AttachedObject") : nullptr; }      // the cart we push
bool localHolds(UObject* o) { if (!o || !G.pawn) return false; bool hit = false; eachHeld([&](UObject* h, u8*) { hit |= h == o; }); return hit || attached() == o; }

// Claims what came into the hands and lets go of what left them. Things that stopped existing (put away, combined,
// destroyed) and things that are new are reported by the object scan. The game sometimes swaps the actor of an object
// while it changes hands, so what left is looked up by its id and watched for a while.
static void syncHands() {
    if (g_quiet || !S.live()) return; std::vector<Held> now; static const FProperty* grab = [] { UStruct* s = static_cast<UStruct*>(find("/Script/CashCleanerSim.InteractiveObjectPickupState")); return s ? prop(s, "bGrab") : nullptr; }();
    eachHeld([&](UObject* o, u8* state) { if (alive(o)) now.push_back({o, guidOf(o), grab && *(state + grab->offset)}); });
    auto in = [&](const FGuid& g) { return std::any_of(now.begin(), now.end(), [&](const Held& n) { return n.g == g; }); };
    for (auto& h : now) if (Obj* r = objects::get(h.o)) if (objects::valid(*r)) { objects::claimLocal(*r, true); if (h.both) objects::grabbed(*r); }
    for (auto& h : g_hands) if (!in(h.g)) g_left.push_back({h.g, S.now});
    g_hands.swap(now); auto& cur = g_hands;
    g_left.erase(std::remove_if(g_left.begin(), g_left.end(), [&](const Left& l) { return S.now - l.t > 3 || std::any_of(cur.begin(), cur.end(), [&](const Held& n) { return n.g == l.g; }); }), g_left.end());
    for (auto& l : g_left) { Obj* r = objects::get(l.g); if (r && r->owner == S.me && r->held && objects::valid(*r) && objByGuid(l.g) == r->o) objects::releaseLocal(*r); }
}
static void onHandsChanged(HookCall& c) { if (c.self == G.pawn) syncHands(); }
void dropLocal(UObject* o) {
    if (!o || !G.pawn) return; Quiet q;
    if (attached() == o) { Call c(pawnComp("PhysicsAttachComponent"), "DetachObject"); c.run(); }
    bool in = false; eachHeld([&](UObject* h, u8*) { in |= h == o; });
    if (in) { Call c(pickup(), "Drop"); c.set("Object", o); c.setBool("CancelAim", true); c.setBool("keepState", false); c.set("Reason", u8(7)); c.setBool("combined", false); c.run(); }      // 7: Deinitialized
    g_hands.erase(std::remove_if(g_hands.begin(), g_hands.end(), [&](const Held& h) { return h.o == o; }), g_hands.end());
}

// The host puts something into our hands (taken out of a machine, handed over by a story object).
static void hGrant(Peer&, Reader& r) {
    if (!S.client()) return; u64 n = r.var(); if (n > 256) return; std::vector<UObject*> v; std::vector<FGuid> ids;
    for (u64 i = 0; i < n && !r.bad; i++) { FGuid g = r.pod<FGuid>(); Obj* o = objects::get(g); if (!o || !objects::valid(*o)) { logf("granted object is not here"); continue; } objects::claimLocal(*o, false); v.push_back(o->o); ids.push_back(g); }
    UObject* c = pickup(); if (r.bad || v.empty() || !c) return; TArr<UObject*> l; l.data = v.data(); l.num = l.max = i32(v.size());
    Call k(c, "Pickup"); k.setCopy("Objects", &l); k.set("Type", u8(v.size() > 1 ? 1 : 0)); k.setBool("Force", true); k.run(); syncHands();      // 1: Group
    for (auto& g : ids) if (Obj* o = objects::get(g)) if (objects::valid(*o) && !localHolds(o->o)) objects::releaseLocal(*o);                    // hands full: it falls down where it is
}

// The cart we push is ours all the time, and it has no time to rest: the others would let go of it.
static void syncCart() { UObject* a = attached(); Obj* r = a ? objects::get(a) : nullptr; if (!r || !objects::valid(*r)) return; if (r->owner != S.me || S.now - r->tClaim > 5) objects::claimLocal(*r, false); r->tMove = r->tFree = S.now; }

// ---- where everybody is. A client tells the host, the host tells everybody; the time is always that of the player's own PC
struct News { u32 told = 0; double at = -100; };
static std::unordered_map<int, News> g_news; static std::unordered_map<int, u32> g_clock; static std::unordered_map<int, std::vector<FGuid>> g_inv; static std::vector<FGuid> g_slots; static bool g_slotsTold = false;
static bool ownPose(avatar::Pose& p) {
    UObject *cap = pawnComp("CapsuleComponent"), *cam = pawnComp("PlayerView"), *mv = pawnComp("CharacterMovement"); if (!cap) return false; const FTransform& c = worldXf(cap);
    p.feet = c.pos; p.feet.z -= ref<float>(cap, "CapsuleHalfHeight"); p.yaw = float(toRot(c.rot).yaw); if (cam) { const FTransform& v = worldXf(cam); p.eye = float(v.pos.z - p.feet.z); p.pitch = float(toRot(v.rot).pitch); }
    bool full = attached() != nullptr; if (!full) eachHeld([&](UObject*, u8*) { full = true; }); p.flags = u8((full ? avatar::F_Carry : 0) | (mv && ref<u8>(mv, "MovementMode") == 3 ? avatar::F_Air : 0)); return true;
}
static void wPose(Writer& w, int id, u32 t, const avatar::Pose& p) {
    float f[3] = {float(p.feet.x), float(p.feet.y), float(p.feet.z)}; w.u8_(u8(id)); w.pod(t); w.raw(f, 12); w.pod(u16(std::lround(p.yaw * (65536 / 360.0)) & 0xFFFF)); w.pod(i16(std::lround(std::clamp(p.pitch, -90.0f, 90.0f) * 100))); w.u8_(u8(std::clamp(p.eye, 0.0f, 255.0f))); w.u8_(p.flags);
}
static bool rPose(Reader& r, int& id, u32& t, avatar::Pose& p) {
    id = r.u8_(); t = r.pod<u32>(); float x = r.pod<float>(), y = r.pod<float>(), z = r.pod<float>(); p.feet = {x, y, z}; p.yaw = r.pod<u16>() * (360.0f / 65536); p.pitch = r.pod<i16>() / 100.0f; p.eye = r.u8_(); p.flags = r.u8_();
    return !r.bad && std::isfinite(x) && std::isfinite(y) && std::isfinite(z) && std::fabs(x) + std::fabs(y) + std::fabs(z) < 1e7f;
}
// The cat is a character, outside the shared object list. Append its position after the
// counted player poses so older guests can still read the same packet.
static bool writeCat(Writer& w) {
    UObject* sub = progress::sub(progress::SCat);
    UObject* cat = sub ? ref<UObject*>(sub, "Cat") : nullptr;
    if (!alive(cat) || !getBool(sub, "bIntroduced") || !alive(rootOf(cat))) return false;
    const auto& x = worldXf(rootOf(cat));
    w.u8_(getBool(cat, "bHidden") ? 1 : 0);
    w.pod(float(x.pos.x)); w.pod(float(x.pos.y)); w.pod(float(x.pos.z)); w.pod(float(toRot(x.rot).yaw));
    return true;
}
struct CatTarget { FVector pos; float yaw = 0; bool hidden = false; double until = -1, retry = -1; };
static CatTarget g_cat;
static void readCat(Reader& r) {
    if (!S.client() || S.phase != Phase::Live || r.left() != 17) return;
    u8 hidden = r.u8_();
    FVector pos{r.pod<float>(), r.pod<float>(), r.pod<float>()};
    float yaw = r.pod<float>();
    if (r.bad || hidden > 1 || !(dist2(pos, {}) < 1e12) || !(std::fabs(yaw) <= 360)) return;
    g_cat.pos = pos; g_cat.yaw = yaw; g_cat.hidden = hidden != 0; g_cat.until = S.now + 0.5;
}
static void followCat() {
    if (!S.client() || S.now > g_cat.until) return;
    UObject* sub = progress::sub(progress::SCat); if (!sub) return;
    if (!getBool(sub, "bIntroduced")) {
        progress::Guard guard;
        Call c(sub, "IntroduceCat"); c.set("Location", g_cat.pos); c.run();
    }
    UObject* cat = ref<UObject*>(sub, "Cat");
    if (!alive(cat)) {
        // A save can contain the introduction without a live character. Respect the local cat setting.
        if (S.now < g_cat.retry) return;
        g_cat.retry = S.now + 1;
        Call enabled(sub, "IsCatEnabledBySettings"); enabled.run();
        if (enabled.getBool("bEnabled")) { Call spawn(sub, "SpawnCat"); spawn.setBool("bFit", true); spawn.run(); }
        return;
    }
    if (!alive(rootOf(cat))) return;
    if (UObject* hands = pickup()) if (ref<UObject*>(hands, "PickedUpProxy") == cat) return;
    if (getBool(cat, "bHidden") != g_cat.hidden) {
        Call c(cat, "SetActorHiddenInGame"); c.setBool("bNewHidden", g_cat.hidden); c.run();
    }
    if (g_cat.hidden) return;
    FVector at = worldXf(rootOf(cat)).pos;
    double d = dist2(at, g_cat.pos); if (d < 10 * 10) return;
    // Ease out ordinary drift. Catch up at once after a long jump or entering the session.
    double a = d > 250 * 250 ? 1.0 : 1.0 - std::exp(-15 * S.dt);
    at.x += (g_cat.pos.x - at.x) * a; at.y += (g_cat.pos.y - at.y) * a; at.z += (g_cat.pos.z - at.z) * a;
    Call c(cat, "K2_SetActorLocationAndRotation"); c.set("NewLocation", at);
    c.set("NewRotation", FRotator{0, g_cat.yaw, 0}); c.setBool("bTeleport", true); c.run();
}
static void hPlayer(Peer& from, Reader& r) {
    int n = r.u8_(); for (int i = 0; i < n && i < MAX_PLAYERS; i++) { int id; u32 t; avatar::Pose p; if (!rPose(r, id, t, p)) return; if (S.host()) { if (from.st != Phase::Live || i) return; id = from.id; } avatar::put(u8(id), t, p); g_clock[id] = t; }
    if (n <= MAX_PLAYERS) readCat(r);
}
static void sendPoses() {
    static double next = 0; if (S.now < next || (S.host() && !S.anyLive())) return; next = std::max(next + 0.033, S.now); Writer w, all; int n = 0;
    auto put = [&](int id, u32 t, const avatar::Pose& p) { News& k = g_news[id]; if (k.told == t && S.now - k.at < 0.5) return; k.told = t; k.at = S.now; wPose(w, id, t, p); n++; };
    static avatar::Pose last; static u32 lastT = 0; avatar::Pose me;
    if (ownPose(me)) { bool same = dist2(me.feet, last.feet) < 0.04 && std::fabs(me.yaw - last.yaw) < 0.3f && std::fabs(me.pitch - last.pitch) < 0.3f && std::fabs(me.eye - last.eye) < 0.5f && me.flags == last.flags; if (!same || S.now * 1000 - lastT > 250) { last = me; lastT = u32(S.now * 1000); } put(S.me, lastT, last); }
    if (S.host()) for (auto& p : S.peers) if (const avatar::Pose* q = avatar::latest(p.id)) put(p.id, g_clock[p.id], *q);
    static double nextCat = 0;
    bool cat = false;
    if (S.host() && S.now >= nextCat) { nextCat = S.now + 0.1; cat = writeCat(w); }
    if (!n && !cat) return; all.u8_(u8(n)); all.raw(w.b.data(), w.b.size()); broadcast(M_Player, all, false);
}

// ---- what a client carries in its inventory: the host puts it on the floor when that player leaves
static void sendSlots() {
    UObject* inv = S.client() ? pawnComp("InventoryComponent") : nullptr; if (!inv) return; auto& s = ref<TArr<FGuid>>(inv, "Slots"); size_t n = size_t(std::clamp(s.num, 0, 64));
    if (g_slotsTold && n == g_slots.size() && std::equal(g_slots.begin(), g_slots.end(), s.data)) return; g_slots.assign(s.data, s.data + n); g_slotsTold = true; Writer w; w.var(n); for (auto& g : g_slots) w.pod(g); broadcast(M_Inventory, w);
}
static void hInventory(Peer& from, Reader& r) { if (!S.host()) return; u64 n = r.var(); if (n > 64) return; std::vector<FGuid> v; for (u64 i = 0; i < n && !r.bad; i++) v.push_back(r.pod<FGuid>()); if (!r.bad) g_inv[from.id].swap(v); }
bool inInventory(u8 id, const FGuid& g) { auto it = g_inv.find(id); return it != g_inv.end() && std::find(it->second.begin(), it->second.end(), g) != it->second.end(); }
bool lastPosition(u8 id, FVector& at) { const avatar::Pose* p = avatar::latest(id); if (!p) return false; at = p->feet; return true; }

// The host's save puts the client where the host stands, with the same things in hand. Those are the host's: empty the hands and step aside.
static bool floorAt(const FVector& p) {
    UObject* mv = pawnComp("CharacterMovement"); if (!mv) return false; Call c(mv, "K2_ComputeFloorDist"); c.set("CapsuleLocation", p); c.set("LineDistance", 60.0f); c.set("SweepDistance", 60.0f); c.set("SweepRadius", 18.0f); c.run();
    FProperty* out = c.p("FloorResult"); FProperty* w = out ? prop(out->strct, "bWalkableFloor") : nullptr; return w && (static_cast<u8*>(c.ptr("FloorResult"))[w->offset + w->b.byteOffset] & w->b.byteMask);
}
static void stepAside() {
    UObject* cap = pawnComp("CapsuleComponent"); if (!cap) return; const FTransform x = worldXf(cap); const double yaw = toRot(x.rot).yaw;
    for (double far : {90.0, 60.0}) for (double a : {90.0, -90.0, 180.0, 135.0, -135.0, 45.0, -45.0, 0.0}) {      // to the host's side first, never into view if it can be helped
        double r = (yaw + a) * 0.017453292519943295; FVector to{x.pos.x + std::cos(r) * far, x.pos.y + std::sin(r) * far, x.pos.z + 2}; if (!floorAt(to)) continue;
        Call c(G.pawn, "K2_TeleportTo"); c.set("DestLocation", to); c.set("DestRotation", FRotator{0, yaw, 0}); c.run(); if (!c.retBool()) continue; const FVector& n = worldXf(cap).pos; if (dist2(n, x.pos) > 40.0 * 40.0 && std::fabs(n.z - x.pos.z) < 50) return;
        Call b(G.pawn, "K2_SetActorLocation"); b.set("NewLocation", x.pos); b.setBool("bTeleport", true); b.run();
    }
}
void clearAfterLoad() {
    if (!G.pawn) return; Quiet q; std::vector<UObject*> v; eachHeld([&](UObject* o, u8*) { v.push_back(o); }); if (UObject* a = attached()) v.push_back(a); for (auto* o : v) dropLocal(o);
    if (UObject* inv = pawnComp("InventoryComponent")) { auto& s = ref<TArr<FGuid>>(inv, "Slots"); std::vector<FGuid> ids(s.data, s.data + std::max(s.num, 0)); for (auto& g : ids) { Call c(inv, "Remove"); c.set("UniqueID", g); c.setBool("silent", true); c.run(); } progress::fire(inv, "OnSlotsChangedEvent", [](Call& c) { c.set("Component", c.obj); }); logf("hands emptied: %d things, inventory %d -> %d", int(v.size()), int(ids.size()), s.num); }
    stepAside();
}

// ---- the storage doors open for the player of their own PC only; keep them open for the others too
struct Door { UObject *o, *box; i32 idx; bool other = false; };
static std::vector<Door> g_doors; static int g_doorScan = 0; static double g_doorNext = 0;
static const char* DOOR = "/Game/Core/Objects/BP_StorageAutoDoor.BP_StorageAutoDoor_C";
static const char *DOOR_IN = "BndEvt__BP_AutomaticDoor_Box_K2Node_ComponentBoundEvent_0_ComponentBeginOverlapSignature__DelegateSignature", *DOOR_OUT = "BndEvt__BP_AutomaticDoor_Box_K2Node_ComponentBoundEvent_1_ComponentEndOverlapSignature__DelegateSignature";
static bool inside(const Door& d, const FVector& feet) {
    const FTransform& t = worldXf(d.box); const FVector& e = ref<FVector>(d.box, "BoxExtent"); const double yaw = toRot(t.rot).yaw * 0.017453292519943295, x = feet.x - t.pos.x, y = feet.y - t.pos.y, z = feet.z + 90 - t.pos.z;
    return std::fabs(x * std::cos(yaw) + y * std::sin(yaw)) < e.x * t.scale.x && std::fabs(y * std::cos(yaw) - x * std::sin(yaw)) < e.y * t.scale.y && std::fabs(z) < e.z * t.scale.z + 90;
}
static void onDoorOut(HookCall& c) { for (auto& d : g_doors) if (d.o == c.self && d.other) c.block = true; }
static void doors() {
    static double scanAt = 0; if (S.now < g_doorNext) return; g_doorNext = S.now + 0.2; std::vector<FVector> who; for (int id = 0; id < MAX_PLAYERS; id++) if (id != S.me) if (const avatar::Pose* p = avatar::latest(u8(id))) who.push_back(p->feet); if (who.empty() && g_doors.empty()) return;
    if (g_doorScan < 3 && (!g_doorScan || S.now > scanAt)) {                      // parts of the map are loaded later
        scanAt = S.now + (++g_doorScan == 1 ? 5 : 30); auto* k = static_cast<UClass*>(find(DOOR)); if (k) for (i32 i = 0, n = objectCount(); i < n; i++) {
            UObject* o = byIndex(i); if (!o || o->cls != k || o == k->cdo || !alive(o, i) || std::any_of(g_doors.begin(), g_doors.end(), [&](const Door& d) { return d.o == o; })) continue; if (UObject* b = ref<UObject*>(o, "Box")) g_doors.push_back({o, b, i}); }
        if (k && !g_doors.empty()) hook(func(k, DOOR_OUT), onDoorOut);
    }
    avatar::Pose me; bool haveMe = ownPose(me);
    for (auto& d : g_doors) {
        if (!alive(d.o, d.idx) || !alive(d.box)) continue; bool other = false; for (auto& f : who) other |= inside(d, f); if (other == d.other) continue; d.other = other; if (haveMe && inside(d, me.feet)) continue;
        Call c(d.o, other ? DOOR_IN : DOOR_OUT); c.set("OtherActor", G.pawn); c.run();
    }
}

void remove(u8 id) { avatar::remove(id); g_inv.erase(id); g_news.erase(id); g_clock.erase(id); }
void init() {
    on(M_Grant, hGrant); on(M_Player, hPlayer); on(M_Inventory, hInventory);
    if (!hook("/Script/CashCleanerSim.PlayerCharacter", "OnPickupConfigurationChanged", nullptr, onHandsChanged)) logf("players: no event for the hands, using the slow way");
}
void reset() { g_cat = {}; g_hands.clear(); g_left.clear(); g_quiet = 0; g_slotsTold = false; g_doors.clear(); g_doorScan = 0; avatar::reset(); }
void shutdown() {
    g_cat = {};
    if (G.ok() && G.pawn) for (auto& d : g_doors) if (d.other) { d.other = false; avatar::Pose me; if (alive(d.o, d.idx) && !(ownPose(me) && inside(d, me.feet))) { Call c(d.o, DOOR_OUT); c.set("OtherActor", G.pawn); c.run(); } }
    g_doors.clear(); g_doorScan = 0; g_hands.clear(); g_left.clear(); g_inv.clear(); g_news.clear(); g_clock.clear(); g_slotsTold = false; avatar::shutdown(); }
void onHost() { g_hands.clear(); }
void onLive() { g_hands.clear(); g_slotsTold = false; }
void onPeerLive(Peer&) {}
void tick() { syncHands(); syncCart(); sendPoses(); followCat(); sendSlots(); avatar::tick(); doors(); }
}
