#include "loadworld.h"
#include "players.h"
#include <cstdio>

namespace coop::loadworld {
enum class St { None, Reading, Moving, Settling, Playing, ToMenu };
static St g_st = St::None; static double g_t = 0, g_stable = 0; static i32 g_count = -1;
constexpr int SLOT = 90;                                                       // the player's own slots are 1-3
static UObject* sub(const char* c) { return instanceOf(static_cast<UClass*>(find(c)), nullptr); }
static UObject* saves() { return sub("/Script/CashCleanerSim.SaveSubsystem"); }
static UObject* transition() { static i32 idx = -1; static UObject* t = nullptr; if (!t || !alive(t, idx)) { t = sub("/Script/CashCleanerSim.TransitionSubsystem"); idx = t ? t->index : -1; } return t; }
static bool transiting() { UObject* t = transition(); return t && ref<u8>(t, "Status") != 0; }
static UObject* localPlayer() { UObject* gi = G.engine ? ref<UObject*>(G.engine, "GameInstance") : nullptr; if (!gi) return nullptr; auto& l = ref<TArr<UObject*>>(gi, "LocalPlayers"); return l.num ? l[0] : nullptr; }
bool gameReady() { return S.inGame && !transiting(); }
static bool inMenu() { return G.world && objName(G.world) == "MainMenu"; }
static void simple(UObject* o, const char* f) { if (o) { Call c(o, f); c.run(); } }
bool atMenu() { return !S.inGame && inMenu() && !transiting() && localPlayer(); }
static UObject* logos() {                                                      // once after the start of the game the makers' logos lie over the main menu
    static UObject* menu = nullptr; static i32 idx = -1; static double next = 0; if (!inMenu()) return nullptr;
    if (!menu || !alive(menu, idx)) { menu = nullptr; if (S.now < next) return nullptr; next = S.now + 0.2; UObject* c = find("/Game/Core/UI/MainMenu/W_MainMenu.W_MainMenu_C"); menu = c ? instanceOf(static_cast<UClass*>(c), nullptr) : nullptr; if (!menu) return nullptr; idx = menu->index; }
    UObject* l = prop(menu->cls, "Logo Animation Screen") ? ref<UObject*>(menu, "Logo Animation Screen") : nullptr; return l && alive(l) && ref<UObject*>(l, "Slot") ? l : nullptr;
}
bool introRunning() { return logos() != nullptr; }
bool skipIntro() { UObject* l = logos(); if (!l) return false; logf("skipping the logos"); simple(l, "SequenceEnd"); return true; }
static bool g_blocked = false;                                                 // the game counts blocks, so block and unblock exactly once
static void block(bool on) { if (on == g_blocked) return; g_blocked = on; simple(saves(), on ? "BlockSave" : "UnblockSave"); if (on) simple(saves(), "DisableAutoSave"); }

static void onRead(HookCall& c) {
    if (!S.client() || g_st != St::Reading) return; UObject* data = c.a<UObject*>("SaveData"); bool ok = *static_cast<u8*>(c.arg("Succeeded")) != 0;
    if (!ok || !data) { leave("The received world could not be read"); return; }
    Call t(saves(), "TransitToSaveData"); t.set("saveSlotIndex", i32(SLOT)); t.set("SaveData", data); t.run(); g_st = St::Moving; g_t = S.now; logf("loading the received world");
}
static void begin() {
    UObject *ss = saves(), *lp = localPlayer(); if (!ss || !lp) { leave("The game is not ready to load"); return; }
    static Delegate sink = makeSink("/Script/LucidCore.LucidSaveSubsystem", "OnLatestSlotSearchProceeded", onRead);
    g_st = St::Reading; g_t = S.now; Call c(ss, "Load"); c.set("LocalPlayer", lp); c.set("saveSlotIndex", i32(SLOT)); c.setBool("minimal", false); c.set("Callback", sink); c.run();
    if (g_st == St::Reading && c.fn && !c.retBool()) leave("The received world could not be opened");
}
static void toMenu() { UObject* t = transition(); if (!t) return; Call c(t, "Transit"); auto* n = reinterpret_cast<FName*>(static_cast<u8*>(c.ptr("Map")) + 8); if (!c.fn) return; n[0] = name("/Game/Maps/MainMenu/MainMenu"); n[1] = name("MainMenu"); c.run(); }

void tick() {
    std::string p;
    switch (g_st) {
    case St::None: case St::Playing: if (S.client() && takeSavePath(p)) begin(); break;
    case St::Reading: if (S.now - g_t > 30) leave("Reading the received world took too long"); break;
    case St::Moving:
        if (S.now - g_t > 120) { leave("Loading the received world took too long"); break; }
        if (gameReady()) { g_st = St::Settling; g_stable = S.now; g_count = -1; block(true); }
        break;
    case St::Settling:                                                         // wait until the game has put every saved object back
        if (!gameReady()) { g_st = St::Moving; break; }
        if (objectsList().num != g_count) { g_count = objectsList().num; g_stable = S.now; }
        if (S.now - g_stable > 0.7) { g_st = St::Playing; logf("world is up: %d objects", g_count); players::clearAfterLoad(); clientLoaded(); }
        break;
    case St::ToMenu: if (transiting()) break; if (inMenu()) { g_st = St::None; block(false); } else if (S.now - g_t > 1) { g_t = S.now; toMenu(); } break;
    }
}
void onLeave(bool wasClient) {                                                 // the loaded world belongs to the host: leave it without saving
    if (!wasClient || g_st == St::None) return;
    if (g_st == St::Reading) { g_st = St::None; return; }
    g_st = St::ToMenu; g_t = 0;                                                // the player may already be on the way there
}
}
