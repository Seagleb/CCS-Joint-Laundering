#include "hooks.h"
#include <utility>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

namespace ue {
struct OutRec { FProperty* p; u8* addr; OutRec* next; };
struct FFrame { void** vt; u8 flags[8]; UFunction* node; UObject* object; u8* code; u8* locals; FProperty* mrp; u8* mrAddr; u8* mrCont; u8 flow[0x30]; FFrame* prev; OutRec* outs; };
using Native = void (*)(UObject*, FFrame*, void*);

constexpr int MAXH = 1536;
struct Slot { UFunction* fn = nullptr; i32 idx = 0, serial = 0; Native orig = nullptr; HookFn pre = nullptr, post = nullptr; void* user = nullptr; bool through = false, iface = false; };
static Slot g_slot[MAXH]; static int g_n = 0;
static std::unordered_map<UFunction*, int> g_at;
static void (*pStep)(FFrame*, UObject*, void*);

static void giveOuts(UFunction* fn, FFrame* st) {                                    // ProcessEvent works on a copy of the parameters, out values go straight to the caller's memory
    if (!(fn->funcFlags & 0x400000)) return; int n = 0; for (OutRec* r = st->outs; r && n < 24; r = r->next, n++) {
        bool own = false; for (FField* f = fn->childProps; f; f = f->next) if (f == r->p) own = true; if (!own) return;
        if ((r->p->pflags & CPF_OutParm) && !(r->p->pflags & (CPF_ReturnParm | CPF_ConstParm))) copyValue(r->p, r->addr, st->locals + r->p->offset); }
}
static void dispatch(int i, UObject* ctx, FFrame* st, void* result) {
    Slot& s = g_slot[i];
    if (!s.pre && !s.post) { s.orig(ctx, st, result); return; }
    if (s.through) { s.through = false; s.orig(ctx, st, result); return; }          // our own call of the original
    if (s.iface) {                                                                   // of an interface: ctx points into the object. Only calls of the object itself are known to belong to st->object
        auto at = reinterpret_cast<u8*>(ctx), o = reinterpret_cast<u8*>(st->object); if (at < o || at >= o + st->object->cls->size) { s.orig(ctx, st, result); return; }
        if (st->node == s.fn) { HookCall c{st->object, s.fn, st->locals}; c.user = s.user; c.result = result; if (s.pre) s.pre(c); if (!c.block) { s.orig(ctx, st, result); if (s.post) s.post(c); } return; }
        ctx = st->object;
    }
    if (st->node == s.fn) {                                                          // via ProcessEvent: the parameter block is ready
        HookCall c{ctx, s.fn, st->locals}; c.user = s.user; c.result = result;
        if (s.pre) s.pre(c);
        if (!c.block) { s.orig(ctx, st, result); if (s.post) s.post(c); } else giveOuts(s.fn, st);
        return;
    }
    // Called from blueprint bytecode: evaluate the arguments ourselves, then run the original through ProcessEvent.
    UFunction* fn = s.fn; alignas(16) u8 local[1024]; u8* buf = fn->size <= i32(sizeof local) ? local : static_cast<u8*>(::malloc(fn->size)); memset(buf, 0, fn->size);
    struct Out { FProperty* p; u8* addr; }; Out outs[24]; int nOut = 0;
    for (FField* f = fn->childProps; f; f = f->next) { auto* p = static_cast<FProperty*>(f); if ((p->pflags & CPF_Parm) && !(p->pflags & CPF_ZeroCtor)) initValue(p, buf + p->offset); }
    for (FField* f = fn->childProps; f && *st->code != 0x16; f = f->next) {          // EX_EndFunctionParms
        auto* p = static_cast<FProperty*>(f); if (!(p->pflags & CPF_Parm) || (p->pflags & CPF_ReturnParm)) continue;
        st->mrAddr = nullptr; st->mrCont = nullptr; st->mrp = nullptr;
        pStep(st, st->object, buf + p->offset);
        if ((p->pflags & CPF_OutParm) && !(p->pflags & CPF_ConstParm) && st->mrAddr && nOut < 24) outs[nOut++] = {p, st->mrAddr};
    }
    st->code++;
    HookCall c{ctx, fn, buf}; c.user = s.user;
    if (s.pre) s.pre(c);
    if (!c.block) { s.through = true; processEvent(ctx, fn, buf); s.through = false; if (s.post) s.post(c); }
    for (int k = 0; k < nOut; k++) if (outs[k].addr != buf + outs[k].p->offset) copyValue(outs[k].p, outs[k].addr, buf + outs[k].p->offset);
    if (result && fn->retOffset != 0xFFFF) for (FField* f = fn->childProps; f; f = f->next) { auto* p = static_cast<FProperty*>(f); if (p->pflags & CPF_ReturnParm) {
        if (ptype(p) == PT::Bool) *static_cast<bool*>(result) = buf[p->offset] != 0; else copyValue(p, result, buf + p->offset); } }
    for (FField* f = fn->childProps; f; f = f->next) { auto* p = static_cast<FProperty*>(f); if ((p->pflags & CPF_Parm) && !(p->pflags & CPF_NoDtor)) destroyValue(p, buf + p->offset); }
    if (buf != local) ::free(buf);
}
template <int N> static void thunk(UObject* c, FFrame* s, void* r) { dispatch(N, c, s, r); }
template <int... I> static constexpr auto table(std::integer_sequence<int, I...>) { struct T { Native f[sizeof...(I)]; }; return T{{&thunk<I>...}}; }
static constexpr auto g_thunks = table(std::make_integer_sequence<int, MAXH>{});

bool hook(UFunction* fn, HookFn pre, HookFn post, void* user) {
    if (!fn) return false;
    if (!pStep) { pStep = reinterpret_cast<decltype(pStep)>(GetProcAddress(GetModuleHandleW(L"UE4SS.dll"), "?Step@FFrame@Unreal@RC@@QEAAXPEAVUObject@23@PEAX@Z")); if (!pStep) { logf("no FFrame::Step"); return false; } }
    auto it = g_at.find(fn); int i;
    if (it != g_at.end() && g_slot[it->second].serial == serialOf(fn)) i = it->second;
    else {
        for (i = 0; i < g_n && g_slot[i].fn; i++) {}
        if (i == MAXH) { logf("too many hooks"); return false; }
        if (i == g_n) g_n++;
        Slot& s = g_slot[i]; s = {}; s.fn = fn; s.idx = fn->index; s.serial = ensureSerial(fn); s.orig = reinterpret_cast<Native>(fn->func); s.iface = static_cast<UClass*>(fn->outer)->classFlags & 0x4000; g_at[fn] = i;      // CLASS_Interface
        fn->func = reinterpret_cast<NativeFunc>(g_thunks.f[i]);
    }
    Slot& s = g_slot[i]; s.pre = pre; s.post = post; s.user = user; s.through = false; return true;
}
bool hook(const char* cls, const char* fname, HookFn pre, HookFn post, void* user) {
    UObject* c = find(cls); UFunction* f = c ? func(static_cast<UStruct*>(c), fname) : nullptr;
    if (!f) { logf("hook: %s.%s not found", cls, fname); return false; }
    return hook(f, pre, post, user);
}
bool isHooked(UFunction* fn) { auto it = g_at.find(fn); return it != g_at.end() && g_slot[it->second].serial == serialOf(fn) && (g_slot[it->second].pre || g_slot[it->second].post); }
void unhookAll() {
    for (int i = 0; i < g_n; i++) { Slot& s = g_slot[i]; if (s.fn && alive(s.fn, s.idx) && serialOf(s.fn) == s.serial && s.fn->func == reinterpret_cast<NativeFunc>(g_thunks.f[i])) s.fn->func = reinterpret_cast<NativeFunc>(s.orig); s = {}; }
    g_n = 0; g_at.clear();
}
void pruneHooks() { for (int i = 0; i < g_n; i++) { Slot& s = g_slot[i]; if (s.fn && !(alive(s.fn, s.idx) && serialOf(s.fn) == s.serial)) { g_at.erase(s.fn); s = {}; } } }
std::string hookList() {                                                        // tests: b before, a after, d also caught when Blueprint code calls it, n native
    std::string r; for (int i = 0; i < g_n; i++) { Slot& s = g_slot[i]; if (!s.fn || !alive(s.fn, s.idx) || serialOf(s.fn) != s.serial) continue; r += s.pre ? 'b' : '-'; r += s.post ? 'a' : '-'; r += !s.fn->script.num ? 'n' : s.fn->funcFlags & FUNC_Native ? 'd' : '-'; r += ' ' + path(s.fn) + '\n'; } return r;
}
int hookCount() { int n = 0; for (int i = 0; i < g_n; i++) if (g_slot[i].fn) n++; return n; }

static std::unordered_map<UFunction*, HookFn> g_sinks;
static void sinkPre(HookCall& c) { auto* cls = static_cast<UClass*>(c.fn->outer); if (c.self == cls->cdo) { c.block = true; auto it = g_sinks.find(c.fn); if (it != g_sinks.end()) it->second(c); } }
Delegate makeSink(const char* cls, const char* fname, HookFn f) {
    Delegate d; auto* c = static_cast<UClass*>(find(cls)); UFunction* fn = c ? func(c, fname) : nullptr;
    if (!fn || !c->cdo) { logf("sink: %s.%s not found", cls, fname); return d; }
    g_sinks[fn] = f; hook(fn, sinkPre);
    i32 ser = ensureSerial(c->cdo);
    d.idx = c->cdo->index; d.serial = ser; d.fn = name(fname); return d;
}
}
