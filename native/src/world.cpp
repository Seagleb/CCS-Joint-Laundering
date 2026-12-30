#include "world.h"

namespace ue {
Game G;

static bool inWorld(const UObject* o, const UObject* w) { for (; o; o = o->outer) if (o == w) return true; return false; }
UObject* instanceOf(UClass* c, UObject* world) {
    if (!c) return nullptr; UObject* any = nullptr;
    for (i32 i = 0, n = objectCount(); i < n; i++) {
        UObject* o = byIndex(i);
        if (!o || !isA(o, c) || (o->flags & 0x30) || o == c->cdo) continue;          // RF_ClassDefaultObject | RF_ArchetypeObject
        if (world && inWorld(o, world)) return o;
        if (!any && !inWorld(o, nullptr)) any = o;
    }
    return any;
}
static UClass* cls(const char* p) { return static_cast<UClass*>(find(p)); }

bool refreshWorld() {
    if (!alive(G.engine)) G.engine = instanceOf(cls("/Script/Engine.GameEngine"), nullptr);
    if (!G.engine) return false;
    UObject* vp = ref<UObject*>(G.engine, "GameViewport"); UObject* w = vp ? ref<UObject*>(vp, "World") : nullptr;
    if (w && !alive(w)) w = nullptr;
    static i32 wIdx = -1, wSer = -1;
    if (w == G.world && w && w->index == wIdx && serialOf(w) == wSer && alive(G.objects)) return false;
    bool changed = w != G.world || !w || w->index != wIdx || serialOf(w) != wSer;
    G.world = w; wIdx = w ? w->index : -1; wSer = w ? serialOf(w) : -1;
    G.objects = G.bank = G.pool = G.time = G.save = G.pc = G.pawn = nullptr;
    if (!w) return changed;
    if (!G.IO) {
        G.IO = cls("/Script/CashCleanerSim.InteractiveObject"); G.State = static_cast<UScriptStruct*>(find("/Script/CashCleanerSim.InteractiveObjectState"));
        FProperty* p = prop(G.IO, "UniqueID"); G.offGuid = p ? p->offset : 0;
        p = prop(cls("/Script/Engine.Actor"), "RootComponent"); G.offRoot = p ? p->offset : 0;
    }
    G.objects = instanceOf(cls("/Script/CashCleanerSim.InteractiveObjectSubsystem"), w);
    G.bank = instanceOf(cls("/Script/CashCleanerSim.InteractiveObjectBank"), w);
    G.pool = instanceOf(cls("/Script/CashCleanerSim.InteractiveObjectPool"), w);
    G.time = instanceOf(cls("/Script/LucidCore.LucidTimeSubsystem"), w);
    g_objToGuid = objGuid; g_guidToObj = objByGuid;
    return changed;
}
bool findTransformOffset() {
    if (G.offC2W) return true; if (!G.objects) return false; struct T { u8* c; i32 size; FVector v; }; std::vector<T> t; auto& l = ref<TArr<UObject*>>(G.objects, "ObjectsList");
    for (i32 i = 0; i < l.num && t.size() < 16; i++) {
        UObject* o = l[i]; if (!alive(o) || !rootOf(o)) continue; Call c(o, "K2_GetActorLocation"); c.run(); FVector v = c.ret<FVector>(); if (v.x * v.x + v.y * v.y + v.z * v.z > 1) t.push_back({reinterpret_cast<u8*>(rootOf(o)), rootOf(o)->cls->size, v});
    }
    if (t.size() < 3) return false;
    for (i32 off = 0x80; off < 0x400; off += 16) {
        bool all = true;
        for (auto& k : t) {
            if (off + i32(sizeof(FTransform)) > k.size) { all = false; break; } auto& x = *reinterpret_cast<FTransform*>(k.c + off); double n = x.rot.x * x.rot.x + x.rot.y * x.rot.y + x.rot.z * x.rot.z + x.rot.w * x.rot.w;
            if (!(n > 0.999 && n < 1.001) || x.pos.x != k.v.x || x.pos.y != k.v.y || x.pos.z != k.v.z || !(x.scale.x > 0.001 && x.scale.x < 1000)) { all = false; break; }
        }
        if (all) { G.offC2W = off; logf("component transform at 0x%X (checked on %zu objects)", off, t.size()); return true; }
    }
    static bool told = false; if (!told) { told = true; logf("component transform offset not found"); } return false;
}
TArr<UObject*>& objectsList() { return ref<TArr<UObject*>>(G.objects, "ObjectsList"); }
bool objGuid(const UObject* o, FGuid& g) { if (!G.IO || !isA(o, G.IO)) return false; g = guidOf(const_cast<UObject*>(o)); return g.valid(); }
UObject* objByGuid(const FGuid& g) {
    if (!G.objects) return nullptr;
    FProperty* p = prop(G.objects->cls, "ObjectsHash"); if (!p) return nullptr;
    void* v = mapFind(reinterpret_cast<u8*>(G.objects) + p->offset, p, &g); UObject* o = v ? *static_cast<UObject**>(v) : nullptr;
    return alive(o) ? o : nullptr;
}
}
