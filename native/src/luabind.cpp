// Everything the Lua side of the mod can call.
#include "guest.h"
#include "avatar.h"
#include "figure.h"
#include "marks.h"
#include "session.h"
#include "objects.h"
#include "players.h"
#include "net.h"
#include "loadworld.h"
#include "ui.h"
#include "lua_bridge.h"
#include <algorithm>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
using namespace ue; using namespace coop;
#define API extern "C" __declspec(dllexport) int

API coop_init(lua_State* s) {
    std::string e; if (!luaInit(e)) { logf("%s", e.c_str()); return 0; }
    L l(s); bool ok = init(e); logf("Joint Laundering " CCS_VERSION "%s%s, game build %08x%s", ok ? "" : " could not start: ", e.c_str(), gameBuild(), gameBuild() == TESTED_BUILD ? "" : " (not the one the mod was made with)"); l.pushBool(ok); l.push(std::string_view(e)); return 2;
}
API coop_tick(lua_State* s) {                                                  // once per frame on the game thread
    static double last = 0; double t = now_ms(); double dt = last ? std::min(0.25, (t - last) / 1000) : 0.016; last = t; if (ready()) tick(dt); (void)s; return 0;
}
API coop_host(lua_State* s) {                                                  // (steam, tcp, port, password) -> ok, error
    L l(s); bool st = l.boolean(), tc = l.boolean(); int port = int(l.integer()); std::string pw = l.str(), e; bool ok = hostStart(st, tc, u16(port ? port : PORT), pw, e); l.pushBool(ok); l.push(std::string_view(e)); return 2;
}
API coop_join(lua_State* s) {                                                  // (address, port, password) -> ok, error
    L l(s); std::string h = l.str(); int port = int(l.integer()); std::string pw = l.str(), e; bool ok = joinTcp(h, u16(port ? port : PORT), pw, e); l.pushBool(ok); l.push(std::string_view(e)); return 2;
}
// Steam. Ids travel as text. Lists come as lines with tab-separated fields.
API coop_steam(lua_State* s) { L l(s); bool ok = net::steamReady(); l.pushBool(ok); l.push(std::string_view(net::myName())); l.pushBool(ok && net::overlayEnabled()); return 3; }    // ready, my name, overlay usable
API coop_friends(lua_State* s) {                                               // online friends: id, state (hosting | game | online), name
    L l(s); std::string r; static const char* T[] = {"online", "game", "hosting"}; for (auto& f : net::friends()) { std::string n = f.name; for (char& c : n) if (c == '\t' || c == '\n') c = ' '; r += std::to_string(f.id) + "\t" + T[f.state] + "\t" + n + "\n"; } l.push(std::string_view(r)); return 1;
}
API coop_join_steam(lua_State* s) {                                            // (friend's id or a whole connect string, password) -> ok, error
    L l(s); std::string w = l.str(), pw = l.str(), e; bool ok = false;
    if (w.rfind("+ccscoop", 0) == 0) ok = joinConnect(w, pw, e);
    else { u64 id = strtoull(w.c_str(), nullptr, 10); std::string c; for (auto& f : net::friends()) if (f.id == id) c = f.connect; if (!id) e = "Choose a friend first"; else ok = joinConnect(c.empty() ? "+ccscoop " + std::to_string(id) : c, pw, e); }
    l.pushBool(ok); l.push(std::string_view(e)); return 2;
}
API coop_invite(lua_State* s) {                                                // (friend's id), or without an id Steam's own invite window -> ok
    L l(s); std::string w = l.str(), c = connectString(true); u64 id = strtoull(w.c_str(), nullptr, 10); l.pushBool(!c.empty() && (id ? net::invite(id, c) : net::overlayEnabled() && net::openInvite(c))); return 1;
}
API coop_players(lua_State* s) {                                               // id, phase, ping in ms (-1 unknown), name; the first line is always the host
    L l(s); std::string r; static const char* P[] = {"idle", "connecting", "syncing", "loading", "live"}; std::vector<int> ids; for (auto& k : names) ids.push_back(k.first); std::sort(ids.begin(), ids.end());
    for (int id : ids) { Peer* p = S.host() ? peer(u8(id)) : id == 0 && !S.peers.empty() ? &S.peers[0] : nullptr; bool self = id == S.me; std::string n = names[id].name; for (char& c : n) if (c == '\t' || c == '\n') c = ' ';
        r += std::to_string(id) + "\t" + (self ? "me" : S.host() && p ? P[int(p->st)] : "live") + "\t" + std::to_string(p && p->rtt > 0 ? int(p->rtt * 1000) : -1) + "\t" + n + "\n"; }
    l.push(std::string_view(r)); return 1;
}
API coop_kick(lua_State* s) { L l(s); kick(u8(l.integer())); return 0; }
API coop_option(lua_State* s) { L l(s); std::string k = l.str(); if (k == "anyone") S.allowAnyone = l.boolean(); return 0; }       // "anyone": people who are not Steam friends may join, too
API coop_at_menu(lua_State* s) { L l(s); l.pushBool(loadworld::atMenu()); return 1; }
API coop_leave(lua_State* s) { L l(s); std::string w = l.str(); leave(w.empty() ? "You left the session" : w); return 0; }
API coop_status(lua_State* s) {                                                // role, phase, status text, number of players, in game
    L l(s); static const char* R[] = {"none", "host", "client"}; static const char* P[] = {"idle", "connecting", "syncing", "loading", "live"};
    l.push(std::string_view(R[int(S.role)])); l.push(std::string_view(P[int(S.phase)])); l.push(std::string_view(S.status)); l.push(int64_t(names.size())); l.pushBool(S.inGame); return 5;
}
API coop_notice(lua_State* s) { L l(s); std::string t; if (takeNotice(t)) l.push(std::string_view(t)); else l.pushNil(); return 1; }
API coop_unload(lua_State*) { if (S.role != Role::None) leave("reloading"); guest::shutdown(); ui::shutdown(); unhookAll(); return 0; }

API coop_debug(lua_State* s) {                                                 // development: (what, ...) -> text
    L l(s); std::string w = l.str(), r; char b[600];
    if (w == "stats") {
        auto& t = objects::stats; snprintf(b, sizeof b, "me=%d objects=%d bank=%d moving=%d held=%d puppets=%d sentState=%d sentMove=%d spawns=%d despawns=%d rejects=%d ms=%.2f hooks=%d", S.me, t.objects, t.bank, t.moving, t.held, t.puppets, t.sentState, t.sentMove, t.spawns, t.despawns, t.rejects, t.msTick, hookCount()); r = b;
        for (auto& p : S.peers) { snprintf(b, sizeof b, "\npeer %d %s phase=%d rtt=%.0fms pending=%zu", p.id, p.name.c_str(), int(p.st), p.rtt * 1000, net::pending(p.conn)); r += b; }
    } else if (w == "hash") { snprintf(b, sizeof b, "%016llx", (unsigned long long)objects::worldHash(nullptr)); r = b; }
    else if (w == "table") { objects::worldHash(&r); }
    else if (w == "partial") r = objects::debugPartial();
    else if (w == "props") r = objects::debugProps(reinterpret_cast<UObject*>(l.integer()));
    else if (w == "avatars") r = avatar::debug();
    else if (w == "clothspeed") r = figure::speed();
    else if (w == "figure") { std::string d = l.str(), e; if (!d.empty()) r = figure::load(d, e) ? "" : e + "\n"; r += figure::debug(); }      // (folder) loads another model; figures that are already there keep the old one
    else if (w == "show") r = avatar::show(l.str());
    else if (w == "obj") r = objects::debug(reinterpret_cast<UObject*>(l.integer()));
    else if (w == "ui") { std::string c = l.str(); r = ui::debug(c, l.str()); }
    else if (w == "marks") r = marks::debug();
    else if (w == "hooks") r = hookList();
    else if (w == "bank") r = objects::debugBank();
    else if (w == "state") { std::string h = l.str(); unsigned a[4] = {}; sscanf(h.c_str(), "%8x%8x%8x%8x", a, a + 1, a + 2, a + 3); FGuid g; g.a = a[0]; g.b = a[1]; g.c = a[2]; g.d = a[3]; r = objects::debugState(g); }
    else if (w == "net") r = traffic(l.isBool() && l.boolean());
    else if (w == "path") { UObject* o = findOrLoad(l.str()); r = o ? path(o) : "not found"; }
    l.push(std::string_view(r)); return 1;
}
