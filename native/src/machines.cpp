// The rules for every interactive class except the counting machines (policy_money.cpp).
#include "policy.h"
#include "players.h"

namespace coop::policy::machines {
// Shorthand of the table below: H = Host, M = Mirror, L = Local, - = Off; ~ = a space inside a function name.
struct Row { const char* cls; const char* pst; const char* except; const char* hostOnly; const char* echo; const char* refresh; };   // pst = press, sensor, timer
static const Row T[] = {
    {"BP_Washer", "MMM", "AreaInteractionObject=L door=L AffectContent=H Destroy~Packs=H", "", "", ""},      // only the host washes what is inside: the time it started is a time of the host's clock
    {"BP_BigWasher", "HHH", "", "", "", "UpdateCoins UpdateWashingMode UpdateCanisterIndicator RecalculateCoins UpdateInteraction"},
    {"BP_Dryer", "HHH", "", "", "StartBlowing StopBlowingEarly", ""},      // it hides the money while it blows it about, and shows it again. See showDryer
    {"BP_Furnace", "HMH", "", "", "StartFurnaceCycle StopFurnaceCycle", ""},
    {"BP_Conveyor", "HHH", "", "MoveObjects ProcessObjectExtraction", "", ""},      // its lights: see Belt
    {"BP_ConveyorComputer BP_Basketball BP_ModifierVolume BP_FurnaceDryerVolume BP_UnlockComputer BP_ObjectiveScreen BP_BigLog", "HHH", "", "", "", ""},
    {"BP_MortarBase", "HHH", "", "", "", "SetupMortar SetupRocket UpdateIfBrokenState UpdateHintVisibility"}, {"BP_BalloonManager", "HHH", "", "", "", "TubeSetup ScreenSetup UpdateIfBroken UpdatePlaySparks"},      // repaired by one player. See showStory
    {"BP_PneumaticMail", "HHH", "UpdateTravelingCapsule=L", "Run", "Launch", ""},
    {"BP_MoneyPig", "HHH", "", "", "VisulizeGoalAchived", "UpdateCounters"},
    {"BP_StorageSwitcher BP_BaseSwitcher BP_Speaker BP_OldSpeaker BP_SpeakerSnowman BP_RotatingStand BP_CashLamp", "MMM", "", "", "", ""},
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
    for (const char* n : {"BP_MoneyPile_C", "BP_CoinPile_C", "BP_MoneyPackPile_C"}) if (i.name == n) r.owned = {"CheckOverlaps", "CheckComposition"};
    if (i.name == "BP_MoneyCoinStack_C") r.owned = {"CheckSplit"};
    if (i.name == "BP_Workbench_C") bench::setup(i); carrier::setup(i);
    if (i.name.rfind("BP_UVLamp", 0) == 0) { if (FProperty* p = prop(i.cls, "bLightEnabled")) i.save.push_back(p); r.commit = {"ToggleLight"}; }      // the game keeps it in a state part of its own
}
bool setupOther(Rule& r) { return fill(r); }
static void tickOn(UObject* o, bool on) { Call c(o, "SetActorTickEnabled"); c.setBool("bEnabled", on); c.run(); }
static void drying(bool on) {                                                  // wet money dries on the host only
    auto* c = static_cast<UClass*>(find("/Script/CashCleanerSim.InteractiveObjectGlobalModifier")); if (!c) return;
    for (i32 i = 0; i < objectCount(); i++) { UObject* o = byIndex(i); if (o && isA(o, c) && !(o->flags & 0x30) && o != c->cdo && alive(o)) tickOn(o, on); }
}

// The conveyor puts a light on everything that lies on it: green is right for the tracked quest, red is wrong. Each PC would judge a thing once, when it gets there, and remember that. A guest did so before the thing was complete
// (red light on the right goods), and its lights stayed when the goods were gone. So guests show the lights of the host, and play the same buzzer.
struct Belt { std::vector<std::pair<FGuid, u8>> on; u8 noise = 0; };
static std::unordered_map<FGuid, Belt, GuidHash> g_belts; static double g_beltT = 0;                      // host: what the others know / client: what the host said
template <class F> static void eachBelt(F f) { for (size_t i = 0; i < objects::all().size(); i++) { Obj& r = *objects::all()[i]; if (r.ci->name == "BP_Conveyor_C" && objects::valid(r)) f(r); } }
static Belt beltOf(UObject* o) {
    Belt b; b.noise = u8(getBool(o, "bIsDenyLoopPlaying") | getBool(o, "bDenySoundPlaying") << 1); FProperty* p = prop(o->cls, "ValidatedObjects"); auto& l = ref<TArr<UObject*>>(o, "Lights"); if (!p) return b;
    for (i32 i = 0; i < l.num; i++) { UObject* x = l[i] && alive(l[i]) ? ref<UObject*>(l[i], "OwnerObject") : nullptr; Obj* r = x && alive(x) ? objects::get(x) : nullptr; if (!r || !objects::valid(*r)) continue; auto* v = static_cast<u8*>(mapFind(&p->at<u8>(o), p, &x)); b.on.push_back({r->g, u8(v && *v)}); }
    std::sort(b.on.begin(), b.on.end(), [](auto& x, auto& y) { return memcmp(&x.first, &y.first, sizeof(FGuid)) < 0; }); return b;
}
static Writer beltMsg(const FGuid& g, const Belt& b) { Writer w; w.u8_(5); w.pod(g); w.u8_(b.noise); w.var(b.on.size()); for (auto& x : b.on) { w.pod(x.first); w.u8_(x.second); } return w; }
static void showBelt(UObject* o, const Belt& b) {
    FProperty* p = prop(o->cls, "ValidatedObjects"); if (!p) return; void* map = &p->at<u8>(o); std::vector<std::pair<UObject*, u8>> v; for (auto& x : b.on) if (Obj* r = objects::get(x.first)) if (objects::valid(*r)) v.push_back({r->o, x.second});
    size_t have = 0, same = 0; eachSetSlot(map, p->mapLayout[3], [&](u8* e, i32) { have++; for (auto& x : v) if (x.first == *reinterpret_cast<UObject**>(e) && x.second == e[p->mapLayout[0]]) same++; });
    if (have != same || same != v.size()) { Writer w; w.var(v.size()); for (auto& x : v) { w.value(p->a, &x.first); w.value(p->c, &x.second); } Reader r(w.b.data(), w.b.size()); r.value(p, map); Call c(o, "UpdateLights"); c.run(); }
    if (getBool(o, "bIsDenyLoopPlaying") != bool(b.noise & 1)) { Call c(o, "PlayDenyLoopSound"); c.setBool("IsPlaying", b.noise & 1); c.run(); }
}
static void beltTick() {
    if (S.now - g_beltT < 0.1 || (S.host() && !S.anyLive())) return; g_beltT = S.now;
    eachBelt([](Obj& r) {
        if (S.client()) { auto it = g_belts.find(r.g); if (it != g_belts.end()) showBelt(r.o, it->second); return; }
        Belt b = beltOf(r.o); Belt& old = g_belts[r.g]; if (b.noise == old.noise && b.on == old.on) return; old = b; objects::flushNow(); broadcast(M_Machine, beltMsg(r.g, b));
    });
}
void hMachine(Peer&, Reader& r) {                                              // 5: a conveyor
    if (!S.client()) { r.p = r.e; return; } FGuid g = r.pod<FGuid>(); Belt b; b.noise = r.u8_(); u64 n = r.var(); for (u64 i = 0; i < n && !r.bad; i++) { FGuid x = r.pod<FGuid>(); b.on.push_back({x, r.u8_()}); } if (r.bad) return;
    Belt& old = g_belts[g]; const bool buzz = b.noise & 2 && !(old.noise & 2); old = b; Obj* o = objects::get(g); if (!o || !objects::valid(*o)) return; showBelt(o->o, b);
    if (buzz) { Call c(o->o, "PlayDeniedSound"); TArr<UObject*> one{&o->o, 1, 1}; if (c.fn) { c.setCopy("Interactive Objects", &one); c.run(); } }      // something wrong was thrown out
}

// The dryer: the money in it shrinks to nothing when it starts and grows again when it slows down (echo). The second one never reached the guests: the dry money was invisible for them until somebody took it.
// This is for a guest that has missed it, and for what else the game changes only where the machine really runs: its display, and whether it runs fast or gently (that is not saved, so it is not part of the state).
static std::unordered_map<FGuid, FName, GuidHash> g_modes; static double g_modeT = 0;      // host: what the others know
template <class F> static void tell(UObject* o, const char* fn, F fill) { Call c(o, fn); if (!c.fn) return; fill(c); tellAll(o, c.fn, c.buf); }
static void dryerTick() {
    if (!S.host() || !S.anyLive() || S.now - g_modeT < 0.2) return; g_modeT = S.now;
    for (size_t i = 0; i < objects::all().size(); i++) {
        Obj& r = *objects::all()[i]; if (r.ci->name != "BP_Dryer_C" || !objects::valid(r)) continue; const FName mode = ref<FName>(r.o, "DryingMode"); FName& old = g_modes[r.g]; if (old == mode) continue; old = mode;
        auto* k = static_cast<UClass*>(find("/Script/Engine.KismetSystemLibrary")); UObject *set = k ? k->cdo : nullptr, *knob = ref<UObject*>(r.o, "SM_DryerRotator"); if (!set) return;
        tell(set, "SetNamePropertyByName", [&](Call& c) { c.set("Object", r.o); c.set("PropertyName", name("DryingMode")); c.set("Value", mode); });
        // This engine exposes one setter for both float and double properties. Its argument is always a double.
        tell(set, "SetDoublePropertyByName", [&](Call& c) { c.set("Object", r.o); c.set("PropertyName", name("Duration")); c.set("Value", double(ref<float>(r.o, "Duration"))); });
        if (knob && alive(knob)) tell(knob, "K2_SetRelativeRotation", [&](Call& c) { c.set("NewRotation", ref<FRotator>(knob, "RelativeRotation")); });
        for (const char* f : {"UpdateMode", "UpdateTimer"}) tell(r.o, f, [](Call&) {});
    }
}
static void showDryer(UObject* o) {
    const bool on = getBool(o, "bRunning"); for (const char* f : {"UpdateInteraction", "UpdateHintWidgetVisibility"}) { Call c(o, f); c.run(); }
    if (UObject* t = ref<UObject*>(o, "TimerWidget"); t && alive(t)) { Call c(t, "SetActive"); c.setBool("bActive", on); c.run(); } if (on) return; { Call c(o, "UpdateTimer"); c.run(); }
    auto& l = ref<TArr<UObject*>>(o, "BlowingObjects");
    for (i32 i = 0; i < l.num; i++) if (UObject* v = l[i] && alive(l[i]) ? objects::comp(l[i], "VisualEffectsComponent") : nullptr) {
        Call t(v, "GetTargetVisualScale"); t.run(); if (!t.fn || t.fn->retOffset == 0xFFFF || t.ret<float>() > 0.99f) continue; Call c(v, "SetVisualScale"); c.set("Scale", 1.f); c.setBool("delayIsOptional", true); c.run();
    }
}

void reset() { bench::reset(); carrier::reset(); boards::reset(); g_belts.clear(); g_beltT = 0; g_modes.clear(); g_modeT = 0; }
void shutdown() { bench::shutdown(); carrier::reset(); if (S.client() && G.ok()) drying(true); }
void onStart() { bench::onStart(); if (S.client()) drying(false); }
void tick() { bench::tick(); carrier::tick(); beltTick(); dryerTick(); }
void onPeerLive(Peer& p) { g_modes.clear(); bench::onPeerLive(p); carrier::onPeerLive(p); eachBelt([&](Obj& r) { send(p, M_Machine, beltMsg(r.g, beltOf(r.o))); }); }
static void showConveyor(UObject* o) {
    bool on = getBool(o, "bActive"); tickOn(o, on); { Call c(o, "UpdateLights"); c.run(); }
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
// Boomboxes: the music plays as long as bIsPlaying is set, but only bAutoPlay is part of the state. Alone they are always the same. Pressing the button turns both round, so two PCs that disagree once would do so for good.
static void showMusic(UObject* o) { if (prop(o->cls, "bAutoPlay") && prop(o->cls, "bIsPlaying") && getBool(o, "bIsPlaying") != getBool(o, "bAutoPlay")) { Call c(o, "PlayMusic"); c.run(); } }
static void showScore(UObject* o) {                                            // of the basketball hoop
    UObject* w = ref<UObject*>(o, "Widget"); if (!w || !alive(w)) return; Call g(w, "GetWidget"); g.run(); UObject* s = g.ret<UObject*>(); if (!s || !alive(s)) return; Call c(s, "UpdateScore"); c.set("Score", ref<i32>(o, "Counter")); c.run();
}
// What one player repairs for the story: the game shows it only there, or when it is loaded. The light switch had no handle for the others, and they could not use it. The arrow over it belongs to a quest, and quests run on the host.
static void showStory(UObject* o, const std::string& n) {
    auto run = [&](const char* f) { Call c(o, f); if (c.fn) c.run(); };
    if (Call a(o, "SetArrowVisibility"); a.fn) { a.setBool("NewVisibility", getBool(o, "ArrowVisibility")); a.run(); }
    if (n == "BP_StorageSwitcher_C") {
        UObject* h = ref<UObject*>(o, "HandleRoot"); if (h && alive(h) && getBool(h, "bHiddenInGame") && !getBool(o, "IsBroken")) run("FixSwitcher");
        Call s(o, "SwitchState"); if (!s.fn) return; s.run(); const bool on = getBool(o, "SwitchIsOn"); if (s.getBool("Switch is On") != on) { Call c(o, "PublicSwitchEvent"); c.setBool("On", on); c.setBool("bSilent", false); c.run(); }
    } else if (n == "BP_BalloonManager_C" && S.client()) {                      // the lever that opens the roof, and the balloon that fills two seconds later
        UObject *l = ref<UObject*>(o, "GasActivateSwitch"), *b = ref<UObject*>(o, "BalloonActor"); const bool on = getBool(o, "IsTubeActivated");
        // A remote button press can move the lever before the host sends the state that starts the roof animation.
        if (alive(l) && (getBool(l, "bActivated") != on || (on && !alive(ref<UObject*>(o, "RoofAnimSeq"))))) {
            { Call c(l, "SetupState"); c.setBool("IsActive", on); c.run(); } setBool(o, "IsTubeActivated", false);
            Call c(o, "BndEvt__BP_BalloonManager_GasActivateSwitch_K2Node_ComponentBoundEvent_1_OnButtonPushedEvent__DelegateSignature"); if (c.fn) { c.set("Lever", l); c.setBool("bActivated", on); replay(c); } setBool(o, "IsTubeActivated", on);
        }
        if (getBool(o, "IsBalloonReady") && b && alive(b) && prop(b->cls, "StaticMeshComponent")) { UObject* m = ref<UObject*>(b, "StaticMeshComponent"); if (!alive(m)) return; UObject* was = ref<UObject*>(m, "StaticMesh"); run("ChangeBalloonModel"); if (alive(m) && ref<UObject*>(m, "StaticMesh") != was) run("StartHotAirFillCycle"); }
    }
}
static void showVacuum(UObject* o) { for (const char* f : {"UpdateMode", "UpdateCapacity", "UpdateAmmo"}) { Call c(o, f); c.run(); } }      // what it sucks in, how much of that fits in, and its screen
void afterState(Obj& r, u32 mask) {
    const std::string& n = r.ci->name; boards::show(r, mask); if (!alive(r.o)) return;
    if (mask >> P_Props & 1) { showMusic(r.o); if (n == "BP_VacuumCleaner_C") showVacuum(r.o); else if (n == "BP_StorageSwitcher_C" || n == "BP_BalloonManager_C" || n == "BP_MortarBase_C") showStory(r.o, n); if (!alive(r.o)) return; }
    if (S.client() && (mask >> P_Props & 1)) { if (n == "BP_Conveyor_C") showConveyor(r.o); else if (n == "BP_PneumaticMail_C") showMail(r.o); else if (n == "BP_Dryer_C") showDryer(r.o); else if (n == "BP_Basketball_C") showScore(r.o); if (!alive(r.o)) return; }
    if (mask >> P_Closed & 1) {                                                // lids: the game only moves them when its own player opens them
        Call c(r.o, "HandleInteraction"); if (!c.fn) return; if (prop(c.fn, "bPlaySound")) c.setBool("bPlaySound", true); if (prop(c.fn, "AnimationSpeed")) c.set("AnimationSpeed", 1.0); c.run();
    }
}
bool customInner(Obj& r, const std::vector<FGuid>& next, const std::vector<FGuid>&, const std::vector<FGuid>&) { return bench::customInner(r, next); }
bool customData(Obj& r, u32, TArr<FInstancedStruct>& data) { return bench::customData(r, data) || boards::customData(r, data); }
}
