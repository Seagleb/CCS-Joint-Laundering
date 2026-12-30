// Money counters, the counter for marked bills and the coin sorter. The host counts. A client only shows it: numbers,
// stacks and settings arrive as saved state; the bills in between, the screens and the sound are done here.
#include "policy.h"
#include <algorithm>

namespace coop::policy::money {
static bool sorter(const std::string& c) { return c == "BP_CoinSorter_C"; }
bool owns(const std::string& c) { return (c.rfind("BP_MoneyCounter", 0) == 0 && c.rfind("BP_MoneyCounterStack", 0) != 0) || c == "BP_MarkedCounter_C" || sorter(c); }

void setup(ClassInfo& i) {
    Rule& r = rule(i); i.flags |= CF_Fast; auto have = [&](std::vector<std::string>& to, std::initializer_list<const char*> l) { for (const char* n : l) if (func(i.cls, n)) to.push_back(n); };
    if (sorter(i.name)) { have(r.hostOnly, {"LandCoin", "PassCoin", "ShootRoll", "ConsumeCoins", "DiscardCoin", "Reset"}); have(r.commit, {"EmptyRoll"}); return; }
    have(r.hostOnly, {"HandleInput", "HandleOutput", "HandleIncoming", "CheckOverlaps", "StartCounting", "Reset"});
    have(r.ask, {"PickupIncoming", "PickupOutgoing"});
}

// ---- small helpers
static void call(UObject* o, const char* f) { if (func(o->cls, f)) { Call c(o, f); c.run(); } }
static FProperty* parm(UFunction* f, int n) { for (FField* k = f->childProps; k; k = k->next) { auto* p = static_cast<FProperty*>(k); if ((p->pflags & CPF_Parm) && n-- == 0) return p; } return nullptr; }
static void callBool(UObject* o, const char* f, bool v) { UFunction* u = func(o->cls, f); FProperty* p = u ? parm(u, 0) : nullptr; if (!p) return; Call c(o, f); c.setBool(str(p->name), v); c.run(); }
static void callInt(UObject* o, const char* f, i32 v) { UFunction* u = func(o->cls, f); FProperty* p = u ? parm(u, 0) : nullptr; if (!p) return; Call c(o, f); c.set(str(p->name), v); c.run(); }
static bool has(UObject* o, const char* p) { return prop(o->cls, p) != nullptr; }
static bool flag(UObject* o, const char* p) { return has(o, p) && getBool(o, p); }

// Bills on their way through the machine are pictures that only this PC has. The game drops its list of them when a state
// is applied, so the list is put aside before and given back afterwards.
struct Flying { UObject* bill; double since; };
static std::vector<Flying> g_flying;
static std::vector<Flying> takeBills(UObject* o) {
    std::vector<Flying> v; FProperty* p = prop(o->cls, "CountingBills"); if (!p) return v; u8* m = &p->at<u8>(o);
    eachSetSlot(m, p->mapLayout[3], [&](u8* e, i32) { v.push_back({*reinterpret_cast<UObject**>(e), *reinterpret_cast<double*>(e + p->mapLayout[0])}); });
    if (!v.empty()) clearSet(m, p->a, p->c, p->mapLayout + 1, p->mapLayout[0]);
    v.erase(std::remove_if(v.begin(), v.end(), [](const Flying& f) { return !f.bill || !alive(f.bill); }), v.end()); return v;
}
static void giveBills(UObject* o, const std::vector<Flying>& v) {
    FProperty* p = prop(o->cls, "CountingBills"); if (!p || v.empty()) return; u8* m = &p->at<u8>(o); auto it = v.begin(); buildSet(m, i32(v.size()), p->mapLayout + 1);
    eachSetSlot(m, p->mapLayout[3], [&](u8* e, i32) { *reinterpret_cast<UObject**>(e) = it->bill; *reinterpret_cast<double*>(e + p->mapLayout[0]) = it->since; ++it; }); rehashSet(m, p->a, p->mapLayout + 1);
}
static void putAway(const std::vector<Flying>& v) { for (auto& f : v) if (alive(f.bill)) { Call c(f.bill, "ReturnToPool"); c.set("stateHandling", u8(0)); c.run(); } }

struct Shown { bool counting = false, enabled = false, max = false, limit = false, working = false; };
static Shown look(UObject* o) { return {flag(o, "bCounting"), flag(o, "bEnabled"), flag(o, "bMaxTriggered"), flag(o, "bCountSettingTriggered"), flag(o, "bWorking")}; }
static Shown g_was; static bool g_screens = false;                               // what the machine showed before the state that is being applied
static std::unordered_map<FGuid, std::pair<double, u32>, GuidHash> g_busy;       // machines that count: time and number of the last picture sent through

static void initPre(HookCall& c) { if (g_screens) c.block = true; }              // the game's own part of ExecuteInitialization, when only the screens are wanted
bool customData(Obj& r, u32, TArr<FInstancedStruct>&) { g_was = look(r.o); g_flying = takeBills(r.o); return false; }
bool customInner(Obj&, const std::vector<FGuid>&, const std::vector<FGuid>&, const std::vector<FGuid>&) { return false; }

// SetCounting starts timers of its own. The ones a client should have come from the host (policy.cpp), so those are taken back.
struct KeepTimers {
    Obj& r; std::vector<u64> ids; KeepTimers(Obj& x) : r(x) { for (i32 at : r.ci->timerIds) ids.push_back(id(at)); } u64& id(i32 at) { return *reinterpret_cast<u64*>(reinterpret_cast<u8*>(r.o) + at); }
    ~KeepTimers() { for (size_t i = 0; i < ids.size(); i++) { u64& now = id(r.ci->timerIds[i]); if (now == ids[i]) continue; if (now) { Call c(G.time, "StopTimer"); c.set("ID", now); c.run(); } now = ids[i]; } }
};

static void showSorter(UObject* o) {
    { Call c(o, "UpdateIncomingCoins"); FProperty *a = c.fn ? parm(c.fn, 0) : nullptr; if (a) { c.setBool(str(a->name), true); c.run(); } }
    for (i32 i = 0; i < 4; i++) callInt(o, "UpdateRoll", i); for (const char* f : {"UpdatePaper", "UpdateStartButton", "UpdateScreenWidget", "HandleLoopSound"}) call(o, f);
    bool on = flag(o, "bWorking"); if (on != g_was.working) call(o, on ? "StartShaking" : "StopShaking");
}
void afterState(Obj& r, u32 mask) {
    if (!S.client() || !(mask & (1u << P_Props | 1u << P_Inner))) return; UObject* o = r.o; if (sorter(r.ci->name)) { showSorter(o); return; }
    KeepTimers keep(r); putAway(takeBills(o)); giveBills(o, g_flying); g_flying.clear(); const Shown now = look(o); static const FName play = name("Initialization.Phase.Play");
    // The game's functions switch lamps, screens, sounds and wheels. What they would count is blocked on a client (setup).
    if (now.enabled != g_was.enabled) { setBool(o, "bEnabled", g_was.enabled); setBool(o, "bCounting", g_was.counting); callBool(o, "SetEnabled", now.enabled); g_was.counting = flag(o, "bCounting"); }
    setBool(o, "bCounting", false); g_screens = true; { Call c(o, "ExecuteInitialization"); c.set("phase", play); c.run(); } g_screens = false;
    if (now.counting != g_was.counting) { setBool(o, "bCounting", g_was.counting); callBool(o, "SetCounting", now.counting); }
    if (has(o, "bMaxTriggered") && now.max != g_was.max) callBool(o, "SetMaxTriggered", now.max); if (has(o, "bCountSettingTriggered") && now.limit != g_was.limit) callBool(o, "SetCountSettingTriggered", now.limit);
    setBool(o, "bCounting", now.counting); if (has(o, "bEnabled")) setBool(o, "bEnabled", now.enabled); if (has(o, "bMaxTriggered")) setBool(o, "bMaxTriggered", now.max); if (has(o, "bCountSettingTriggered")) setBool(o, "bCountSettingTriggered", now.limit);
    for (const char* f : {"UpdateButtons", "UpdateFakeFilterSwitcherState", "Update Countand Moneyonthe Screen"}) call(o, f);
    for (const char* f : {"UpdateCountandMoneyonTheScreen", "Update Denomitaion Btn Currency"}) for (i32 slot = 0; slot < 3; slot++) callInt(o, f, slot);           // tier 3 has three of each
    if (now.counting) g_busy.emplace(r.g, std::make_pair(S.now, 0u)); else g_busy.erase(r.g);
}
void tick() {                                                                   // client: bills that run through a counting machine
    if (!S.client()) return;
    for (auto it = g_busy.begin(); it != g_busy.end();) {
        Obj* r = objects::get(it->first); if (!r || !objects::valid(*r) || !getBool(r->o, "bCounting")) { it = g_busy.erase(it); continue; }
        auto& b = it->second; ++it; if (S.now - b.first < 0.055) continue; b.first = S.now; UObject* o = r->o; UFunction* f = func(o->cls, "LaunchBill"); FProperty* id = f ? parm(f, 0) : nullptr; if (!id) continue; Call c(o, "LaunchBill");
        if (FProperty* m = prop(o->cls, "CountingBillsPerSlotMap")) {                // three outputs: the state says which bill goes where
            std::vector<std::pair<FGuid, i32>> v; eachSetSlot(&m->at<u8>(o), m->mapLayout[3], [&](u8* e, i32) { v.push_back({*reinterpret_cast<FGuid*>(e), *reinterpret_cast<i32*>(e + m->mapLayout[0])}); });
            FProperty* slot = parm(f, 1); if (v.empty() || !slot) continue; auto& k = v[b.second++ % v.size()]; c.set(str(id->name), k.first); c.set(str(slot->name), k.second); c.run(); continue;
        }
        auto* in = objects::innerOf(o); i32 out = ref<i32>(o, "OutgoingBillsCount"), n = ref<i32>(o, "CountingBillsCount"); if (!in || n <= 0 || out < 0 || out + n > in->num) continue;
        c.set(str(id->name), in->data[out + i32(b.second++ % u32(n))]); c.run();
    }
}
static void hookOnce() { hook("/Script/LucidCore.LucidInitializable", "ExecuteInitialization", initPre); }
void reset() { g_busy.clear(); } void shutdown() { g_busy.clear(); } void onStart() { if (S.client()) hookOnce(); } void onPeerLive(Peer&) {}
void hMachine(Peer&, Reader&) {}
}
