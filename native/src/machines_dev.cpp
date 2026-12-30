// Development only. In Lua: package.loadlib(CCSCOOP_DLL, "coop_policy")("rules" | "timers" | "save" | "contents", address of an object)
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
    else if (w == "inside") { std::string cls = l.str(); r = inside(cls, int(l.integer())); }
    else if (w == "contents") { auto* o = reinterpret_cast<UObject*>(l.integer()); int n = 0, m = 0; char b[80]; auto* a = o ? coop::objects::innerOf(o) : nullptr; u64 h = a ? contents(*a, n, m, 0) : 0; snprintf(b, sizeof b, "%016llx n=%d missing=%d", (unsigned long long)h, n, m); r = b; }
    l.push(std::string_view(r)); return 1;
}
