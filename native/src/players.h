// The people in the session: the local player, what everyone holds, remote avatars with name tags, inventories.
#pragma once
#include "objects.h"

namespace coop::players {
void init();                                                   // once per process: message handlers (M_Player, M_Hold, M_Inventory, M_Grant)
void reset();                                                  // the map changed: every UObject pointer is gone
void shutdown();                                               // the session ended: remove avatars
void findLocal();                                              // every frame, also without a session: fills G.pc, G.pawn, S.inGame
void tick();                                                   // every frame while S.live()
void onHost(); void onLive();                                  // host: the session starts now / client: in the session now
void onPeerLive(Peer& p);                                      // host: a client finished loading
void remove(u8 id);                                            // a player left
bool localHolds(UObject* o);                                   // in the local player's hands right now
void dropLocal(UObject* o);                                    // force it out of the local player's hands
bool lastPosition(u8 id, FVector& at);                         // feet position of a remote player; false if unknown
bool inInventory(u8 id, const FGuid& g);                       // host: this client has the stored item in its inventory
void clearAfterLoad();                                         // client: the host's save was loaded; empty hands and inventory (those things are the host's)
}
