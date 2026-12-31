// Outlines and glows that would stay for ever, because the game counts on one player.
#pragma once
#include "session.h"
namespace coop::outline {
void reset(); void tick();
void taken(ue::UObject* o);                       // another player has taken it: it stops glowing here as well
}
