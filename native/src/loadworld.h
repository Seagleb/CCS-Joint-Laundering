// Client: loads the world received from the host, keeps the game from saving it, and goes back to the menu afterwards.
#pragma once
#include "session.h"

namespace coop::loadworld {
void tick();                                                   // every frame, also outside a session
void onLeave(bool wasClient);                                  // the session ended
bool atMenu();                                                                    // main menu, nothing loading
bool introRunning();                                          // the logos at the start of the game still cover the menu
bool skipIntro();                                             // ends them, as a key press would; false when there are none
bool gameReady();                                             // map loaded, player exists, no loading screen
}
