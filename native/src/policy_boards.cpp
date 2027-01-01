// The collection boards (the compendiums for art, marked money, coins and banknotes). What is on a board arrives with its state, but the game draws it only when its own player puts something
// there, or when the board is loaded: everybody else looked at an empty place. Nothing ever comes off a board again, and what was put on it is gone from the world.
#include "policy.h"
#include <unordered_set>

namespace coop::policy::boards {
struct Board { const char *draw, *list, *map, *kind; };                        // the function that draws it / saved: the complete entries / saved: entry -> its bill, or how many of them / the kind in the game's list of collections
static const Board* boardOf(const std::string& cls) {
    static const std::unordered_map<std::string, Board> m = {
        {"BP_RareMoneyCompendium_C", {"UpdateBills", "CollectedDenominations", nullptr, "Object.Specific.MoneyCollection"}},
        {"BP_PoundsRareMoneyCompendium_C", {"UpdateBills", "CollectedDenominations", nullptr, "Object.Specific.PoundsMoneyCollection"}},
        {"BP_CoinCompendium_C", {"UpdateCoins", "CollectedDenominations", nullptr, "Object.Specific.CoinCompendium"}},
        {"BP_MarkedMoneyCompendium_C", {"UpdateBills", "CollectedMarks", "CollectedBills", "Object.Specific.MarkedCompendium"}},
        {"BP_AllMoneyCompendium_C", {"UpdateBills", "CollectionTagComtainer", "CollectedBills", "Object.Specific.AllMoneyCompendium"}}};      // the name is the game's
    auto it = m.find(cls); return it == m.end() ? nullptr : &it->second;
}
static UObject* g_list = nullptr; static double g_next = 0;                    // the game's list of collections: orders offer what is still missing, achievements wait for what is complete
static UObject* collections() {
    if (g_list && alive(g_list)) return g_list; if (S.now < g_next) return nullptr; g_next = S.now + 2;
    auto* c = static_cast<UClass*>(find("/Game/Core/Collectibles/BP_CollectibleSubsystem.BP_CollectibleSubsystem_C")); return g_list = c ? instanceOf(c, G.world) : nullptr;
}
static UObject* library(const char* cls) { auto* c = static_cast<UClass*>(find(cls)); return c ? c->cdo : nullptr; }
static UObject* tagLibrary() { return library("/Script/GameplayTags.BlueprintGameplayTagLibrary"); }

// The banknote board keeps the bills themselves, two of each. Each one on it is a picture of a stored bill, and the function only ever adds pictures: those that are there have to go first.
static bool stale(UObject* o) {
    auto& v = ref<TArr<UObject*>>(o, "SpawnedBills"); auto* in = objects::innerOf(o); const i32 n = in ? in->num : 0; std::unordered_set<FGuid, GuidHash> have; for (i32 i = 0; i < v.num; i++) if (v[i] && alive(v[i])) have.insert(guidOf(v[i]));
    bool same = v.num == n && i32(have.size()) == n; for (i32 i = 0; same && i < n; i++) same = have.count(in->data[i]) > 0; if (same) return false;
    for (i32 i = 0; i < v.num; i++) if (v[i] && alive(v[i])) { Call c(v[i], "ReturnToPool"); c.set("stateHandling", u8(0)); c.run(); } v.num = 0; return true;
}
void show(Obj& r, u32 mask) {
    const Board* b = mask & (1u << P_Props | 1u << P_Inner) ? boardOf(r.ci->name) : nullptr; if (!b) return; UObject* o = r.o; FProperty* l = prop(o->cls, b->list); if (!l) return;
    if (!prop(o->cls, "SpawnedBills") || stale(o)) { Call c(o, b->draw); c.run(); }
    UObject *s = collections(), *t = tagLibrary(); if (!s || !t) return; Call k(t, "MakeGameplayTagContainerFromTag"), c(s, "RegisterCollection"); if (!k.fn || !c.fn) return;
    k.set("SingleTag", name(b->kind)); k.run(); c.set("Owner", r.g); c.setCopy("Collection", &l->at<u8>(o)); c.setCopy("Metadata", k.buf + k.fn->retOffset); c.setBool("bOverride", true); c.run();
}

// Host: two players may put something on the same board before they have heard of each other. What arrives from a guest then lacks what somebody else has put there, and that would be lost for good.
// So the host puts it back and tells everybody.
struct Entry { FName key; u64 val; };
static std::vector<Entry> entries(UObject* o, const FProperty* m) {
    std::vector<Entry> v; if (m) eachSetSlot(&m->at<u8>(o), m->mapLayout[3], [&](u8* e, i32) { Entry x{*reinterpret_cast<FName*>(e), 0}; memcpy(&x.val, e + m->mapLayout[0], std::min<size_t>(8, size_t(m->c->elemSize))); v.push_back(x); }); return v;
}
static std::vector<FName> tags(UObject* o, const FProperty* l) { auto& t = l->at<TArr<FName>>(o); return std::vector<FName>(t.data, t.data + t.num); }
static std::vector<Entry> counted(UObject* o) {                                // banknote board: how many of each are really there
    std::vector<Entry> v; UObject* lib = library("/Game/Core/Objects/System/FL_InteractiveObject.FL_InteractiveObject_C"); auto* in = objects::innerOf(o); if (!lib || !in) return v;
    for (i32 i = 0; i < in->num; i++) {
        Call c(lib, "GetDenominationFromState"); if (!c.fn) return v; c.set("UniqueId", in->data[i]); c.set("__WorldContext", o); c.run(); if (!c.getBool("bValid")) continue;
        const FName d = c.get<FName>("Denomination"); auto it = std::find_if(v.begin(), v.end(), [&](auto& e) { return e.key == d; }); if (it == v.end()) v.push_back({d, 1}); else it->val++;
    }
    return v;
}
bool customData(Obj& r, TArr<FInstancedStruct>& data) {
    const Board* b = S.host() ? boardOf(r.ci->name) : nullptr; UObject* o = r.o; FProperty *l = b ? prop(o->cls, b->list) : nullptr, *m = l && b->map ? prop(o->cls, b->map) : nullptr; if (!l) return false;
    const bool count = m && prop(o->cls, "SpawnedBills") != nullptr; auto had = tags(o, l); auto was = entries(o, m); objects::applyData(r, data); if (!alive(o)) return true;
    if (count) { was = counted(o); for (auto& e : was) if (e.val >= 2) had.push_back(e.key); }
    auto now = entries(o, m); bool more = false, added = false;
    for (auto& e : was) { auto it = std::find_if(now.begin(), now.end(), [&](auto& x) { return x.key == e.key; }); if (it == now.end()) { now.push_back(e); more = true; } else if (count && it->val < e.val) { it->val = e.val; more = true; } }
    if (more) { Writer w; w.var(now.size()); for (auto& e : now) { w.value(m->a, &e.key); w.value(m->c, &e.val); } Reader q(w.b.data(), w.b.size()); q.value(m, &m->at<u8>(o)); }
    for (FName t : had) {
        auto have = tags(o, l); if (std::find(have.begin(), have.end(), t) != have.end()) continue; UObject* lib = tagLibrary(); if (!lib) break;
        Call c(lib, "AddGameplayTag"); if (!c.fn) break; c.setCopy("TagContainer", &l->at<u8>(o)); c.set("Tag", t); c.run(); copyValue(l, &l->at<u8>(o), c.ptr("TagContainer")); added = true;
    }
    if (more || added) { logf("two players have put something on the %s at the same time", r.ci->name.c_str()); again(r.g); }
    return true;
}
void reset() { g_list = nullptr; g_next = 0; }
}
