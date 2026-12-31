// The game puts an outline round whatever the player looks at, and lets new goods glow for half a minute. Alone, a player ends both by what he does next. With two players
//  - what is fastened to something else is lit together with it: the money in a dryer, the things on a workbench, the load of a sack truck. When one player looks at it while the other one
//    takes something out, that thing is on its own from then on, and nobody puts its light out;
//  - the glow of new goods ends when they are taken, but only on the PC of whoever takes them.
// So every thing is looked at twice a second: is it lit although nobody asks for it?
#include "outline.h"
#include "objects.h"
#include <unordered_set>
using namespace ue;

namespace coop::outline {
static std::unordered_set<FGuid, GuidHash> g_keep;                             // lit for a reason of its own: leave it alone
static size_t g_cursor = 0; static int g_told = 0;

static UObject* light(UObject* o) { UObject* h = objects::comp(o, "HighlightComponent"); return h && alive(h) ? h : nullptr; }
static TArr<UObject*>& askers(UObject* h) { static const i32 at = prop(h->cls, "ObjectHighlightRequesters")->offset; return *reinterpret_cast<TArr<UObject*>*>(reinterpret_cast<u8*>(h) + at); }
static bool asked(UObject* h) { static const i32 parts = prop(h->cls, "HighlightedComponents")->offset; return askers(h).num || setCount(reinterpret_cast<u8*>(h) + parts); }      // the whole thing, or a button of it
static bool lit(UObject* h) {
    static const i32 parts = prop(h->cls, "InteractiveObjectComponents")->offset; static const FProperty* bit = prop(static_cast<UClass*>(find("/Script/Engine.PrimitiveComponent")), "bRenderCustomDepth");
    auto& a = *reinterpret_cast<TArr<UObject*>*>(reinterpret_cast<u8*>(h) + parts); for (i32 i = 0; i < a.num; i++) if (a[i] && reinterpret_cast<u8*>(a[i])[bit->offset + bit->b.byteOffset] & bit->b.fieldMask) return true;
    return false;
}
static bool litByWhatItHangsOn(UObject* o) {
    static const i32 up = prop(static_cast<UClass*>(find("/Script/Engine.SceneComponent")), "AttachParent")->offset;
    for (int depth = 0; depth < 8; depth++) {
        UObject *root = rootOf(o), *p = root ? *reinterpret_cast<UObject**>(reinterpret_cast<u8*>(root) + up) : nullptr; if (!p || !p->outer || p->outer == o) return false;
        o = p->outer; if (isA(o, G.IO)) if (UObject* h = light(o)) if (asked(h)) return true;
    }
    return false;
}
// Whoever asks for an outline keeps a list of what it has outlined. A thing that is not in there any more was forgotten.
static bool forgotten(UObject* who, UObject* o) {
    if (const FProperty* p = prop(who->cls, "HighlightedObjects")) { auto& l = p->at<TArr<UObject*>>(who); for (i32 i = 0; i < l.num; i++) if (l[i] == o) return false; return true; }
    if (const FProperty* p = prop(who->cls, "HoveredObject")) return p->at<UObject*>(who) != o;      // the workbench
    return false;
}
static void tell(const Obj& r, const char* why) { if (g_told++ < 20) logf("put out the outline of %s: %s", r.ci->name.c_str(), why); }
static void check(Obj& r) {
    UObject* h = light(r.o); if (!h) return; auto& a = askers(h); bool dead = false;
    for (i32 i = a.num; i-- > 0;) {
        UObject* x = a[i]; if (x && alive(x)) { if (forgotten(x, r.o)) { tell(r, "nobody looks at it"); Call c(h, "SetObjectHighlighted"); c.set("requester", x); c.setBool("highlighted", false); c.run(); return; } }
        else { memmove(a.data + i, a.data + i + 1, size_t(a.num - i - 1) * sizeof(UObject*)); a.num--; dead = true; }
    }
    if (!dead && !lit(h)) { if (!g_keep.empty()) g_keep.erase(r.g); return; }
    if (asked(h) || g_keep.count(r.g) || litByWhatItHangsOn(r.o)) return;
    tell(r, dead ? "whoever looked at it is gone" : "it belongs to nothing that is looked at"); Call c(h, "UpdateHighlight"); c.setBool("silent", false); c.setBool("propagate", true); c.run(); if (lit(h)) g_keep.insert(r.g);
}
void taken(UObject* o) { if (UObject* h = light(o)) { Call c(h, "SetOverlay"); c.setBool("persistent", false); c.set("Duration", -1.f); c.run(); } }      // as the game does it for the player who takes it
void tick() {
    const auto& l = objects::all(); const size_t n = l.size(); if (!n) return;
    for (size_t step = std::min(n, std::max<size_t>(8, size_t(double(n) * std::min(S.dt, 0.1) * 2) + 1)); step-- > 0;) { if (g_cursor >= l.size()) g_cursor = 0; Obj& r = *l[g_cursor++]; if (objects::valid(r)) check(r); }
}
void reset() { g_keep.clear(); g_cursor = 0; g_told = 0; }
}
