// A guest plays in somebody else's save. Nothing that happens there may count for the guest's own Steam achievements and statistics.
#pragma once
namespace coop::guest {
void tick();                                                    // every frame, also without a session
bool locked();
void shutdown();                                                // before this DLL goes: nothing may point into it any more
}
