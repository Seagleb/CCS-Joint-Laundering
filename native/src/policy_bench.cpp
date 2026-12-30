// The workbench. One player at a time works at it. What lies on it is stored inside the bench, and every PC shows pictures
// of these things. While somebody works, his PC decides where the pictures lie and what happens to the things; otherwise the
// host does. The tools' remaining uses belong to everybody.
#include "policy.h"
#include <algorithm>
#include <cmath>
#include <unordered_set>

namespace coop::policy::bench {
enum Sub : u8 { B_User = 1, B_Used, B_Tools, B_Items };                        // who works there / uses a client used up / all tools (host) / where things lie
struct Place { FVector p; FQuat q; };
struct Bench {
    int user = -1, pull = -1; double missing = 0; size_t check = 0, renew = 0; std::vector<FGuid> all;       // pull: does gravity work on the bench of this PC (-1 = not known yet)
    std::unordered_map<FGuid, Place, GuidHash> at;                             // as last sent or received
    std::unordered_map<FGuid, u64, GuidHash> look;                             // stored state when the picture was made
    std::unordered_set<FGuid, GuidHash> glide;                                 // pictures that are on their way to `at`
};
static std::unordered_map<FGuid, Bench, GuidHash> g_b;
static UClass* g_cls = nullptr; static double g_t1 = 0, g_t2 = 0; static UObject* g_sub = nullptr;

static bool isBench(const Obj& r) { return g_cls && r.ci->cls == g_cls; }
static bool here(UObject* o) { return getBool(o, "bEntered"); }                // the player of this PC works there
static UObject* space(UObject* o) { return ref<UObject*>(o, "WorkbenchSpace"); }
static int other(UObject* o) { auto it = g_b.find(guidOf(o)); return it == g_b.end() || it->second.user == S.me ? -1 : it->second.user; }      // somebody else works there
static bool decides(const Bench& b) { return (b.user < 0 ? 0 : b.user) == S.me; }
static Writer msg(Sub s) { Writer w; w.u8_(3); w.u8_(s); return w; }
static void toAll(const Writer& w, int except = -1) { broadcast(M_Machine, w, true, except); }

// ---- pictures
static std::vector<UObject*> pictures(UObject* o) {
    std::vector<UObject*> v; UObject* s = space(o); if (!s) return v; auto& c = ref<TArr<UObject*>>(s, "CapturedObjects");
    for (i32 i = 0; i < c.num; i++) if (c[i] && alive(c[i]) && rootOf(c[i])) v.push_back(c[i]); return v;
}
static Place placeOf(UObject* c) { UObject* r = rootOf(c); return {ref<FVector>(r, "RelativeLocation"), toQuat(ref<FRotator>(r, "RelativeRotation"))}; }
static void setPlace(UObject* c, const Place& p) {
    FTransform t; t.pos = p.p; t.rot = p.q; t.scale = ref<FVector>(rootOf(c), "RelativeScale3D"); Call k(c, "K2_SetActorRelativeTransform"); k.set("NewRelativeTransform", t); k.setBool("bTeleport", true); k.run();
}
static bool near(const Place& a, const Place& b) { return dist2(a.p, b.p) < 0.03 * 0.03 && std::fabs(a.q.x * b.q.x + a.q.y * b.q.y + a.q.z * b.q.z + a.q.w * b.q.w) > 0.999995; }
static void grabbable(UObject* c, bool on) { UObject* p = ref<UObject*>(c, "PickupComponent"); if (!p) return; Call k(p, "SetPickupBlocked"); k.setBool("blocked", !on); k.run(); }
static u64 lookOf(const FGuid& g, int& left, int depth = 0) {                  // of a stored thing with what is inside
    u64 h = objects::storedHash(g); left--; auto* in = h && depth < 4 ? objects::storedInner(g) : nullptr; if (in) for (i32 i = 0; i < in->num && left > 0; i++) h = mix(h, lookOf(in->data[i], left, depth + 1)); return h;
}
static u64 lookOf(const FGuid& g) { int left = 130; return lookOf(g, left); }
static UObject* make(Obj& r, Bench& b, const FGuid& g) {
    if (!objects::storedHash(g)) return nullptr; auto it = b.at.find(g); bool known = it != b.at.end(); FTransform t; if (known) { t.pos = it->second.p; t.rot = it->second.q; }
    Call k(space(r.o), "RegisterObject"); k.set("UniqueId", g); k.setBool("bForceTransform", known); k.set("Transform", t); k.setBool("bLiftForcedTransform", !known); k.setBool("bAllowFlipping", false); k.run();
    UObject* c = k.get<UObject*>("RegisteredObject"); if (!c || !alive(c)) return nullptr;
    if (known) setPlace(c, it->second); b.look[g] = lookOf(g); b.glide.erase(g); if (other(r.o) >= 0) grabbable(c, false); return c;
}
static bool complete(Obj& r, Bench& b, bool fix) {                             // does everything on the bench have a picture?
    auto* in = objects::innerOf(r.o); if (!in) return true; std::unordered_set<FGuid, GuidHash> have; for (UObject* c : pictures(r.o)) have.insert(guidOf(c));
    std::vector<FGuid> want; for (i32 i = 0; i < in->num; i++) if (!have.count(in->data[i])) want.push_back(in->data[i]); if (fix) for (auto& g : want) make(r, b, g); return want.empty();
}
bool customInner(Obj& r, const std::vector<FGuid>& next) {                     // new contents from another PC
    if (!isBench(r)) return false; Bench& b = g_b[r.g]; std::unordered_set<FGuid, GuidHash> keep(next.begin(), next.end());
    // The pictures go first. Otherwise the game would take the pictures that are left for the contents.
    for (UObject* c : pictures(r.o)) { const FGuid g = guidOf(c); if (keep.count(g)) continue; b.at.erase(g); b.look.erase(g); b.glide.erase(g); Call k(space(r.o), "DestroyObject"); k.set("Object", c); k.setBool("bNotify", false); k.run(); }
    objects::setContents(r, next); if (here(r.o)) complete(r, b, true); return true;                                     // where new things lie is told by B_Items
}
bool customData(Obj& r, TArr<FInstancedStruct>& data) {                        // the game would add all pictures once more, so that part is left out
    if (!isBench(r)) return false; static const FName own = name("S_InteractiveObjectData_WorkbenchSpace"); const bool was = here(r.o);
    for (i32 i = 0; i < data.num; i++) if (data[i].type && data[i].type->name == own) { destroyStruct(data[i].type, data[i].mem); dealloc(data[i].mem); data[i] = data[data.num - 1]; data[--data.num] = {}; i--; }
    objects::applyData(r, data); if (alive(r.o)) setBool(r.o, "bSavedEntered", was); return true;
}

// ---- where things lie
static void put(Writer& w, const FGuid& g, const Place& p) { float f[7] = {float(p.p.x), float(p.p.y), float(p.p.z), float(p.q.x), float(p.q.y), float(p.q.z), float(p.q.w)}; w.pod(g); w.raw(f, sizeof f); }
static void sendItems(Obj& r, Bench& b, bool all, Peer* only = nullptr) {
    Writer l; u32 n = 0; bool fresh = false;
    for (UObject* c : pictures(r.o)) { const FGuid g = guidOf(c); const Place p = placeOf(c); auto it = b.at.find(g); if (!all && it != b.at.end() && near(it->second, p)) continue; fresh |= it == b.at.end(); if (!only) b.at[g] = p; put(l, g, p); n++; }
    if (!n) return; if (fresh && !only) objects::commit(r.o); objects::flushNow(); Writer w = msg(B_Items); w.pod(r.g); w.var(n); w.raw(l.b.data(), l.b.size()); if (only) send(*only, M_Machine, w); else toAll(w);
}
static void hItems(Peer& from, Reader& r) {
    const u8* begin = r.p; const FGuid g = r.pod<FGuid>(); u64 n = r.var(); if (r.bad || n > 5000) { r.bad = true; return; } Bench& b = g_b[g]; if (S.host() && b.user >= 0 && b.user != from.id) return;
    Obj* x = objects::get(g); const bool mine = x && objects::valid(*x) && here(x->o);
    for (u64 i = 0; i < n; i++) {
        const FGuid id = r.pod<FGuid>(); float f[7]; r.raw(f, sizeof f); double l = 0, s = 0; for (int k = 0; k < 7; k++) { s += std::fabs(f[k]); if (k > 2) l += double(f[k]) * f[k]; } if (r.bad || !std::isfinite(s) || s > 2000 || l < 0.5) return;
        l = std::sqrt(l); if (!mine) { b.at[id] = {{f[0], f[1], f[2]}, {f[3] / l, f[4] / l, f[5] / l, f[6] / l}}; b.glide.insert(id); }
    }
    if (S.host() && S.peers.size() > 1) { Writer w = msg(B_Items); w.raw(begin, size_t(r.p - begin)); toAll(w, from.id); }
    if (x && objects::valid(*x) && isBench(*x) && !mine) complete(*x, b, true);
}
static void glide(Obj& r, Bench& b) {
    if (b.glide.empty()) return; const double k = 1 - std::exp(-S.dt * 20); std::unordered_set<FGuid, GuidHash> seen;
    for (UObject* c : pictures(r.o)) {
        const FGuid g = guidOf(c); auto it = b.at.find(g); if (!b.glide.count(g) || it == b.at.end()) continue; const Place& to = it->second; Place p = placeOf(c); seen.insert(g);
        if (dist2(p.p, to.p) < 0.05 * 0.05 || dist2(p.p, to.p) > 60 * 60) { setPlace(c, to); b.glide.erase(g); continue; }
        setPlace(c, {{p.p.x + (to.p.x - p.p.x) * k, p.p.y + (to.p.y - p.p.y) * k, p.p.z + (to.p.z - p.p.z) * k}, nlerp(p.q, to.q, k)});
    }
    for (auto it = b.glide.begin(); it != b.glide.end();) if (seen.count(*it)) ++it; else it = b.glide.erase(it);
}
static void watchLook(Obj& r, Bench& b) {                                      // washed or marked by the one who works there: show it
    auto v = pictures(r.o); if (v.empty()) return; static const FName held = name("Object.Status.PickedUp"), in = name("Object.Status.Contained");
    for (int n = 0; n < 6 && n < int(v.size()); n++) {
        UObject* c = v[b.check++ % v.size()]; const FGuid g = guidOf(c); u64 now = lookOf(g); if (!now) continue; auto it = b.look.find(g); if (it == b.look.end()) { b.look[g] = now; continue; } if (it->second == now) continue; it->second = now;
        { Call k(c, "OverrideFromBank"); k.set("UniqueID", g); k.setBool("notify", true); k.run(); } if (!alive(c)) return;
        if (UObject* t = ref<UObject*>(c, "GameplayTags")) for (FName tag : {held, in}) { Call k(t, "AddTag"); k.set("Tag", tag); k.setBool("silent", true); k.run(); }
    }
}
static void renewStates(Obj& r, Bench& b) {                                    // while we work there: the others need what our tools have changed
    auto* in = objects::innerOf(r.o); if (!in) return; if (b.renew >= b.all.size()) { b.all.clear(); objects::allInside(in->data, in->num, b.all); b.renew = 0; }
    size_t n = std::min<size_t>(120, b.all.size() - b.renew); objects::renewBank(b.all.data() + b.renew, n); b.renew += n;
}

// ---- who works there
static void tellUser(const FGuid& g, int id, int except = -1) { Writer w = msg(B_User); w.pod(g); w.u8_(id < 0 ? 255 : u8(id)); toAll(w, except); }
static void adapt(Obj& r, bool leave) {                                        // somebody else came or left
    const int w = other(r.o); if (w >= 0 && leave && here(r.o)) { notice(playerName(u8(w)) + " was faster at the workbench"); Call c(r.o, "Exit"); c.run(); }
    for (UObject* c : pictures(r.o)) grabbable(c, w < 0); grabbable(r.o, w < 0);
}
static void gravity(Obj& r, Bench& b, bool on) { if (b.pull == int(on)) return; b.pull = on; if (UObject* s = space(r.o)) { Call c(s, "SetComponentTickEnabled"); c.setBool("bEnabled", on); c.run(); } }      // things fall only on the PC that decides
static void hUser(Peer& from, Reader& r) {
    const FGuid g = r.pod<FGuid>(); int id = r.u8_(); if (r.bad) return; if (id == 255) id = -1; Bench& b = g_b[g];
    if (S.host()) {
        if (id < 0 ? b.user != from.id : b.user >= 0 && b.user != from.id) { if (id >= 0) { Writer w = msg(B_User); w.pod(g); w.u8_(u8(b.user)); send(from, M_Machine, w); } return; }
        if (id >= 0) id = from.id; b.user = id; tellUser(g, id, from.id);
    } else b.user = id;
    if (Obj* x = objects::get(g)) if (objects::valid(*x) && isBench(*x)) adapt(*x, true);
}
static void enterPre(HookCall& c) {
    if (!S.live() || here(c.self)) return; const int w = other(c.self); if (w >= 0) { c.block = true; notice(playerName(u8(w)) + " is working there"); return; }
    if (Obj* r = objects::adopt(c.self)) { Bench& b = g_b[r->g]; complete(*r, b, true); b.look.clear(); b.glide.clear(); b.all.clear(); b.renew = 0; }
}
static void enterPost(HookCall& c) {
    Obj* r = S.live() && here(c.self) ? objects::adopt(c.self) : nullptr; if (!r) return; Bench& b = g_b[r->g]; if (b.user == S.me) return; b.user = S.me; tellUser(r->g, S.me); objects::commit(r->o); sendItems(*r, b, false);
}
static void exitPost(HookCall& c) {
    Obj* r = S.live() && !here(c.self) ? objects::adopt(c.self) : nullptr; if (!r) return; Bench& b = g_b[r->g]; if (b.user != S.me) return;
    if (auto* in = objects::innerOf(r->o)) { b.all.clear(); objects::allInside(in->data, in->num, b.all); objects::renewBank(b.all.data(), b.all.size()); b.all.clear(); b.renew = 0; }
    objects::commit(r->o); sendItems(*r, b, true); b.user = -1; b.look.clear(); tellUser(r->g, -1);
}
static void takePre(HookCall& c) { if (S.live() && !visual(c.self) && other(c.self) >= 0) { c.block = true; if (c.ret()) *static_cast<bool*>(c.ret()) = true; } }       // nobody takes things from under someone's hands. bHandled, or the game would take them itself
static void takePost(HookCall& c) { if (S.client() && S.live() && !visual(c.self)) objects::commit(c.self); }
static void thrownPost(HookCall& c) { Obj* r = S.live() && !here(c.self) ? objects::adopt(c.self) : nullptr; if (r) { objects::commit(r->o); sendItems(*r, g_b[r->g], false); } }      // thrown onto the bench
static void changePre(HookCall& c) {                                           // foam that works, things that dry
    UObject* o = c.self->outer; if (!S.live() || !o || !G.IO || !isA(o, G.IO) || !g_cls || o->cls != g_cls) return; if (!decides(g_b[guidOf(o)])) c.block = true;
}
void setup(ClassInfo& i) {
    g_cls = i.cls; i.save.erase(std::remove_if(i.save.begin(), i.save.end(), [](FProperty* p) { return str(p->name) == "bSavedEntered"; }), i.save.end());             // is about one PC
    hookDeep(func(i.cls, "Enter"), enterPre, enterPost); hookDeep(func(i.cls, "Exit"), nullptr, exitPost); hookDeep(func(i.cls, "HandlePartialPickup"), takePre, takePost); hookDeep(func(i.cls, "OverlapCaptureObjects"), nullptr, thrownPost);
}

// ---- the tools
using Tools = std::vector<std::pair<FName, i32>>;
static Tools g_tools; static bool g_haveTools = false;                         // as last agreed
static UObject* tools() {
    if (g_sub && alive(g_sub)) return g_sub; static double next = 0; if (S.now < next) return nullptr; next = S.now + 2;
    auto* c = static_cast<UClass*>(find("/Game/Core/Workbench/BP_WorkbenchSubsystem.BP_WorkbenchSubsystem_C")); return g_sub = c ? instanceOf(c, G.world) : nullptr;
}
static Tools readTools(UObject* s) {
    Tools v; FProperty* p = prop(s->cls, "AvailableTools"); if (!p) return v; eachSetSlot(&p->at<u8>(s), p->mapLayout[3], [&](u8* e, i32) { v.push_back({*reinterpret_cast<FName*>(e), *reinterpret_cast<i32*>(e + p->mapLayout[0])}); });
    std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.first.key() < b.first.key(); }); return v;
}
static const i32* find(const Tools& v, FName n) { for (auto& k : v) if (k.first == n) return &k.second; return nullptr; }
static void sendTools(Peer* only) { Writer w = msg(B_Tools); w.var(g_tools.size()); for (auto& t : g_tools) { w.name(t.first); w.svar(t.second); } if (only) send(*only, M_Machine, w); else toAll(w); }
static void watchTools() {
    UObject* s = tools(); if (!s) return; Tools now = readTools(s); if (!g_haveTools) { g_tools = now; g_haveTools = true; return; } if (now == g_tools) return; Tools old = std::move(g_tools); g_tools = now;
    if (S.host()) { if (S.anyLive()) sendTools(nullptr); return; }
    Tools used; for (auto& t : now) if (const i32* a = find(old, t.first)) if (t.second < *a) used.push_back({t.first, *a - t.second}); if (used.empty()) return;
    Writer w = msg(B_Used); w.var(used.size()); for (auto& t : used) { w.name(t.first); w.svar(t.second); } toAll(w);
}
static void hUsed(Reader& r) {
    UObject* s = S.host() ? tools() : nullptr; u64 n = r.var(); for (u64 i = 0; i < n && !r.bad; i++) { FName t = r.name(); i64 u = r.svar(); if (r.bad || !s || u <= 0 || u > 100000) continue; Call c(s, "ChangeToolUses"); c.set("Tool", t); c.set("Delta", i32(-u)); c.run(); }
}
static void hTools(Reader& r) {
    if (!S.client()) return; UObject* s = tools(); if (s) watchTools();         // what we have just used goes out first
    Tools v; u64 n = r.var(); for (u64 i = 0; i < n && !r.bad; i++) { FName t = r.name(); v.push_back({t, i32(r.svar())}); } if (r.bad || !s) return; const Tools mine = readTools(s);
    auto have = [&](FName t, bool on) { Call c(s, "SetToolAvailability"); c.set("Tool", t); c.setBool("bAvailable", on); c.setBool("bSilent", true); c.run(); };
    for (auto& t : mine) if (!find(v, t.first)) have(t.first, false);
    for (auto& t : v) { const i32* a = find(mine, t.first); if (!a) have(t.first, true); if (!a || *a != t.second) { Call c(s, "SetToolUses"); c.set("Tool", t.first); c.set("Uses", t.second); c.run(); } }
    g_tools = readTools(s); g_haveTools = true;
}

// ---- called by machines.cpp
void hMachine(Peer& from, Reader& r) { switch (r.u8_()) { case B_User: hUser(from, r); break; case B_Used: hUsed(r); break; case B_Tools: hTools(r); break; case B_Items: hItems(from, r); break; default: r.bad = true; } }
void tick() {
    const bool t1 = S.now >= g_t1, t2 = S.now >= g_t2; if (t1) g_t1 = S.now + 0.1; if (t2) { g_t2 = S.now + 0.5; watchTools(); } if (!g_cls) return;
    for (size_t i = 0; i < objects::all().size(); i++) {
        Obj& r = *objects::all()[i]; if (!isBench(r) || !objects::valid(r)) continue; Bench& b = g_b[r.g]; gravity(r, b, decides(b) || here(r.o));
        if (here(r.o) && b.user == S.me) { if (t1) sendItems(r, b, false); renewStates(r, b); continue; }
        glide(r, b); if (!decides(b)) watchLook(r, b); else if (t2 && b.glide.empty() && S.anyLive()) sendItems(r, b, false);       // nobody works there: things may still fall
        if (t2) { if (complete(r, b, false)) b.missing = 0; else if (!b.missing) b.missing = S.now; else if (S.now - b.missing > 0.9) { complete(r, b, true); b.missing = 0; } }      // nobody told us where it lies
    }
}
void onStart() {
    hook("/Script/CashCleanerSim.InteractiveObjectModifier", "PerformModification", changePre);
    for (size_t i = 0; i < objects::all().size(); i++) { Obj& r = *objects::all()[i]; if (!isBench(r) || !here(r.o)) continue; if (S.host()) g_b[r.g].user = 0; else { Call c(r.o, "Exit"); c.run(); } }        // a client: it was the host who stood there when the world was saved
}
void onPeerLive(Peer& p) {
    if (g_haveTools) sendTools(&p);
    for (size_t i = 0; i < objects::all().size(); i++) { Obj& r = *objects::all()[i]; if (!isBench(r) || !objects::valid(r)) continue; Bench& b = g_b[r.g]; sendItems(r, b, true, &p); if (b.user >= 0) { Writer w = msg(B_User); w.pod(r.g); w.u8_(u8(b.user)); send(p, M_Machine, w); } }
}
void onPeerGone(u8 id) { for (auto& k : g_b) if (k.second.user == id) { k.second.user = -1; tellUser(k.first, -1); if (Obj* x = objects::get(k.first)) if (objects::valid(*x) && isBench(*x)) adapt(*x, false); } }
void reset() { g_b.clear(); g_cls = nullptr; g_tools.clear(); g_haveTools = false; g_sub = nullptr; }
void shutdown() {
    if (g_cls && G.ok()) for (auto& k : g_b) if (Obj* x = objects::get(k.first)) if (objects::valid(*x) && isBench(*x)) { gravity(*x, k.second, true); if (k.second.user >= 0 && k.second.user != S.me) { k.second.user = -1; adapt(*x, false); } }
    g_b.clear(); g_tools.clear(); g_haveTools = false;
}
}
