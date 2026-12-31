// Development aid of the progress module, reached from Lua with package.loadlib(DLL, "coop_progress")(what, ...).
//   trace <pattern,pattern,...>   log every call of the UFunctions whose path contains one of the patterns ("!x" = leave out)
//   traceoff                      stop that (also removes all other hooks, so only use it without a session)
//   get <subsystem number or object path or class path (its first instance)> <property>   exported value;   time   ticks of the game clock, paused, flow state
//   set <like get> <property> <value as Unreal writes it>
//   call <subsystem number or object path or class path (its first instance)> <function> [name=value ...]   values as Unreal writes them; gives back what comes out
//   counts                        how often each traced function was called since the last "counts"
#include "progress_int.h"
#include "lua_bridge.h"
#include <algorithm>
#include <map>

namespace coop::progress {
struct Tr { std::string nm; int n = 0, total = 0; };
static std::unordered_map<UFunction*, Tr> g_tr; static int g_max = 12; static int g_depth = 0;
static void trPre(HookCall& c) {
    auto it = g_tr.find(c.fn); if (it == g_tr.end()) return; Tr& t = it->second; t.n++; t.total++;
    if (t.n <= g_max) {
        std::string a; for (FField* f = c.fn->childProps; f && a.size() < 300; f = f->next) { auto* p = static_cast<FProperty*>(f); if (!(p->pflags & CPF_Parm)) continue;
            u8* v = c.parms + p->offset; char b[80]; switch (ptype(p)) {
            case PT::Bool: a += *v ? " true" : " false"; break; case PT::I32: snprintf(b, sizeof b, " %d", *reinterpret_cast<i32*>(v)); a += b; break; case PT::F32: snprintf(b, sizeof b, " %.3f", *reinterpret_cast<float*>(v)); a += b; break;
            case PT::F64: snprintf(b, sizeof b, " %.3f", *reinterpret_cast<double*>(v)); a += b; break; case PT::Name: a += " " + str(*reinterpret_cast<FName*>(v)); break; case PT::Enum: case PT::U8: snprintf(b, sizeof b, " e%d", *v); a += b; break;
            case PT::Object: a += " " + objName(*reinterpret_cast<UObject**>(v)); break;
            case PT::Array: snprintf(b, sizeof b, " [%d]", reinterpret_cast<RawArray*>(v)->num); a += b; break; case PT::Str: a += " \"" + utf8(*reinterpret_cast<RawArray*>(v)).substr(0, 60) + "\""; break;
            case PT::Struct: { std::string sn = objName(p->strct); if (sn == "Guid") { auto& g = *reinterpret_cast<FGuid*>(v); snprintf(b, sizeof b, " %08X%08X%08X%08X", g.a, g.b, g.c, g.d); a += b; } else if (sn == "GameplayTag") a += " #" + str(*reinterpret_cast<FName*>(v));
                else if (sn == "GameplayTagContainer") { auto& t = *reinterpret_cast<TArr<FName>*>(v); a += " {"; for (i32 i = 0; i < t.num && i < 6; i++) a += str(t[i]) + ","; a += "}"; } else if (sn == "LucidTimerId") { snprintf(b, sizeof b, " t%d", *reinterpret_cast<i32*>(v)); a += b; } else a += " (" + sn + ")"; break; }
            case PT::Text: { std::u16string t; exportText(p, v, t); a += " " + toU8(t.data(), std::min<size_t>(t.size(), 90)); break; }
            default: a += " ?"; } }
        logf("T%*s %s <%s>%s", g_depth * 2, "", t.nm.c_str(), objName(c.self).c_str(), a.c_str());
    }
    g_depth++;
}
static void trPost(HookCall&) { if (g_depth > 0) g_depth--; }
static std::vector<std::string> split(const std::string& s, char d) { std::vector<std::string> r; size_t p = 0; while (p <= s.size()) { size_t q = s.find(d, p); if (q == std::string::npos) q = s.size(); if (q > p) r.push_back(s.substr(p, q - p)); p = q + 1; } return r; }
static std::string trace(const std::string& pats, int max) {
    g_max = max > 0 ? max : 12; auto ps = split(pats, ','); int n = 0;
    for (i32 i = 0, e = objectCount(); i < e; i++) {
        UObject* o = byIndex(i); if (!o || !o->cls) continue; if (objName(o->cls) != "Function") continue;
        std::string p = path(o); bool yes = false, no = false; for (auto& s : ps) { if (s[0] == '!') { if (p.find(s.c_str() + 1) != std::string::npos) no = true; } else if (p.find(s) != std::string::npos) yes = true; }
        if (!yes || no) continue; auto* f = static_cast<UFunction*>(o); if (!f->func) continue;
        std::string nm = objName(o->outer) + "." + objName(o); if (!hook(f, trPre, trPost)) break; g_tr[f] = {nm}; n++;
    }
    return std::to_string(n) + " functions traced, hooks " + std::to_string(hookCount());
}
static std::string counts() { std::vector<std::pair<int, std::string>> v; for (auto& k : g_tr) if (k.second.total) { v.push_back({k.second.total, k.second.nm}); k.second.total = 0; k.second.n = 0; } std::sort(v.rbegin(), v.rend()); std::string r; for (auto& k : v) r += std::to_string(k.first) + " " + k.second + "\n"; return r; }
static std::string get(UObject* o, const std::string& pn) { FProperty* p = o ? prop(o->cls, pn) : nullptr; if (!p) return "?"; std::u16string t; exportText(p, reinterpret_cast<u8*>(o) + p->offset, t); return toU8(t.data(), t.size()); }
static std::string props(const std::string& cls) {          // saved properties of a class; the others in brackets
    auto* c = static_cast<UStruct*>(findOrLoad(cls)); std::string a, b; for (; c && objName(c) != "Object"; c = c->super) for (FField* f = c->childProps; f; f = f->next) { auto* p = static_cast<FProperty*>(f); PT t = ptype(p); if (t == PT::Multicast || t == PT::Delegate) continue; std::string n = str(p->name); if (t == PT::Struct) n += ":" + objName(p->strct); (p->pflags & CPF_SaveGame ? a : b) += " " + n; }
    return a + "  [" + b + "]";
}
static UObject* someone(const std::string& w) {
    if (!w.empty() && w.size() < 3) return sub(Sub(atoi(w.c_str()))); UObject* o = find(w.c_str()); if (o && classIs(o->cls, static_cast<UStruct*>(find("/Script/CoreUObject.Class")))) o = instanceOf(static_cast<UClass*>(o), G.world); return o;
}
static std::string callFn(UObject* o, const std::string& fn, L& l) {
    if (!o) return "?object"; Call c(o, fn.c_str()); if (!c.fn) return "?function";
    for (;;) { std::string s = l.str(); if (s.empty()) break; size_t e = s.find('='); FProperty* p = c.p(s.substr(0, e)); if (!p) return "?parameter " + s; if (!importText(p, c.buf + p->offset, toU16(s.substr(e + 1)))) return "?value " + s; }
    c.run(); std::string r; for (FField* f = c.fn->childProps; f; f = f->next) { auto* p = static_cast<FProperty*>(f); if (!(p->pflags & CPF_Parm) || !(p->pflags & CPF_OutParm) || (p->pflags & CPF_ConstParm)) continue; std::u16string t; exportText(p, c.buf + p->offset, t); r += (r.empty() ? "" : " ") + str(p->name) + "=" + toU8(t.data(), t.size()); }
    return r;
}
static std::string time() {
    UObject* t = sub(STime); if (!t) return "?"; Call f(t, "GetTimeFlowState"); f.run(); Call g(static_cast<UClass*>(find("/Script/Engine.GameplayStatics"))->cdo, "IsGamePaused"); g.set("WorldContextObject", G.world); g.run();
    return std::to_string(ref<i64>(t, "CurrentGameTime")) + " " + std::to_string(int(g.retBool())) + " " + std::to_string(f.ret<u8>());
}
}
using namespace coop;
extern "C" __declspec(dllexport) int coop_progress(lua_State* s) {
    L l(s); std::string w = l.str(), r;
    if (w == "trace") { std::string p = l.str(); r = progress::trace(p, int(l.integer())); }
    else if (w == "traceoff") { unhookAll(); progress::g_tr.clear(); progress::g_depth = 0; r = "off"; }
    else if (w == "counts") r = progress::counts();
    else if (w == "get") { UObject* o = progress::someone(l.str()); r = progress::get(o, l.str()); }
    else if (w == "set") { UObject* o = progress::someone(l.str()); std::string f = l.str(); FProperty* p = o ? prop(o->cls, f) : nullptr; r = p && importText(p, reinterpret_cast<u8*>(o) + p->offset, toU16(l.str())) ? "ok" : "cannot set " + f; }
    else if (w == "call") { UObject* o = progress::someone(l.str()); std::string f = l.str(); r = progress::callFn(o, f, l); }
    else if (w == "advance") { i64 iv = l.integer() * 10000000; float d = float(l.number()); Call c(progress::sub(progress::STime), "AdvanceGameTime"); c.set("interval", iv); c.set("Duration", d); c.run(); }
    else if (w == "props") r = progress::props(l.str());
    else if (w == "quests") r = progress::questReport(l.str());
    else if (w == "time") r = progress::time();
    else if (w == "mark") { logf("---- %s", l.str().c_str()); }
    l.push(std::string_view(r)); return 1;
}
