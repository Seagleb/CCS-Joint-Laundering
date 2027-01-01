// Message transport: Steam peer-to-peer (friends, no port forwarding) and plain TCP (LAN / direct IP).
#pragma once
#include <cstdint>
#include <string>
#include <vector>

struct NetEvent { enum T { Open, Closed, Data } type; uint32_t conn; std::vector<uint8_t> data; std::string text; };

namespace net {
constexpr size_t MAX_MSG = 400 * 1024;                          // larger payloads are split by the session layer
bool listenTcp(uint16_t port, std::string& err);
bool listenSteam(std::string& err);
uint32_t connectTcp(const std::string& host, uint16_t port, std::string& err);       // 0 on failure; Open/Closed follows as event
uint32_t connectSteam(uint64_t steamId, std::string& err);
void poll(std::vector<NetEvent>& out);
bool send(uint32_t conn, const void* d, size_t n, bool reliable);
size_t pending(uint32_t conn);                                  // bytes waiting to go out
void close(uint32_t conn, const char* why);
void stop();                                                    // closes everything
std::string describe(uint32_t conn);                            // "Steam 7656…" / "192.168.1.5"
uint64_t steamIdOf(uint32_t conn);
int pingMs(uint32_t conn);
void simulate(int lagMs, int jitterMs, int lossPercent);         // development: imitate a slow connection (outgoing side)

// Steam extras (all safe to call without Steam)
bool steamReady();
uint64_t mySteamId();
std::string myName();
std::string friendName(uint64_t id);
bool isFriend(uint64_t id);
void setJoinable(const std::string& connectString);             // rich presence; empty clears it
bool openInvite(const std::string& connectString);              // Steam overlay invite dialog
bool invite(uint64_t id, const std::string& connectString);     // chat invitation; works without the overlay
bool overlayEnabled();
std::string takeJoinRequest();                                  // connect string from "Join game" in Steam or from the command line Steam started us with, or empty
enum FriendState { F_Online, F_InGame, F_Hosting };
struct Friend { uint64_t id; std::string name; std::string connect; int state; bool asked; };
std::vector<Friend> friends(bool ask = false);                  // everyone who is online: hosts first, then players of this game. With ask the friends' games are asked too whether they host (asked: there was time for an answer)
bool askPump();                                                 // while the list is on the screen, a few times a second: true if there is an answer
bool asking();                                                  // somebody has not had the time to answer yet
void askStop(); std::string askMyself();
bool shownOffline();                                            // friends see me as offline, so nobody finds my game
bool devIpOn(); void devIp(uint16_t port);                                      // development: Steam sockets over plain UDP on this PC instead of peer-to-peer (two copies share one account)
}
