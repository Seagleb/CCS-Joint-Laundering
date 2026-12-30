// The other players as you see them: the figure from figure.h with the game's own gloved arms, and a name tag.
#pragma once
#include "session.h"

namespace coop::avatar {
enum : u8 { F_Carry = 1, F_Air = 2, F_One = 4, F_Push = 8 }; // F_One, F_Push: only for pictures, one small thing or the nearest cart
struct Pose { FVector feet; float yaw = 0, pitch = 0, eye = 170; u8 flags = 0; };      // eye: height above the feet
void put(u8 id, u32 t, const Pose& p);                          // news from the network; t = the sender's clock in milliseconds
const Pose* latest(u8 id);                                     // as last heard, null = unknown
void tick();                                                   // every frame while S.live()
void remove(u8 id);                                            // a player left
void reset();                                                  // the map changed: every UObject pointer is gone
void shutdown();                                               // the session ended
std::string debug();
std::string show(const std::string& lines);                    // development: figures without players, for pictures (tools/figure.py)
}
