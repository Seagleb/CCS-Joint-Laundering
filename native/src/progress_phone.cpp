// The phone. Its messages, calls, chats and the list of its applications belong to everybody; what somebody has read and how
// the phone is set up is that player's own business. The host pushes notifications, starts calls and moves chats along; the
// others get the same notification, follow the call and get the state of the chats.
#include "progress_int.h"
#include <algorithm>

namespace coop::progress {
// ---- applications
static void tagCall(UObject* o, const char* fn, const char* arg, FName t) { Call c(o, fn); c.set(arg, t); run(c); }
static bool takeApps(UObject* ph, Reader& r, FProperty* p) {
    Tags want = readTags(r, p), have = tagsOf(&p->at<u8>(ph)); if (r.bad) return true;
    for (FName t : want.v) if (!have.has(t)) tagCall(ph, "MakeApplicationAvailable", "NewAppSpecificTag", t);
    for (FName t : have.v) if (!want.has(t)) tagCall(ph, "DisableApplication", "Tag", t);
    return true;
}
static bool takeAllowed(UObject* ph, Reader& r, FProperty* p) {                   // the tutorial allows notifications step by step. Whatever is allowed there is allowed here, the rest is a personal setting
    Tags off = readTags(r, p), mine = tagsOf(&p->at<u8>(ph)); if (!r.bad) for (FName t : mine.v) if (!off.has(t)) tagCall(ph, "AllowAppNotifications", "AppSpecificTag", t);
    return true;
}

// ---- calls: the client's phone follows the host's
// coming: one waits until the phone is free. The game shows no notifications then either, so that the call does not take them away again
struct CallNow { FName tag; bool active = false, accepted = false, coming = false; bool operator==(const CallNow& o) const { return tag == o.tag && active == o.active && accepted == o.accepted && coming == o.coming; } };
static CallNow g_call; static bool g_callKnown = false, g_callTaken = false, g_hold = false; static double g_callT = 0, g_callTried = -10;
static void* waitingCalls(UObject* ph, FProperty*& m) { m = prop(ph->cls, "PendingCalls"); return m ? &m->at<u8>(ph) : nullptr; }
static CallNow callNow(UObject* ph) {
    CallNow c; FProperty* p = prop(ph->cls, "CallState"); if (!p) return c; u8* v = &p->at<u8>(ph); auto* s = p->strct;
    FProperty* m; if (void* w = waitingCalls(ph, m)) c.coming = setCount(w) > 0;
    c.active = prop(s, "CallId")->at<FGuid>(v).valid(); if (c.active) { c.tag = prop(s, "CallTag")->at<FName>(v); c.accepted = prop(s, "bAccepted")->at<u8>(v) != 0; } return c;
}
static Writer callMsg() { Writer w; w.u8_(T_Call); w.u8_(u8(g_call.active) | u8(g_call.accepted) << 1 | u8(g_call.coming) << 2); w.name(g_call.tag); return w; }
static void tellCall(UObject* ph) { CallNow a = callNow(ph); if (a == g_call) return; g_call = a; if (S.anyLive()) broadcast(M_Progress, callMsg()); }
static void hCall(Reader& r) { CallNow c; u8 f = r.u8_(); c.active = f & 1; c.accepted = f & 2; c.coming = f & 4; c.tag = r.name(); if (r.bad) return; if (!g_callKnown || !(c == g_call)) g_callTried = -10; if (!c.active || !(c.tag == g_call.tag)) g_callTaken = false; g_call = c; g_callKnown = true; }
static void hold(UObject* ph, bool on) { if (on == g_hold) return; g_hold = on; Call c(ph, on ? "BlockNotifications" : "UnblockNotifications"); c.set("instigator", ph); c.set(on ? "Duration" : "Delay", -1.0f); run(c); }
static void callTick(UObject* ph) {
    if (S.now - g_callT < 0.2) return; g_callT = S.now; if (S.host()) { tellCall(ph); return; }
    if (!g_callKnown) return; CallNow a = callNow(ph); const bool wait = g_call.coming && !g_call.active; if (wait) hold(ph, true);
    if (a.coming && !g_call.coming && !g_call.active) {                              // it was over before our phone was free
        FProperty* m; void* w = waitingCalls(ph, m); std::vector<FGuid> ids; eachSetSlot(w, m->mapLayout[3], [&](u8* e, i32) { ids.push_back(*reinterpret_cast<FGuid*>(e + m->mapLayout[0])); });
        for (auto& g : ids) { Call c(ph, "StopCall"); c.set("CallId", g); run(c); }
    }
    if (a.active && (!g_call.active || !(a.tag == g_call.tag))) { logf("call %s is over", str(a.tag).c_str()); Call c(ph, "StopActiveCall"); run(c); }
    else if (g_call.active && !a.active) { if (g_callTaken || S.now - g_callTried < 3) return; logf("call %s rings", str(g_call.tag).c_str());                              // taken and gone: its sound cannot be played here
        g_callTried = S.now; Call c(ph, "StartCall"); c.set("CallTag", g_call.tag); c.setBool("onlyIfNotPlayedBefore", false); run(c); }      // it may have to wait for the pause between two calls
    else if (g_call.accepted && !a.accepted) { logf("call %s is answered", str(a.tag).c_str()); g_callTaken = true; Call c(ph, "AcceptCall"); run(c); }
    if (!wait) hold(ph, false);                                                      // now a call that has just been put into the queue rings
}

// ---- notifications: everything the host's phone is told is told to the others as well.
// A notification waits while somebody calls or a finished quest is celebrated. But when such a thing begins while a notification is on the screen, that one is taken away
// and never comes back. On the host the call or the celebration was there first; here it comes a moment later, so what waited there waits here for the same reason.
static bool busy(UObject* ph) {
    CallNow a = callNow(ph); bool b = a.active || a.coming || g_hold; FProperty* m = prop(ph->cls, "NotificationBlockers"); if (b || !m) return b;
    eachSetSlot(&m->at<u8>(ph), m->mapLayout[3], [&](u8* e, i32) { UObject* o = *reinterpret_cast<UObject**>(e); if (o && objName(o->cls) == "W_QuestFinishedNotification_C") b = true; }); return b;
}
static void notePost(HookCall& c) {
    if (!S.host() || !S.anyLive() || (c.ret() && *static_cast<i32*>(c.ret()) == -1)) return;                                                        // -1: the application is not unlocked yet
    mirrorNow("AvailableAppsTags"); mirrorNow("NotificationsStopList"); tellCall(c.self); Writer w; w.u8_(T_Note); writeParams(w, c.fn, c.parms); w.u8_(busy(c.self)); broadcast(M_Progress, w);
}
struct Note { std::vector<u8> b; double t; bool waits; }; static std::vector<Note> g_notes;
static void hNote(Reader& r) {
    UObject* ph = sub(SPhone); const u8* from = r.p; if (!ph) { r.p = r.e; return; } Call c(ph, "PushNotification"); if (!c.fn) return; readParams(r, c); if (r.bad) return;
    const bool waits = r.left() && r.u8_() && !busy(ph); if (!waits && g_notes.empty()) run(c); else g_notes.push_back({{from, r.e}, S.now, waits});
}
static void noteTick(UObject* ph) {
    if (g_notes.empty()) return; size_t k = 0; const bool now = busy(ph); for (; k < g_notes.size() && (now || !g_notes[k].waits || S.now - g_notes[k].t > 3); k++) { Reader r(g_notes[k].b.data(), g_notes[k].b.size()); Call c(ph, "PushNotification"); readParams(r, c); if (!r.bad) run(c); }
    g_notes.erase(g_notes.begin(), g_notes.begin() + ptrdiff_t(k));
}
// What the host's phone was told after the world of a joining player was written down.
int news() { UObject* ph = sub(SPhone); FProperty* l = ph ? prop(ph->cls, "Notifications") : nullptr; return l ? l->at<RawArray>(ph).num : 0; }
static void tellMissed(Peer& p, UObject* ph) {
    const int n = news(), from = std::max(p.news, n - 20); if (from >= n) return; FProperty* l = prop(ph->cls, "Notifications"); const UStruct* s = l->c->strct; Writer w; w.u8_(T_Missed); w.var(u64(n - from));
    for (int i = from; i < n; i++) {
        u8* e = l->at<RawArray>(ph).data + size_t(i) * size_t(l->c->elemSize); Call c(ph, "PushNotification"); if (!c.fn) return; auto put = [&](const char* arg, const char* field) { if (FProperty* q = prop(s, field)) c.setCopy(arg, e + q->offset); };
        put("Message", "Message"); put("Tags", "GameplayTags"); put("MetaData", "ApplicationMetadata"); c.setBool("Display", true); writeParams(w, c.fn, c.buf);
    }
    send(p, M_Progress, w);
}
static void hMissed(Reader& r) {
    UObject* ph = sub(SPhone); if (!ph) { r.p = r.e; return; } const u64 n = r.var(); u64 i = 0;
    for (; i < n; i++) { Call c(ph, "PushNotification"); if (!c.fn) return; readParams(r, c); if (r.bad) return; run(c); }
    logf("%d notifications came while this world was loading", int(i));
}
static void noNote(HookCall& c) { if (c.ret()) *static_cast<i32*>(c.ret()) = -1; }

// ---- chats: the host's list of dialogues. Only what has changed is sent: the state of a dialogue (how far, which answers) by its id, short lists as a whole
static const char* const LISTS[] = {"Charts", "PendingDialogues", "ActiveDialogues", "UnreadDialogues", "DialoguesByClient"}; constexpr int NL = 5;
static std::unordered_map<FGuid, u64, GuidHash> g_said; static u64 g_listSaid[NL]; static double g_chatT = 0;
static FProperty* states(UObject* d) { return prop(d->cls, "ChartStates"); }
static bool chatMsg(UObject* d, Writer& out, bool all) {
    FProperty* m = states(d); if (!m) return false; Writer w; w.u8_(T_Dialogue); w.u8_(all); std::vector<u8*> ch; std::vector<FGuid> there; void* map = &m->at<u8>(d);
    eachSetSlot(map, m->mapLayout[3], [&](u8* e, i32) { FGuid id = *reinterpret_cast<FGuid*>(e); there.push_back(id); u64 h = deepHash(m->c, e + m->mapLayout[0]); u64& o = g_said[id]; if (all || h != o) { o = h; ch.push_back(e); } });
    w.var(ch.size()); for (u8* e : ch) { w.pod(*reinterpret_cast<FGuid*>(e)); w.value(m->c, e + m->mapLayout[0]); }
    bool gone = g_said.size() > there.size(); if (gone) for (auto it = g_said.begin(); it != g_said.end();) if (std::find(there.begin(), there.end(), it->first) == there.end()) it = g_said.erase(it); else ++it;
    w.u8_(all || gone); if (all || gone) { w.var(there.size()); for (auto& g : there) w.pod(g); }                                                       // the complete list of ids, when some have to go
    u8 which = 0; for (int i = 0; i < NL; i++) { u64 h = deepHashProp(prop(d->cls, LISTS[i]), d); if (all || h != g_listSaid[i]) { g_listSaid[i] = h; which |= u8(1 << i); } }
    w.u8_(which); for (int i = 0; i < NL; i++) if (which >> i & 1) w.prop(prop(d->cls, LISTS[i]), d);
    if (ch.empty() && !gone && !which) return false; out = std::move(w); return true;
}
static void chatTick(UObject* d) { if (S.now - g_chatT < 0.2) return; g_chatT = S.now; Writer w; if (chatMsg(d, w, false)) broadcast(M_Progress, w); }
static FGuid g_evId; static const void* g_evClient = nullptr;
static void dlg(UObject* d, const char* ev) { fire(d, ev, [](Call& c) { c.set("Subsystem", c.obj); c.set("DialogueId", g_evId); if (g_evClient) c.setCopy("Client", g_evClient); }); }
static void hDialogue(Reader& r) {
    UObject* d = sub(SDialogue); FProperty* m = d ? states(d) : nullptr; if (!m) { r.p = r.e; return; } void* map = &m->at<u8>(d); const UStruct* cs = m->c->strct;
    struct Ev { FGuid id; bool isNew, moved, done, read; }; std::vector<Ev> ev; const bool all = r.u8_(); u64 n = r.var(); if (n > r.left()) { r.bad = true; return; }
    u8* v = static_cast<u8*>(alloc(m->c->elemSize, 16)); memset(v, 0, size_t(m->c->elemSize)); initValue(m->c, v);
    for (u64 i = 0; i < n && !r.bad; i++) {
        FGuid id = r.pod<FGuid>(); r.value(m->c, v); if (r.bad) break; u8* was = static_cast<u8*>(mapFind(map, m, &id)); if (was && deepHash(m->c, was) == deepHash(m->c, v)) continue;
        auto diff = [&](const char* f) { FProperty* p = prop(cs, f); return !was || deepHashProp(p, was) != deepHashProp(p, v); };
        ev.push_back({id, !was, diff("cueIndex") || diff("CueTimestamps") || diff("Branches"), diff("Status") && prop(cs, "Status")->at<u8>(v) > 1, diff("PlayerReadIndex")}); mapPut(map, m, &id, v);
    }
    destroyValue(m->c, v); dealloc(v); if (r.bad) return;
    if (r.u8_()) {
        u64 k = r.var(); if (k > r.left() / 16) { r.bad = true; return; } std::vector<FGuid> there; for (u64 i = 0; i < k; i++) there.push_back(r.pod<FGuid>());
        Writer keep; u64 left = 0; eachSetSlot(map, m->mapLayout[3], [&](u8* e, i32) { if (std::find(there.begin(), there.end(), *reinterpret_cast<FGuid*>(e)) != there.end()) { keep.value(m->a, e); keep.value(m->c, e + m->mapLayout[0]); left++; } });
        if (left < u64(setCount(map))) { Writer w; w.var(left); w.raw(keep.b.data(), keep.b.size()); Reader x(w.b.data(), w.b.size()); x.value(m, map); }
    }
    const u8 which = r.u8_(); for (int i = 0; i < NL && !r.bad; i++) if (which >> i & 1) r.prop(prop(d->cls, LISTS[i]), d); if (r.bad) return;
    if (which >> 4 & 1) fire(d, "OnClientsChangedEvent", [](Call& c) { c.set("Subsystem", c.obj); });
    for (auto& e : ev) {
        g_evId = e.id; Call g(d, "GetClientForDialogue"); g.set("DialogueId", e.id); g.run(); if (!g.fn) return;
        g_evClient = nullptr; if (e.isNew) dlg(d, "OnDialogueStartedEvent"); else if (e.moved) dlg(d, "OnDialogueAdvancedEvent"); if (e.read && !e.isNew) dlg(d, "OnDialogueReadEvent"); if (e.done) dlg(d, "OnDialogueFinishedEvent"); dlg(d, "OnDialogueChangedEvent");
        g_evClient = g.buf + g.fn->retOffset; dlg(d, "OnClientDialogueChangedEvent"); g_evClient = nullptr;
    }
    if (all) logf("chats: %zu brought up to date", ev.size());
}
static bool mayAnswer(Peer&, Call& c) { UObject* d = sub(SDialogue); Call q(d, "IsPendingForPlayerChoice"); q.set("DialogueId", c.get<FGuid>("DialogueId")); q.run(); return q.retBool(); }                 // the first answer counts
static bool mayRead(Peer&, Call& c) { UObject* d = sub(SDialogue); auto& l = ref<TArr<FGuid>>(d, "UnreadDialogues"); FGuid id = c.get<FGuid>("DialogueId"); for (i32 i = 0; i < l.num; i++) if (l[i] == id) return true; return false; }

static const GateDef g_gate[] = {
    {SPhone, "PushNotification", Never, noNote}, {SPhone, "MakeApplicationAvailable", Never}, {SPhone, "DisableApplication", Never},
    {SPhone, "StartCall", Never}, {SPhone, "StopCall", Never}, {SPhone, "AcceptCall", Ask}, {SPhone, "StopActiveCall", Ask}, {SPhone, "OnActiveCallAudioEventEnded", Never},
    {SDialogue, "StartDialogue", Never}, {SDialogue, "StopDialogue", Never}, {SDialogue, "FastForwardDialogue", Never}, {SDialogue, "OnCueDelayEnded", Never}, {SDialogue, "OnClientCooldownEnded", Never},
    {SDialogue, "CommitPlayerCue", Ask, nullptr, mayAnswer}, {SDialogue, "MarkDialogueRead", Ask, nullptr, mayRead},
};
static const MirrorDef g_mirrored[] = {{SPhone, "AvailableAppsTags", nullptr, takeApps}, {SPhone, "NotificationsStopList", nullptr, takeAllowed}};

static void pInit() { gates(g_gate, int(std::size(g_gate))); mirrors(g_mirrored, int(std::size(g_mirrored))); topic(T_Note, hNote); topic(T_Missed, hMissed); topic(T_Call, hCall); topic(T_Dialogue, hDialogue); }
static void pReset() { g_call = {}; g_callKnown = g_hold = false; g_callTried = -10; g_notes.clear(); g_said.clear(); for (auto& h : g_listSaid) h = 0; }
static void pStart() { pReset(); if (S.host()) if (UObject* ph = sub(SPhone)) gated(ph, "PushNotification", nullptr, notePost); }
static void pTick() { if (UObject* ph = sub(SPhone)) { callTick(ph); if (S.client()) noteTick(ph); } if (S.host() && S.anyLive()) if (UObject* d = sub(SDialogue)) chatTick(d); }
static void pPeerLive(Peer& p) { if (UObject* ph = sub(SPhone)) { tellCall(ph); tellMissed(p, ph); } send(p, M_Progress, callMsg()); if (UObject* d = sub(SDialogue)) { Writer w; if (chatMsg(d, w, true)) broadcast(M_Progress, w); } }
const Part phone = {pInit, pReset, pReset, pStart, pTick, pPeerLive};
}
