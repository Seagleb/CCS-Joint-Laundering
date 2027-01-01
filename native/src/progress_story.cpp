// The story: world events ("the fire has started", "this area is unlocked", "the pig has been shown") and world messages.
// Every PC runs the game's own story script: the host's list of events is registered on the clients one by one, so their
// script plays the same scenes, streams the same parts of the map and unlocks the same machines. What the script does
// beyond that (quests, calls, chats, new objects, saving) is switched off on a client and comes from the host.
#include "progress_int.h"

namespace coop::progress {
static void tagCall(UObject* o, const char* fn, FName t) { Call c(o, fn); c.set("Tag", t); run(c); }

// ---- scenes that a step or a button of one player starts. The game plays them on that PC only, the others play them when the world event tells so
static constexpr const char *SAFE = "/Game/Maps/GasholderSandbox/GSafe.GSafe_C", *BARRIER = "/Game/Core/World/Areas/BP_AreaUnlocker.BP_AreaUnlocker_C";
static bool g_dropped = false;                                                    // the safe has come down on this PC
template <class F> static void each(const char* cls, F f) { auto* c = static_cast<UClass*>(find(cls)); if (c) for (i32 i = 0; i < objectCount(); i++) { UObject* o = byIndex(i); if (o && o != c->cdo && !(o->flags & 0x30) && isA(o, c) && alive(o)) f(o); } }
static void dropPre(HookCall& c) { if (g_dropped) c.block = true; g_dropped = true; }
// The safe sequence registers racks and loot with fresh IDs during preparation, then reveals them at the end.
// Keep the scene and level changes local, but let only the host supply both groups of objects.
static void safeGroupPre(HookCall& c) {
    if (!S.client() || S.phase != Phase::Live || c.self != G.objects) return;
    static const FName safe = name("Object.InitializationGroup.Safe"), storage = name("Object.InitializationGroup.Storage");
    const FName group = c.a<FName>("Group");
    if (group == safe || group == storage) c.block = true;
}
static bool isWait(FName t) { static FName w = name("World.Event.WaitForSafeFalling"); return t == w; }
static void dropSafe() { if (!g_dropped) each(SAFE, [](UObject* o) { logf("the safe comes down"); Call c(o, "DropSafe"); c.run(); }); }            // somebody walked under it
static void openArea(FName t) {
    if (str(t).rfind("World.Area.", 0) != 0) return;
    each(BARRIER, [&](UObject* o) { UObject* p = ref<UObject*>(o, "UnlockPanel"); if (!p || getBool(o, "bUnlocked") || !(ref<FName>(p, "AreaTag") == t)) return; logf("the barrier of %s goes", str(t).c_str()); Call c(o, "OnAreaUnlocked"); c.set("UnlockPanel", p); c.run(); });
}
static bool takeEvents(UObject* w, Reader& r, FProperty* p) {
    Tags want = readTags(r, p), have = tagsOf(&p->at<u8>(w)); if (r.bad) return true;
    for (FName t : want.v) if (!have.has(t)) { logf("world event %s", str(t).c_str()); tagCall(w, "RegisterWorldEvent", t); openArea(t); }
    for (FName t : have.v) if (!want.has(t)) { logf("world event %s is over", str(t).c_str()); tagCall(w, "UnregisterWorldEvent", t); if (isWait(t)) dropSafe(); }
    return true;
}
static bool registered(Call& c) { UObject* w = sub(SWorld); return w && tagsOf(&ref<u8>(w, "WorldEvents")).has(c.get<FName>("Tag")); }
static bool mayRegister(Peer& p, Call& c) { if (registered(c)) return false; logf("%s: world event %s", p.name.c_str(), str(c.get<FName>("Tag")).c_str()); return true; }
static bool mayUnregister(Peer& p, Call& c) { if (!registered(c)) return false; if (isWait(c.get<FName>("Tag"))) { logf("%s walked under the safe", p.name.c_str()); dropSafe(); } return true; }

// Messages are heard once by everybody who listens at that moment. "A scene has started/ended" is about the screen of one player.
static bool ownScreen(HookCall& c) { std::string t = str(c.a<FName>("Tag")); return t.find("Cutscene") != std::string::npos; }
static bool g_heard = false;
static void msgPre(HookCall& c) { if (S.client() && S.phase == Phase::Live && !g_heard && !ownScreen(c)) c.block = true; }
static void msgPost(HookCall& c) { if (!S.host() || !S.anyLive() || ownScreen(c)) return; mirrorNow("WorldEvents"); Writer w; w.u8_(T_World); writeParams(w, c.fn, c.parms); broadcast(M_Progress, w); }
static void hWorld(Reader& r) { UObject* s = sub(SWorld); if (!s) { r.p = r.e; return; } Call c(s, "PostWorldMessage"); readParams(r, c); if (r.bad) return; logf("world message %s", str(c.get<FName>("Tag")).c_str()); Guard g; g_heard = true; c.run(); g_heard = false; }

static const GateDef g_gate[] = {
    {SWorld, "RegisterWorldEvent", Ask, nullptr, mayRegister}, {SWorld, "UnregisterWorldEvent", Ask, nullptr, mayUnregister},
    {SGameMode, "OnCallStopped", Never}, {SGameMode, "OnMoneyGoalAchived", Never}, {SGameMode, "CheckAndSpawnIfFolderDeleted", Never}, {SGameMode, "OnObjectDestroyedByModifiers", Never},
    {SGameMode, "SpawnObjectInDefaultSpanwer", Never}, {SGameMode, "SpawnLightSwitch", Never}, {SGameMode, "StartDryAllMoneyOnTheLevel", Never}, {SGameMode, "SaveGameNow", Never},
    {SWorld, "Execute", Never, nullptr, nullptr, "/Game/Core/Quests/Actions/BP_QuestAction_ManageWorldEvent.BP_QuestAction_ManageWorldEvent_C"},
};
static const MirrorDef g_mirrored[] = {{SWorld, "WorldEvents", nullptr, takeEvents}};
static void sInit() { gates(g_gate, int(std::size(g_gate))); mirrors(g_mirrored, int(std::size(g_mirrored))); topic(T_World, hWorld); }
static void sReset() { g_dropped = false; }
static void sStart() {
    g_heard = false;
    if (UObject* w = sub(SWorld)) gated(w, "PostWorldMessage", msgPre, msgPost);
    each(SAFE, [](UObject* o) { gated(o, "DropSafe", dropPre); });
    if (S.client()) {
        gated(G.objects, "PreInitializeGroup", safeGroupPre);
        gated(G.objects, "FinishGroupInitialization", safeGroupPre);
    }
}
const Part story = {sInit, sReset, nullptr, sStart, nullptr, nullptr};
}
