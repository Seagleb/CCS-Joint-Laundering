// Things the whole team shares: money, reputation, quests, market orders, messages, world events, game time.
#pragma once
#include "session.h"

namespace coop::progress {
void init();                                                   // once per process: message handlers (M_Progress, M_Time, M_Quest, M_Rpc, M_World)
void reset();                                                  // the map changed: every UObject pointer is gone
void shutdown();                                               // the session ended: undo hooks, unlock time
void onHost(); void onLive();                                  // host: the session starts now / client: in the session now
void onPeerLive(Peer& p);                                      // host: a client finished loading: send it the full state
void tick();                                                   // every frame while S.live()
int news();                                                    // host: how many notifications the phone has. A joining player gets those that come after its world was saved
}
