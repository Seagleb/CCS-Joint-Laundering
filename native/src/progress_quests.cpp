// Quests. The host's lists are the truth. A quest is a small tree of objects (objectives, rewards, bonuses, actions, tag
// holders); the host sends the tree of every new quest and later the parts that changed. A client builds its copy with
// the game's own functions (RegisterQuest, StartQuest, SetState, FinishQuest), so that its displays, sounds and trackers
// react as usual, while everything that decides or pays something is switched off there.
#include "progress_int.h"
#include <algorithm>

namespace coop::progress {
enum Q : u8 { Q_Full, Q_Delta, Q_Finish, Q_Gone, Q_List, Q_Want, Q_Set };           // Want, Set: client -> host
enum Stage : u8 { Available, Active, Finished, Unknown };
using Tree = std::vector<UObject*>;

// ---- the parts of a quest
static UClass *C_Quest, *C_Obj, *C_Reward, *C_Bonus, *C_Action, *C_Gen, *C_Tags, *C_Counted[4];
struct Shape { std::vector<FProperty*> data, links; bool obj = false, tags = false; };  // data: what is sent; links: may lead to more parts
static std::unordered_map<UClass*, Shape> g_shape;
static UClass* cls(const char* p) { return static_cast<UClass*>(find(p)); }
static bool classes() {
    if (C_Quest) return true;
#define C(v, n) v = cls("/Script/CashCleanerSim." n)
    C(C_Obj, "QuestObjective"); C(C_Reward, "QuestReward"); C(C_Bonus, "QuestBonus"); C(C_Action, "QuestAction"); C(C_Gen, "InteractiveObjectCompositionGenerator"); C_Tags = cls("/Script/LucidCore.GameplayTagsHolder");
    C(C_Counted[0], "QuestObjective_ProvideMoneyValue"); C(C_Counted[1], "QuestObjective_ProvideObjectsCount"); C(C_Counted[2], "QuestObjective_DestroyMoneyValue"); C(C_Counted[3], "QuestObjective_DestroyObjectsCount"); C(C_Quest, "Quest");
#undef C
    return C_Quest && C_Obj && C_Tags;
}
static bool isPart(const UObject* o) {
    bool k = false; for (UClass* c : {C_Tags, C_Obj, C_Reward, C_Bonus, C_Action, C_Gen, C_Quest}) if (c && isA(o, c)) { k = true; break; } if (!k) return false;
    for (const UObject* x = o; x; x = x->outer) if (x == G.world) return true; return false;                             // not the templates inside of assets
}
static bool leads(const FProperty* p, int depth = 0) {
    if (depth > 4) return false;
    switch (ptype(p)) {
    case PT::Object: return true; case PT::Array: return leads(p->c, depth + 1); case PT::Set: return leads(p->a, depth + 1); case PT::Map: return leads(p->a, depth + 1) || leads(p->c, depth + 1);
    case PT::Struct: for (FProperty* q = p->strct->propLink; q; q = q->linkNext) if (leads(q, depth + 1)) return true; return false; default: return false; }
}
static const Shape& shape(UClass* c) {
    auto it = g_shape.find(c); if (it != g_shape.end()) return it->second; Shape s; s.obj = classIs(c, C_Obj); s.tags = classIs(c, C_Tags);
    std::vector<const UStruct*> up; for (const UStruct* x = c; x; x = x->super) up.insert(up.begin(), x);
    for (auto* x : up) for (FField* f = x->childProps; f; f = f->next) {
        auto* p = static_cast<FProperty*>(f); PT t = ptype(p); std::string n = str(p->name);
        if (s.tags ? n != "GameplayTags" : !(p->pflags & CPF_SaveGame) || t == PT::Delegate || t == PT::Multicast || n == "LastProgress" || (t == PT::Struct && objName(p->strct) == "LucidTimerId")) continue;
        s.data.push_back(p); if (leads(p)) s.links.push_back(p);
    }
    return g_shape[c] = s;
}
template <class F> static void refs(const FProperty* p, u8* v, F& f) {
    switch (ptype(p)) {
    case PT::Object: f(*reinterpret_cast<UObject**>(v)); break;
    case PT::Struct: for (FProperty* q = p->strct->propLink; q; q = q->linkNext) for (i32 i = 0; i < q->dim; i++) refs(q, v + q->offset + i * q->elemSize, f); break;
    case PT::Array: { auto* a = reinterpret_cast<RawArray*>(v); if (leads(p->c)) for (i32 i = 0; i < a->num; i++) refs(p->c, a->data + i64(i) * p->c->elemSize, f); break; }
    case PT::Map: if (leads(p)) eachSetSlot(v, p->mapLayout[3], [&](u8* e, i32) { refs(p->a, e, f); refs(p->c, e + p->mapLayout[0], f); }); break;
    default: break; }
}
static void collect(UObject* o, Tree& t) {                                       // same order on every PC, because the properties are the same
    if (!o || !alive(o) || std::find(t.begin(), t.end(), o) != t.end() || !isPart(o) || t.size() > 400) return; t.push_back(o);
    auto f = [&](UObject* x) { if (x) collect(x, t); }; for (auto* p : shape(o->cls).links) for (i32 i = 0; i < p->dim; i++) refs(p, reinterpret_cast<u8*>(o) + p->offset + i * p->elemSize, f);
}

// While a tree is written or read its parts are named by their position, everything else as usual.
static Tree* g_tree = nullptr; static bool (*g_toGuid0)(const UObject*, FGuid&) = nullptr; static UObject* (*g_toObj0)(const FGuid&) = nullptr;
constexpr u32 TREE = 0x51557E57;
struct Names {
    Names(Tree& t) { g_tree = &t; g_toGuid0 = g_objToGuid; g_toObj0 = g_guidToObj;
        g_objToGuid = [](const UObject* o, FGuid& g) { for (size_t i = 0; i < g_tree->size(); i++) if ((*g_tree)[i] == o) { g = {TREE, TREE, 0, u32(i)}; return true; } return g_toGuid0 && g_toGuid0(o, g); };
        g_guidToObj = [](const FGuid& g) -> UObject* { if (g.a == TREE && g.b == TREE) return g.d < g_tree->size() ? (*g_tree)[g.d] : nullptr; return g_toObj0 ? g_toObj0(g) : nullptr; }; }
    ~Names() { g_objToGuid = g_toGuid0; g_guidToObj = g_toObj0; g_tree = nullptr; }
};
static u8 state(UObject* o) { Call c(o, "GetState"); c.run(); return c.fn ? c.ret<u8>() : 0; }
static void put(Writer& w, UObject* o) { const Shape& s = shape(o->cls); if (s.obj) w.u8_(state(o)); for (auto* p : s.data) w.prop(p, o); }
static u64 hashOf(UObject* o) { const Shape& s = shape(o->cls); u64 h = s.obj ? state(o) + 1 : 0; for (auto* p : s.data) h = mix(h, deepHashProp(p, o)); return h; }

// ---- the lists
static TArr<UObject*>& list(UObject* qs, Stage s) { return ref<TArr<UObject*>>(qs, s == Available ? "AvailableQuests" : "ActiveQuests"); }
static FGuid& idOf(UObject* q) { return ref<FGuid>(q, "QuestId"); }
static FProperty* doneProp(UObject* qs) { return prop(qs->cls, "FinishedQuests"); }
static void* done(UObject* qs, const FGuid& id) { FProperty* p = doneProp(qs); return p ? mapFind(reinterpret_cast<u8*>(qs) + p->offset, p, &id) : nullptr; }
static UObject* quest(UObject* qs, const FGuid& id, Stage& s) {
    for (Stage k : {Available, Active}) { auto& l = list(qs, k); for (i32 i = 0; i < l.num; i++) if (l[i] && idOf(l[i]) == id) { s = k; return l[i]; } } s = Unknown; return nullptr;
}

// ---- host: watch and tell
struct Known { FGuid id; Stage stage = Available; std::vector<u64> h; double tFast = 0, tFull = 0; bool seen = false; };
static std::vector<Known> g_known; static double g_tList = 0;
static void to(Peer* p, const Writer& w) { if (p) send(*p, M_Quest, w); else broadcast(M_Quest, w); }
static void sendFull(Peer* p, UObject* q, Stage s, Known* k) {
    Tree t; collect(q, t); if (t.empty()) return; Names n(t); Writer w; w.u8_(Q_Full); w.pod(idOf(q)); w.u8_(s); w.var(t.size());
    for (auto* o : t) { w.obj(o->cls); size_t up = 0; for (size_t i = 0; i < t.size(); i++) if (t[i] == o->outer) up = i + 1; w.var(up); }
    for (auto* o : t) put(w, o); to(p, w); if (k) { k->h.clear(); for (auto* o : t) k->h.push_back(hashOf(o)); }
}
static void sendDelta(Known& k, UObject* q, bool all) {
    Tree t; collect(q, t); if (t.size() != k.h.size()) { sendFull(nullptr, q, k.stage, &k); return; }
    Names n(t); Writer b; size_t c = 0; for (size_t i = 0; i < t.size(); i++) { if (!all && !shape(t[i]->cls).obj) continue; u64 h = hashOf(t[i]); if (h == k.h[i]) continue; k.h[i] = h; b.var(i); put(b, t[i]); c++; }
    if (!c) return; Writer w; w.u8_(Q_Delta); w.pod(k.id); w.var(t.size()); w.var(c); w.raw(b.b.data(), b.b.size()); broadcast(M_Quest, w);      // the string table of b starts empty, like the reader's
}
static void sendEnd(Peer* p, UObject* qs, const FGuid& id) {                      // the quest is in no list any more
    Writer w; void* d = done(qs, id); w.u8_(d ? Q_Finish : Q_Gone); w.pod(id); if (d) w.value(doneProp(qs)->c, d); to(p, w);
}
static void sendList(Peer* p, UObject* qs, bool all) {
    Writer w; w.u8_(Q_List); for (Stage s : {Available, Active}) { auto& l = list(qs, s); w.var(u64(l.num)); for (i32 i = 0; i < l.num; i++) w.pod(l[i] ? idOf(l[i]) : FGuid{}); }
    FProperty* m = doneProp(qs); void* v = reinterpret_cast<u8*>(qs) + m->offset; w.var(all ? u64(setCount(v)) : 0); if (all) eachSetSlot(v, m->mapLayout[3], [&](u8* e, i32) { w.pod(*reinterpret_cast<FGuid*>(e)); }); to(p, w);
}
static void hostTick(UObject* qs) {
    for (auto& k : g_known) k.seen = false; std::vector<std::pair<UObject*, Stage>> now;
    for (Stage s : {Available, Active}) { auto& l = list(qs, s); for (i32 i = 0; i < l.num; i++) if (l[i] && idOf(l[i]).valid()) now.push_back({l[i], s}); }
    auto known = [&](const FGuid& id) -> Known* { for (auto& k : g_known) if (k.id == id) return &k; return nullptr; };
    for (auto& n : now) if (Known* k = known(idOf(n.first))) k->seen = true;
    bool talk = S.anyLive();
    for (size_t i = 0; i < g_known.size();) { if (g_known[i].seen) { i++; continue; } if (talk) sendEnd(nullptr, qs, g_known[i].id); g_known.erase(g_known.begin() + i); }
    bool full = false; for (auto& n : now) {
        Known* k = known(idOf(n.first)); bool isNew = !k; if (isNew) { g_known.push_back({idOf(n.first), n.second}); k = &g_known.back(); }
        if (isNew || k->stage != n.second) { k->stage = n.second; k->tFull = S.now; if (talk) sendFull(nullptr, n.first, n.second, k); else k->h.clear(); continue; }
        if (!talk) { k->h.clear(); continue; }
        if (!full && S.now - k->tFull > (n.second == Active ? 2 : 4)) { full = true; k->tFull = k->tFast = S.now; sendDelta(*k, n.first, true); }
        else if (n.second == Active && S.now - k->tFast > 0.1) { k->tFast = S.now; sendDelta(*k, n.first, false); }
    }
    if (talk && S.now - g_tList > 5) { g_tList = S.now; sendList(nullptr, qs, false); }
}

// ---- client: follow
static std::unordered_map<FGuid, double, GuidHash> g_wanted;
static void want(const FGuid& id, const char* why) { double& t = g_wanted[id]; if (t && S.now - t < 3) return; t = S.now; logf("quest %s: %s, asking again", hex(id).c_str(), why); Writer w; w.u8_(Q_Want); w.pod(id); broadcast(M_Quest, w); }
static bool match(const std::vector<std::pair<UClass*, size_t>>& head, const Tree& have, UObject* outer, Tree& t) {     // the k-th object of a class here belongs to the k-th there
    t.assign(head.size(), nullptr); std::vector<bool> used(have.size());
    for (size_t i = 0; i < head.size(); i++) {
        UClass* c = head[i].first; if (!c) return false; UObject* up = head[i].second && head[i].second <= i ? t[head[i].second - 1] : nullptr;
        if (classIs(c, C_Tags)) { t[i] = up ? ref<UObject*>(up, "GameplayTags") : nullptr; if (!t[i]) return false; continue; }                    // created together with its owner
        for (size_t k = 0; k < have.size() && !t[i]; k++) if (!used[k] && have[k]->cls == c) { used[k] = true; t[i] = have[k]; }
        if (t[i]) continue;
        Call n(cls("/Script/Engine.GameplayStatics")->cdo, "SpawnObject"); n.set("objectClass", c); n.set("Outer", up ? up : i && t[0] ? t[0] : outer); n.run(); t[i] = n.ret<UObject*>(); if (!t[i]) return false;
    }
    return true;
}
static void setState(UObject* o, u8 s) { if (state(o) == s) return; Call c(o, "SetState"); c.set("State", s); run(c); }
static void take(Reader& r, UObject* o, bool plain) {                             // plain: only the data, the object is not in use yet
    const Shape& s = shape(o->cls); if (s.obj) { u8 v = r.u8_(); if (!plain && !r.bad) setState(o, v); }
    if (plain && s.tags) { alignas(16) u8 skip[32] = {}; r.value(s.data[0], skip); destroyValue(s.data[0], skip); return; }                          // the game sets the first tags itself
    for (auto* p : s.data) r.prop(p, o);
    if (o->cls == C_Quest || classIs(o->cls, C_Quest)) for (const char* k : {"GlobalSuccessCondition", "GlobalFailCondition"}) ref<u8>(o, k) = 0;           // EQuestFlow::None: goals that are done do not end it here, the host says when
}
// The game sets a quest and its goals up before it uses them: a goal then knows its fixed tags (it has a bar, it is optional, it is hidden) and follows what the player does.
static bool ready(UObject* o) { UObject* h = ref<UObject*>(o, "GameplayTags"); return !h || !ref<Delegate>(h, "injector").fn.none(); }
static void setUp(UObject* o) { if (!ready(o)) { Call c(o, "Initialize"); run(c); } }
static void idCall(UObject* qs, const char* fn, const FGuid& id) { Call c(qs, fn); c.set("QuestId", id); run(c); }
static void hFull(Reader& r, UObject* qs) {
    FGuid id = r.pod<FGuid>(); Stage want_ = Stage(r.u8_()), have; u64 n = r.var(); if (r.bad || n > 400) { r.bad = true; return; }
    std::vector<std::pair<UClass*, size_t>> head; for (u64 i = 0; i < n; i++) { auto* c = static_cast<UClass*>(r.obj()); head.push_back({c, size_t(r.var())}); } if (r.bad) return;
    UObject* q = quest(qs, id, have); Tree t; const Reader body = r;
    if (!q) {
        if (done(qs, id)) { logf("quest %s is finished here but not on the host", hex(id).c_str()); }
        if (!match(head, {}, qs, t)) { logf("quest %s: cannot build it", hex(id).c_str()); r.p = r.e; return; }
        { Names k(t); for (auto* o : t) take(r, o, true); } if (r.bad) return; q = t[0]; arrayResize(ref<RawArray>(q, "Bonuses"), prop(q->cls, "Bonuses")->c, 0); setUp(q);
        Call c(qs, "RegisterQuest"); c.set("Quest", q); run(c); if (idOf(q) != id) { logf("quest %s got another id", hex(id).c_str()); idOf(q) = id; }
        if (!quest(qs, id, have)) { logf("quest %s: RegisterQuest did not take it", hex(id).c_str()); auto& l = ref<RawArray>(qs, "AvailableQuests"); arrayResize(l, prop(qs->cls, "AvailableQuests")->c, l.num + 1); reinterpret_cast<UObject**>(l.data)[l.num - 1] = q; have = Available; }
    }
    if (want_ == Active && have == Available) { idCall(qs, "StartQuest", id); if (!quest(qs, id, have) || have != Active) logf("quest %s did not start here", hex(id).c_str()); }
    Tree old; collect(q, old); r = body; if (!match(head, old, qs, t)) { r.p = r.e; return; } Names k(t); auto late = [](UObject* o) { return classIs(o->cls, C_Obj) && !ready(o); };
    if (std::any_of(t.begin(), t.end(), late)) { Reader b = body; for (auto* o : t) take(b, o, true); for (auto* o : t) if (late(o)) setUp(o); }      // a goal that the quest got later
    for (auto* o : t) take(r, o, false); g_wanted.erase(id);
}
static void hDelta(Reader& r, UObject* qs) {
    FGuid id = r.pod<FGuid>(); u64 n = r.var(), c = r.var(); if (r.bad) return; Stage s; UObject* q = quest(qs, id, s); Tree t; if (q) collect(q, t);
    if (t.size() != n) { want(id, q ? "it is built differently here" : "unknown"); r.p = r.e; return; }
    Reader b(r.p, r.left()); r.p = r.e; Names k(t); for (u64 i = 0; i < c && !b.bad; i++) { u64 x = b.var(); if (b.bad || x >= n) { r.bad = true; return; } take(b, t[x], false); } r.bad = b.bad;
}
struct Ended { FGuid id; u8* data; double t; }; static std::vector<Ended> g_ended;       // the host's records of quests that end right now
static void hFinish(Reader& r, UObject* qs) {
    FGuid id = r.pod<FGuid>(); FProperty* m = doneProp(qs); u8* d = static_cast<u8*>(alloc(m->c->elemSize, 16)); memset(d, 0, m->c->elemSize); initValue(m->c, d); r.value(m->c, d);
    if (r.bad) { destroyValue(m->c, d); dealloc(d); return; }
    Stage s; UObject* q = quest(qs, id, s); if (q && s == Available) { idCall(qs, "StartQuest", id); q = quest(qs, id, s); }
    if (q) { Call c(qs, "FinishQuest"); c.set("QuestId", id); c.setCopy("Resolution", d + prop(m->c->strct, "QuestResolution")->offset); run(c); }
    g_ended.push_back({id, d, S.now}); g_wanted.erase(id);
}
static void endTick(UObject* qs) {                                                // the game takes the quest off the list a moment later and writes a record with this PC's clock: the host's one replaces it
    FProperty* m = doneProp(qs); void* map = reinterpret_cast<u8*>(qs) + m->offset;
    for (size_t i = 0; i < g_ended.size();) {
        Ended& e = g_ended[i]; Stage s; const double age = S.now - e.t;
        if (quest(qs, e.id, s) && age > 1) { logf("quest %s did not finish here, removed", hex(e.id).c_str()); Call u(qs, "UnregisterQuest"); u.set("QuestId", e.id); u.setBool("Destroy", true); run(u); }
        if (!quest(qs, e.id, s)) { void* have = mapFind(map, m, &e.id); if (!have || deepHash(m->c, have) != deepHash(m->c, e.data)) mapPut(map, m, &e.id, e.data); }
        if (age < 3) { i++; continue; } destroyValue(m->c, e.data); dealloc(e.data); g_ended.erase(g_ended.begin() + i);
    }
}
static void drop(UObject* qs, const FGuid& id) {
    Stage s; UObject* q = quest(qs, id, s); if (!q) return; static UObject* cur; cur = q;
    if (s == Available) fire(qs, "OnQuestAvailabilityEndedEvent", [](Call& c) { c.set("Subsystem", c.obj); c.set("Quest", cur); });
    Call c(qs, "UnregisterQuest"); c.set("QuestId", id); c.setBool("Destroy", true); run(c); if (quest(qs, id, s)) logf("quest %s cannot be removed here", hex(id).c_str());
}
static void hList(Reader& r, UObject* qs) {
    std::vector<FGuid> l[3]; for (auto& v : l) { u64 n = r.var(); if (n > r.left() / 16) { r.bad = true; return; } for (u64 i = 0; i < n; i++) v.push_back(r.pod<FGuid>()); }
    for (Stage k : {Available, Active}) {
        for (auto& id : l[k]) { Stage s; UObject* q = quest(qs, id, s); if (!q || s != k) want(id, "not the same here"); }
        auto& have = list(qs, k); for (i32 i = 0; i < have.num; i++) { if (!have[i]) continue; FGuid id = idOf(have[i]); bool there = false; for (auto& v : {&l[0], &l[1]}) for (auto& x : *v) if (x == id) there = true; if (!there) want(id, "not on the host"); }
    }
    for (auto& id : l[2]) if (!done(qs, id)) want(id, "finished without us");
}
static bool counted(UObject* o) { for (auto* c : C_Counted) if (c && isA(o, c)) return true; return false; }
static void setStatePre(HookCall& c) {                                            // tutorials: something this player did fulfils an objective
    if (!S.client() || S.phase != Phase::Live || applying) return; c.block = true; u8 v = c.a<u8>("State"), from = state(c.self); if ((v != 2 && v != 3) || from == v || counted(c.self)) return;      // goals that wait for their turn say "ongoing" with every movement of the mouse
    UObject* q = ref<UObject*>(c.self, "ownerQuest"); if (!q) return; auto& l = ref<TArr<UObject*>>(q, "Objectives");
    struct Told { double at = -10; u8 from = 0; }; static std::unordered_map<UObject*, Told> told; if (told.size() > 200) told.clear(); Told& t = told[c.self]; if (t.from == from && S.now - t.at < 2) return; t = {S.now, from};      // and some reach their end again in every frame until the host has answered
    for (i32 i = 0; i < l.num; i++) if (l[i] == c.self) { logf("objective %s reached, telling the host", objName(c.self).c_str()); Writer w; w.u8_(Q_Set); w.pod(idOf(q)); w.var(u64(i)); w.u8_(v); broadcast(M_Quest, w); }
}
static void hQuest(Peer& p, Reader& r) {
    UObject* qs = sub(SQuest); u8 k = r.u8_(); if (!qs || !classes()) { r.p = r.e; return; }
    if (S.host()) {
        FGuid id = r.pod<FGuid>(); if (r.bad) return; Stage s; UObject* q = quest(qs, id, s);
        if (k == Q_Want) { if (q) sendFull(&p, q, s, nullptr); else sendEnd(&p, qs, id); }
        else if (k == Q_Set) { u64 i = r.var(); u8 v = r.u8_(); if (r.bad || !q || s != Active) return; auto& l = ref<TArr<UObject*>>(q, "Objectives"); if (i < u64(l.num) && l[i32(i)] && (v == 2 || v == 3) && state(l[i32(i)]) == 1 && !counted(l[i32(i)])) { Call c(l[i32(i)], "SetState"); c.set("State", v); c.run(); } }
        return;
    }
    if (!S.client()) return; Guard g;
    switch (k) { case Q_Full: hFull(r, qs); break; case Q_Delta: hDelta(r, qs); break; case Q_Finish: hFinish(r, qs); break; case Q_Gone: drop(qs, r.pod<FGuid>()); break; case Q_List: hList(r, qs); break; default: r.bad = true; }
}

// ---- what a client may do
static void yes(HookCall& c) { if (auto* r = static_cast<u8*>(c.ret())) *r = 1; }
static bool mayStart(Peer&, Call& c) { UObject* qs = sub(SQuest); Stage s; return qs && quest(qs, c.get<FGuid>("QuestId"), s) && s == Available; }
static bool mayFinish(Peer&, Call& c) { UObject* qs = sub(SQuest); Stage s; return qs && quest(qs, c.get<FGuid>("QuestId"), s) && s == Active; }
static bool mayTrack(Peer&, Call& c) { UObject* qs = sub(SQuest); Stage s; return qs && quest(qs, c.get<FGuid>("QuestId"), s) && ref<FGuid>(qs, "TrackingQuestId") != c.get<FGuid>("QuestId"); }
static bool mayRegister(Peer&, Call& c) {                                          // picking up some things starts a quest of the story; the game mode looks whether it is there already
    FProperty* p = c.p("QuestPreset"); std::u16string t; if (p) exportText(p, c.buf + p->offset, t); std::string s = toU8(t.data(), t.size()); bool ok = false;
    for (const char* n : {"DA_Quest_Main_PreLaunchProtocol", "DA_Quest_Main_LaunchCodeOINK", "DA_Quest_Main_PrimingTheShot"}) if (s.find(n) != std::string::npos) ok = true;
    UObject* gm = ok ? sub(SGameMode) : nullptr; if (!gm) return false; Call g(gm, "RegisterQuestIfNotExist"); if (g.fn && p) { g.setCopy("QuestPreset", c.buf + p->offset); g.run(); } return false;
}
static bool takeTracked(UObject* qs, Reader& r, FProperty* p) {
    FGuid id; r.prop(p, reinterpret_cast<u8*>(&id) - p->offset); FGuid& cur = p->at<FGuid>(qs); if (r.bad || cur == id) return true;
    if (id.valid()) idCall(qs, "TrackQuest", id); else { Call c(qs, "ClearTrackingQuest"); run(c); } if (cur != id) cur = id; return true;
}
#define SIM "/Script/CashCleanerSim."
static const GateDef g_gate[] = {
    {SQuest, "StartQuest", Ask, yes, mayStart}, {SQuest, "FinishQuest", Ask, yes, mayFinish}, {SQuest, "TrackQuest", Ask, yes, mayTrack}, {SQuest, "ClearTrackingQuest", Ask},
    {SQuest, "RegisterQuest", Applying}, {SQuest, "UnregisterQuest", Applying}, {SQuest, "RegisterQuestPreset", Ask, nullptr, mayRegister}, {SQuest, "ForceStartQuest", Never}, {SQuest, "ForceStartQuestPreset", Never},
    {SQuest, "TimeOut", Never, nullptr, nullptr, SIM "Quest"}, {SQuest, "NotifyTimeLimitWarning", Applying, nullptr, nullptr, SIM "Quest"}, {SQuest, "OnAvailabilityEnded", Never, nullptr, nullptr, SIM "Quest"},
    {SQuest, "Tick", Never, nullptr, nullptr, SIM "QuestObjective"}, {SQuest, "PostTick", Never, nullptr, nullptr, SIM "QuestObjective"}, {SQuest, "GrantReward", Never, nullptr, nullptr, SIM "QuestReward"},
    {SQuest, "Execute", Never, nullptr, nullptr, SIM "QuestAction"}, {SQuest, "SpawnObjectsLatent", Never, nullptr, nullptr, SIM "InteractiveObjectSpawner"},
    {SGenerator, "OnQuestPullingIntervalEnded", Never}, {SGenerator, "Start", Never}, {SGenerator, "InstantGenerateToMax", Never}, {SGenerator, "OnReputationLevelChanged", Never},
    {SGenerator, "OnAvailableQuestsChanged", Never}, {SGenerator, "OnActiveQuestsChanged", Never},
    {SGameMode, "OnQuestFinished", Never}, {SGameMode, "OnQuestStarted", Never}, {SGameMode, "OnReputationChanged", Never},
};
static const MirrorDef g_mirrored[] = {{SQuest, "TrackingQuestId", nullptr, takeTracked}, {SQuest, "PendingDelivery"}};

static void qInit() { on(M_Quest, hQuest); gates(g_gate, int(std::size(g_gate))); mirrors(g_mirrored, int(std::size(g_mirrored))); }
static void qReset() { g_known.clear(); g_wanted.clear(); g_ended.clear(); g_shape.clear(); C_Quest = nullptr; }
static void qStart() { qReset(); classes(); if (S.client()) if (auto* c = cls(SIM "QuestObjective")) gated(c->cdo, "SetState", setStatePre); }
static void qTick() { UObject* qs = sub(SQuest); if (!qs || !classes()) return; if (S.host()) hostTick(qs); else if (!g_ended.empty()) endTick(qs); }
static void qPeerLive(Peer& p) {
    UObject* qs = sub(SQuest); if (!qs || !classes()) return;
    for (Stage s : {Available, Active}) { auto& l = list(qs, s); for (i32 i = 0; i < l.num; i++) if (l[i] && idOf(l[i]).valid()) sendFull(&p, l[i], s, nullptr); } sendList(&p, qs, true);
    for (auto& k : g_known) k.h.clear();                                          // a fresh comparison: whatever changed meanwhile goes to everybody
}
const Part quests = {qInit, qReset, qReset, qStart, qTick, qPeerLive};

// For the tests: one line per quest with a fingerprint that is equal on both sides when everything in it is equal.
std::string questReport(const std::string& detail) {
    UObject* qs = sub(SQuest); if (!qs || !classes()) return "?"; std::string out; char b[200];
    for (Stage s : {Available, Active}) { auto& l = list(qs, s); std::vector<std::string> v; for (i32 i = 0; i < l.num; i++) {
            Tree t; collect(l[i], t); Names n(t); u64 h = 0; std::string more; for (auto* o : t) { u8 keep[2] = {}; const bool isQ = isA(o, C_Quest); const char* const cond[] = {"GlobalSuccessCondition", "GlobalFailCondition"}; if (isQ) for (int k = 0; k < 2; k++) std::swap(keep[k], ref<u8>(o, cond[k])); u64 x = hashOf(o); if (isQ) for (int k = 0; k < 2; k++) std::swap(keep[k], ref<u8>(o, cond[k])); h = mix(h, x); if (!detail.empty() && hex(idOf(l[i])).rfind(detail, 0) == 0) { snprintf(b, sizeof b, "\n    %s %08X", objName(o->cls).c_str(), u32(x)); more += b;
                for (auto* p : shape(o->cls).data) { snprintf(b, sizeof b, " %s=%04X", str(p->name).c_str(), u32(deepHashProp(p, o)) & 0xFFFF); more += b; } } }
            std::string st; auto& ob = ref<TArr<UObject*>>(l[i], "Objectives"); for (i32 k = 0; k < ob.num; k++) st += char('0' + state(ob[k]));
            snprintf(b, sizeof b, "%s %s parts=%d states=%s %08X", s == Available ? "available" : "active", hex(idOf(l[i])).substr(0, 8).c_str(), int(t.size()), st.c_str(), u32(h)); v.push_back(b + more); }
        std::sort(v.begin(), v.end()); for (auto& x : v) out += x + "\n"; }
    FProperty* m = doneProp(qs); void* v = reinterpret_cast<u8*>(qs) + m->offset; u64 h = 0; eachSetSlot(v, m->mapLayout[3], [&](u8* e, i32) { h += mix(deepHash(m->a, e), deepHash(m->c, e + m->mapLayout[0])); });
    snprintf(b, sizeof b, "finished %d %08X\ntracking %s", int(setCount(v)), u32(h), hex(ref<FGuid>(qs, "TrackingQuestId")).substr(0, 8).c_str()); return out + b;
}
}
