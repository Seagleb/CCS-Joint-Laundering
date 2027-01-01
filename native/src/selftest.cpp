// Development checks, callable from Lua as coop_selftest(name).
#include "world.h"
#include "lua_bridge.h"
#include "hooks.h"
#include "net.h"
#include "objects.h"
#include <chrono>
using namespace ue;
static double now() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

static std::string roundtrip() {
    refreshWorld(); if (!G.ok()) return "no world";
    auto& list = objectsList(); std::string out; char b[600];
    double tS = 0, tW = 0, tR = 0, tH = 0; size_t bytes = 0; int bad = 0, n = 0; std::unordered_map<std::string, std::pair<int, size_t>> per;
    for (i32 i = 0; i < list.num; i++) {
        UObject* o = list[i]; if (!alive(o)) continue; n++;
        double t0 = now(); Call c(o, "SerializeState"); c.run(); void* st = c.ptr("State"); double t1 = now();
        Writer w; w.strct(G.State, st); double t2 = now();
        u64 h1 = deepHashStruct(G.State, st); double t3 = now();
        std::vector<u8> tmp(G.State->size); initStruct(G.State, tmp.data()); double t4 = now();
        Reader r(w.b.data(), w.b.size()); r.strct(G.State, tmp.data()); double t5 = now();
        u64 h2 = deepHashStruct(G.State, tmp.data()); Writer w2; w2.strct(G.State, tmp.data());
        bool good = !r.bad && r.left() == 0 && h1 == h2 && w2.b.size() == w.b.size();
        if (!good && bad++ < 5) { snprintf(b, sizeof b, "MISMATCH %s bad=%d left=%d h=%d size %d/%d\n", objName(o->cls).c_str(), r.bad, int(r.left()), h1 == h2, int(w.b.size()), int(w2.b.size())); out += b; }
        destroyStruct(G.State, tmp.data());
        tS += t1 - t0; tW += t2 - t1; tH += t3 - t2; tR += t5 - t4; bytes += w.b.size();
        auto& e = per[objName(o->cls)]; e.first++; e.second += w.b.size();
    }
    snprintf(b, sizeof b, "%d objects, %d mismatches, %zu bytes; per object us: SerializeState %.1f, write %.1f, hash %.1f, read %.1f\n", n, bad, bytes, tS * 1000 / n, tW * 1000 / n, tH * 1000 / n, tR * 1000 / n); out += b;
    for (auto& k : per) { snprintf(b, sizeof b, "  %-40s x%-4d %zu bytes each\n", k.first.c_str(), k.second.first, k.second.second / k.second.first); out += b; }
    return out;
}
static std::string bankTest() {
    refreshWorld(); if (!G.ok()) return "no world"; std::string out; char b[400];
    for (const char* m : {"SerializedStates", "StoredStates", "ReserveStates"}) {
        FProperty* p = prop(G.bank->cls, m); u8* map = reinterpret_cast<u8*>(G.bank) + p->offset; int n = setCount(map); size_t bytes = 0; int found = 0;
        double t0 = now(); eachSetSlot(map, p->mapLayout[3], [&](u8* e, i32) { Writer w; w.strct(G.State, e + p->mapLayout[0]); bytes += w.b.size(); });
        double t1 = now(); u64 h = 0; eachSetSlot(map, p->mapLayout[3], [&](u8* e, i32) { h += deepHashStruct(G.State, e + p->mapLayout[0]); });
        double t2 = now(); eachSetSlot(map, p->mapLayout[3], [&](u8* e, i32) { if (mapFind(map, p, e) == e + p->mapLayout[0]) found++; }); double t3 = now();
        Writer all; all.value(p, map); double t4 = now();
        std::vector<u8> copy(0x50); memset(copy.data(), 0, 0x50); Reader r(all.b.data(), all.b.size()); r.value(p, copy.data()); double t5 = now();
        int found2 = 0; eachSetSlot(map, p->mapLayout[3], [&](u8* e, i32) { if (mapFind(copy.data(), p, e)) found2++; });
        bool same = identical(p, map, copy.data()), h2 = deepHash(p, map) == deepHash(p, copy.data());
        snprintf(b, sizeof b, "%s: %d states, %zu bytes separately, write %.2f ms, hash %.2f ms, found by key %d in %.2f ms; whole map %zu bytes in %.2f ms, read %.2f ms, bad=%d, found in copy %d, engine says identical=%d, hash equal=%d\n",
            m, n, bytes, t1 - t0, t2 - t1, found, t3 - t2, all.b.size(), t4 - t3, t5 - t4, r.bad, found2, same, h2); out += b;
        clearSet(copy.data(), p->a, p->c, p->mapLayout + 1, p->mapLayout[0]);
    }
    return out;
}
static std::string dumpObj(UObject* o) {
    std::string out; char b[400]; Call c(o, "SerializeState"); c.run(); u8* st = static_cast<u8*>(c.ptr("State"));
    auto& data = *reinterpret_cast<TArr<FInstancedStruct>*>(st + 0x40);
    out = objName(o) + " guid ok=" + (objByGuid(guidOf(o)) == o ? "yes" : "NO") + "\n";
    for (i32 i = 0; i < data.num; i++) {
        snprintf(b, sizeof b, " [%d] %s\n", i, objName(data[i].type).c_str()); out += b;
        for (FField* f = data[i].type->childProps; f; f = f->next) { FProperty* p = static_cast<FProperty*>(f); std::u16string t; exportText(p, data[i].mem + p->offset, t); std::string s = toU8(t.data(), t.size()); out += "    " + str(p->name) + " = " + s.substr(0, 1500) + "\n"; }
        if (objName(data[i].type) == "InteractiveObjectData_Generic") {
            auto& a = *reinterpret_cast<RawArray*>(data[i].mem); std::string h;
            for (i32 k = 0; k < a.num && k < 900; k++) { u8 ch = a.data[k]; if (ch >= 32 && ch < 127) h += char(ch); else { snprintf(b, sizeof b, "\\%02x", ch); h += b; } } out += "    raw: " + h + "\n";
        }
    }
    return out;
}
static std::string halve(UObject* o, double frac, bool notify) {     // apply the same state with only part of the inner items
    refreshWorld(); Call c(o, "SerializeState"); c.run(); u8* st = static_cast<u8*>(c.ptr("State")); auto& data = *reinterpret_cast<TArr<FInstancedStruct>*>(st + 0x40); char b[200]; int had = -1, now_ = -1;
    static std::unordered_map<UObject*, std::vector<u8>> orig;
    if (frac < 0) { auto& v = orig[o]; if (v.empty()) return "nothing stored"; Reader r(v.data(), v.size()); r.strct(G.State, st); }
    else { Writer w; w.strct(G.State, st); orig[o] = w.b; }
    for (i32 i = 0; i < data.num; i++) if (objName(data[i].type) == "InteractiveObjectData_Composition") { auto& a = *reinterpret_cast<TArr<FGuid>*>(data[i].mem); had = a.num; if (frac >= 0) a.num = i32(a.num * frac); now_ = a.num; }
    Call a(o, "OverrideData"); a.setCopy("Data", st + 0x40); a.setBool("notify", notify); double t0 = now(); a.run(); double t1 = now();
    snprintf(b, sizeof b, "inner %d -> %d, OverrideData took %.2f ms", had, now_, t1 - t0); return b;
}
static std::string clone(UObject* o, double x, double y, double z) { // new object with a new id from the state of another one
    refreshWorld(); Call c(o, "SerializeState"); c.run(); u8* st = static_cast<u8*>(c.ptr("State")); FGuid g{u32(now() * 1000), 0xC00B, 77, 5}; *reinterpret_cast<FGuid*>(st) = g;
    Call p(G.pool, "GetObjectFromState"); p.setCopy("State", st); p.set("Location", FVector{x, y, z}); p.set("Rotation", FRotator{0, 0, 0}); double t0 = now(); p.run(); double t1 = now(); UObject* r = p.ret<UObject*>();
    char b[300]; snprintf(b, sizeof b, "clone=%s in %.2f ms, found by guid=%d", objName(r).c_str(), t1 - t0, objByGuid(g) == r); return b;
}
static std::string g_trace; static int g_traceN = 0;
static std::string argText(const HookCall& c, bool ret) {
    std::string r; for (FField* f = c.fn->childProps; f; f = f->next) { auto* p = static_cast<FProperty*>(f); if (!(p->pflags & CPF_Parm) || bool(p->pflags & CPF_ReturnParm) != ret) continue;
        std::u16string t; exportText(p, c.parms + p->offset, t); std::string v = toU8(t.data(), t.size()); size_t q = v.find("PersistentLevel."); if (q != std::string::npos) v = v.substr(q + 16); r += (r.empty() ? "" : ", ") + str(p->name) + "=" + v.substr(0, 160); }
    return r;
}
static void tracePre(HookCall& c) { if (g_traceN++ < 3000) g_trace += objName(c.self) + "." + str(c.fn->name) + "(" + argText(c, false) + ")\n"; }
static void tracePost(HookCall& c) { if (g_traceN < 3000 && c.fn->retOffset != 0xFFFF) g_trace += "    -> " + argText(c, true) + "\n"; }
extern "C" __declspec(dllexport) int coop_trace(lua_State* s) {          // coop_trace(class path, function) | coop_trace() returns and clears the log | coop_trace("off")
    L l(s); std::string c = l.str(), f = l.str();
    if (c == "off") { unhookAll(); l.push(std::string_view("off")); return 1; }
    if (c.empty()) { l.push(std::string_view(g_trace)); g_trace.clear(); g_traceN = 0; return 1; }
    UObject* k = findOrLoad(c); UFunction* fn = k ? func(static_cast<UStruct*>(k), f) : nullptr; bool ok = fn && hook(fn, tracePre, tracePost); l.push(std::string_view(ok ? "tracing" : "not found")); return 1;
}
// Steam transport inside one process: listen, connect to our own Steam id, exchange data. Call with "start", then "step" until it says done.
static std::string steamLoop(const std::string& cmd) {
    static uint32_t a = 0, b = 0; static size_t got = 0, small = 0, unrel = 0, total = 0; static double t0 = 0, tOpen = 0; static bool sent = false, bad = false; static std::string log; char x[300]; std::string e;
    if (cmd == "start") { a = b = 0; got = small = unrel = total = 0; sent = bad = false; log.clear(); t0 = now(); bool l = net::listenSteam(e); if (!l) return "listen failed: " + e; a = net::connectSteam(net::mySteamId(), e); snprintf(x, sizeof x, "me=%llu listen=%d connect=%u %s", (unsigned long long)net::mySteamId(), l, a, e.c_str()); return x; }
    if (cmd == "stop") { net::stop(); return "stopped"; }
    std::vector<NetEvent> ev; net::poll(ev);
    for (auto& v : ev) {
        if (v.type == NetEvent::Open) { if (v.conn != a) b = v.conn; snprintf(x, sizeof x, "open %u (%s) after %.0f ms\n", v.conn, v.text.c_str(), now() - t0); log += x; if (!tOpen) tOpen = now(); }
        else if (v.type == NetEvent::Closed) { snprintf(x, sizeof x, "closed %u: %s\n", v.conn, v.text.c_str()); log += x; }
        else { if (v.data.size() < 4) { bad = true; continue; } uint8_t k = v.data[0]; if (k == 1) small++; else if (k == 2) unrel++; else { got++; total += v.data.size(); for (size_t i = 1; i < v.data.size(); i += 997) if (v.data[i] != uint8_t(i * 7 + v.data[1] * 0 + 3) && i != 1) bad = true; } }
    }
    if (a && b && !sent) {
        sent = true; std::vector<uint8_t> big(net::MAX_MSG); for (size_t i = 0; i < big.size(); i++) big[i] = uint8_t(i * 7 + 3); big[0] = 3; tOpen = now();
        int ok = 0; for (int i = 0; i < 20; i++) ok += net::send(a, big.data(), big.size(), true); uint8_t s1[8] = {1}, s2[8] = {2}; for (int i = 0; i < 50; i++) { ok += net::send(b, s1, 8, true); ok += net::send(a, s2, 8, false); } snprintf(x, sizeof x, "accepted sends: %d of 120, pending %zu bytes, steam id on the host side %llu\n", ok, net::pending(a), (unsigned long long)net::steamIdOf(b)); log += x;
    }
    if (sent && got == 20 && small == 50) { snprintf(x, sizeof x, "done: 20 big (%zu bytes) and 50 small reliable, %zu of 50 unreliable, content ok=%d, %.0f ms, ping %d ms\n", total, unrel, !bad, now() - tOpen, net::pingMs(a)); log += x; }
    std::string r = std::move(log); log.clear(); return r;
}
extern "C" __declspec(dllexport) int coop_selftest(lua_State* s) {
    L l(s); std::string w = l.str(), r;
    if (w == "roundtrip") r = roundtrip(); else if (w == "bank") r = bankTest(); else if (w == "dump") r = dumpObj(reinterpret_cast<UObject*>(l.integer())); 
    else if (w == "part") { auto* o = reinterpret_cast<UObject*>(l.integer()); double f = l.number(); r = halve(o, f, l.boolean()); }
    else if (w == "clone") { auto* o = reinterpret_cast<UObject*>(l.integer()); double x = l.number(), y = l.number(), z = l.number(); r = clone(o, x, y, z); }
    else if (w == "steam") r = steamLoop(l.str());
    else if (w == "steamip") { net::devIp(uint16_t(l.integer())); r = net::steamReady() ? "ok" : "no steam"; }
    else if (w == "connect") r = coop::connectString(true);
    else if (w == "ask") r = net::askMyself();
    else if (w == "lag") { int a = int(l.integer()), b = int(l.integer()), c = int(l.integer()); net::simulate(a, b, c); r = "ok"; }
    else if (w == "claim" || w == "release") {                                  // as if the local player took it / let it go
        auto* o = reinterpret_cast<UObject*>(l.integer()); bool held = l.boolean(); if (auto* e = coop::objects::adopt(o)) { if (w == "claim") coop::objects::claimLocal(*e, held); else coop::objects::releaseLocal(*e); r = "ok"; } else r = "no record";
    }
    else r = "?";
    l.push(std::string_view(r)); return 1;
}
