// The general mechanism behind the rules described in policy.h. The classes themselves are in machines*.cpp and policy_money.cpp.
#include "policy.h"
#include "players.h"
#include "avatar.h"
#include <unordered_set>

namespace coop::policy {
enum class Ev : u8 { Press, Button, Sensor };
struct Entry { FName comp, delegate, fn; Ev ev; };                             // a function of a class that a component's delegate is bound to
struct RuleX { Rule r; bool known = true; std::unordered_map<u64, Run> ex; std::unordered_set<u64> callable; };
enum How : u8 { H_Ask, H_Mirror, H_Tell };                                     // M_Interact: run it on the host / run it everywhere / host says: run this
static std::unordered_map<UClass*, RuleX> g_rules;
static std::unordered_map<UFunction*, Entry> g_entries;
static u8 g_actor = 0; static int g_remote = 0, g_echoDepth = 0;
static std::vector<FGuid> g_given;                                             // host: objects a handler wants to put into the acting client's hands

static void keyed(RuleX& x) { x.callable.insert(name("SetFrozen").key()); for (auto& k : x.r.except) x.ex[name(k.first).key()] = k.second; for (auto& k : x.r.callable) x.callable.insert(name(k).key()); for (auto& k : x.r.ask) x.callable.insert(name(k).key()); }
static RuleX* rulesOf(UObject* o) {                                            // of the object itself or of what it belongs to; components may have rules of their own
    for (int i = 0; o && i < 4; o = o->outer, i++) {
        auto it = g_rules.find(o->cls); if (it != g_rules.end()) { if (it->second.known) return &it->second; continue; }
        if (!(o->cls->classFlags & 0x40000) || (G.IO && isA(o, G.IO))) continue;                               // CLASS_CompiledFromBlueprint; objects get theirs in setupClass
        RuleX& x = g_rules[o->cls]; x.r.cls = objName(o->cls); x.known = machines::setupOther(x.r); keyed(x); if (x.known) return &x;
    }
    return nullptr;
}
Rule* ruleOf(UObject* o) { auto* x = rulesOf(o); return x ? &x->r : nullptr; }
Rule& rule(ClassInfo& i) { return g_rules[i.cls].r; }
u8 actor() { return g_actor; }
bool remote() { return g_remote > 0; }
void replay(Call& c) { g_remote++; c.run(); g_remote--; }
bool visual(UObject* o) { return G.IO && isA(o, G.IO) && getBool(o, "bVisual"); }     // previews and ghosts belong to one PC
static Run lookup(const RuleX& x, FName n, Run other) { auto it = x.ex.find(n.key()); return it == x.ex.end() ? other : it->second; }

// ---- Blueprint functions called by Blueprint code of the same class skip UFunction::Func unless they are marked as native
struct Deep { UFunction* f; i32 idx, serial; };
static std::vector<Deep> g_deep;
static bool isDeep(UFunction* f) { for (auto& d : g_deep) if (d.f == f) return true; return false; }
void deep(UFunction* f) { if (f && !(f->funcFlags & FUNC_Native)) { f->funcFlags |= FUNC_Native; g_deep.push_back({f, f->index, ensureSerial(f)}); } }
void hookDeep(UFunction* f, HookFn pre, HookFn post) { if (f && hook(f, pre, post)) deep(f); }
// The mark and the hook come off together, the mark first. A marked function without a hook would run its caller's code in the wrong frame, and a hook that stays without the mark misses calls of Blueprint code, also in the next session.
static void undeep() { for (auto& d : g_deep) if (alive(d.f, d.idx) && serialOf(d.f) == d.serial) { d.f->funcFlags &= ~u32(FUNC_Native); hook(d.f, nullptr, nullptr); } g_deep.clear(); }

// ---- messages: [how][object][function][number of objects among the parameters][parameters]
template <class F> static void eachParam(UFunction* fn, F f) { for (FField* k = fn->childProps; k; k = k->next) { auto* p = static_cast<FProperty*>(k); if ((p->pflags & CPF_Parm) && !(p->pflags & CPF_ReturnParm)) f(p); } }
static u8 objectParams(UFunction* fn, const void* parms) { u8 n = 0; eachParam(fn, [&](FProperty* p) { if (ptype(p) == PT::Object && p->at<UObject*>(const_cast<void*>(parms))) n++; }); return n; }
static UObject* firstObject(UFunction* fn, const void* parms) { UObject* o = nullptr; bool got = false; eachParam(fn, [&](FProperty* p) { if (!got && ptype(p) == PT::Object) { got = true; o = p->at<UObject*>(const_cast<void*>(parms)); } }); return o; }   // the button or the component of an event
static void writeCall(Writer& w, How how, UObject* self, UFunction* fn, const void* parms) {
    w.u8_(how); w.obj(self); w.name(fn->name); w.u8_(objectParams(fn, parms)); eachParam(fn, [&](FProperty* p) { w.prop(p, parms); });
}
void askHost(UObject* self, UFunction* fn, const void* parms) {
    if (!S.client() || !S.live() || !fn) return; if (Obj* o = objects::get(self)) objects::scanNow(*o);
    objects::flushNow(); Writer w; writeCall(w, H_Ask, self, fn, parms); broadcast(M_Interact, w);
}
void tellAll(UObject* self, UFunction* fn, const void* parms, int except) {
    if (!S.host() || !S.anyLive() || !fn) return; Writer w; writeCall(w, H_Tell, self, fn, parms); broadcast(M_Interact, w, true, except);
}
// The button or lever itself moves on every PC; its owner's handler is a separate call. tell: clients except this one move theirs too (-2 = nobody).
static void moveButton(UObject* b, UFunction* fn, const void* parms, bool here, int tell) {
    if (!b) return; bool lever = func(b->cls, "SetupState"); Call p(b, lever ? "SetupState" : "PushButton"); if (!p.fn) return;
    if (lever) { FProperty* q = prop(fn, "bActivated"); p.setBool("IsActive", q && static_cast<const u8*>(parms)[q->offset]); }
    if (tell > -2) tellAll(b, p.fn, p.buf, tell); if (here) p.run();
}
// A mirrored press runs on every PC by itself, and the state it leads to travels on its own. When two players press within a moment, these cross on the way, and a switch may end up on here and off there.
// So the host says once more how it is when things are quiet.
static std::unordered_map<FGuid, double, GuidHash> g_settle;
static void settle(UObject* self, const RuleX& x) { if (S.host() && x.ex.empty() && x.r.timer == Run::Mirror && G.IO && isA(self, G.IO)) g_settle[guidOf(self)] = S.now + 0.6; }
void again(const FGuid& g) { if (S.host()) g_settle[g] = S.now + 0.2; }
static void settled() { for (auto it = g_settle.begin(); it != g_settle.end();) { Obj* r = S.now < it->second ? nullptr : objects::get(it->first); if (S.now >= it->second && (!r || objects::scanNow(*r, 1u << P_Props) || S.now > it->second + 3)) it = g_settle.erase(it); else ++it; } }
static void hInteract(Peer& from, Reader& r) {
    const u8* begin = r.p; How how = How(r.u8_()); UObject* self = r.obj(); FName fname = r.name(); u8 objs = r.u8_(); if (r.bad) return;
    if (!self) { if (how != H_Tell) logf("%s: %s for an object that is not here", from.name.c_str(), str(fname).c_str()); return; }
    if (G.IO && isA(self, G.IO)) objects::adopt(self);
    RuleX* x = rulesOf(self); Call c(self, str(fname).c_str()); if (!c.fn || (!x && S.host())) return; auto e = g_entries.find(c.fn); bool entry = e != g_entries.end();
    if (S.host() && !entry && !x->callable.count(fname.key())) { logf("%s may not call %s on %s", from.name.c_str(), str(fname).c_str(), x->r.cls.c_str()); return; }
    eachParam(c.fn, [&](FProperty* p) { r.prop(p, c.buf); }); if (r.bad) return;
    if (objectParams(c.fn, c.buf) != objs) { if (how != H_Tell) logf("%s: something %s needs is not here", from.name.c_str(), str(fname).c_str()); return; }
    UObject* comp = entry ? firstObject(c.fn, c.buf) : nullptr;
    if (S.host() && how == H_Mirror && S.peers.size() > 1) { Writer w; w.raw(begin, size_t(r.p - begin)); broadcast(M_Interact, w, true, from.id); }
    u8 prev = g_actor; g_actor = S.host() ? from.id : 0; g_remote++; g_given.clear();
    if (entry && e->second.ev == Ev::Button) moveButton(comp, c.fn, c.buf, true, S.host() && how == H_Ask ? from.id : -2);
    c.run(); g_remote--; g_actor = prev;
    if (!alive(self)) return; if (how == H_Mirror && x) settle(self, *x); Obj* o = nullptr; for (UObject* q = self; q && !o; q = q->outer) if (G.IO && isA(q, G.IO)) o = objects::adopt(q);
    if (o) objects::touch(*o);
    if (S.host() && !g_given.empty()) { auto v = std::move(g_given); g_given.clear(); logf("%s takes %zu objects from %s", from.name.c_str(), v.size(), x ? x->r.cls.c_str() : "?"); objects::giveHeld(from.id, v); }
}

// ---- delegates
static UObject* targetOf(const void* d) { auto* w = static_cast<const i32*>(d); UObject* o = w && w[1] ? byIndex(w[0]) : nullptr; return o && serialOf(o) == w[1] ? o : nullptr; }   // of a delegate
static FName nameOf(const void* d) { return *reinterpret_cast<const FName*>(static_cast<const u8*>(d) + 8); }

// ---- effects: what the host's press, sensor and timer handlers of a Host class do to look and sound is repeated on the clients
static std::vector<u8> g_ctx;                                                  // host: running handlers, 1 = of a Host class
static bool fxOn() { return !g_ctx.empty() && g_ctx.back() && !g_echoDepth && S.anyLive(); }
static void fxPre(HookCall& c) {
    if (!fxOn() || !rulesOf(c.self) || visual(c.self)) return; static UObject* dyn = find("/Script/Engine.MaterialInstanceDynamic"); bool own = false;       // a dynamic material exists only on this PC
    eachParam(c.fn, [&](FProperty* p) { if (ptype(p) == PT::Object) { UObject* o = p->at<UObject*>(c.parms); if (o && dyn && isA(o, static_cast<UClass*>(dyn))) own = true; } });
    if (!own) tellAll(c.self, c.fn, c.parms);
}
static void fxHooks() {
    static const struct { const char* cls; const char* fns; } F[] = {
        {"/Script/Engine.TimelineComponent", "Play PlayFromStart Reverse ReverseFromEnd Stop SetNewTime SetPlayRate SetPlaybackPosition"}, {"/Script/AkAudio.AkGameObject", "PostAkEvent SetRTPCValue Stop"},
        {"/Script/Engine.ActorComponent", "Activate Deactivate SetActive"}, {"/Script/Engine.SceneComponent", "SetVisibility SetHiddenInGame"}, {"/Script/Engine.PrimitiveComponent", "SetMaterial"},
        {"/Script/Engine.StaticMeshComponent", "SetStaticMesh"}, {"/Script/Engine.SkeletalMeshComponent", "PlayAnimation Play Stop SetPosition SetPlayRate SetAnimation"}, {"/Script/Engine.LightComponent", "SetIntensity SetLightColor"}};
    for (auto& f : F) { std::string w; for (const char* s = f.fns;; s++) if (*s && *s != ' ') w += *s; else { hook(f.cls, w.c_str(), fxPre); w.clear(); if (!*s) break; } }
}

// ---- timers: the host's timers run on clients too, but call nothing there. So bars, countdowns and "is it still running" work.
static Delegate g_idle; static void idle(HookCall&) {}
static std::unordered_map<FGuid, std::vector<u64>, GuidHash> g_sentTimers;
static UObject* timeSys(); static u8* timerData(u64 id);
constexpr i32 TD_Callback = 0x10, TD_Rate = 0x20, TD_Loops = 0x24, TD_Left = 0x2C;                                             // FLucidTimerData
static void sendTimers(UObject* o) {
    Obj* r = nullptr; for (int i = 0; o && !r && i < 4; o = o->outer, i++) if (G.IO && isA(o, G.IO)) r = objects::adopt(o);
    if (!r || r->ci->timerIds.empty()) return; std::vector<u64> now; for (i32 at : r->ci->timerIds) now.push_back(*reinterpret_cast<u64*>(reinterpret_cast<u8*>(r->o) + at));
    auto& old = g_sentTimers[r->g]; if (old == now) return; Writer w; w.u8_(2); w.obj(r->o);
    for (size_t i = 0; i < now.size(); i++) if (i >= old.size() || old[i] != now[i]) { u8* d = timerData(now[i]); w.u8_(u8(i)); w.u8_(d != nullptr); if (d) { w.pod(*reinterpret_cast<float*>(d + TD_Rate)); w.pod(*reinterpret_cast<i32*>(d + TD_Loops)); w.pod(*reinterpret_cast<float*>(d + TD_Left)); } }
    old = now; broadcast(M_Machine, w);
}
static void hTimers(Reader& r) {
    UObject* o = r.obj(); Obj* x = o && G.IO && isA(o, G.IO) ? objects::adopt(o) : nullptr;
    while (x && r.left() && !r.bad) {
        u8 i = r.u8_(); bool runs = r.u8_(); float rate = 0, left = 0; i32 loops = 0; if (runs) { rate = r.pod<float>(); loops = r.pod<i32>(); left = r.pod<float>(); }
        if (r.bad || i >= x->ci->timerIds.size()) return; u64& id = *reinterpret_cast<u64*>(reinterpret_cast<u8*>(o) + x->ci->timerIds[i]);
        if (id && timerData(id) && targetOf(timerData(id) + TD_Callback) == byIndex(g_idle.idx)) { Call c(timeSys(), "StopTimer"); c.set("ID", id); c.run(); }
        id = 0; if (!runs) continue; Call c(timeSys(), "SetTimer"); c.set("Callback", g_idle).set("Rate", rate).set("Loops", loops).set("Flags", i32(0)); c.run(); id = c.ret<u64>();
        if (u8* d = timerData(id)) *reinterpret_cast<float*>(d + TD_Left) = left;
    }
}
static void ctxPre(HookCall& c) { g_ctx.push_back(S.host() && S.live() && !visual(c.self)); }
static void ctxPost(HookCall& c) { if (g_ctx.empty()) return; bool host = g_ctx.back(); g_ctx.pop_back(); if (host && S.anyLive()) sendTimers(c.self); }

// ---- hooks
static Run choose(const RuleX& x, const Entry& e, HookCall& c) {
    Run w = e.ev == Ev::Sensor ? x.r.sensor : x.r.press; if (x.ex.empty()) return w;
    w = lookup(x, e.fn, lookup(x, e.delegate, lookup(x, e.comp, w))); FName id;
    if (auto* p = static_cast<FName*>(c.arg("Id"))) id = *p;
    else if (e.ev == Ev::Press) { UObject* a = c.a<UObject*>("Component"); if (a) id = ref<FName>(a, "InteractionId"); }
    return id.none() ? w : lookup(x, id, w);
}
static bool isMine(UObject* o) { Obj* r = o ? objects::adopt(o) : nullptr; return r && r->owner == S.me; }
static bool keepMine(HookCall& c) {                                            // a sensor that works where the player is: only for what this player holds or has thrown; the host has everything that nobody holds
    struct Hit { UObject *sensor, *obj, *comp; };
    if (auto* l = static_cast<TArr<Hit>*>(c.arg("Overlaps"))) { i32 n = 0; for (i32 i = 0; i < l->num; i++) if (isMine(l->data[i].obj)) std::swap(l->data[n++], l->data[i]); l->num = n; return n > 0; }
    for (const char* n : {"OtherObject", "OtherActor"}) if (c.arg(n)) return isMine(c.a<UObject*>(n));
    return false;
}
static void entryRun(HookCall& c) {
    if (!S.live()) return; auto it = g_entries.find(c.fn); RuleX* x = rulesOf(c.self); if (it == g_entries.end() || !x || visual(c.self)) return;
    const Entry& e = it->second; Run w = choose(*x, e, c); if (S.host() && w == Run::Host) g_ctx.back() = 1;
    if (e.ev == Ev::Sensor && G.pawn && c.a<UObject*>("OtherActor") == G.pawn) return;                               // doors, ladders: about the player of this PC
    if (e.ev == Ev::Sensor) { if (w == Run::Local ? !keepMine(c) : S.client() && w != Run::Mirror) c.block = true; return; }
    if (g_remote) return;                                                      // this is the relayed event itself
    if (G.IO && isA(c.self, G.IO)) if (Obj* o = objects::adopt(c.self)) objects::touch(*o);
    if (S.client()) { if (w == Run::Host || w == Run::Off) c.block = true; if (w == Run::Host) askHost(c.self, c.fn, c.parms); else if (w == Run::Mirror) { objects::flushNow(); Writer m; writeCall(m, H_Mirror, c.self, c.fn, c.parms); broadcast(M_Interact, m); } }
    else if (w == Run::Host && e.ev == Ev::Button) moveButton(firstObject(c.fn, c.parms), c.fn, c.parms, false, -1);
    else if (w == Run::Mirror && S.anyLive()) { objects::flushNow(); Writer m; writeCall(m, H_Mirror, c.self, c.fn, c.parms); broadcast(M_Interact, m); settle(c.self, *x); }
}
static void entryPre(HookCall& c) {
    g_ctx.push_back(0);                                                        // popped in entryPost, or here when the handler is blocked
    entryRun(c); if (c.block) g_ctx.pop_back();
}
static void commitPost(HookCall& c) { if (S.client() && S.live() && !g_remote && !visual(c.self)) objects::commit(c.self); }
static void entryPost(HookCall& c) { ctxPost(c); if (S.client() && S.live() && !g_remote) if (UObject* o = c.self) { auto it = g_entries.find(c.fn); RuleX* x = rulesOf(o); if (it != g_entries.end() && x && choose(*x, it->second, c) == Run::Local && G.IO && isA(o, G.IO) && !visual(o)) objects::commit(o); } }
static void blockPre(HookCall& c) { if (S.client() && S.live() && !visual(c.self)) c.block = true; }
static void ownedPre(HookCall& c) { if (S.live() && !visual(c.self) && !objects::inCharge(c.self)) c.block = true; }
// A pile takes in what lies near it. Every PC does that for the piles it moves, and only with things it moves itself: two piles that two PCs look after would swallow each other.
static int g_taking = 0; static void takingPre(HookCall& c) { ownedPre(c); if (!c.block) g_taking++; } static void takingPost(HookCall&) { g_taking--; }
static void nearPost(HookCall& c) { if (!g_taking || !S.live() || !c.ret()) return; auto& l = *static_cast<TArr<UObject*>*>(c.ret()); i32 n = 0; for (i32 i = 0; i < l.num; i++) if (objects::inCharge(l.data[i])) l.data[n++] = l.data[i]; l.num = n; }
static void askPre(HookCall& c) { if (S.client() && S.live() && !visual(c.self)) { c.block = true; askHost(c.self, c.fn, c.parms); } }
static void echoPre(HookCall&) { g_echoDepth++; }
static void echoPost(HookCall& c) { if (--g_echoDepth == 0 && S.host() && S.live() && !visual(c.self)) tellAll(c.self, c.fn, c.parms); }

static bool timerRuns(const void* d) {                                         // client: may this timer callback run here?
    UObject* o = targetOf(d); RuleX* x = o ? rulesOf(o) : nullptr; if (!x || visual(o)) return true;
    UFunction* f = func(o->cls, str(nameOf(d))); if (!f || (f->script.num == 0)) return true;                                                    // the engine's own timers
    Run w = lookup(*x, nameOf(d), x->r.timer); return w == Run::Mirror || w == Run::Local;
}
static UObject* timeSys() { return G.time; }
template <class F> static void eachTimer(F f) {                                // f(id, address of the FLucidTimerData)
    UObject* t = timeSys(); FProperty* p = t ? prop(t->cls, "timerData") : nullptr; if (p) eachSetSlot(&p->at<u8>(t), p->mapLayout[3], [&](u8* e, i32) { f(*reinterpret_cast<u64*>(e), e + p->mapLayout[0]); });
}
static u8* timerData(u64 id) { UObject* t = timeSys(); FProperty* p = t ? prop(t->cls, "timerData") : nullptr; return p ? static_cast<u8*>(mapFind(&p->at<u8>(t), p, &id)) : nullptr; }
static void watchTimer(const void* d) {                                       // host: what a timer of a Host class does is seen by everybody
    UObject* o = targetOf(d); RuleX* x = o ? rulesOf(o) : nullptr; if (!x || visual(o) || lookup(*x, nameOf(d), x->r.timer) != Run::Host) return;
    UFunction* f = func(o->cls, str(nameOf(d))); if (f && f->script.num && !isHooked(f)) hook(f, ctxPre, ctxPost);
}
static void timerPre(HookCall& c) { if (!S.live()) return; void* d = c.arg("Callback"); if (S.host()) watchTimer(d); else if (!timerRuns(d)) *static_cast<Delegate*>(d) = g_idle; }
static void overridePre(HookCall& c) {
    if (!S.live()) return; void* cb = c.arg("Callback"); if (S.host()) watchTimer(cb);
    // Timer ids mean nothing in another process: a state that came over the network must not take over a timer of somebody else.
    u8* d = timerData(*static_cast<u64*>(c.arg("ID"))); if (!d) return; UObject* now = targetOf(d + TD_Callback); if (now && now != targetOf(cb)) { c.block = true; return; }
    if (S.client() && !timerRuns(cb)) *static_cast<Delegate*>(cb) = g_idle;
}
static void takeTimers() {                                                     // timers that came with the save
    std::vector<u64> ids; eachTimer([&](u64 id, u8* d) { if (S.host()) watchTimer(d + TD_Callback); else if (!timerRuns(d + TD_Callback)) { ids.push_back(id); *reinterpret_cast<Delegate*>(d + TD_Callback) = g_idle; } });
    if (!ids.empty()) logf("%zu machine timers are the host's", ids.size());
}
static void groupedPre(HookCall& c) { if (S.client() && S.live()) c.block = true; }
static void fellPre(HookCall& c) { if (S.client() && S.live() && !isMine(c.a<UObject*>("object"))) c.block = true; }

// what "the player" holds, while a handler runs for a client
static std::vector<UObject*> actorHolds() { std::vector<UObject*> v; for (auto* r : objects::all()) if (r->held && r->owner == g_actor && objects::valid(*r)) v.push_back(r->o); return v; }
static void pickupPre(HookCall& c) {
    if (!S.host() || !g_actor) return; c.block = true; if (auto* l = static_cast<TArr<UObject*>*>(c.arg("Objects"))) for (i32 i = 0; i < l->num; i++) if (alive(l->data[i])) g_given.push_back(guidOf(l->data[i]));
    if (c.ret()) *static_cast<u8*>(c.ret()) = 1;
}
static void heldListPre(HookCall& c) { if (!S.host() || !g_actor) return; c.block = true; auto v = actorHolds(); auto& l = *static_cast<TArr<UObject*>*>(c.ret()); if (v.empty()) return; l.data = static_cast<UObject**>(alloc(v.size() * 8)); l.num = l.max = i32(v.size()); memcpy(l.data, v.data(), v.size() * 8); }
static void heldFirstPre(HookCall& c) { if (!S.host() || !g_actor) return; c.block = true; auto v = actorHolds(); *static_cast<UObject**>(c.ret()) = v.empty() ? nullptr : v[0]; }
static void heldCountPre(HookCall& c) { if (!S.host() || !g_actor) return; c.block = true; *static_cast<i32*>(c.ret()) = i32(actorHolds().size()); }
static void heldAnyPre(HookCall& c) { if (!S.host() || !g_actor) return; c.block = true; *static_cast<u8*>(c.ret()) = !actorHolds().empty(); }
FVector actorEye(FRotator* look) { const avatar::Pose* p = g_actor ? avatar::latest(g_actor) : nullptr; if (!p) return {}; if (look) *look = {p->pitch, p->yaw, 0}; return {p->feet.x, p->feet.y, p->feet.z + p->eye}; }

// ---- setting up a class
template <class F> static void eachBinding(UClass* c, F f) {
    for (UStruct* s = c; s; s = s->super) {
        FProperty* p = prop(s->cls, "DynamicBindingObjects"); if (!p) return; auto& a = p->at<TArr<UObject*>>(s); struct B { FName comp, delegate, fn; };
        for (i32 i = 0; i < a.num; i++) { UObject* b = a[i]; FProperty* q = b && alive(b) ? prop(b->cls, "ComponentDelegateBindings") : nullptr; if (!q) continue; auto& l = q->at<TArr<B>>(b); for (i32 k = 0; k < l.num; k++) f(l[k]); }
    }
}
static bool eventKind(const std::string& d, Ev& ev) {
    if (d == "OnInteractionRequestedEvent") { ev = Ev::Press; return true; } if (d == "OnButtonPushedEvent") { ev = Ev::Button; return true; }
    ev = Ev::Sensor; return d.find("Overlap") != std::string::npos || d == "OnComponentHit";
}
static void hookClass(UClass* cls, RuleX& x) {
    keyed(x);
    eachBinding(cls, [&](auto& b) { Ev ev; if (!eventKind(str(b.delegate), ev)) return; UFunction* f = func(cls, str(b.fn)); if (!f) return; g_entries[f] = {b.comp, b.delegate, b.fn, ev}; hook(f, entryPre, entryPost); });
    if (S.client()) for (auto& n : x.r.hostOnly) { UFunction* f = func(cls, n); if (f) hookDeep(f, blockPre); else logf("%s has no function %s", x.r.cls.c_str(), n.c_str()); }
    for (auto& n : x.r.owned) { UFunction* f = func(cls, n); if (f) { if (n == "CheckOverlaps") hookDeep(f, takingPre, takingPost); else hookDeep(f, ownedPre); } else logf("%s has no function %s", x.r.cls.c_str(), n.c_str()); }
    if (S.client()) for (auto& n : x.r.ask) { UFunction* f = func(cls, n); if (f) hookDeep(f, askPre); else logf("%s has no function %s", x.r.cls.c_str(), n.c_str()); }
    if (S.client()) { auto l = x.r.commit; for (const char* n : {"HandleCombination", "HandlePartialPickup"}) if (UFunction* f = func(cls, n)) if (f->script.num) l.push_back(n); for (auto& n : l) { UFunction* f = func(cls, n); if (f && !isHooked(f)) hookDeep(f, nullptr, commitPost); } }
    if (S.host()) for (auto& n : x.r.echo) { UFunction* f = func(cls, n); if (f) hookDeep(f, echoPre, echoPost); else logf("%s has no function %s", x.r.cls.c_str(), n.c_str()); }
}
void setupClass(ClassInfo& i) {
    RuleX& x = g_rules[i.cls]; x = {}; x.r.cls = i.name;
    if (money::owns(i.name)) money::setup(i); else machines::setup(i);
    hookClass(i.cls, x);
}
static void hookGame() {
    if (g_idle.idx < 0) g_idle = makeSink("/Script/Engine.KismetSystemLibrary", "ResetGamepadAssignments", idle);
    if (S.host()) fxHooks();
    const char* T = "/Script/LucidCore.LucidTimeSubsystem"; hook(T, "SetTimer", timerPre); hook(T, "SetTimerNextFrame", timerPre); hook(T, "OverrideTimerCallback", overridePre);
    if (G.objects) { UClass* c = G.objects->cls; if (S.client()) hookDeep(func(c, "RunGroupOptimization"), groupedPre); for (const char* n : {"OnBillsGrouped", "OnPacksGrouped", "OnCoinsGrouped"}) hook(func(c, n), groupedPre); hook(func(c, "OnObjectFellOutOfWorld"), fellPre); }
    if (!hook("/Script/CashCleanerSim.OverlapHandlerObjectComponent", "GetOverlappingInteractiveObjects", nullptr, nearPost)) logf("what lies near a pile cannot be sorted");
    const char* P = "/Script/CashCleanerSim.PickupCharacterComponent"; hook(P, "Pickup", pickupPre); hook(P, "Grab", pickupPre); hook(P, "GetPickedUpObjectsList", heldListPre); hook(P, "GetFirstPickedUpObject", heldFirstPre);
    hook(P, "GetPickedUpObjectsCount", heldCountPre); hook(P, "PickedUpAnything", heldAnyPre); hook(P, "IsGrabbedAnything", heldAnyPre);
}

// ---- called by the session and the object layer
Writer machineMsg() { Writer w; w.u8_(1); return w; }
static void hMachine(Peer& from, Reader& r) { u8 k = r.u8_(); if (k == 2) { if (S.client()) hTimers(r); } else if (k == 1) money::hMachine(from, r); else if (k == 3) bench::hMachine(from, r); else if (k == 4) carrier::hMachine(from, r); else machines::hMachine(from, r); }
void init() { on(M_Interact, hInteract); on(M_Machine, hMachine); }
void reset() { undeep(); g_rules.clear(); g_entries.clear(); g_ctx.clear(); g_sentTimers.clear(); g_settle.clear(); g_echoDepth = g_taking = 0; money::reset(); machines::reset(); }
void shutdown() { undeep(); g_settle.clear(); money::shutdown(); machines::shutdown(); }
void onHost() { hookGame(); takeTimers(); machines::onStart(); money::onStart(); }
void onLive() { hookGame(); takeTimers(); machines::onStart(); money::onStart(); }
void onPeerLive(Peer& p) { money::onPeerLive(p); machines::onPeerLive(p); }
void onPeerGone(u8 id) { bench::onPeerGone(id); }
void tick() { machines::tick(); money::tick(); if (S.host()) settled(); }
std::string debugSave() {                                                      // SaveGame properties (what the object layer replicates) of every class seen so far
    std::string o; for (i32 i = 0; i < objectCount(); i++) { UObject* c = byIndex(i); if (c && objName(c->cls) == "BlueprintGeneratedClass" && classIs(static_cast<UClass*>(c), G.IO)) objects::classInfo(static_cast<UClass*>(c)); }
    for (auto& k : g_rules) if (k.second.known && classIs(k.first, G.IO)) { ClassInfo* i = objects::classInfo(k.first); o += i->name + ":"; for (auto* p : i->save) o += " " + str(p->name); if (!i->timerIds.empty()) o += " timers=" + std::to_string(i->timerIds.size()); o += "\n"; }
    return o;
}
void afterState(Obj& r, u32 mask) {
    if (RuleX* x = rulesOf(r.o)) for (auto& f : x->r.refresh) { Call c(r.o, f.c_str()); c.run(); if (!alive(r.o)) return; }
    if (money::owns(r.ci->name)) money::afterState(r, mask); else machines::afterState(r, mask);
}
bool customInner(Obj& r, const std::vector<FGuid>& next, const std::vector<FGuid>& del, const std::vector<FGuid>& add) { return money::owns(r.ci->name) ? money::customInner(r, next, del, add) : machines::customInner(r, next, del, add); }
bool customData(Obj& r, u32 mask, TArr<FInstancedStruct>& data) { return money::owns(r.ci->name) ? money::customData(r, mask, data) : machines::customData(r, mask, data); }

// ---- development: what is known about a class, live timers
std::string debugRules() {
    static const char* R[] = {"Host", "Mirror", "Local", "Off"}; std::string o;
    for (auto& k : g_rules) { auto& r = k.second.r; o += r.cls + " press=" + R[int(r.press)] + " sensor=" + R[int(r.sensor)] + " timer=" + R[int(r.timer)]; for (auto& e : r.except) o += " " + e.first + "=" + R[int(e.second)]; for (auto& e : r.hostOnly) o += " -" + e; for (auto& e : r.echo) o += " +" + e; o += "\n"; }
    return o;
}
std::string debugTimers() {
    std::string o; std::unordered_map<std::string, int> n;
    eachTimer([&](u64, u8* d) { UObject* t = targetOf(d + TD_Callback); UFunction* f = t ? func(t->cls, str(nameOf(d + TD_Callback))) : nullptr;
        UObject* a = t; while (a && G.IO && !isA(a, G.IO) && a->outer) a = a->outer; char b[80]; snprintf(b, sizeof b, " %s rate=%.2f loops=%d", f && f->script.num ? "BP" : "native", *reinterpret_cast<float*>(d + 0x20), *reinterpret_cast<i32*>(d + 0x24));
        n[(t ? objName(t->cls) + "." + str(nameOf(d + TD_Callback)) + (a && a != t && isA(a, G.IO) ? " in " + objName(a->cls) : "") : std::string("(no target) ") + str(nameOf(d + TD_Callback))) + b]++; });
    std::vector<std::string> v; for (auto& k : n) v.push_back(std::to_string(k.second) + " x " + k.first); std::sort(v.begin(), v.end()); for (auto& s : v) o += s + "\n"; return o;
}
}
