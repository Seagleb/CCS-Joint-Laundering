// What players do to things without moving them: stickers on walls and floors (stickers on objects are part of the object's
// state) and pinning things in place with the freeze gun.
#pragma once
#include "session.h"
namespace coop::marks {
void init(); void reset(); void start(); void tick(); void onPeerLive(Peer& p);
std::string debug();
}
