// What the team shares: money, reputation, time. Also the base for quests, market, phone and story (progress_*.cpp):
// on a client the game logic behind these things is switched off, its menu actions are sent to the host as requests
// (M_Rpc), and the host's state is mirrored back.
#include "progress_int.h"
#include "policy.h"
#include <cmath>

namespace coop::progress {
int applying = 0, actor = 0;
static const Part* const g_parts[] = {&quests, &market, &phone, &story};
std::string hex(const FGuid& g) { char b[40]; snprintf(b, sizeof b, "%08X%08X%08X%08X", g.a, g.b, g.c, g.d); return b; }

// ---- subsystems
static const char* const g_subCls[S_COUNT] = {"QuestSubsystem", "MarketSubsystem", "SmartphoneSubsystem", "DialogueSubsystem", "WorldStateSubsystem", "/Script/LucidCore.LucidTimeSubsystem",
    "QuestGenerator", "GameplayPlayerState", "GameplayGameMode", "/Game/Core/Workbench/BP_WorkbenchSubsystem.BP_WorkbenchSubsystem_C", "/Game/Core/Cat/BP_CatSubsystem.BP_CatSubsystem_C"};
struct SubRef { UObject* o = nullptr; i32 idx = 0, ser = 0; double tried = -10; };
static SubRef g_sub[S_COUNT];
UObject* sub(Sub s) {
    SubRef& r = g_sub[s]; if (r.o && alive(r.o, r.idx) && serialOf(r.o) == r.ser) return r.o;
    if (S.now - r.tried < 1 || !G.world) return nullptr; r.tried = S.now; r.o = nullptr;          // the search walks over all objects
    std::string p = g_subCls[s][0] == '/' ? g_subCls[s] : std::string("/Script/CashCleanerSim.") + g_subCls[s];
    auto* c = static_cast<UClass*>(find(p.c_str())); UObject* o = c ? instanceOf(c, G.world) : nullptr; if (!o) return nullptr;
    r.o = o; r.idx = o->index; r.ser = ensureSerial(o); return o;
}

// ---- gates: what may run on a client
struct Entry { GateDef d; bool in = false; };
static std::vector<Entry> g_gates; static std::vector<UFunction*> g_mine; static UFunction* g_pass = nullptr; static bool g_installed = false; static double g_retry = 0;
void gates(const GateDef* d, int n) { for (int i = 0; i < n; i++) g_gates.push_back({d[i]}); }
static bool wanted(const FProperty* p) { return (p->pflags & CPF_Parm) && !(p->pflags & CPF_ReturnParm) && (!(p->pflags & CPF_OutParm) || (p->pflags & CPF_ConstParm)); }
void writeParams(Writer& w, UFunction* fn, const void* parms) { for (FField* f = fn->childProps; f; f = f->next) { auto* p = static_cast<FProperty*>(f); if (wanted(p)) w.prop(p, parms); } }
void readParams(Reader& r, Call& c) { for (FField* f = c.fn->childProps; f; f = f->next) { auto* p = static_cast<FProperty*>(f); if (wanted(p)) r.prop(p, c.buf); } }
static void request(size_t i, HookCall& c) {
    Writer w; w.var(i); writeParams(w, c.fn, c.parms);
    broadcast(M_Rpc, w); logf("asking the host: %s", g_gates[i].d.fn);
}
bool ask(const char* fn, HookCall& c) { for (size_t i = 0; i < g_gates.size(); i++) if (!strcmp(g_gates[i].d.fn, fn)) { request(i, c); return true; } return false; }
static void gatePre(HookCall& c) {
    if (!S.client() || S.phase != Phase::Live) return;
    size_t i = reinterpret_cast<size_t>(c.user) - 1; if (i >= g_gates.size()) return; const GateDef& d = g_gates[i].d;
    if (g_pass == c.fn) { g_pass = nullptr; return; }
    if (d.gate == Applying && applying) return;
    c.block = true;
    if (d.gate == Ask && !applying) request(i, c);
    if (d.answer) d.answer(c);
}
void run(Call& c) { if (!c.fn) return; UFunction* was = g_pass; g_pass = isHooked(c.fn) ? c.fn : nullptr; applying++; c.run(); applying--; g_pass = was; }
static UObject* target(const GateDef& d) { if (!d.cls) return sub(d.sub); auto* c = static_cast<UClass*>(find(d.cls)); return c ? c->cdo : nullptr; }
static bool put(UFunction* f, HookFn pre, HookFn post, void* user) {
    if (isHooked(f)) for (auto* m : g_mine) if (m == f) goto ok;
    if (isHooked(f)) { logf("progress: %s is already hooked by somebody else", path(f).c_str()); return false; }
ok: if (!hook(f, pre, post, user)) return false; if (f->script.num) policy::deep(f); g_mine.push_back(f); return true;
}
bool gated(UObject* o, const char* fn, HookFn pre, HookFn post) { UFunction* f = o ? func(o->cls, fn) : nullptr; if (!f) { logf("progress: no function %s", fn); return false; } return put(f, pre, post, nullptr); }
static void install() {
    int open = 0; for (size_t i = 0; i < g_gates.size(); i++) { Entry& e = g_gates[i]; if (e.in) continue; UObject* o = target(e.d); if (!o) { open++; continue; }
        UFunction* f = func(o->cls, e.d.fn); if (!f) logf("progress: no function %s on %s", e.d.fn, objName(o->cls).c_str()); else put(f, gatePre, nullptr, reinterpret_cast<void*>(i + 1)); e.in = true; }
    g_installed = open == 0; g_retry = S.now;
}
static void uninstall() { for (auto* f : g_mine) if (isHooked(f)) hook(f, nullptr, nullptr); g_mine.clear(); for (auto& e : g_gates) e.in = false; g_installed = false; applying = 0; g_pass = nullptr; }
static void hRpc(Peer& p, Reader& r) {
    if (!S.host()) return; u64 i = r.var(); if (r.bad || i >= g_gates.size() || g_gates[i].d.gate != Ask) { logf("request %d from %s refused", int(i), p.name.c_str()); return; }
    const GateDef& d = g_gates[i].d; UObject* o = target(d); if (!o) return; Call c(o, d.fn); if (!c.fn) return;
    readParams(r, c); if (r.bad) return;
    std::string who = p.name; actor = p.id; bool yes = !d.check || d.check(p, c); if (yes) c.run(); actor = 0; logf("request of %s: %s%s", who.c_str(), d.fn, yes ? "" : " (handled or refused)");
}

// ---- event dispatchers
struct ScriptDelegate { i32 idx, serial; FName fn; };
void fire(UObject* o, const char* event, void (*fill)(Call&)) {
    FProperty* p = o ? prop(o->cls, event) : nullptr; if (!p || ptype(p) != PT::Multicast || p->elemSize != 16) { logf("progress: no event %s", event); return; }
    auto* sig = reinterpret_cast<UFunction*>(p->a); Call c(o, objName(sig).c_str()); if (!c.fn) return; if (fill) fill(c);
    auto& l = p->at<TArr<ScriptDelegate>>(o); std::vector<ScriptDelegate> v(l.data, l.data + l.num);                        // listeners may come and go while we call them
    for (auto& d : v) { UObject* t = d.serial ? byIndex(d.idx) : nullptr; if (!t || serialOf(t) != d.serial || !alive(t)) continue; if (UFunction* f = func(t->cls, str(d.fn))) processEvent(t, f, c.buf); }
}

// ---- mirrored properties
struct Mirror { MirrorDef d; u64 hash = 0; };
static std::vector<Mirror> g_mirror; static size_t g_mirrorAt = 0;
void mirrors(const MirrorDef* d, int n) { for (int i = 0; i < n; i++) g_mirror.push_back({d[i]}); }
static bool mirrorMsg(size_t i, Writer& w) { Mirror& m = g_mirror[i]; UObject* o = sub(m.d.sub); FProperty* p = o ? prop(o->cls, m.d.prop) : nullptr; if (!p) return false; w.u8_(T_Prop); w.var(i); w.prop(p, o); return true; }
static void mirrorTick() {                                                        // a few per frame, every property about 10 times a second
    if (g_mirror.empty()) return; size_t n = std::max<size_t>(1, size_t(double(g_mirror.size()) * S.dt * 10 + 0.99));
    for (size_t k = 0; k < std::min(n, g_mirror.size()); k++) {
        size_t i = g_mirrorAt++ % g_mirror.size(); Mirror& m = g_mirror[i]; UObject* o = sub(m.d.sub); FProperty* p = o ? prop(o->cls, m.d.prop) : nullptr; if (!p) continue;
        u64 h = deepHashProp(p, o); if (h == m.hash) continue; m.hash = h; Writer w; if (mirrorMsg(i, w)) broadcast(M_Progress, w);
    }
}
void mirrorNow(const char* pn) {
    if (!S.host() || !S.anyLive()) return;
    for (size_t i = 0; i < g_mirror.size(); i++) { Mirror& m = g_mirror[i]; if (strcmp(m.d.prop, pn)) continue; UObject* o = sub(m.d.sub); FProperty* p = o ? prop(o->cls, pn) : nullptr; if (!p) return;
        u64 h = deepHashProp(p, o); if (h == m.hash) return; m.hash = h; Writer w; if (mirrorMsg(i, w)) broadcast(M_Progress, w); return; }
}
void mirrorAgain(const char* pn) { for (auto& m : g_mirror) if (!strcmp(m.d.prop, pn)) m.hash = 0; }
Tags tagsOf(const void* c) { Tags t; auto& l = *static_cast<const TArr<FName>*>(c); for (i32 i = 0; i < l.num; i++) t.v.push_back(l.data[i]); return t; }
Tags readTags(Reader& r, const FProperty* p) { alignas(16) u8 b[64] = {}; Tags t; if (p->elemSize > i32(sizeof b)) { r.bad = true; return t; } initValue(p, b); r.value(p, b); if (!r.bad) t = tagsOf(b); destroyValue(p, b); return t; }
void* mapPut(void* map, const FProperty* m, const void* key, const void* val) {   // a new entry: the map is written out and read back with it
    if (void* v = mapFind(map, m, key)) { copyValue(m->c, v, val); return v; }
    Writer w; w.var(u64(setCount(map)) + 1); eachSetSlot(map, m->mapLayout[3], [&](u8* e, i32) { w.value(m->a, e); w.value(m->c, e + m->mapLayout[0]); }); w.value(m->a, key); w.value(m->c, val);
    Reader r(w.b.data(), w.b.size()); r.value(m, map); return mapFind(map, m, key);
}
static void hProp(Reader& r) {
    u64 i = r.var(); if (r.bad || i >= g_mirror.size()) { r.bad = true; return; } Mirror& m = g_mirror[i]; UObject* o = sub(m.d.sub); FProperty* p = o ? prop(o->cls, m.d.prop) : nullptr; if (!p) { r.p = r.e; return; }
    Guard g; if (m.d.apply) { m.d.apply(o, r, p); return; }
    if (!m.d.applied) { r.prop(p, o); return; }
    size_t sz = size_t(p->elemSize) * p->dim; u8* old = static_cast<u8*>(alloc(sz, 16)); memset(old, 0, sz); u8* now = reinterpret_cast<u8*>(o) + p->offset;
    for (i32 k = 0; k < p->dim; k++) { initValue(p, old + k * p->elemSize); copyValue(p, old + k * p->elemSize, now + k * p->elemSize); }
    r.prop(p, o); if (!r.bad) m.d.applied(o, old, p);
    for (i32 k = 0; k < p->dim; k++) destroyValue(p, old + k * p->elemSize); dealloc(old);
}
static TopicFn g_topic[16]; void topic(Topic t, TopicFn f) { g_topic[t] = f; }
static void hProgress(Peer&, Reader& r) { if (!S.client()) return; u8 t = r.u8_(); if (t < 16 && g_topic[t]) g_topic[t](r); else r.bad = true; }

// ---- money and reputation
struct Money { i32 crypto = 0, level = 0, points = 0; bool operator==(const Money& o) const { return crypto == o.crypto && level == o.level && points == o.points; } };
static Money g_money; static bool g_moneyKnown = false;
static Money moneyNow(UObject* s) { return {ref<i32>(s, "CryptoCurrency"), ref<i32>(s, "ReputationLevel"), ref<i32>(s, "ReputationPoints")}; }
static Writer moneyMsg(const Money& m) { Writer w; w.u8_(T_Money); w.pod(m.crypto); w.pod(m.level); w.pod(m.points); return w; }
static void setMoney(UObject* s, const Money& m) {                                 // with the game's own functions, so that every display hears about it
    Money a = moneyNow(s);
    if (a.crypto != m.crypto) { Call c(s, "SetCryptoCurrency"); c.set("Value", m.crypto); run(c); }
    if (a.level != m.level || a.points != m.points) {
        if (a.level != m.level) { Call c(s, "SetReputationLevel"); c.set("Value", m.level); c.setBool("finalChange", false); run(c); }
        if (ref<i32>(s, "ReputationPoints") != m.points) { Call c(s, "SetReputationPoints"); c.set("Value", m.points); c.setBool("finalChange", false); run(c); }
        Call n(s, "NotifyReputationChange"); n.set("previousLevel", a.level); n.set("previousPoints", a.points); run(n);
    }
    a = moneyNow(s); if (!(a == m)) { logf("money: the game made %d/%d/%d out of %d/%d/%d", a.crypto, a.level, a.points, m.crypto, m.level, m.points); ref<i32>(s, "CryptoCurrency") = m.crypto; ref<i32>(s, "ReputationLevel") = m.level; ref<i32>(s, "ReputationPoints") = m.points; }
}
static void moneyTick() {
    UObject* s = sub(SPlayerState); if (!s) return; Money m = moneyNow(s);
    if (S.host()) { if (!g_moneyKnown || !(m == g_money)) { g_money = m; g_moneyKnown = true; broadcast(M_Progress, moneyMsg(m)); } }
    else if (g_moneyKnown && !(m == g_money)) { logf("money changed without the host (%d/%d/%d), undone", m.crypto, m.level, m.points); setMoney(s, g_money); }
}
static void hMoney(Reader& r) { Money m; m.crypto = r.pod<i32>(); m.level = r.pod<i32>(); m.points = r.pod<i32>(); if (r.bad) return; g_money = m; g_moneyKnown = true; if (UObject* s = sub(SPlayerState)) setMoney(s, m); }

// How often things were made by hand (tutorials and achievements look at it). The game counts in C++, so a client counts too: its share is sent to the host and the total comes back.
struct Stat { i32 made, used; };
static std::unordered_map<std::string, Stat> g_stats; static double g_statsT = 0;    // client: what the host knows / host: what was sent
template <class F> static void eachStat(UObject* s, F f) { FProperty* p = prop(s->cls, "ManipulationStats"); if (p) eachSetSlot(reinterpret_cast<u8*>(s) + p->offset, p->mapLayout[3], [&](u8* e, i32) { auto* n = reinterpret_cast<FName*>(e + 8); f(e, str(n[0]) + "." + str(n[1]), *reinterpret_cast<Stat*>(e + p->mapLayout[0])); }); }
static void addStat(UObject* s, const std::string& cls, Stat d) {
    size_t dot = cls.rfind('.'); if (dot == std::string::npos) return; bool found = false; Guard g;
    Call c(s, "RegisterManipulationStatsForObject"); auto* key = static_cast<u8*>(c.ptr("objectClass")); if (!key) return; reinterpret_cast<FName*>(key + 8)[0] = name(cls.substr(0, dot)); reinterpret_cast<FName*>(key + 8)[1] = name(cls.substr(dot + 1)); *reinterpret_cast<i32*>(key) = -1;
    c.set("stats", d); c.run(); (void)found;
}
static void statsTick() {
    if (S.now - g_statsT < 1) return; g_statsT = S.now; UObject* s = sub(SPlayerState); if (!s) return; Writer w; w.u8_(T_Stats); size_t n = 0; Writer b;
    eachStat(s, [&](u8*, const std::string& k, Stat& v) { Stat& o = g_stats[k]; if (o.made == v.made && o.used == v.used) return; b.str(k); if (S.host()) b.pod(v); else { Stat d{v.made - o.made, v.used - o.used}; b.pod(d); } o = v; n++; });
    if (n) { w.var(n); w.raw(b.b.data(), b.b.size()); broadcast(M_Progress, w); }
}
static void hStats(Reader& r) {                                                    // client: totals of the host
    u64 n = r.var(); UObject* s = sub(SPlayerState); for (u64 i = 0; i < n && !r.bad; i++) { std::string k = r.str(); Stat v = r.pod<Stat>(); if (r.bad || !s) return; Stat have{0, 0}; eachStat(s, [&](u8*, const std::string& c, Stat& x) { if (c == k) have = x; });
        if (v.made != have.made || v.used != have.used) addStat(s, k, {v.made - have.made, v.used - have.used}); g_stats[k] = v; }
}

// ---- time: the host's clock counts, and no menu stops it while people play together
static i64 g_tSent = 0; static double g_tSentAt = -10, g_rate = 0, g_ratePrevT = 0; static i64 g_ratePrev = 0;
static i64 g_tHost = 0, g_tStart = 0; static double g_tHostAt = 0, g_tHostRate = 0; static bool g_tKnown = false;
static void keepRunning() {
    if (S.host() && !S.anyLive()) return;                                          // alone, the menu may pause as usual
    UObject* lvl = G.world ? ref<UObject*>(G.world, "PersistentLevel") : nullptr; UObject* ws = lvl ? ref<UObject*>(lvl, "WorldSettings") : nullptr;
    if (ws && ref<UObject*>(ws, "PauserPlayerState")) { UObject* gs = static_cast<UClass*>(find("/Script/Engine.GameplayStatics"))->cdo; Call c(gs, "SetGamePaused"); c.set("WorldContextObject", G.world); c.setBool("bPaused", false); c.run(); }
    static double t = 0; UObject* ts = sub(STime); if (!ts || S.now - t < 0.1) return; t = S.now;
    Call f(ts, "GetTimeFlowState"); f.run(); if (f.fn && f.ret<u8>() != 0) { Call c(ts, "SetTimeFlowState"); c.set("timeFlowState", u8(0)); c.setBool("Force", true); c.run(); }
}
static void timeTick() {
    keepRunning(); UObject* ts = sub(STime); if (!ts) return; i64& cur = ref<i64>(ts, "CurrentGameTime");
    if (S.host()) {
        if (S.now - g_ratePrevT > 0.1) { if (g_ratePrevT > 0) g_rate = double(cur - g_ratePrev) / (S.now - g_ratePrevT); g_ratePrev = cur; g_ratePrevT = S.now; }
        double want = double(g_tSent) + g_rate * (S.now - g_tSentAt), off = std::fabs(double(cur) - want), since = S.now - g_tSentAt;
        if (since > 2 || (since > 0.1 && off > std::max(1e7, std::fabs(g_rate) * 0.5))) { g_tSent = cur; g_tSentAt = S.now; Writer w; w.pod(cur); w.pod(g_rate); w.pod(ref<i64>(ts, "StartGameTime")); broadcast(M_Time, w, since > 1); }
    } else if (g_tKnown) {
        double want = double(g_tHost) + g_tHostRate * (S.now - g_tHostAt);
        // A new game saves nothing before its story has begun, so a guest's world does not know when it began: in the year 1. The game counts the seconds since then in a
        // float, and two thousand years later it would move once in four minutes: no call would ring, no pile take in bills, nothing move at the workbench.
        i64& start = ref<i64>(ts, "StartGameTime"); if (const i64 begin = g_tStart ? g_tStart : start ? start : i64(want); start != begin) { start = begin; cur = std::max(cur, begin); logf("the game began when the host's began"); }
        const double off = want - double(cur);
        if (std::fabs(off) > std::max(5e6, std::fabs(g_tHostRate) * 0.4)) { i64 to = std::fabs(off) > 864e9 ? i64(want) : cur + i64(off * std::min(1.0, S.dt * 6)); Guard g; Call c(ts, "SetCurrentGameTime"); c.set("Time", to); c.run(); }
    }
}
static void hTime(Peer& p, Reader& r) { if (!S.client()) return; i64 t = r.pod<i64>(); double v = r.pod<double>(); if (r.bad) return; if (r.left() >= 8) g_tStart = r.pod<i64>(); g_tHost = t + i64(v * p.rtt / 2); g_tHostRate = v; g_tHostAt = S.now; g_tKnown = true; }
static bool mayAdvance(Peer& p, Call&) { notice(p.name + " is letting the time pass"); return true; }

static const GateDef g_base[] = {
    {SPlayerState, "ChangeCryptoCurrency", Applying}, {SPlayerState, "SetCryptoCurrency", Applying}, {SPlayerState, "ChangeReputationLevel", Applying}, {SPlayerState, "SetReputationLevel", Applying},
    {SPlayerState, "ChangeReputationPoints", Applying}, {SPlayerState, "SetReputationPoints", Applying},
    {STime, "AdvanceGameTime", Ask, nullptr, mayAdvance}, {STime, "CancelGameTimeAdvance", Ask}, {STime, "RevertGameTime", Ask},
};

// ---- module interface
static void hProgressAny(Peer& p, Reader& r) {
    if (S.client()) { hProgress(p, r); return; }
    if (r.u8_() != T_Stats) { r.bad = true; return; } u64 n = r.var(); UObject* s = sub(SPlayerState);                // the only thing a client reports by itself
    for (u64 i = 0; i < n && !r.bad && s; i++) { std::string k = r.str(); Stat d = r.pod<Stat>(); if (!r.bad && d.made >= 0 && d.used >= 0 && d.made < 100000 && d.used < 100000) addStat(s, k, d); }
}
void init() {
    on(M_Progress, hProgressAny); on(M_Time, hTime); on(M_Rpc, hRpc); topic(T_Money, hMoney); topic(T_Stats, hStats); topic(T_Prop, hProp);
    gates(g_base, int(std::size(g_base))); for (auto* p : g_parts) if (p->init) p->init();
}
static void clear() { for (auto& r : g_sub) r = {}; g_moneyKnown = g_tKnown = false; g_tStart = 0; g_stats.clear(); g_tSentAt = -10; g_ratePrevT = 0; for (auto& m : g_mirror) m.hash = 0; applying = actor = 0; }
// The map has changed. Most functions are still there, and so are our hooks: without taking them off, somebody who was a guest and hosts next keeps the guest's, and passes on no notifications. Hooks of functions that are gone were forgotten before this (pruneHooks).
void reset() { uninstall(); clear(); for (auto* p : g_parts) if (p->reset) p->reset(); }
void shutdown() { for (auto* p : g_parts) if (p->shutdown) p->shutdown(); uninstall(); clear(); }
static void begin() { clear(); if (UObject* s = sub(SPlayerState)) eachStat(s, [&](u8*, const std::string& k, Stat& v) { g_stats[k] = v; }); for (auto* p : g_parts) if (p->start) p->start(); }
void onHost() { begin(); }
void onLive() { begin(); install(); }
void onPeerLive(Peer& p) {
    if (UObject* s = sub(SPlayerState)) { send(p, M_Progress, moneyMsg(moneyNow(s))); Writer w; w.u8_(T_Stats); u64 n = 0; Writer b; eachStat(s, [&](u8*, const std::string& k, Stat& v) { b.str(k); b.pod(v); n++; }); w.var(n); w.raw(b.b.data(), b.b.size()); send(p, M_Progress, w); }
    for (size_t i = 0; i < g_mirror.size(); i++) { Writer w; if (mirrorMsg(i, w)) send(p, M_Progress, w); }
    g_tSentAt = -10; for (auto* q : g_parts) if (q->peerLive) q->peerLive(p);
}
void tick() {
    if (S.client() && !g_installed && S.now - g_retry > 1) install();
    moneyTick(); timeTick(); statsTick();
    for (auto* p : g_parts) if (p->tick) p->tick();
    if (S.host()) mirrorTick();                                                    // after the lists, so that a mirrored id is already known on the other side
}
}
