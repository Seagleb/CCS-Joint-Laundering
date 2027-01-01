#include "marks.h"
#include "objects.h"
#include "policy.h"
#include <cmath>
#include <unordered_set>
using namespace ue;
#define PROP(c, n) ([](UObject* x_) -> FProperty* { static FProperty* p_ = prop(x_->cls, n); return p_; }(c))

namespace coop::marks {
// Every sticker has the host's id on the line. A client that has added one itself or got one later has another id for it here.
enum Op : u8 { Add, Remove, Id, All };
struct Mark { FName tag; FTransform t; };
using Ids = std::unordered_set<FGuid, GuidHash>;
static std::unordered_map<FGuid, FGuid, GuidHash> g_here, g_host;               // client, where the ids differ: host's -> ours and ours -> host's
static Ids g_known, g_waiting, g_gone;                                         // ours: everybody has them / the host has not told its id yet / removed again before that
static i32 g_count = -1; static double g_next = 0;

static UObject* sub() { static UObject *o = nullptr, *w = nullptr; static i32 idx = -1; if (!o || w != G.world || !alive(o, idx)) { o = instanceOf(static_cast<UClass*>(find("/Script/CashCleanerSim.StickerSubsystem")), w = G.world); idx = o ? o->index : -1; } return o; }
static u8* states(UObject* s, FProperty*& p) { p = PROP(s, "StickerStates"); return &p->at<u8>(s); }
static Mark markAt(const u8* v) {
    static const UStruct* t = static_cast<UStruct*>(find("/Script/CashCleanerSim.StickerState")); static const i32 tag = prop(t, "stickerTag")->offset, at = prop(t, "LocalTransform")->offset;
    return {*reinterpret_cast<const FName*>(v + tag), *reinterpret_cast<const FTransform*>(v + at)};
}
static void write(Writer& w, const Mark& k) {
    w.name(k.tag); float f[10] = {float(k.t.pos.x), float(k.t.pos.y), float(k.t.pos.z), float(k.t.rot.x), float(k.t.rot.y), float(k.t.rot.z), float(k.t.rot.w), float(k.t.scale.x), float(k.t.scale.y), float(k.t.scale.z)}; w.raw(f, sizeof f);
}
static bool read(Reader& r, Mark& k) {
    k.tag = r.name(); float f[10] = {}; r.raw(f, sizeof f); if (r.bad) return false; double q = 0; for (int i = 0; i < 10; i++) if (!std::isfinite(f[i]) || std::fabs(f[i]) > (i < 3 ? 1e6 : i < 7 ? 1.1 : 100)) return false; for (int i = 3; i < 7; i++) q += double(f[i]) * f[i];
    if (q < 0.9 || q > 1.1) return false; k.t = {}; k.t.pos = {f[0], f[1], f[2]}; k.t.rot = {f[3], f[4], f[5], f[6]}; k.t.scale = {f[7], f[8], f[9]};
    UObject* s = sub(); if (!s) return false; FProperty* p = PROP(s, "PresetsMap"); bool known = false; eachSetSlot(&p->at<u8>(s), p->mapLayout[3], [&](u8* e, i32) { if (*reinterpret_cast<FName*>(e) == k.tag) known = true; }); return known;     // only stickers this game has
}
static FGuid put(const Mark& k) { UObject* s = sub(); if (!s) return {}; Call c(s, "AddSticker"); c.set("stickerTag", k.tag); c.set("WorldTransform", k.t); c.setBool("Update", true); c.run(); FGuid g = c.ret<FGuid>(); if (g.valid()) g_known.insert(g); return g; }
static void take(const FGuid& g) { UObject* s = sub(); if (!s) return; g_known.erase(g); Call c(s, "RemoveSticker"); c.set("ID", g); c.setBool("Update", true); c.run(); }
static FGuid here(const FGuid& host) { auto it = g_here.find(host); return it == g_here.end() ? host : it->second; }
static void pair(const FGuid& host, const FGuid& ours) { if (host == ours) return; g_here[host] = ours; g_host[ours] = host; }
static void sayAdd(const FGuid& g, const Mark& k, int except = -1) { Writer w; w.u8_(Add); w.pod(g); write(w, k); broadcast(M_Mark, w, true, except); }
static void sayRemove(const FGuid& host, int except = -1) { Writer w; w.u8_(Remove); w.pod(host); broadcast(M_Mark, w, true, except); }

static void hMark(Peer& from, Reader& r) {
    u8 op = r.u8_(); UObject* s = sub(); if (!s) return;
    if (op == Add) {
        FGuid id = r.pod<FGuid>(); Mark k; if (!read(r, k)) { logf("bad sticker from %s", from.name.c_str()); return; }
        if (S.host()) { if (g_known.size() > 20000) return; FGuid g = put(k); if (!g.valid()) return; Writer w; w.u8_(Id); w.pod(id); w.pod(g); send(from, M_Mark, w); sayAdd(g, k, from.id); }
        else if (!g_known.count(here(id))) { FGuid g = put(k); if (g.valid()) pair(id, g); }
    } else if (op == Id && S.client()) {
        FGuid ours = r.pod<FGuid>(), host = r.pod<FGuid>(); if (r.bad) return; g_waiting.erase(ours); if (g_gone.erase(ours)) sayRemove(host); else pair(host, ours);
    } else if (op == Remove) {
        FGuid id = r.pod<FGuid>(); if (r.bad) return; FGuid g = S.host() ? id : here(id); if (!g_known.count(g)) return; take(g); g_here.erase(id); g_host.erase(g); if (S.host()) sayRemove(id, from.id);
    } else if (op == All && S.client()) {                                       // after joining: what changed since the save was written
        u64 n = r.var(); Ids seen; for (u64 i = 0; i < n && !r.bad; i++) { FGuid id = r.pod<FGuid>(); Mark k; if (!read(r, k)) { if (r.bad) return; continue; } FGuid g = here(id); if (!g_known.count(g)) { g = put(k); if (g.valid()) pair(id, g); } seen.insert(g); }
        std::vector<FGuid> old; for (auto& g : g_known) if (!seen.count(g) && !g_waiting.count(g)) old.push_back(g); for (auto& g : old) take(g);
    }
}
void onPeerLive(Peer& p) {
    UObject* s = sub(); if (!s) return; FProperty* q; u8* m = states(s, q); Writer w; w.u8_(All); w.var(u64(setCount(m)));
    eachSetSlot(m, q->mapLayout[3], [&](u8* e, i32) { w.pod(*reinterpret_cast<FGuid*>(e)); write(w, markAt(e + q->mapLayout[0])); }); send(p, M_Mark, w);
}
void tick() {                                                                   // the sticker gun works in the game's own code, so look for what is new or gone
    UObject* s = sub(); if (!s) return; FProperty* p; u8* m = states(s, p); i32 n = setCount(m); if (n == g_count && S.now < g_next) return; g_count = n; g_next = S.now + 0.5;
    bool tell = S.client() || S.anyLive(); Ids now; eachSetSlot(m, p->mapLayout[3], [&](u8* e, i32) {
        FGuid g = *reinterpret_cast<FGuid*>(e); now.insert(g); if (!g_known.insert(g).second || !tell) return; if (S.client()) g_waiting.insert(g); sayAdd(g, markAt(e + p->mapLayout[0])); });
    if (now.size() == g_known.size()) return; std::vector<FGuid> gone; for (auto& g : g_known) if (!now.count(g)) gone.push_back(g);
    for (auto& g : gone) {
        g_known.erase(g); if (!tell) continue; if (g_waiting.erase(g)) { g_gone.insert(g); continue; }
        auto it = g_host.find(g); FGuid host = it == g_host.end() ? g : it->second; if (it != g_host.end()) { g_here.erase(host); g_host.erase(it); } sayRemove(host);
    }
}

// The label gun in somebody else's hand counts as picked up here too, so with every label it used it began to show our own player where the next one would go. The label remover does the same.
static void modePre(HookCall& c) { if (Obj* r = S.live() && c.self->outer ? objects::get(c.self->outer) : nullptr) if (r->held && r->owner != S.me) c.a<u8>("Mode") = 0; }

// ---- the freeze gun
static void pinned(HookCall& c) {
    if (!S.live() || objects::applying() || policy::visual(c.self)) return; Obj* r = objects::adopt(c.self); if (!r) return;
    if (S.host()) { if (S.anyLive() && !r->held) objects::sayRest(*r); }
    else if (r->owner != S.me || !(r->held || r->moving)) policy::askHost(c.self, c.fn, c.parms);      // what is still ours is told when it rests
}
void init() { on(M_Mark, hMark); }
void reset() { g_here.clear(); g_host.clear(); g_known.clear(); g_waiting.clear(); g_gone.clear(); g_count = -1; g_next = 0; }
void start() {
    reset(); if (UObject* s = sub()) { FProperty* p; u8* m = states(s, p); eachSetSlot(m, p->mapLayout[3], [&](u8* e, i32) { g_known.insert(*reinterpret_cast<FGuid*>(e)); }); }
    hook("/Script/CashCleanerSim.InteractiveObject", "SetFrozen", nullptr, pinned); hook("/Script/CashCleanerSim.StickerManagerObjectComponent", "SetMode", modePre);
}
std::string debug() { UObject* s = sub(); if (!s) return "none"; FProperty* p; u8* m = states(s, p); return std::to_string(setCount(m)) + " stickers, known " + std::to_string(g_known.size()) + ", waiting " + std::to_string(g_waiting.size()) + ", other ids " + std::to_string(g_here.size()); }
}
