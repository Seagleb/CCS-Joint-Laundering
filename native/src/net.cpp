#include "net.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <cstring>
#include <algorithm>
#include <unordered_map>
namespace ue { void logf(const char* fmt, ...); void keepOutOfLog(const std::string& s); }
using ue::logf;

namespace net {
struct Conn { bool steam = false; SOCKET s = INVALID_SOCKET; uint32_t h = 0; bool open = false; std::vector<uint8_t> in, out; size_t outPos = 0; std::string who; uint64_t sid = 0; ULONGLONG t0 = 0; };
static std::unordered_map<uint32_t, Conn> g_c; static uint32_t g_next = 1;
static SOCKET g_listen = INVALID_SOCKET;
static std::vector<NetEvent> g_ev;

// ---- TCP
static bool wsa() { static int ok = -1; if (ok < 0) { WSADATA d; ok = WSAStartup(MAKEWORD(2, 2), &d) == 0; } return ok == 1; }
static void tune(SOCKET s) { u_long nb = 1; ioctlsocket(s, FIONBIO, &nb); int one = 1; setsockopt(s, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<char*>(&one), sizeof one); int big = 1 << 20; setsockopt(s, SOL_SOCKET, SO_SNDBUF, reinterpret_cast<char*>(&big), sizeof big); setsockopt(s, SOL_SOCKET, SO_RCVBUF, reinterpret_cast<char*>(&big), sizeof big); }
bool listenTcp(uint16_t port, std::string& err) {
    if (!wsa()) { err = "Windows sockets are not available"; return false; }
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP); sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons(port); a.sin_addr.s_addr = INADDR_ANY;
    if (s == INVALID_SOCKET || bind(s, reinterpret_cast<sockaddr*>(&a), sizeof a) || listen(s, 8)) { err = "Port " + std::to_string(port) + " is in use or blocked (error " + std::to_string(WSAGetLastError()) + ")"; if (s != INVALID_SOCKET) closesocket(s); return false; }
    tune(s); g_listen = s; return true;
}
uint32_t connectTcp(const std::string& host, uint16_t port, std::string& err) {
    if (!wsa()) { err = "Windows sockets are not available"; return 0; }
    ue::keepOutOfLog(host); addrinfo hint{}, *res = nullptr; hint.ai_family = AF_INET; hint.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(host.c_str(), std::to_string(port).c_str(), &hint, &res) || !res) { err = "Cannot find the address " + host; return 0; }
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP); tune(s); connect(s, res->ai_addr, int(res->ai_addrlen)); freeaddrinfo(res);
    uint32_t id = g_next++; Conn& c = g_c[id]; c.s = s; c.who = host; c.t0 = GetTickCount64(); return id;
}
static void drop(uint32_t id, const std::string& why) {
    auto it = g_c.find(id); if (it == g_c.end()) return;
    if (it->second.s != INVALID_SOCKET) closesocket(it->second.s);
    g_ev.push_back({NetEvent::Closed, id, {}, why}); g_c.erase(it);
}
static bool flush(Conn& c) {
    while (c.outPos < c.out.size()) {
        int n = ::send(c.s, reinterpret_cast<char*>(c.out.data() + c.outPos), int(std::min(c.out.size() - c.outPos, size_t(1 << 20))), 0);
        if (n > 0) c.outPos += size_t(n); else if (WSAGetLastError() == WSAEWOULDBLOCK) break; else return false;
    }
    if (c.outPos == c.out.size()) { c.out.clear(); c.outPos = 0; } else if (c.outPos > (1 << 20)) { c.out.erase(c.out.begin(), c.out.begin() + ptrdiff_t(c.outPos)); c.outPos = 0; }
    return true;
}
static void pollTcp() {
    if (g_listen != INVALID_SOCKET) for (;;) {
        sockaddr_in a{}; int al = sizeof a; SOCKET s = accept(g_listen, reinterpret_cast<sockaddr*>(&a), &al); if (s == INVALID_SOCKET) break;
        tune(s); char ip[64] = ""; inet_ntop(AF_INET, &a.sin_addr, ip, sizeof ip);
        uint32_t id = g_next++; Conn& c = g_c[id]; c.s = s; c.open = true; c.who = ip; g_ev.push_back({NetEvent::Open, id, {}, ip});
    }
    std::vector<uint32_t> ids; for (auto& k : g_c) if (!k.second.steam) ids.push_back(k.first);
    for (uint32_t id : ids) {
        Conn& c = g_c[id];
        if (!c.open) {
            fd_set w, e; FD_ZERO(&w); FD_ZERO(&e); FD_SET(c.s, &w); FD_SET(c.s, &e); timeval tv{0, 0}; select(0, nullptr, &w, &e, &tv);
            if (FD_ISSET(c.s, &e)) { drop(id, "No answer from " + c.who + ". Is the host running, and is the port open?"); continue; }
            if (FD_ISSET(c.s, &w)) { c.open = true; g_ev.push_back({NetEvent::Open, id, {}, c.who}); }
            else { if (GetTickCount64() - c.t0 > 12000) drop(id, "No answer from " + c.who + " (timed out)"); continue; }
        }
        char buf[65536]; bool dead = false; std::string why = "Connection closed";
        for (int k = 0; k < 64; k++) {
            int n = recv(c.s, buf, sizeof buf, 0);
            if (n > 0) c.in.insert(c.in.end(), buf, buf + n);
            else if (n == 0) { dead = true; break; }
            else { int e = WSAGetLastError(); if (e != WSAEWOULDBLOCK) { dead = true; why = "Connection lost (error " + std::to_string(e) + ")"; } break; }
        }
        size_t p = 0;
        while (c.in.size() - p >= 4) {
            uint32_t n; memcpy(&n, c.in.data() + p, 4); if (n > MAX_MSG + 64) { dead = true; why = "Bad data received"; break; }
            if (c.in.size() - p < 4 + n) break;
            g_ev.push_back({NetEvent::Data, id, std::vector<uint8_t>(c.in.begin() + ptrdiff_t(p + 4), c.in.begin() + ptrdiff_t(p + 4 + n)), {}}); p += 4 + n;
        }
        if (p) c.in.erase(c.in.begin(), c.in.begin() + ptrdiff_t(p));
        if (!dead && !flush(c)) { dead = true; why = "Connection lost"; }
        if (dead) drop(id, why);
    }
}

// ---- Steam
#pragma pack(push, 1)
struct Identity { int type; int size; union { uint64_t id; char raw[128]; }; };
struct IpAddr { uint8_t ip[16]; uint16_t port; };
#pragma pack(pop)
static_assert(sizeof(Identity) == 136); static_assert(sizeof(IpAddr) == 18);
struct ConnInfo { Identity remote; int64_t user; uint32_t listen; uint8_t addr[18]; uint16_t pad; uint32_t pop1, pop2; int state; int endReason; char endDebug[128]; char desc[128]; int flags; uint32_t res[63]; };
static_assert(sizeof(ConnInfo) == 696);
struct StatusChanged { uint32_t conn; ConnInfo info; int old; };
static_assert(offsetof(StatusChanged, info) == 8);
struct Msg { void* data; int size; };
struct Opt { int key; int type; union { int32_t i; void* p; int64_t l; }; };
struct Quality { int state; int ping; float ql, qr, outPps, outBps, inPps, inBps; int sendRate; int pendUnrel, pendRel, sentUnacked; int64_t queue; uint32_t res[16]; };

static struct Api {
    bool loaded = false, dead = false; void *sock = nullptr, *util = nullptr, *fr = nullptr, *user = nullptr, *apps = nullptr, *utils = nullptr;
    uint32_t (*listenP2P)(void*, int, int, const Opt*); uint32_t (*connectP2P)(void*, const Identity*, int, int, const Opt*); int (*accept)(void*, uint32_t); bool (*closeConn)(void*, uint32_t, int, const char*, bool); bool (*closeListen)(void*, uint32_t);
    int (*sendMsg)(void*, uint32_t, const void*, uint32_t, int, int64_t*); int (*recvMsg)(void*, uint32_t, Msg**, int); void (*release)(Msg*); void (*runCb)(void*); int (*quality)(void*, uint32_t, Quality*, int, void*);
    void (*initRelay)(void*); bool (*setInt)(void*, int, int32_t); uint64_t (*steamId)(void*); const char* (*persona)(void*); const char* (*friendPersona)(void*, uint64_t); int (*relation)(void*, uint64_t);
    bool (*setRp)(void*, const char*, const char*); void (*clearRp)(void*); void (*inviteDlg)(void*, const char*); void (*regCb)(void*, int); int (*friendCount)(void*, int); uint64_t (*friendAt)(void*, int, int); bool (*friendGame)(void*, uint64_t, void*); const char* (*friendRp)(void*, uint64_t, const char*); void (*reqRp)(void*, uint64_t);
    bool (*invite)(void*, uint64_t, const char*); int (*state)(void*, uint64_t); int (*launch)(void*, char*, int); bool (*overlay)(void*); uint32_t (*listenIp)(void*, const IpAddr*, int, const Opt*); uint32_t (*connectIp)(void*, const IpAddr*, int, const Opt*); int (*myState)(void*);
} S;
static uint32_t g_sListen = 0; static std::vector<StatusChanged> g_status; static std::string g_join;
static void onStatus(StatusChanged* c) { g_status.push_back(*c); }

struct Callback { void** vt; uint8_t flags; int id; };
static void cbRun(Callback* self, void* d) { if (self->id == 1281) { logf("steam: relay network status %d", *static_cast<int*>(d)); return; } if (self->id == 337) { char* s = static_cast<char*>(d) + 8; s[255] = 0; g_join = s; logf("steam: join request %s", s); } }
static void cbRun3(Callback* self, void* d, bool, uint64_t) { cbRun(self, d); }
static int cbSize(Callback* c) { return c->id == 337 ? 264 : 272; }
static void* g_cbVt[] = {reinterpret_cast<void*>(&cbRun3), reinterpret_cast<void*>(&cbRun), reinterpret_cast<void*>(&cbSize)};
static Callback g_cbJoin{g_cbVt, 0, 337}, g_cbRelay{g_cbVt, 0, 1281};   // "join game" in the friends list; relay network ready (shows that callbacks reach us)

template <class T> static bool get(HMODULE m, T& f, const char* n) { f = reinterpret_cast<T>(GetProcAddress(m, n)); if (!f) logf("steam: %s missing", n); return f != nullptr; }
static bool loadApi(HMODULE m) {
    bool ok = true;
#define F(v, n) ok = get(m, S.v, n) && ok;
    F(listenP2P, "SteamAPI_ISteamNetworkingSockets_CreateListenSocketP2P") F(connectP2P, "SteamAPI_ISteamNetworkingSockets_ConnectP2P") F(accept, "SteamAPI_ISteamNetworkingSockets_AcceptConnection")
    F(closeConn, "SteamAPI_ISteamNetworkingSockets_CloseConnection") F(closeListen, "SteamAPI_ISteamNetworkingSockets_CloseListenSocket") F(sendMsg, "SteamAPI_ISteamNetworkingSockets_SendMessageToConnection")
    F(recvMsg, "SteamAPI_ISteamNetworkingSockets_ReceiveMessagesOnConnection") F(release, "SteamAPI_SteamNetworkingMessage_t_Release") F(runCb, "SteamAPI_ISteamNetworkingSockets_RunCallbacks") F(quality, "SteamAPI_ISteamNetworkingSockets_GetConnectionRealTimeStatus")
    F(initRelay, "SteamAPI_ISteamNetworkingUtils_InitRelayNetworkAccess") F(setInt, "SteamAPI_ISteamNetworkingUtils_SetGlobalConfigValueInt32") F(steamId, "SteamAPI_ISteamUser_GetSteamID") F(persona, "SteamAPI_ISteamFriends_GetPersonaName")
    F(friendPersona, "SteamAPI_ISteamFriends_GetFriendPersonaName") F(relation, "SteamAPI_ISteamFriends_GetFriendRelationship") F(setRp, "SteamAPI_ISteamFriends_SetRichPresence") F(clearRp, "SteamAPI_ISteamFriends_ClearRichPresence")
    F(inviteDlg, "SteamAPI_ISteamFriends_ActivateGameOverlayInviteDialogConnectString") F(regCb, "SteamAPI_RegisterCallback") F(friendCount, "SteamAPI_ISteamFriends_GetFriendCount") F(friendAt, "SteamAPI_ISteamFriends_GetFriendByIndex")
    F(friendGame, "SteamAPI_ISteamFriends_GetFriendGamePlayed") F(friendRp, "SteamAPI_ISteamFriends_GetFriendRichPresence") F(reqRp, "SteamAPI_ISteamFriends_RequestFriendRichPresence")
    F(invite, "SteamAPI_ISteamFriends_InviteUserToGame") F(state, "SteamAPI_ISteamFriends_GetFriendPersonaState") F(launch, "SteamAPI_ISteamApps_GetLaunchCommandLine") F(overlay, "SteamAPI_ISteamUtils_IsOverlayEnabled")
    F(listenIp, "SteamAPI_ISteamNetworkingSockets_CreateListenSocketIP") F(connectIp, "SteamAPI_ISteamNetworkingSockets_ConnectByIPAddress") F(myState, "SteamAPI_ISteamFriends_GetPersonaState")
#undef F
    return ok;
}
// Asked every frame. The game may start Steam's interfaces later than us, so try again until they are there.
bool steamReady() {
    if (S.sock) return true; if (S.dead) return false;
    static ULONGLONG next = 0; if (GetTickCount64() < next) return false; next = GetTickCount64() + 2000;
    HMODULE m = GetModuleHandleW(L"steam_api64.dll"); if (!m) return false;
    if (!S.loaded && !loadApi(m)) { S.dead = true; return false; } S.loaded = true; void* (*a)() = nullptr;
    if (get(m, a, "SteamAPI_SteamNetworkingUtils_SteamAPI_v004")) S.util = a();
    if (get(m, a, "SteamAPI_SteamFriends_v017")) S.fr = a();
    if (get(m, a, "SteamAPI_SteamUser_v021")) S.user = a();
    if (get(m, a, "SteamAPI_SteamApps_v008")) S.apps = a();
    if (get(m, a, "SteamAPI_SteamUtils_v010")) S.utils = a();
    if (get(m, a, "SteamAPI_SteamNetworkingSockets_SteamAPI_v012") && S.util && S.fr && S.user) S.sock = a();
    if (!S.sock) { static bool said = false; if (!said) logf("steam: interfaces not available yet (is Steam running?)"); said = true; return false; }
    S.initRelay(S.util); S.setInt(S.util, 9, 16 << 20);            // SendBufferSize
    S.regCb(&g_cbJoin, 337); S.regCb(&g_cbRelay, 1281);
    logf("steam: ready"); return true;
}
static uint16_t g_devIp = 0;
void devIp(uint16_t port) { g_devIp = port; if (port && steamReady()) S.setInt(S.util, 23, 1); }          // 23 = IP_AllowWithoutAuth
bool devIpOn() { return g_devIp != 0; }
static IpAddr loopback(bool any) { IpAddr a{}; a.port = g_devIp; if (!any) { a.ip[10] = a.ip[11] = 0xFF; a.ip[12] = 127; a.ip[15] = 1; } return a; }
bool listenSteam(std::string& err) {
    if (!steamReady()) { err = "Steam is not available"; return false; }
    Opt o{201, 5, {}}; o.p = reinterpret_cast<void*>(&onStatus); IpAddr ip = loopback(true); g_sListen = g_devIp ? S.listenIp(S.sock, &ip, 1, &o) : S.listenP2P(S.sock, 7, 1, &o);
    if (!g_sListen) { err = "Steam refused to open a session"; return false; } return true;
}
uint32_t connectSteam(uint64_t id, std::string& err) {
    if (!steamReady()) { err = "Steam is not available"; return 0; } askStop();
    Identity to{}; to.type = 16; to.size = 8; to.id = id; Opt o{201, 5, {}}; o.p = reinterpret_cast<void*>(&onStatus);
    IpAddr ip = loopback(false); uint32_t h = g_devIp ? S.connectIp(S.sock, &ip, 1, &o) : S.connectP2P(S.sock, &to, 7, 1, &o); if (!h) { err = "Steam could not start the connection"; return 0; }
    uint32_t n = g_next++; Conn& c = g_c[n]; c.steam = true; c.h = h; c.sid = id; c.who = friendName(id); return n;
}
static uint32_t byHandle(uint32_t h) { for (auto& k : g_c) if (k.second.steam && k.second.h == h) return k.first; return 0; }
static void pollSteam() {
    if (!S.sock) return;
    S.runCb(S.sock); auto st = std::move(g_status); g_status.clear();
    for (auto& s : st) {
        uint32_t id = byHandle(s.conn);
        if (s.info.state == 1 && !id && g_sListen && s.info.listen == g_sListen) {
            if (S.accept(S.sock, s.conn) == 1) { uint32_t n = g_next++; Conn& c = g_c[n]; c.steam = true; c.h = s.conn; c.sid = s.info.remote.type == 16 ? s.info.remote.id : 0; c.who = friendName(c.sid); } else S.closeConn(S.sock, s.conn, 0, nullptr, false);
        } else if (s.info.state == 3 && id && !g_c[id].open) { g_c[id].open = true; g_ev.push_back({NetEvent::Open, id, {}, g_c[id].who}); }
        else if ((s.info.state == 4 || s.info.state == 5) && id) {
            s.info.endDebug[127] = 0; std::string why = s.info.state == 4 ? "Connection closed" : "Connection lost"; if (s.info.endDebug[0]) why += std::string(": ") + s.info.endDebug;
            S.closeConn(S.sock, s.conn, 0, nullptr, false); drop(id, why);
        }
    }
    std::vector<uint32_t> ids; for (auto& k : g_c) if (k.second.steam) ids.push_back(k.first);
    for (uint32_t id : ids) { Msg* m[64]; int n; do { n = S.recvMsg(S.sock, g_c[id].h, m, 64); for (int i = 0; i < n; i++) { auto* d = static_cast<uint8_t*>(m[i]->data); g_ev.push_back({NetEvent::Data, id, std::vector<uint8_t>(d, d + m[i]->size), {}}); S.release(m[i]); } } while (n == 64); }
}

// ---- common
static void pumpHeld();
void poll(std::vector<NetEvent>& out) { pumpHeld(); pollTcp(); pollSteam(); out = std::move(g_ev); g_ev.clear(); }
// Development: hold outgoing messages back to imitate a slow connection.
struct Held { uint32_t id; std::vector<uint8_t> d; bool rel; double due; }; static std::vector<Held> g_held; static int g_lag = 0, g_jit = 0, g_loss = 0; static std::unordered_map<uint32_t, double> g_lastDue;
static double ms() { LARGE_INTEGER c, f; QueryPerformanceCounter(&c); QueryPerformanceFrequency(&f); return double(c.QuadPart) * 1000 / double(f.QuadPart); }
static bool sendNow(uint32_t id, const void* d, size_t n, bool reliable);
void simulate(int lag, int jitter, int loss) { g_lag = lag; g_jit = jitter; g_loss = loss; }
static void pumpHeld() { double t = ms(); for (size_t i = 0; i < g_held.size();) if (g_held[i].due <= t) { Held h = std::move(g_held[i]); g_held.erase(g_held.begin() + ptrdiff_t(i)); sendNow(h.id, h.d.data(), h.d.size(), h.rel); } else i++; }
bool send(uint32_t id, const void* d, size_t n, bool reliable) {
    if (!g_lag && !g_jit && !g_loss) return sendNow(id, d, n, reliable);
    if (!reliable && rand() % 100 < g_loss) return true; double due = ms() + g_lag + (g_jit ? rand() % g_jit : 0); if (reliable) { double& l = g_lastDue[id]; if (due < l) due = l; l = due; }
    auto* b = static_cast<const uint8_t*>(d); g_held.push_back({id, std::vector<uint8_t>(b, b + n), reliable, due}); return true;
}
static bool sendNow(uint32_t id, const void* d, size_t n, bool reliable) {
    auto it = g_c.find(id); if (it == g_c.end() || !it->second.open || n > MAX_MSG) return false; Conn& c = it->second;
    if (c.steam) return S.sendMsg(S.sock, c.h, d, uint32_t(n), reliable ? 8 | 1 : 4 | 1, nullptr) == 1;     // reliable | no-nagle, unreliable | no-delay-ish
    if (!reliable && c.out.size() - c.outPos > 256 * 1024) return false;
    uint32_t l = uint32_t(n); auto* p = reinterpret_cast<uint8_t*>(&l); c.out.insert(c.out.end(), p, p + 4); auto* q = static_cast<const uint8_t*>(d); c.out.insert(c.out.end(), q, q + n); return true;
}
size_t pending(uint32_t id) {
    auto it = g_c.find(id); if (it == g_c.end()) return 0; Conn& c = it->second; if (!c.steam) return c.out.size() - c.outPos;
    Quality q{}; return S.quality(S.sock, c.h, &q, 0, nullptr) == 1 ? size_t(q.pendRel) + size_t(q.sentUnacked) : 0;
}
int pingMs(uint32_t id) { auto it = g_c.find(id); if (it == g_c.end() || !it->second.steam) return -1; Quality q{}; return S.quality(S.sock, it->second.h, &q, 0, nullptr) == 1 ? q.ping : -1; }
void close(uint32_t id, const char* why) {
    auto it = g_c.find(id); if (it == g_c.end()) return; Conn& c = it->second;
    if (c.steam) S.closeConn(S.sock, c.h, 0, why, true); else { flush(c); shutdown(c.s, SD_SEND); closesocket(c.s); }
    g_c.erase(it);
}
void stop() { g_held.clear(); g_lastDue.clear(); while (!g_c.empty()) close(g_c.begin()->first, "Session ended"); if (g_listen != INVALID_SOCKET) { closesocket(g_listen); g_listen = INVALID_SOCKET; } if (g_sListen && S.sock) { S.closeListen(S.sock, g_sListen); g_sListen = 0; } g_ev.clear(); g_status.clear(); }
std::string describe(uint32_t id) { auto it = g_c.find(id); return it == g_c.end() ? "?" : it->second.who; }
uint64_t steamIdOf(uint32_t id) { auto it = g_c.find(id); return it == g_c.end() ? 0 : it->second.sid; }
uint64_t mySteamId() { return steamReady() ? S.steamId(S.user) : 0; }
// Test copies of the game: nothing may become visible to friends from there.
static bool testCopy() { return GetModuleHandleW(L"nostats.dll") != nullptr; }
std::string myName() { if (const char* t = testCopy() ? std::getenv("CCS_NAME") : nullptr) return t; const char* n = steamReady() ? S.persona(S.fr) : nullptr; return n && *n ? n : "Player"; }
std::string friendName(uint64_t id) { const char* n = steamReady() && id ? S.friendPersona(S.fr, id) : nullptr; return n && *n && strcmp(n, "[unknown]") ? n : "Player"; }
bool isFriend(uint64_t id) { return steamReady() && id && (id == mySteamId() || S.relation(S.fr, id) == 3); }
void setJoinable(const std::string& c) { if (testCopy()) return; if (steamReady()) { S.setRp(S.fr, "connect", c.empty() ? nullptr : c.c_str()); S.setRp(S.fr, "ccscoop", c.empty() ? nullptr : c.c_str()); } }
bool openInvite(const std::string& c) { if (!steamReady()) return false; if (testCopy()) { logf("test copy: no invite window"); return true; } S.inviteDlg(S.fr, c.c_str()); return true; }
bool invite(uint64_t id, const std::string& c) { if (testCopy()) { logf("test copy: no invitation sent (%s)", c.c_str()); return true; } return steamReady() && S.invite(S.fr, id, c.c_str()); }
bool overlayEnabled() { return steamReady() && S.utils && S.overlay(S.utils); }
std::string takeJoinRequest() {
    if (!steamReady()) return "";
    static bool first = true;                                    // "Join game" while the game was not running: Steam passes the connect string to the new process
    if (first) { first = false; char b[512] = ""; if (S.apps) S.launch(S.apps, b, sizeof b); b[511] = 0; std::string l = std::string(b) + " " + GetCommandLineA(); size_t p = l.find("+ccscoop "); if (p != std::string::npos && g_join.empty()) { g_join = l.substr(p); logf("steam: started with %s", g_join.c_str()); } }
    std::string s; std::swap(s, g_join); return s;
}
// ---- who is hosting? Steam's note about it ("ccscoop") does not always arrive: in real sessions the list stayed empty while invitations worked. Steam says nothing about people who hide what they play, for example.
// So the panel also asks the friends' games, with the same kind of connection that joining uses. Only a game that is hosting takes it, all others stay silent, and so does Steam. It is closed again at once and carries nothing.
struct Ask { uint32_t h = 0; ULONGLONG t0 = 0, next = 0, note = 0; bool here = false, done = false, yes = false; };      // here: Steam shows them in this game
static std::unordered_map<uint64_t, Ask> g_ask;
static void noStatus(StatusChanged*) {}                                       // without one of our own, Steam reports these connections to the game
static uint32_t askOne(uint64_t id) {
    Identity to{}; to.type = 16; to.size = 8; to.id = id; Opt o[2] = {{201, 5, {}}, {104, 1, {}}}; o[0].p = reinterpret_cast<void*>(&noStatus); o[1].i = 0; IpAddr ip = loopback(false);      // 104 = P2P_Transport_ICE_Enable, 0: only over Steam's relays, so that nobody's IP address is told
    return g_devIp ? S.connectIp(S.sock, &ip, 1, o) : S.connectP2P(S.sock, &to, 7, 2, o);
}
static void hangUp(Ask& a) { if (a.h) S.closeConn(S.sock, a.h, 0, nullptr, false); a.h = 0; }
void askStop() { if (g_ask.empty()) return; for (auto& k : g_ask) hangUp(k.second); g_ask.clear(); }
bool asking() { for (auto& k : g_ask) if (!k.second.done) return true; return false; }
bool askPump() {
    bool news = false; int open = 0; const ULONGLONG now = GetTickCount64(); if (!S.sock || g_ask.empty()) return false; S.runCb(S.sock);
    for (auto& k : g_ask) if (Ask& a = k.second; a.h) {
        Quality q{}; const int st = S.quality(S.sock, a.h, &q, 0, nullptr) == 1 ? q.state : 5; const bool yes = st == 2 || st == 3;       // finding route: the host has taken it, connected
        if (st == 1 && now - a.t0 < (a.here ? 6000u : 4000u)) { open++; continue; }
        hangUp(a); news |= !a.done || a.yes != yes; a.done = true; a.yes = yes; a.next = now + (yes ? 12000 : a.here || g_ask.size() <= 16 ? 1000 : 20000);
    }
    // Check everyone once before retrying. Iterating a fixed hash order can starve the end of a long friends list.
    if (open >= 16) return news;
    std::vector<uint64_t> due;
    for (auto& [id, a] : g_ask) if (!a.h && now >= a.next) due.push_back(id);
    std::sort(due.begin(), due.end(), [](uint64_t x, uint64_t y) {
        const Ask& a = g_ask.at(x); const Ask& b = g_ask.at(y);
        return a.next != b.next ? a.next < b.next : a.here && !b.here;
    });
    for (uint64_t id : due) {
        if (open >= 16) break;
        Ask& a = g_ask.at(id);
        if ((a.h = askOne(id))) { a.t0 = now; open++; } else { news |= !a.done || a.yes; a.done = true; a.yes = false; a.next = now + 5000; }
    }
    return news;
}
std::string askMyself() {                                                        // development: the real call, to this very game. Without a session Steam gives no connection
    if (!steamReady()) return "no steam"; const uint16_t dev = g_devIp; g_devIp = 0; const uint32_t h = askOne(mySteamId()); g_devIp = dev; if (!h) return "no connection"; Quality q{}; const int r = S.quality(S.sock, h, &q, 0, nullptr); S.closeConn(S.sock, h, 0, nullptr, false); return "result " + std::to_string(r) + " state " + std::to_string(q.state);
}
bool shownOffline() { if (!steamReady()) return false; const int s = S.myState(S.fr); return s == 0 || s == 7; }            // 7 = invisible
std::vector<Friend> friends(bool ask) {
    std::vector<Friend> r; if (!steamReady()) return r; int n = S.friendCount(S.fr, 4), byNote = 0, answered = 0, hidden = 0, idle = 0; std::unordered_map<uint64_t, bool> want; const ULONGLONG now = GetTickCount64();
    for (int i = 0; i < n; i++) {
        uint64_t id = S.friendAt(S.fr, i, 4); if (!S.state(S.fr, id)) continue; Friend f{id, friendName(id), "", F_Online, false};
        struct { uint64_t game; uint32_t ip; uint16_t p1, p2; uint64_t lobby; } g{};
        const bool shown = S.friendGame(S.fr, id, &g), here = shown && (g.game & 0xFFFFFF) == 2488370;
        if (here) { f.state = F_InGame; const char* c = S.friendRp(S.fr, id, "ccscoop"); if (c && *c) { f.connect = c; f.state = F_Hosting; byNote++; } }
        if (ask && f.state != F_Hosting && (here || !shown) && !testCopy()) want[id] = here;          // not those who are in another game. Test copies leave the owner's friends alone
        r.push_back(std::move(f));
    }
    if (ask && g_devIp) { want[mySteamId()] = false; r.push_back({mySteamId(), myName(), "", F_Online, false}); }      // tests: both copies run on one account, so it is its own friend
    if (ask) {
        for (auto it = g_ask.begin(); it != g_ask.end();) if (want.count(it->first)) ++it; else { hangUp(it->second); it = g_ask.erase(it); }
        for (auto& w : want) { Ask& a = g_ask[w.first]; a.here = w.second; if (a.here && now >= a.note) { a.note = now + 30000; S.reqRp(S.fr, w.first); } }      // Steam answers that only now and then
        for (auto& f : r) if (auto it = g_ask.find(f.id); it != g_ask.end()) { const Ask& a = it->second; f.asked = a.done; if (a.yes) { f.state = F_Hosting; f.connect = "+ccscoop " + std::to_string(f.id); answered++; hidden += !a.here; } else idle += a.here; }
        static int last = -1; const int sum = byNote * 1000000 + answered * 10000 + hidden * 100 + idle; if (!asking() && sum != last) { last = sum; logf("friends: %d host by Steam's note, %d have answered (%d of them without a game in Steam), %d are in the game and do not host", byNote, answered, hidden, idle); }
    }
    std::sort(r.begin(), r.end(), [](const Friend& a, const Friend& b) { return a.state != b.state ? a.state > b.state : _stricmp(a.name.c_str(), b.name.c_str()) < 0; });
    return r;
}
}
