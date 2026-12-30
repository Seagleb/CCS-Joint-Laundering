// Two locks while this PC is a guest: the game's achievement handlers cannot complete anything, and the Steam calls that would
// change an achievement or a number do nothing. The handlers keep the host's numbers until another save is loaded, so the locks
// stay on until the guest is back in a game of their own.
#include "guest.h"
#include "session.h"
#include <initializer_list>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

namespace coop::guest {
static const char* const CALLS[] = {"SetStatInt32", "SetStatFloat", "UpdateAvgRateStat", "SetAchievement", "ClearAchievement", "StoreStats", "IndicateAchievementProgress", "ResetAllStats"};
constexpr int N = int(sizeof CALLS / sizeof *CALLS);
static bool g_on = false, g_hooked = false; static double g_own = 0; static void** g_vt = nullptr; static int g_slot[N]; static void* g_was[N];
static unsigned long long yes() { return 1; }                   // "done", so that the game does not try again and again

static int slotOf(const u8* f) {                                // the flat export is only: mov rax,[rcx]; jmp [rax+N]
    if (!f || f[0] != 0x48 || f[1] != 0x8B || f[2] != 0x01 || f[3] != 0x48 || f[4] != 0xFF) return -1;
    return f[5] == 0x60 ? f[6] / 8 : f[5] == 0xA0 ? *reinterpret_cast<const i32*>(f + 6) / 8 : -1;
}
static bool put(void** at, void* v) { DWORD old; if (!VirtualProtect(at, 8, PAGE_READWRITE, &old)) return false; *at = v; VirtualProtect(at, 8, old, &old); return true; }
static int steam(bool on) {
    int n = 0; void* const none = reinterpret_cast<void*>(&yes);
    if (on) {
        HMODULE m = GetModuleHandleW(L"steam_api64.dll"); auto get = m ? reinterpret_cast<void* (*)()>(GetProcAddress(m, "SteamAPI_SteamUserStats_v012")) : nullptr; void* o = get ? get() : nullptr; if (!o) return 0;
        g_vt = *static_cast<void***>(o);
        for (int i = 0; i < N; i++) {
            std::string f = std::string("SteamAPI_ISteamUserStats_") + CALLS[i]; g_was[i] = nullptr; g_slot[i] = slotOf(reinterpret_cast<const u8*>(GetProcAddress(m, f.c_str()))); if (g_slot[i] < 0) continue;
            void* v = g_vt[g_slot[i]]; if (put(g_vt + g_slot[i], none)) { g_was[i] = v; n++; }
        }
    } else if (g_vt) { for (int i = 0; i < N; i++) if (g_was[i] && g_vt[g_slot[i]] == none && put(g_vt + g_slot[i], g_was[i])) n++; g_vt = nullptr; }
    return n;
}
static void noAward(HookCall& c) { if (g_on) c.block = true; }
bool locked() { return g_on; }
void shutdown() { if (g_on) steam(false); g_on = false; }
void tick() {
    if (S.client()) {
        g_own = 0; if (g_on) return; g_on = true; int n = steam(true);
        g_hooked = hook("/Script/CashCleanerSim.AchievementHandler", "MarkCompleted", noAward); logf("achievements and statistics are off while you are a guest (%d of %d, handlers %d)", n, N, int(g_hooked)); return;
    }
    if (!g_on) return;
    if (!S.inGame) { g_own = 0; return; } if (!g_own) g_own = S.now; if (S.now - g_own < 5) return;         // a game of their own is loaded, so every number belongs to them again
    int n = steam(false); g_on = false; hook("/Script/CashCleanerSim.AchievementHandler", "MarkCompleted", nullptr); logf("achievements and statistics count again (%d)", n);
}
}
