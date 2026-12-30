// The rules for every interactive class except the counting machines (policy_money.cpp).
#include "policy.h"
#include "players.h"

namespace coop::policy::machines {
// Shorthand of the table below: H = Host, M = Mirror, L = Local, - = Off; ~ = a space inside a function name.
struct Row { const char* cls; const char* pst; const char* except; const char* hostOnly; const char* echo; const char* refresh; };   // pst = press, sensor, timer
static const Row T[] = {
    {"BP_Washer", "MMM", "AreaInteractionObject=L door=L AffectContent=H Destroy~Packs=H", "", "", ""},      // only the host washes what is inside: the time it started is a time of the host's clock
    {"BP_BigWasher", "HHH", "", "", "", "UpdateCoins UpdateWashingMode UpdateCanisterIndicator RecalculateCoins UpdateInteraction"},
    {"BP_Dryer", "HHH", "", "", "StartBlowing", ""},
    {"BP_Furnace", "HMH", "", "", "StartFurnaceCycle StopFurnaceCycle", ""},
    {"BP_Conveyor", "HHH", "", "MoveObjects ProcessObjectExtraction", "EnableHighlightObject", ""},
    {"BP_ConveyorComputer BP_Basketball BP_ModifierVolume BP_FurnaceDryerVolume BP_BalloonManager BP_MortarBase BP_UnlockComputer BP_ObjectiveScreen BP_BigLog", "HHH", "", "", "", ""},
    {"BP_PneumaticMail", "HHH", "UpdateTravelingCapsule=L", "Run", "Launch", ""},
    {"BP_MoneyPig", "HHH", "", "", "VisulizeGoalAchived", "UpdateCounters"},
    {"BP_StorageSwitcher BP_BaseSwitcher BP_Speaker BP_SpeakerSnowman BP_RotatingStand BP_CashLamp", "MMM", "", "", "", ""},
    {"BP_FoldingRack", "HHL", "", "", "SetFolded", ""},
    {"BP_Lift", "MHL", "", "LiftObjects", "", ""},
    {"BP_Lever BP_FurnaceHeatingVolume", "LLL", "", "", "", ""},
    // What somebody holds or touches runs where that player is.
    {"BP_UVLamp BP_UVLamp_Big", "LLL", "", "", "", "UpdateLight"}, {"BP_CatBowl", "LLL", "", "", "", "Update"},
    {"BP_Canister BP_ClingWrap BP_CoinPaper BP_MoneyTape BP_StickerGun BP_StickerRemover BP_StickerTape BP_Knife BP_FreezeGun BP_MoneyGun BP_VacuumCleaner BP_CharacterHands", "LLL", "", "", "", ""},
    {"BP_CoinPile BP_MoneyPile BP_MoneyPackPile BP_CoinWrappedBlock BP_MoneyWrappedBlock BP_CoinBlock BP_MoneyBlock BP_GoldIngotBlock BP_InteractiveObject BP_WorkbenchToolProxy BP_MoneyBill BP_MoneyPack BP_MoneyStack BP_MoneyCoin BP_MoneyCoinRoll BP_MoneyCoinStack", "LLL", "", "", "", ""},
    {"BP_ShelfUnit_2x2 BP_ShelfUnit_3x3 BP_ShelfUnitDrawer BP_Cart_MoneyChute BP_Cart_Shopping BP_HeavyLifter BP_Ladder BP_TrashBag BP_WorkbenchStash", "LLL", "", "", "", ""}, {"BP_Mattress BP_Pinyata", "LLL", "", "", "", "RuntimeInitialize"},
    {"BP_Workbench BP_Armchair BP_BallChair BP_CartCouch BP_LargeSofa BP_Sofa BP_DocumentFolder BP_BettysLetter BP_RareMoneyCompendium BP_MarkedMoneyCompendium BP_AllMoneyCompendium BP_PoundsRareMoneyCompendium BP_CoinCompendium BP_TutorialNote", "LLL", "", "", "", ""},
};
static Run runOf(char c) { return c == 'M' ? Run::Mirror : c == 'L' ? Run::Local : c == '-' ? Run::Off : Run::Host; }
template <class F> static void words(const char* s, F f) { std::string w; for (;; s++) if (*s && *s != ' ') w += *s == '~' ? ' ' : *s; else { if (!w.empty()) f(w); w.clear(); if (!*s) return; } }
static const Row* rowOf(const std::string& cls) {                              // cls = "BP_Washer_C"
    static std::unordered_map<std::string, const Row*> m; if (m.empty()) for (auto& r : T) words(r.cls, [&](const std::string& w) { m[w + "_C"] = &r; });
    auto it = m.find(cls); return it == m.end() ? nullptr : it->second;
}
static bool hasLid(UClass* c) { UFunction* f = func(c, "HandleInteraction"); return f && prop(f, "bPlaySound"); }        // boxes, bags, cases

static bool fill(Rule& r) {
    const Row* w = rowOf(r.cls); if (!w) return false;
    r.press = runOf(w->pst[0]); r.sensor = runOf(w->pst[1]); r.timer = runOf(w->pst[2]);
    words(w->except, [&](const std::string& s) { size_t k = s.find('='); r.except[s.substr(0, k)] = runOf(s[k + 1]); });
    words(w->hostOnly, [&](const std::string& s) { r.hostOnly.push_back(s); }); words(w->echo, [&](const std::string& s) { r.echo.push_back(s); });
    words(w->refresh, [&](const std::string& s) { r.refresh.push_back(s); }); return true;
}
void setup(ClassInfo& i) {
    Rule& r = rule(i); if (!fill(r) && hasLid(i.cls)) r.press = Run::Local;
    if (i.name == "BP_Workbench_C") bench::setup(i); carrier::setup(i);
    if (i.name.rfind("BP_UVLamp", 0) == 0) { if (FProperty* p = prop(i.cls, "bLightEnabled")) i.save.push_back(p); r.commit = {"ToggleLight"}; }      // the game keeps it in a state part of its own
}
bool setupOther(Rule& r) { return fill(r); }
static void tickOn(UObject* o, bool on) { Call c(o, "SetActorTickEnabled"); c.setBool("bEnabled", on); c.run(); }
static void drying(bool on) {                                                  // wet money dries on the host only
    auto* c = static_cast<UClass*>(find("/Script/CashCleanerSim.InteractiveObjectGlobalModifier")); if (!c) return;
    for (i32 i = 0; i < objectCount(); i++) { UObject* o = byIndex(i); if (o && isA(o, c) && !(o->flags & 0x30) && o != c->cdo && alive(o)) tickOn(o, on); }
}
void reset() { bench::reset(); carrier::reset(); }
void shutdown() { bench::shutdown(); carrier::reset(); if (S.client() && G.ok()) drying(true); }
void onStart() { bench::onStart(); if (S.client()) drying(false); }
void tick() { bench::tick(); carrier::tick(); }
void onPeerLive(Peer& p) { bench::onPeerLive(p); carrier::onPeerLive(p); }
static void showConveyor(UObject* o) {
    bool on = getBool(o, "bActive"); tickOn(o, on); { Call c(o, "CheckHighlightObjects"); c.run(); }
    for (auto* k : objects::all()) if (k->ci->name == "BP_ConveyorComputer_C" && objects::valid(*k) && ref<UObject*>(k->o, "Conveyor") == o) {      // the lamp on its screen
        UObject* w = ref<UObject*>(k->o, "Widget"); if (!w) continue; Call g(w, "GetWidget"); g.run(); UObject* s = g.ret<UObject*>(); UFunction* f = s ? func(s->cls, "SetPushed") : nullptr; if (!f || !f->childProps) continue;
        Call p(s, "SetPushed"); p.setBool(str(f->childProps->name), on); p.run();
    }
}
static void showMail(UObject* o) {                                             // the capsule in the tube is a picture of this PC; the host says when it has arrived
    if (getBool(o, "bRunning")) return; UObject*& cap = ref<UObject*>(o, "TravelingCapsule"); if (!cap) return;
    if (alive(cap)) { Call c(cap, "K2_DestroyActor"); c.run(); } cap = nullptr;
    FProperty* t = prop(o->cls, "CapsuleUpdateTimerId"); if (t && t->at<u64>(o)) { Call c(G.time, "StopTimer"); c.set("ID", t->at<u64>(o)); c.run(); t->at<u64>(o) = 0; }
}
void afterState(Obj& r, u32 mask) {
    if (S.client() && (mask >> P_Props & 1)) { if (r.ci->name == "BP_Conveyor_C") showConveyor(r.o); else if (r.ci->name == "BP_PneumaticMail_C") showMail(r.o); if (!alive(r.o)) return; }
    if (mask >> P_Closed & 1) {                                                // lids: the game only moves them when its own player opens them
        Call c(r.o, "HandleInteraction"); if (!c.fn) return; if (prop(c.fn, "bPlaySound")) c.setBool("bPlaySound", true); if (prop(c.fn, "AnimationSpeed")) c.set("AnimationSpeed", 1.0); c.run();
    }
}
bool customInner(Obj& r, const std::vector<FGuid>& next, const std::vector<FGuid>&, const std::vector<FGuid>&) { return bench::customInner(r, next); }
bool customData(Obj& r, u32, TArr<FInstancedStruct>& data) { return bench::customData(r, data); }
void hMachine(Peer&, Reader&) {}
}
