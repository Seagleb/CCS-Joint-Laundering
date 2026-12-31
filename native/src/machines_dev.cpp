// Development only. In Lua: package.loadlib(CCSCOOP_DLL, "coop_policy")("rules" | "timers" | "save" | "contents" | "shown", address of an object)
#include "policy.h"
#include "lua_bridge.h"
namespace coop::policy { std::string debugRules(); std::string debugTimers(); std::string debugSave(); }
using namespace ue;
// Hash of everything inside an object, also inside packs inside boxes: equal on two PCs when the contents are equal.
static u64 contents(const TArr<FGuid>& ids, int& n, int& missing, int depth) {
    u64 h = 0; FProperty* bp = prop(G.bank->cls, "StoredStates"); if (depth > 5) return 0;
    for (i32 i = 0; i < ids.num; i++) {
        u8* s = static_cast<u8*>(mapFind(&bp->at<u8>(G.bank), bp, &ids.data[i])); if (!s) { missing++; continue; } n++; h += coop::objects::storedHash(ids.data[i]);
        auto& d = prop(G.State, "Data")->at<TArr<FInstancedStruct>>(s); for (i32 k = 0; k < d.num; k++) if (d[k].type && objName(d[k].type) == "InteractiveObjectData_Composition") h = mix(h, contents(*reinterpret_cast<TArr<FGuid>*>(d[k].mem), n, missing, depth + 1));
    }
    return h;
}
// where is something of this class? "<id of the container> <its class> <id of the thing>", at most 50 per container
static std::string inside(const std::string& cls, int most) {
    std::string o; FProperty* bp = prop(G.bank->cls, "StoredStates"); int n = 0; FProperty* lc = prop(G.State, "objectClass"); char b[120];
    for (auto* r : coop::objects::all()) { if (!coop::objects::valid(*r)) continue; auto* in = coop::objects::innerOf(r->o); if (!in) continue; int k = 0;
        for (i32 i = 0; i < in->num && k < 50 && n < most; i++) { u8* s = static_cast<u8*>(mapFind(&bp->at<u8>(G.bank), bp, &in->data[i])); if (!s) continue; std::u16string t; exportText(lc, &lc->at<u8>(s), t); if (toU8(t.data(), t.size()).find(cls) == std::string::npos) continue;
            const FGuid &a = r->g, &g = in->data[i]; snprintf(b, sizeof b, "%08X%08X%08X%08X %s %08X%08X%08X%08X\n", a.a, a.b, a.c, a.d, r->ci->name.c_str(), g.a, g.b, g.c, g.d); o += b; k++; n++; } }
    return o;
}
// What this PC shows of the contents of a box: real copies, copies drawn in one go, and a number for how they look
static std::string shown(UObject* o) {
    UObject* c = o ? coop::objects::comp(o, "ContainerComponent") : nullptr; if (!c) return "no container"; char b[300]; auto* in = coop::objects::innerOf(o); u64 look = 0; std::string first; int known = 0;
    FProperty *q = prop(c->cls, "Content"), *n = prop(c->cls, "InstancedContent"); auto& a = ref<TArr<u8>>(c, "ContentData"); const bool open = reinterpret_cast<u8*>(c)[prop(c->cls, "OpeningCounter")->offset + 0x1A] != 0;
    eachSetSlot(&q->at<u8>(c), q->mapLayout[3], [&](u8* e, i32) { UObject* v = *reinterpret_cast<UObject**>(e + q->mapLayout[0]); UObject* m = v ? coop::objects::comp(v, "ModifierComponent") : nullptr; look += mix(hashBytes(e, 16), m ? deepHashProp(prop(m->cls, "SelfModifiers"), m) : 1); if (first.empty() && v) first = " " + objName(v->cls); });
    for (i32 k = 0; k < a.num; k++) { u8* e = a.data + k * 0xF0; if (!e[0xE8]) continue; known++; auto& f = *reinterpret_cast<TArr<float>*>(e + 0xD8); look += mix(hashBytes(e, 16), hashBytes(f.data, size_t(f.num) * 4)); if (known == 1) for (i32 j = 0; j < f.num && j < 12; j++) { snprintf(b, sizeof b, " %.3f", f.data[j]); first += b; } }
    snprintf(b, sizeof b, "inside=%d real=%d drawn=%d known=%d look=%016llx closed=%d open=%d", in ? in->num : 0, setCount(&q->at<u8>(c)), setCount(&n->at<u8>(c)), known, (unsigned long long)look, getBool(c, "bClosed"), open); return b + first;
}
// Which things have an outline or a glow on this PC, who asked for it, and what this player is really looking at
static std::string who(UObject* o) { if (!o) return "null"; if (!alive(o)) return "DEAD"; std::string s = objName(o->cls); if (isA(o, G.IO)) { FGuid g = guidOf(o); char b[40]; snprintf(b, sizeof b, "/%08X%08X%08X%08X", g.a, g.b, g.c, g.d); s += b; } return s; }
static std::string glow() {
    std::string o; static auto* hc = static_cast<UClass*>(find("/Script/CashCleanerSim.HighlightObjectComponent")); static auto* pc = static_cast<UClass*>(find("/Script/CashCleanerSim.PickupCharacterComponent")); static auto* ic = static_cast<UClass*>(find("/Script/CashCleanerSim.InteractionCharacterComponent")); static auto* prim = static_cast<UClass*>(find("/Script/Engine.PrimitiveComponent")); char b[400];
    auto list = [&](TArr<UObject*>& a) { std::string r; for (i32 i = 0; i < a.num; i++) r += (i ? "," : "") + who(a[i]); return "[" + r + "]"; };
    for (i32 n = objectCount(), i = 0; i < n; i++) { UObject* x = byIndex(i); if (!x || !alive(x) || !x->outer) continue;
        if (isA(x, hc)) {
            auto& r = ref<TArr<UObject*>>(x, "ObjectHighlightRequesters"); FProperty* p = prop(x->cls, "HighlightedComponents"); int comps = 0, lit = 0; std::string by; const float op = *reinterpret_cast<float*>(reinterpret_cast<u8*>(x) + 0x1D0), left = *reinterpret_cast<float*>(reinterpret_cast<u8*>(x) + 0x1D4); const u8 forever = reinterpret_cast<u8*>(x)[0x1D8];
            eachSetSlot(&p->at<u8>(x), p->mapLayout[3], [&](u8* e, i32) { comps++; by += list(*reinterpret_cast<TArr<UObject*>*>(e + p->mapLayout[0])); }); auto& cs = ref<TArr<UObject*>>(x, "InteractiveObjectComponents"); for (i32 k = 0; k < cs.num; k++) if (cs[k] && alive(cs[k]) && isA(cs[k], prim) && getBool(cs[k], "bRenderCustomDepth")) lit++;
            if (!r.num && !comps && !lit && left <= 0 && !forever && op <= 0) continue; UObject* t = x->outer; if (objName(t).rfind("Default__", 0) == 0) continue; FVector v{}; if (isA(t, G.IO)) if (UObject* c = ref<UObject*>(t, "RootComponent")) v = coop::worldXf(c).pos;
            snprintf(b, sizeof b, "THING %s known=%d hidden=%d at %.0f,%.0f,%.0f lit=%d comps=%d left=%.2f forever=%d op=%.2f by=", who(t).c_str(), coop::objects::get(t) != nullptr, getBool(t, "bHidden"), v.x, v.y, v.z, lit, comps, left, forever, op); o += b + list(r) + " parts=" + by + "\n";
        } else if (isA(x, pc) && who(ref<UObject*>(x, "OwnerCharacter")) != "null") o += "PICKUP objects=" + list(ref<TArr<UObject*>>(x, "HighlightedObjects")) + " drawn=" + std::to_string(ref<TArr<UObject*>>(x, "HighlightedInstances").num) + " proxy=" + who(ref<UObject*>(x, "HighlightedProxy")) + "\n";
        else if (isA(x, prim)) {                                              // a lit part that does not belong to the parts the game keeps a list of
            if (!getBool(x, "bRenderCustomDepth") || objName(x).rfind("Default__", 0) == 0 || (x->flags & 0x30)) continue; UObject* t = x->outer; bool listed = false; if (alive(t) && isA(t, G.IO)) if (UObject* h = ref<UObject*>(t, "HighlightComponent")) { auto& cs = ref<TArr<UObject*>>(h, "InteractiveObjectComponents"); for (i32 k = 0; k < cs.num; k++) listed |= cs[k] == x; }
            if (!listed) o += "LOOSE " + who(t) + " part=" + objName(x) + "\n";
        }
        else if (isA(x, ic) && who(ref<UObject*>(x, "OwnerCharacter")) != "null") o += "INTERACT parts=" + std::to_string(ref<TArr<UObject*>>(x, "HighlightedComponents").num) + "\n";
    }
    return o;
}
extern "C" __declspec(dllexport) int coop_policy(lua_State* s) {
    L l(s); std::string w = l.str(), r;
    if (w == "timers") r = coop::policy::debugTimers(); else if (w == "save") r = coop::policy::debugSave(); else if (w == "rules") r = coop::policy::debugRules();
    else if (w == "soil") {                                                    // (object, tag, change, rule): what a sponge or foam does to a thing
        auto* o = reinterpret_cast<UObject*>(l.integer()); FName tag = name(l.str()); float v = float(l.integer()) / 100; int rule = int(l.integer()); UObject* m = o ? ref<UObject*>(o, "ModifierComponent") : nullptr;
        if (m) { Call c(m, "ChangeModifiers"); FProperty* q = c.p("modifierChanges"); u8* at = static_cast<u8*>(c.ptr("modifierChanges")); buildSet(at, 1, q->mapLayout + 1); eachSetSlot(at, q->mapLayout[3], [&](u8* e, i32) { *reinterpret_cast<FName*>(e) = tag; *reinterpret_cast<float*>(e + q->mapLayout[0]) = v; }); rehashSet(at, q->a, q->mapLayout + 1);
            c.set("Rule", u8(rule)); c.setBool("silent", false); c.run(); r = c.retBool() ? "changed" : "nothing"; Call b(o, "SerializeStateToBank"); b.run(); } else r = "cannot get dirty";
    }
    else if (w == "make") {                                                    // (class path, x, y, z): a new thing, as if it had been bought. Host only
        std::string cls = l.str(); FVector at; at.x = l.number(); at.y = l.number(); at.z = l.number(); UObject* k = findOrLoad(cls);
        if (!k || !G.pool) r = "no such class"; else { Call p(G.pool, "GetObject"); importText(p.p("objectClass"), p.ptr("objectClass"), toU16(cls)); p.set("Location", at); p.run(); UObject* o = p.ret<UObject*>(); if (o) { FGuid g = guidOf(o); char t[40]; snprintf(t, sizeof t, "%08X%08X%08X%08X", g.a, g.b, g.c, g.d); r = t; } else r = "nothing"; }
    }
    else if (w == "glow") r = glow();
    else if (w == "shown") r = shown(reinterpret_cast<UObject*>(l.integer()));
    else if (w == "inside") { std::string cls = l.str(); r = inside(cls, int(l.integer())); }
    else if (w == "contents") { auto* o = reinterpret_cast<UObject*>(l.integer()); int n = 0, m = 0; char b[80]; auto* a = o ? coop::objects::innerOf(o) : nullptr; u64 h = a ? contents(*a, n, m, 0) : 0; snprintf(b, sizeof b, "%016llx n=%d missing=%d", (unsigned long long)h, n, m); r = b; }
    l.push(std::string_view(r)); return 1;
}
