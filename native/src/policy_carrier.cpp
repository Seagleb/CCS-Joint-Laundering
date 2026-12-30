// Things that are fastened to other things: the load of the sack truck (BP_HeavyLifter) and the drawers of a shelf unit.
// They move with what they are fastened to, so the object layer leaves their position alone (CF_Carrier, objects::fastened).
#include "policy.h"

namespace coop::policy::carrier {
static std::unordered_map<FGuid, FGuid, GuidHash> g_load, g_due;                // sack truck -> what the others know to be on it / what a message wants on it as soon as both are here
static std::vector<FGuid> g_shelves;                                           // client: shelf units that wait for the host's drawers

static bool isTruck(const Obj& r) { return r.ci->name == "BP_HeavyLifter_C"; }
static bool isShelf(const Obj& r) { return r.ci->name == "BP_ShelfUnit_2x2_C" || r.ci->name == "BP_ShelfUnit_3x3_C"; }
static Obj* here(const FGuid& g) { Obj* r = g.valid() ? objects::get(g) : nullptr; return r && objects::valid(*r) ? r : nullptr; }
static Obj* loadOf(const Obj& r) { UObject* o = ref<UObject*>(r.o, "AttachedObject"); Obj* x = o && alive(o) ? objects::get(o) : nullptr; return x && objects::valid(*x) ? x : nullptr; }
static void tell(const FGuid& truck, const FGuid& x, Peer* only, int except = -1) { Writer w; w.u8_(4); w.pod(truck); w.pod(x); if (only) send(*only, M_Machine, w); else broadcast(M_Machine, w, true, except); }
static void put(Obj& t, Obj* x) {
    Obj* old = loadOf(t); if (old == x && (x || !ref<UObject*>(t.o, "AttachedObject"))) return;
    if (ref<UObject*>(t.o, "AttachedObject")) { Call c(t.o, "Detach"); c.run(); if (old && objects::valid(*old)) objects::loosen(*old); }
    if (x) { objects::fasten(*x); Call c(t.o, "Attach"); c.set("Object", x->o); c.run(); } g_load[t.g] = x ? x->g : FGuid{};
}
// A shelf unit makes its drawers one frame after it appeared. On a client they are the host's: wait until they have arrived.
static void drawersToZero(UObject* o) {                                         // the game attaches them with the place they have, and its own are at zero
    auto& ids = ref<TArr<FGuid>>(o, "DrawerIds"); for (i32 i = 0; i < ids.num; i++) if (Obj* d = here(ids[i])) {
        objects::fasten(*d); { Call c(d->o, "SetSimulatePhysics"); c.setBool("Simulate", false); c.run(); } Call c(d->o, "K2_SetActorLocationAndRotation"); c.set("NewLocation", FVector{}); c.set("NewRotation", FRotator{}); c.setBool("bTeleport", true); c.run(); }
}
static bool drawersHere(UObject* o) {
    FProperty* c = prop(o->cls, "DrawersCount"); if (!c) return true; double* n = &c->at<double>(o); auto& ids = ref<TArr<FGuid>>(o, "DrawerIds"); int want = int(n[0] * n[1] + 0.5); if (ids.num < want) return false;
    for (i32 i = 0; i < want; i++) if (!objByGuid(ids[i])) return false; return true;
}
void tick() {
    for (auto it = g_due.begin(); it != g_due.end();) { Obj *t = here(it->first), *x = here(it->second); if (t && x) { put(*t, x); it = g_due.erase(it); } else ++it; }
    std::vector<std::pair<FGuid, FGuid>> news;
    for (auto* t : objects::all()) {
        if (!isTruck(*t) || !objects::valid(*t)) continue; Obj* x = loadOf(*t); FGuid g = x ? x->g : FGuid{}, was = g_load[t->g]; if (g == was || g_due.count(t->g)) continue;
        g_load[t->g] = g; if (Obj* o = here(was)) objects::loosen(*o); if (x) objects::fasten(*x); news.push_back({t->g, g});
    }
    if (!news.empty()) { objects::flushNow(); for (auto& n : news) tell(n.first, n.second, nullptr); }
    if (!g_shelves.empty()) { std::vector<FGuid> w; w.swap(g_shelves); for (auto& g : w) if (Obj* r = here(g)) { if (!drawersHere(r->o)) { g_shelves.push_back(g); continue; } drawersToZero(r->o); Call c(r->o, "SetupDrawers"); c.run(); } }
}
void hMachine(Peer& from, Reader& r) {
    FGuid t = r.pod<FGuid>(), x = r.pod<FGuid>(); if (r.bad) return; Obj *a = here(t), *b = here(x);
    if (S.host()) {
        if (!a || !isTruck(*a)) return; Obj* cur = loadOf(*a); if (x.valid() && (!b || (cur && cur != b))) { tell(t, cur ? cur->g : FGuid{}, &from); return; }
        put(*a, b); if (S.peers.size() > 1) tell(t, x, nullptr, from.id); return;
    }
    if (x.valid() && (!a || !b)) { g_due[t] = x; return; } g_due.erase(t); if (a && isTruck(*a)) put(*a, b);
}
void onPeerLive(Peer& p) { for (auto* t : objects::all()) if (isTruck(*t) && objects::valid(*t)) if (Obj* x = loadOf(*t)) tell(t->g, x->g, &p); }

// When a shelf begins to fall again, the engine welds what is attached to it, and moving a welded drawer crashes the game.
// The game itself never gets there (it switches the drawers' collision off for as long as the shelf is carried).
static void noWeld(UObject* o) {
    auto& d = ref<TArr<UObject*>>(o, "Drawers"); for (i32 i = 0; i < d.num; i++) if (d[i] && alive(d[i])) if (UObject* m = rootOf(d[i])) if (FProperty* b = prop(m->cls, "BodyInstance")) if (FProperty* w = prop(b->strct, "bAutoWeld")) {
        u8& f = *(reinterpret_cast<u8*>(m) + b->offset + w->offset + w->b.byteOffset); f = u8(f & ~w->b.fieldMask); }
}
static void onSetupDone(HookCall& c) { if (!c.block) noWeld(c.self); }
static void onSetup(HookCall& c) { if (!S.client() || visual(c.self) || drawersHere(c.self)) return; c.block = true; FGuid g = guidOf(c.self); for (auto& s : g_shelves) if (s == g) return; g_shelves.push_back(g); }
void setup(ClassInfo& i) {
    if (i.name != "BP_HeavyLifter_C" && i.name != "BP_ShelfUnit_2x2_C" && i.name != "BP_ShelfUnit_3x3_C") return; i.flags |= CF_Carrier;
    if (UFunction* f = func(i.cls, "SetupDrawers")) hookDeep(f, onSetup, onSetupDone);
}
// The game tells an object that it was picked up only on the PC where that happened.
void afterHeld(Obj& r, bool on) {
    if (isShelf(r)) { noWeld(r.o); Call c(r.o, "UpdateDrawers"); c.setBool("bFunctional", !on); c.run(); }
    else if (isTruck(r)) if (Obj* x = loadOf(r)) { Call c(x->o, "SetActorEnableCollision"); c.setBool("bNewActorEnableCollision", !on); c.run(); }
}
void reset() { g_load.clear(); g_due.clear(); g_shelves.clear(); }
}
