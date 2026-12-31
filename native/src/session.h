// Session: who is connected, handshake, save transfer to joining players, message dispatch.
// Star topology. The host (id 0) is the authority; clients only talk to the host.
#pragma once
#include "world.h"
#include "hooks.h"

namespace coop {
using namespace ue;
#define CCS_VERSION "1.2"                                                        // what players see
constexpr u32 PROTO = 120;                                                     // raise it with every change of a message or of the order in the gate tables: both PCs must have the same number
constexpr u32 TESTED_BUILD = 0x933f7e32;                                          // gameBuild() of game version 1.7.5.1419, which this version of the mod was made with
constexpr u16 PORT = 27488; constexpr int MAX_PLAYERS = 8;

enum Msg : u8 {
    M_Frag = 1, M_Hello, M_Welcome, M_Refuse, M_PeerJoin, M_PeerLeave, M_SaveBegin, M_SaveChunk, M_SaveEnd, M_Loaded, M_Live, M_Ping, M_Pong, M_Notice,
    M_Bank = 20, M_Spawn, M_Despawn, M_State, M_Move, M_Rest, M_Own, M_Table, M_Want, M_BankTable, M_BankWant, M_Reject, M_Batch,
    M_Player = 40, M_Hold, M_Inventory,
    M_Interact = 50, M_Grant, M_Call, M_Machine, M_Mark,
    M_Progress = 60, M_Time, M_Quest, M_Rpc, M_World,
    M_COUNT = 96
};
enum class Role : u8 { None, Host, Client };
enum class Phase : u8 { Idle, Connecting, Syncing, Loading, Live };           // for a client: its own progress; for a peer on the host: that peer's progress
struct Peer {
    u8 id = 0; u32 conn = 0; std::string name; u64 steam = 0; Phase st = Phase::Connecting; std::vector<u8> frag; double tOpen = 0, tJoin = 0, tKick = 0; double rtt = 0;
    std::vector<u8> save; size_t savePos = 0; int news = 0;                     // host: file being sent; how many notifications there were when it was written
};
struct Session {
    Role role = Role::None; Phase phase = Phase::Idle; u8 me = 0; std::vector<Peer> peers;       // host: clients; client: just the host
    double now = 0; double dt = 0; u32 tick = 0; std::string status, password, token; bool allowAnyone = false;
    bool inGame = false;                                                        // a gameplay map is loaded and the player character exists
    bool host() const { return role == Role::Host; } bool client() const { return role == Role::Client; }
    bool live() const { return inGame && (role == Role::Host || (role == Role::Client && phase == Phase::Live)); }
    bool anyLive() const { for (auto& p : peers) if (p.st == Phase::Live) return true; return false; }
};
extern Session S;

using Handler = void (*)(Peer& from, Reader& r);
void on(Msg type, Handler h);
void send(Peer& to, Msg type, const std::vector<u8>& body, bool reliable = true);
inline void send(Peer& to, Msg type, const Writer& w, bool reliable = true) { send(to, type, w.b, reliable); }
void broadcast(Msg type, const Writer& w, bool reliable = true, int except = -1);      // host: every live client; client: the host
Peer* peer(u8 id);
std::string playerName(u8 id);                                                    // any player, also other clients

bool hostStart(bool steam, bool tcp, u16 port, const std::string& password, std::string& err);
bool joinTcp(const std::string& host, u16 port, const std::string& password, std::string& err);
bool joinSteam(u64 id, const std::string& token, const std::string& password, std::string& err);
bool joinConnect(const std::string& connect, const std::string& password, std::string& err);   // "+ccscoop <steam id> <token>", what friends see and invitations carry
std::string connectString(bool withToken);                                         // host: the token lets the holder in without being a friend and without the password
void kick(u8 id);                                                                  // host
void leave(const std::string& why);
void tick(double dt); std::string traffic(bool reset);
void notice(const std::string& text);                                              // shown to the local player
bool takeNotice(std::string& text);
bool takeSavePath(std::string& path);                                              // client: a received save is ready to be loaded
void clientLoaded();                                                               // client: the received world is up
u32 gameBuild();
struct Known { std::string name; }; extern std::unordered_map<int, Known> names;   // player id -> name

std::vector<u8> pack(const u8* d, size_t n); bool unpack(const u8* d, size_t n, std::vector<u8>& out);
}
