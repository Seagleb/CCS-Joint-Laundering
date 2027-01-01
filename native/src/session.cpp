#include "guest.h"
#include "marks.h"
#include "outline.h"
#include "session.h"
#include "net.h"
#include "objects.h"
#include "players.h"
#include "policy.h"
#include "progress.h"
#include "loadworld.h"
#include "ui.h"
#include <deque>
#include <cstdio>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

namespace coop {
Session S; std::unordered_map<int, Known> names;
static Handler g_h[256]; static std::deque<std::string> g_notice; static std::string g_savePath; static std::vector<u8> g_saveBuf; static u64 g_saveSize = 0;
static std::string g_pendingPw, g_pendingToken;
static bool g_steamHost = false; static double g_tShown = 0, g_tOut = 0;
static std::string g_want; static double g_wantT = 0; static bool g_wantTold = false;               // a "Join game" from Steam that waits for the main menu

void on(Msg t, Handler h) { g_h[t] = h; }
void notice(const std::string& t) { logf("notice: %s", t.c_str()); g_notice.push_back(t); if (g_notice.size() > 20) g_notice.pop_front(); }
bool takeNotice(std::string& t) { if (g_notice.empty()) return false; t = g_notice.front(); g_notice.pop_front(); return true; }
bool takeSavePath(std::string& p) { if (g_savePath.empty()) return false; p = g_savePath; g_savePath.clear(); return true; }
Peer* peer(u8 id) { for (auto& p : S.peers) if (p.id == id) return &p; return nullptr; }
static Peer* byConn(u32 c) { for (auto& p : S.peers) if (p.conn == c) return &p; return nullptr; }
std::string playerName(u8 id) { auto it = names.find(id); return it != names.end() ? it->second.name : "Player " + std::to_string(id + 1); }

// ---- framing: [type | 0x80 when compressed][body]
struct Count { u64 n = 0, bytes = 0, raw = 0; }; static Count g_out[128], g_in[128]; static double g_tCount = 0;
std::string traffic(bool reset) {                                              // for tests: what went over the line since the last reset, per message type
    double t = std::max(0.001, S.now - g_tCount); char b[200]; snprintf(b, sizeof b, "seconds %.1f", t); std::string r = b;
    for (int d = 0; d < 2; d++) for (int i = 0; i < 128; i++) { Count& c = (d ? g_in : g_out)[i]; if (!c.n) continue; snprintf(b, sizeof b, "\n%s %d n=%llu bytes=%llu raw=%llu", d ? "in" : "out", i, (unsigned long long)c.n, (unsigned long long)c.bytes, (unsigned long long)c.raw); r += b; }
    if (reset) { for (auto& c : g_out) c = {}; for (auto& c : g_in) c = {}; g_tCount = S.now; } return r;
}
static std::vector<u8> encode(Msg type, const std::vector<u8>& body) {
    std::vector<u8> m; m.push_back(type);
    if (body.size() > 160 && type != M_SaveChunk) { auto z = pack(body.data(), body.size()); if (z.size() < body.size()) { m[0] |= 0x80; m.insert(m.end(), z.begin(), z.end()); } else m.insert(m.end(), body.begin(), body.end()); }
    else m.insert(m.end(), body.begin(), body.end());
    return m;
}
static void sendEncoded(Peer& to, const std::vector<u8>& m, bool reliable, size_t raw) {
    Count& c = g_out[m[0] & 0x7F]; c.n++; c.bytes += m.size(); c.raw += raw; constexpr size_t MAXP = 256 * 1024;
    if (m.size() <= MAXP) { net::send(to.conn, m.data(), m.size(), reliable); return; }
    if (!reliable) return;
    for (size_t p = 0; p < m.size(); p += MAXP) { size_t n = std::min(MAXP, m.size() - p); std::vector<u8> f; f.push_back(M_Frag); f.push_back(p + n >= m.size()); f.insert(f.end(), m.begin() + ptrdiff_t(p), m.begin() + ptrdiff_t(p + n)); net::send(to.conn, f.data(), f.size(), true); }
}
void send(Peer& to, Msg type, const std::vector<u8>& body, bool reliable) { sendEncoded(to, encode(type, body), reliable, body.size()); }
void broadcast(Msg type, const Writer& w, bool reliable, int except) {
    std::vector<u8> m; for (auto& p : S.peers) if ((S.client() || p.st == Phase::Live) && int(p.id) != except) { if (m.empty()) m = encode(type, w.b); sendEncoded(p, m, reliable, w.b.size()); }
}
static void dispatch(Peer& p, const u8* d, size_t n) {
    if (n < 1) return; u8 t = d[0];
    if (t == M_Frag) { if (n < 2 || p.frag.size() > (300u << 20)) return; p.frag.insert(p.frag.end(), d + 2, d + n); if (d[1]) { auto f = std::move(p.frag); p.frag.clear(); if (!f.empty() && (f[0] & 0x7F) != M_Frag) dispatch(p, f.data(), f.size()); } return; }
    std::vector<u8> z; const u8* b = d + 1; size_t bn = n - 1; { Count& c = g_in[t & 0x7F]; c.n++; c.bytes += n; }
    if (t & 0x80) { t &= 0x7F; if (!unpack(b, bn, z)) { logf("bad compressed message %d", t); return; } b = z.data(); bn = z.size(); }
    // Before a player is fully in the session only handshake messages count.
    bool early = t <= M_Notice; if (!early && ((S.host() && p.st != Phase::Live) || !S.live())) return;
    if (!g_h[t]) { logf("no handler for message %d", t); return; }
    Reader r(b, bn); g_h[t](p, r); if (r.bad) logf("message %d was malformed", t);                   // p may be gone now
}

// ---- save file of the running game, made for a joining player
static int g_saveState = 0;                                                    // 0 idle, 1 waiting for the game to write it, 2 ready, 3 failed
static std::vector<u8> g_hostSave; static double g_saveT = 0; static int g_saveNews = 0;
static bool readFile(const std::string& p, std::vector<u8>& o) { FILE* f = _wfopen(reinterpret_cast<const wchar_t*>(toU16(p).c_str()), L"rb"); if (!f) return false; fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET); o.resize(size_t(std::max(0L, n))); size_t r = fread(o.data(), 1, o.size(), f); fclose(f); return r == o.size() && n > 0; }
static bool writeFile(const std::string& p, const std::vector<u8>& d) { FILE* f = _wfopen(reinterpret_cast<const wchar_t*>(toU16(p).c_str()), L"wb"); if (!f) return false; size_t r = fwrite(d.data(), 1, d.size(), f); fclose(f); return r == d.size(); }
static UObject* inst(const char* cls) { return instanceOf(static_cast<UClass*>(find(cls)), nullptr); }
constexpr int HOST_SLOT = 91, CLIENT_SLOT = 90;                                // the game's own slots are 1-3
static std::string slotFile(int slot, bool full) { UObject* ss = inst("/Script/CashCleanerSim.SaveSubsystem"); Call c(ss, "FormatSaveSlot"); c.set("slotIndex", i32(slot)); c.setBool("fullPath", full); c.run(); return c.fn ? utf8(c.ret<RawArray>()) : ""; }
static void onSaved(HookCall& c) { bool ok = c.parms[0]; g_saveState = ok && readFile(slotFile(HOST_SLOT, true), g_hostSave) ? 2 : 3; std::string f = slotFile(HOST_SLOT, true); _wremove(reinterpret_cast<const wchar_t*>(toU16(f).c_str())); logf("host save written: %d, %zu bytes", g_saveState == 2, g_hostSave.size()); }
static void startHostSave() {
    g_saveState = 1; g_saveT = S.now; g_saveNews = progress::news(); UObject* ls = inst("/Script/LucidCore.LucidSaveSubsystem"); if (!ls) { g_saveState = 3; return; }
    static Delegate sink = makeSink("/Script/LucidCore.LucidSaveSubsystem", "OnSaveResponded", onSaved); FName tag = name("Save.Group.Gameplay"); const double t = now_ms();
    objects::beforeSave(); { Call g(ls, "GetSaveStates"); g.set("Group", tag); g.setBool("recollect", true); g.run(); } objects::afterSave();      // PopulateSaveData alone hands out what was collected for the last save of the game: an old world, in a new game none at all
    logf("world collected in %.0f ms", now_ms() - t);
    Call p(ls, "PopulateSaveData"); p.set("saveDataClass", find("/Script/CashCleanerSim.CustomSaveData")); struct Tags { TArr<FName> a, b; } tags; tags.a = {&tag, 1, 1}; p.setCopy("Groups", &tags); p.run(); UObject* data = p.ret<UObject*>();
    if (!data) { logf("PopulateSaveData gave nothing"); g_saveState = 3; return; }
    Call s(ls, "Save"); s.set("SaveData", data); s.set("Location", u8(0)); s.set("UserIndex", i32(0)); setFString(*static_cast<RawArray*>(s.ptr("Slot")), slotFile(HOST_SLOT, false)); s.set("Response", sink); s.set("Flags", i32(0)); s.run();
}
// The host's own saves while others are in the game: nothing the others carry may get lost. The game's timer for automatic saves cannot be intercepted, so the mod does that job meanwhile.
static bool g_autoMine = false; static double g_tAuto = 0;
static UObject* settings() { static i32 idx = -1; static UObject* o = nullptr; if (!o || !alive(o, idx)) { o = inst("/Script/CashCleanerSim.CustomSettings_Local"); idx = o ? o->index : -1; } return o; }
static void giveBackAutosave() { if (!g_autoMine) return; g_autoMine = false; UObject* s = settings(); if (S.inGame && s && getBool(s, "bAutoSave")) { Call c(inst("/Script/CashCleanerSim.SaveSubsystem"), "EnableAutoSave"); c.set("interval", ref<float>(s, "AutoSaveInterval") * 60); c.run(); } }
static void guardSaves() {
    static double next = 0; if (S.now < next) return; next = S.now + 1; if (!S.inGame || !S.anyLive()) { giveBackAutosave(); return; }
    static UObject* ss = nullptr; static i32 idx = -1; if (!ss || !alive(ss, idx)) { ss = inst("/Script/CashCleanerSim.SaveSubsystem"); idx = ss ? ss->index : -1; } UObject* set = settings(); if (!ss || !set) return;
    { Call c(ss, "IsAutoSaveEnabled"); c.run(); if (c.retBool()) { Call d(ss, "DisableAutoSave"); d.run(); if (!g_autoMine) { g_autoMine = true; g_tAuto = S.now; } } }
    if (!g_autoMine || !getBool(set, "bAutoSave")) { g_tAuto = S.now; return; } if (S.now - g_tAuto < std::max(60.0f, ref<float>(set, "AutoSaveInterval") * 60)) return;
    { Call c(ss, "IsSaveBlocked"); c.run(); if (c.retBool()) return; } g_tAuto = S.now; logf("autosave"); objects::beforeSave(); { Call c(ss, "EnableAutoSave"); c.set("interval", 3600.0f); c.run(); } { Call c(ss, "ForceAutoSave"); c.run(); } { Call c(ss, "DisableAutoSave"); c.run(); } objects::afterSave();       // it does nothing while they are switched off
}
static void beforeSave(HookCall&) { objects::beforeSave(); }
static void afterSave(HookCall&) { objects::afterSave(); g_tAuto = S.now; }

static void pumpSaves() {
    bool want = false; for (auto& p : S.peers) if (p.st == Phase::Syncing && p.save.empty()) want = true;
    if (want && g_saveState == 0 && S.inGame) startHostSave();
    if (g_saveState == 1 && S.now - g_saveT > 30) g_saveState = 3;
    if (g_saveState >= 2) {
        for (auto& p : S.peers) if (p.st == Phase::Syncing && p.save.empty()) {
            if (g_saveState == 3) { Writer w; w.str("The host could not write its save. Try joining again."); send(p, M_Refuse, w); continue; }
            p.save = g_hostSave; p.savePos = 0; p.news = g_saveNews; Writer w; w.var(p.save.size()); w.pod(hashBytes(p.save.data(), p.save.size())); send(p, M_SaveBegin, w);
        }
        g_saveState = 0; g_hostSave.clear();
    }
    for (auto& p : S.peers) if (p.st == Phase::Syncing && !p.save.empty()) {
        while (p.savePos < p.save.size() && net::pending(p.conn) < 512 * 1024) { size_t n = std::min(size_t(64 * 1024), p.save.size() - p.savePos); send(p, M_SaveChunk, std::vector<u8>(p.save.begin() + ptrdiff_t(p.savePos), p.save.begin() + ptrdiff_t(p.savePos + n))); p.savePos += n; }
        if (p.savePos >= p.save.size()) { send(p, M_SaveEnd, Writer{}); p.st = Phase::Loading; p.save.clear(); p.save.shrink_to_fit(); logf("save sent to %s", p.name.c_str()); }
    }
}

// ---- handshake
u32 gameBuild() {
    static u32 b = 0; if (b) return b;
    auto* base = reinterpret_cast<u8*>(GetModuleHandleW(nullptr)); auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew);
    b = u32(hashBytes(&nt->FileHeader.TimeDateStamp, 4, nt->OptionalHeader.SizeOfImage)); return b;
}
static void hHello(Peer& p, Reader& r) {
    if (!S.host() || p.st != Phase::Connecting) return;
    u32 magic = r.pod<u32>(), proto = r.pod<u32>(), build = r.pod<u32>(); std::string nm = r.str().substr(0, 40), pw = r.str(), tok = r.str();
    const bool mine = p.steam && net::isFriend(p.steam), invited = tok == S.token; const char* no = nullptr; logf("connection from %s", p.name.c_str());       // not earlier: a friend's list of games also knocks, and says nothing
    if (r.bad || magic != 0xC0C4) no = "This is not a co-op session.";
    else if (proto != PROTO) no = "Different mod version. The host has Joint Laundering " CCS_VERSION ". Both players need the same one.";
    else if (build != gameBuild()) no = "Different game version. Let Steam update the game on both PCs.";
    else if (!S.password.empty() && pw != S.password && !invited && !mine) no = "Wrong password.";     // it is for joining by address; Steam tells who a friend is
    else if (p.steam && !S.allowAnyone && !mine && !invited) no = "The host only accepts Steam friends or invited players.";
    else if (names.size() >= size_t(MAX_PLAYERS)) no = "The session is full.";
    if (no) { Writer w; w.str(no); send(p, M_Refuse, w); logf("refused %s: %s", nm.c_str(), no); return; }
    if (p.steam) { std::string sn = net::friendName(p.steam); if (sn != "Player") nm = sn; } if (nm.empty()) nm = "Player";
    p.name = nm; p.st = Phase::Syncing; names[p.id] = {nm};
    Writer w; w.u8_(p.id); w.str(names[0].name); w.var(names.size()); for (auto& k : names) { w.u8_(u8(k.first)); w.str(k.second.name); } send(p, M_Welcome, w);
    Writer j; j.u8_(p.id); j.str(nm); for (auto& q : S.peers) if (q.id != p.id && q.st != Phase::Connecting) send(q, M_PeerJoin, j);
    notice(nm + " is joining");
}
static void hWelcome(Peer& p, Reader& r) {
    if (!S.client()) return; S.me = r.u8_(); p.name = r.str(); u64 n = r.var(); names.clear(); for (u64 i = 0; i < n && !r.bad; i++) { int id = r.u8_(); names[id] = {r.str()}; }
    S.phase = Phase::Syncing; S.status = "Connected to " + p.name + ", receiving the world...";
}
static void hRefuse(Peer&, Reader& r) { if (S.client()) { std::string t = r.str(); notice(t); leave(t); } }
static void hPeerJoin(Peer&, Reader& r) { if (S.client()) { int id = r.u8_(); names[id] = {r.str()}; notice(names[id].name + " is joining"); } }
static void hPeerLeave(Peer&, Reader& r) { if (S.client()) { int id = r.u8_(); notice(playerName(u8(id)) + " left"); players::remove(u8(id)); names.erase(id); } }
static void hSaveBegin(Peer&, Reader& r) { if (S.client()) { g_saveSize = r.var(); if (g_saveSize > (512u << 20)) { leave("The host's save is too large"); return; } g_saveBuf.clear(); g_saveBuf.reserve(g_saveSize); } }
static void hSaveChunk(Peer&, Reader& r) { if (S.client() && g_saveBuf.size() + r.left() <= g_saveSize) { g_saveBuf.insert(g_saveBuf.end(), r.p, r.e); r.p = r.e; S.status = "Receiving the world: " + std::to_string(g_saveSize ? g_saveBuf.size() * 100 / g_saveSize : 0) + "%"; } }
static void hSaveEnd(Peer&, Reader&) {
    if (!S.client()) return; std::string f = slotFile(CLIENT_SLOT, true);
    if (g_saveBuf.size() != g_saveSize || !writeFile(f, g_saveBuf)) { leave("The world could not be received"); return; }
    g_saveBuf.clear(); g_savePath = f; S.phase = Phase::Loading; S.status = "Loading the world...";
}
static void hLoaded(Peer& p, Reader&) {
    if (!S.host() || p.st != Phase::Loading) return; p.st = Phase::Live; p.tJoin = S.now; send(p, M_Live, Writer{});
    objects::onPeerLive(p); players::onPeerLive(p); policy::onPeerLive(p); marks::onPeerLive(p); progress::onPeerLive(p); notice(p.name + " joined");
}
static void hLive(Peer&, Reader&) { if (S.client()) { S.phase = Phase::Live; S.status = "Playing with " + S.peers[0].name; objects::onLive(); players::onLive(); policy::onLive(); marks::start(); progress::onLive(); notice("You are in " + S.peers[0].name + "'s game"); } }
static void hPing(Peer& p, Reader& r) { Writer w; w.pod(r.pod<double>()); send(p, M_Pong, w); }
static void hPong(Peer& p, Reader& r) { double t = r.pod<double>(); p.rtt = p.rtt ? p.rtt * 0.8 + (S.now - t) * 0.2 : S.now - t; }
static void hNotice(Peer&, Reader& r) { if (S.client()) notice(r.str().substr(0, 200)); }
void clientLoaded() { if (S.client() && S.phase == Phase::Loading && !S.peers.empty()) { objects::reset(); send(S.peers[0], M_Loaded, Writer{}); S.status = "Synchronising..."; _wremove(reinterpret_cast<const wchar_t*>(toU16(slotFile(CLIENT_SLOT, true)).c_str())); } }

static void initHandlers() {
    static bool done = false; if (done) return; done = true;
    on(M_Hello, hHello); on(M_Welcome, hWelcome); on(M_Refuse, hRefuse); on(M_PeerJoin, hPeerJoin); on(M_PeerLeave, hPeerLeave); on(M_SaveBegin, hSaveBegin); on(M_SaveChunk, hSaveChunk); on(M_SaveEnd, hSaveEnd);
    on(M_Loaded, hLoaded); on(M_Live, hLive); on(M_Ping, hPing); on(M_Pong, hPong); on(M_Notice, hNotice); objects::init(); players::init(); policy::init(); marks::init(); progress::init();
}
bool hostStart(bool steam, bool tcp, u16 port, const std::string& pw, std::string& err) {
    if (S.role != Role::None) { err = "A session is already running"; return false; }
    if (!S.inGame) { err = "Load your game first, then host"; return false; }
    initHandlers(); std::string e1, e2; bool ok = false;
    if (steam && net::listenSteam(e1)) ok = true;
    if (tcp && net::listenTcp(port, e2)) ok = true;
    if (!ok) { err = e1.empty() ? e2 : e1; net::stop(); return false; }
    S.role = Role::Host; S.phase = Phase::Live; S.me = 0; S.password = pw; S.peers.clear(); names.clear(); names[0] = {net::myName()};
    LARGE_INTEGER c; QueryPerformanceCounter(&c); char t[32]; snprintf(t, sizeof t, "%llx", (unsigned long long)hashBytes(&c, 8, GetCurrentProcessId())); S.token = t;
    g_steamHost = steam && e1.empty(); g_tShown = 0; g_tOut = 0;
    S.status = "Hosting"; hook("/Script/CashCleanerSim.SaveSubsystem", "Save", beforeSave, afterSave); objects::reset(); players::onHost(); policy::onHost(); marks::start(); progress::onHost(); logf("hosting: steam=%d tcp=%d port=%d", steam, tcp, port); return true;
}
static void startJoin(u32 conn, const std::string& pw, const std::string& tok) {
    S.role = Role::Client; S.phase = Phase::Connecting; S.peers.clear(); g_tOut = 0; Peer h; h.id = 0; h.conn = conn; S.peers.push_back(h); S.status = "Connecting to " + net::describe(conn) + "..."; g_pendingPw = pw; g_pendingToken = tok;
}
bool joinTcp(const std::string& host, u16 port, const std::string& pw, std::string& err) { if (S.role != Role::None) { err = "A session is already running"; return false; } initHandlers(); u32 c = net::connectTcp(host, port, err); if (!c) return false; startJoin(c, pw, ""); return true; }
bool joinSteam(u64 id, const std::string& tok, const std::string& pw, std::string& err) { if (S.role != Role::None) { err = "A session is already running"; return false; } initHandlers(); u32 c = net::connectSteam(id, err); if (!c) return false; startJoin(c, pw, tok); return true; }
std::string connectString(bool withToken) { u64 id = net::mySteamId(); return id && S.host() ? "+ccscoop " + std::to_string(id) + (withToken ? " " + S.token : "") : ""; }
bool joinConnect(const std::string& c, const std::string& pw, std::string& err) {
    unsigned long long id = 0; char tok[64] = ""; if (sscanf(c.c_str(), "+ccscoop %llu %63[0-9a-f]", &id, tok) < 1 || !id) { err = "This invitation is not valid"; return false; }
    if (id == net::mySteamId() && !net::devIpOn()) { err = "This is your own game"; return false; } return joinSteam(id, tok, pw, err);
}
void kick(u8 id) { Peer* p = S.host() ? peer(id) : nullptr; if (!p || p->tKick) return; Writer w; w.str("The host removed you from the session."); send(*p, M_Refuse, w); p->tKick = S.now; }
void leave(const std::string& why) {
    if (S.role == Role::None) return; logf("session ended: %s", why.c_str()); bool client = S.client();
    if (!client && S.inGame) for (auto& p : S.peers) if (p.st == Phase::Live) objects::onPeerGone(p);
    giveBackAutosave(); objects::shutdown(); players::shutdown(); policy::shutdown(); marks::reset(); progress::shutdown(); net::stop(); net::setJoinable(""); loadworld::onLeave(client);
    S.role = Role::None; S.phase = Phase::Idle; S.peers.clear(); S.me = 0; S.status = why; names.clear(); g_saveBuf.clear(); g_savePath.clear(); g_saveState = 0;
}

// "Join game" in Steam, or the game was started by it. Joining replaces the loaded world, so it waits for the main menu.
static void pumpJoinRequests() {
    std::string r = net::takeJoinRequest(); if (!r.empty()) { g_want = r; g_wantT = 0; g_wantTold = false; } if (g_want.empty()) return;
    if (S.role != Role::None) { g_want.clear(); notice("Leave this session first, then join your friend again."); return; }
    if (S.inGame) { if (!g_wantTold) { g_wantTold = true; notice("Save and quit to the main menu to join your friend. Joining starts there by itself."); } return; }
    if (!loadworld::atMenu() || loadworld::skipIntro()) { g_wantT = 0; return; } if (!g_wantT) g_wantT = S.now; if (S.now - g_wantT < 2) return;
    std::string c = g_want, e; g_want.clear(); if (!joinConnect(c, "", e)) notice(e);
}
static void dropPeer(u32 conn) {                                                // host: this connection is gone
    Peer* p = byConn(conn); if (!p) return; Peer gone = *p; S.peers.erase(S.peers.begin() + (p - S.peers.data())); if (gone.st == Phase::Connecting) return;
    Writer w; w.u8_(gone.id); for (auto& q : S.peers) if (q.st != Phase::Connecting) send(q, M_PeerLeave, w); notice(gone.name + " left"); objects::onPeerGone(gone); policy::onPeerGone(gone.id); players::remove(gone.id); names.erase(gone.id);
}
void tick(double dt) {
    LARGE_INTEGER c, f; QueryPerformanceCounter(&c); QueryPerformanceFrequency(&f); S.now = double(c.QuadPart) / double(f.QuadPart); S.dt = dt; S.tick++;
    bool changed = refreshWorld();
    if (changed) { pruneHooks(); clearCaches(); objects::reset(); players::reset(); policy::reset(); marks::reset(); outline::reset(); progress::reset(); ui::reset(); }
    players::findLocal(); guest::tick(); loadworld::tick(); pumpJoinRequests(); ui::tick();
    if (S.role == Role::None) return;
    std::vector<NetEvent> ev; net::poll(ev);
    for (auto& e : ev) {
        if (S.role == Role::None) break;
        if (e.type == NetEvent::Open) {
            if (S.host()) { Peer p; p.conn = e.conn; p.tOpen = S.now; p.steam = net::steamIdOf(e.conn); u8 id = 1; while (peer(id)) id++; p.id = id; p.name = e.text; S.peers.push_back(p); }
            else if (!S.peers.empty() && S.peers[0].conn == e.conn) { Writer w; w.pod(u32(0xC0C4)); w.pod(PROTO); w.pod(gameBuild()); w.str(net::myName()); w.str(g_pendingPw); w.str(g_pendingToken); send(S.peers[0], M_Hello, w); }
        } else if (e.type == NetEvent::Closed) {
            Peer* p = byConn(e.conn); if (!p) continue;
            if (S.client()) { bool was = S.phase == Phase::Live; leave(was ? "The host closed the session" : e.text); notice(S.status); }
            else dropPeer(e.conn);
        } else if (Peer* p = byConn(e.conn)) { u32 conn = e.conn; dispatch(*p, e.data.data(), e.data.size()); (void)conn; }
    }
    if (S.host()) {
        if (S.inGame) g_tOut = 0; else if (!g_tOut) g_tOut = S.now; else if (S.now - g_tOut > 3) { leave("You left the game, so the session ended"); return; }
        for (size_t i = 0; i < S.peers.size(); i++) { Peer& p = S.peers[i]; if ((p.st == Phase::Connecting && S.now - p.tOpen > 20) || (p.tKick && S.now - p.tKick > 3)) { u32 c = p.conn; net::close(c, "Removed by the host"); dropPeer(c); break; } }
        if (g_steamHost && S.now - g_tShown > 15) { g_tShown = S.now; net::setJoinable(connectString(S.password.empty())); }     // again and again, in case the game clears it
        pumpSaves(); guardSaves();
    } else if (S.phase == Phase::Live) {                                         // the player used "Quit to main menu"
        if (S.inGame) g_tOut = 0; else if (!g_tOut) g_tOut = S.now; else if (S.now - g_tOut > 1.5) { leave("You left the session"); return; }
    }
    static double tPing = 0; if (S.now - tPing > 1) { tPing = S.now; Writer w; w.pod(S.now); for (auto& p : S.peers) if (p.st != Phase::Connecting || S.client()) send(p, M_Ping, w, false); }
    if (S.live()) { objects::tick(); players::tick(); policy::tick(); marks::tick(); outline::tick(); progress::tick(); }
}
}
