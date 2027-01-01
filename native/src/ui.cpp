// In-game menus, built at run time from the engine's plain widgets plus the game's own menu buttons:
// a CO-OP button in the main menu and in the pause menu, the panel behind it, and short messages on screen.
// Everything is rebuilt after a map change. Clicks are polled, so no delegates have to be bound.
#include "ui.h"
#include "session.h"
#include "net.h"
#include "loadworld.h"
#include <algorithm>
#include <cstdio>
#include <functional>

namespace coop::ui {
struct Ref { UObject* o = nullptr; i32 idx = 0, serial = 0; Ref() = default; Ref(UObject* x) : o(x), idx(x ? x->index : 0), serial(x ? ensureSerial(x) : 0) {} bool ok() const { return o && alive(o, idx) && serialOf(o) == serial; } };
enum Vis : u8 { V_Visible, V_Collapsed, V_Hidden, V_Ghost /* seen, but the mouse goes through */, V_SelfGhost };
enum Act { A_None, A_Open, A_Close, A_Host, A_Stop, A_Join, A_JoinIp, A_Invite, A_SteamWindow, A_Kick, A_Anyone, A_Direct, A_Hidden };
struct Button { Ref w; Act act; std::string arg, label; bool down = false; };
struct Toast { Ref w; double t; };
struct V2 { double x = 0, y = 0; };

static Ref g_root, g_canvas, g_open, g_panel, g_body, g_status, g_toasts, g_lists[2], g_ip, g_pw;
static std::vector<Button> g_buttons; static std::vector<Toast> g_toastList;
static std::string g_sig, g_empty, g_listSig[2], g_ipText = "", g_pwText = "", g_error; static bool g_shown = false, g_direct = false; static int g_menu = 0;   // g_menu: 1 main menu, 2 pause menu
static V2 g_placed;                                                          // the screen for which the button was placed
static double g_tMenu = 0, g_tList = 0, g_tBuild = 0; static std::vector<net::Friend> g_friends; static std::unordered_map<std::string, double> g_invited;

// ---- building blocks
static void put(UObject* o, const char* p, const char* text) { FProperty* f = o ? prop(o->cls, p) : nullptr; if (!f || !importText(f, reinterpret_cast<u8*>(o) + f->offset, toU16(text))) logf("ui: cannot set %s", p); }
static UObject* make(const char* cls) {
    static UObject* gs = find("/Script/Engine.Default__GameplayStatics"); UObject* c = find(cls); if (!gs || !c || !g_root.o) return nullptr;
    Call k(gs, "SpawnObject"); k.set("objectClass", c); k.set("Outer", g_root.o); k.run(); return k.ret<UObject*>();
}
static void setText(UObject* w, const std::string& s) {
    static UObject* lib = find("/Script/Engine.Default__KismetTextLibrary"); if (!w || !lib) return;
    Call t(lib, "Conv_StringToText"); setFString(*static_cast<RawArray*>(t.ptr("InString")), s); t.run(); Call c(w, "SetText"); if (c.fn) { c.setCopy("InText", t.buf + t.fn->retOffset); c.run(); }
}
static std::string getText(UObject* w) {
    static UObject* lib = find("/Script/Engine.Default__KismetTextLibrary"); if (!w || !lib) return ""; Call c(w, "GetText"); c.run(); if (!c.fn) return "";
    Call t(lib, "Conv_TextToString"); t.setCopy("InText", c.buf + c.fn->retOffset); t.run(); return utf8(t.ret<RawArray>());
}
static void show(UObject* w, Vis v) { if (!w) return; Call c(w, "SetVisibility"); c.set("InVisibility", v); c.run(); }
static bool is(UObject* w, const char* q) { Call c(w, q); c.run(); return c.retBool(); }
struct Pad { float l = 0, t = 0, r = 0, b = 0; };
static UObject* add(UObject* parent, UObject* child, Pad pad = {}, u8 h = 0, u8 v = 0, float fill = 0) {     // h/v: 0 fill, 1 start, 2 centre, 3 end
    if (!parent || !child) return nullptr; Call c(parent, "AddChild"); c.set("Content", child); c.run(); UObject* s = c.ret<UObject*>(); if (!s) return nullptr;
    if (func(s->cls, "SetPadding")) { Call p(s, "SetPadding"); p.set("InPadding", pad); p.run(); }
    if (func(s->cls, "SetHorizontalAlignment")) { Call p(s, "SetHorizontalAlignment"); p.set("InHorizontalAlignment", h); p.run(); }
    if (func(s->cls, "SetVerticalAlignment")) { Call p(s, "SetVerticalAlignment"); p.set("InVerticalAlignment", v); p.run(); }
    if (fill > 0 && func(s->cls, "SetSize")) { struct Size { float value; u8 rule; } z{fill, 1}; Call p(s, "SetSize"); p.set("InSize", z); p.run(); }
    return s;
}
static void anchor(UObject* slot, V2 at, V2 align, V2 pos, V2 size = {0, 0}) {  // on the canvas; without a size the widget decides
    if (!slot) return; struct { V2 a, b; } an{at, at}; { Call c(slot, "SetAnchors"); c.set("InAnchors", an); c.run(); } { Call c(slot, "SetAlignment"); c.set("InAlignment", align); c.run(); }
    { Call c(slot, "SetPosition"); c.set("InPosition", pos); c.run(); } if (size.x > 0) { Call c(slot, "SetSize"); c.set("InSize", size); c.run(); } else { Call c(slot, "SetAutoSize"); c.setBool("InbAutoSize", true); c.run(); }
}
// The game's colours, as linear values.
#define PINK "R=1.0,G=0.09,B=0.69,A=1"
#define LIGHT "R=1.0,G=0.52,B=0.88,A=1"
#define PURPLE "R=0.36,G=0.035,B=1.0,A=1"
#define DARK "R=0.0144,G=0.004,B=0.032,A=0.97"
#define INK "R=0.05448,G=0,B=0.046665,A=1"
#define CYAN "R=0,G=1,B=0.75,A=1"
#define WHITE "R=1,G=1,B=1,A=1"
#define GREY "R=0.55,G=0.48,B=0.62,A=1"
static UObject* text(const std::string& s, int size, const char* color = WHITE, bool heavy = true, bool wrap = false) {
    UObject* w = make("/Script/UMG.TextBlock"); if (!w) return nullptr; char b[400];
    snprintf(b, sizeof b, "(TypefaceFontName=\"%s\",Size=%d,LetterSpacing=%d,OutlineSettings=(OutlineSize=%d,OutlineColor=(" INK ")))", heavy ? "Bold" : "Regular", size, heavy ? 90 : 10, heavy ? 2 : 0); put(w, "Font", b);
    snprintf(b, sizeof b, "(SpecifiedColor=(%s),ColorUseRule=UseColor_Specified)", color); put(w, "ColorAndOpacity", b); if (wrap) setBool(w, "AutoWrapText", true); setText(w, s); return w;
}
void* nameTag(const std::string& s, const char* color) {
    UObject* gi = G.engine ? ref<UObject*>(G.engine, "GameInstance") : nullptr; static UObject* gs = find("/Script/Engine.Default__GameplayStatics"); if (!gi || !gs) return nullptr; const Ref keep = g_root;
    Call k(gs, "SpawnObject"); k.set("objectClass", find("/Script/UMG.UserWidget")); k.set("Outer", gi); k.run(); UObject* w = k.ret<UObject*>(); if (!w) return nullptr;
    g_root = Ref(w); UObject *tree = make("/Script/UMG.WidgetTree"), *t = text(s, 15, color); g_root = keep; if (!tree || !t) return nullptr;       // make() puts everything into g_root
    ref<UObject*>(w, "WidgetTree") = tree; ref<UObject*>(tree, "RootWidget") = t; show(w, V_Ghost); return w;
}
static std::string brush(const char* fill, const char* line, float width, float radius) {
    char b[500]; snprintf(b, sizeof b, "(DrawAs=RoundedBox,TintColor=(SpecifiedColor=(%s),ColorUseRule=UseColor_Specified),OutlineSettings=(CornerRadii=(X=%.0f,Y=%.0f,Z=%.0f,W=%.0f),Color=(SpecifiedColor=(%s),ColorUseRule=UseColor_Specified),Width=%.1f,RoundingType=FixedRadius))", fill, radius, radius, radius, radius, line, width); return b;
}
static UObject* frame(const char* fill, const char* line, float width) { UObject* w = make("/Script/UMG.Border"); if (w) put(w, "Background", brush(fill, line, width, 5).c_str()); return w; }
static UObject* button(UObject* parent, const std::string& label, Act act, const std::string& arg = "", bool strong = true, int size = 13, Pad pad = {8, 3, 0, 3}) {
    UObject* w = make("/Script/UMG.Button"); if (!w) return nullptr;
    std::string st = "(Normal=" + (strong ? brush(PINK, INK, 2, 3) : brush(PURPLE, INK, 2, 3)) + ",Hovered=" + brush(LIGHT, CYAN, 2, 3) + ",Pressed=" + brush(CYAN, INK, 2, 3) + ",Disabled=" + brush(GREY, INK, 2, 3) + ",NormalPadding=(Left=16,Top=5,Right=16,Bottom=5),PressedPadding=(Left=16,Top=6,Right=16,Bottom=4))";
    put(w, "WidgetStyle", st.c_str()); add(w, text(label, size), {}, 2, 2); add(parent, w, pad, 3, 2); g_buttons.push_back({w, act, arg, label}); return w;
}
static UObject* column() { return make("/Script/UMG.VerticalBox"); }
static UObject* line(UObject* parent, Pad pad = {0, 3, 0, 3}) { UObject* r = make("/Script/UMG.HorizontalBox"); add(parent, r, pad); return r; }
static void heading(UObject* parent, const std::string& s) { add(parent, text(s, 13, PINK), {0, 14, 0, 4}); }
static void para(UObject* parent, const std::string& s, const char* color = GREY) { add(parent, text(s, 13, color, false, true), {0, 2, 0, 4}); }
static UObject* input(UObject* parent, const std::string& value, const char* hint, float fill) {
    UObject* w = make("/Script/UMG.EditableTextBox"); if (!w) return nullptr; std::string n = brush("R=0.05,G=0.02,B=0.09,A=1", PURPLE, 2, 3), f = brush("R=0.08,G=0.03,B=0.14,A=1", CYAN, 2, 3);
    std::string st = "(BackgroundImageNormal=" + n + ",BackgroundImageHovered=" + n + ",BackgroundImageFocused=" + f + ",BackgroundImageReadOnly=" + n + ",Padding=(Left=10,Top=6,Right=10,Bottom=6),ForegroundColor=(SpecifiedColor=(" WHITE ")),FocusedForegroundColor=(SpecifiedColor=(" WHITE ")),TextStyle=(Font=(Size=13),ColorAndOpacity=(SpecifiedColor=(" WHITE "))))";
    put(w, "WidgetStyle", st.c_str()); if (!value.empty()) setText(w, value);
    { static UObject* lib = find("/Script/Engine.Default__KismetTextLibrary"); Call t(lib, "Conv_StringToText"); setFString(*static_cast<RawArray*>(t.ptr("InString")), hint); t.run(); Call c(w, "SetHintText"); if (c.fn) { c.setCopy("InText", t.buf + t.fn->retOffset); c.run(); } }
    add(parent, w, {0, 0, 0, 0}, 0, 2, fill); return w;
}
static void clear(UObject* panel) {                                             // also forgets the buttons that were in it
    if (!panel) return; Call c(panel, "ClearChildren"); c.run();
}
static void forgetButtons(Act a) { g_buttons.erase(std::remove_if(g_buttons.begin(), g_buttons.end(), [a](const Button& b) { return b.act == a; }), g_buttons.end()); }

// ---- the lists: who is here, friends
static const char* phaseText(const Peer& p) { return p.st == Phase::Syncing ? "receiving the world" : p.st == Phase::Loading ? "loading" : p.st == Phase::Live ? "" : "connecting"; }
static void fillPlayers() {
    std::vector<int> ids; for (auto& k : names) ids.push_back(k.first); std::sort(ids.begin(), ids.end()); std::string sig;
    auto info = [&](int id) { Peer* p = S.host() ? peer(u8(id)) : id == 0 && !S.peers.empty() ? &S.peers[0] : nullptr; std::string t = id == S.me ? "you" : ""; if (id == 0) t += t.empty() ? "host" : ", host"; if (p) { std::string s = S.host() ? phaseText(*p) : ""; if (s.empty() && p->rtt > 0) s = std::to_string(int(p->rtt * 1000 / 10 + 0.5) * 10) + " ms"; if (!s.empty()) t += (t.empty() ? "" : ", ") + s; } return t; };
    for (int id : ids) sig += std::to_string(id) + names[id].name + info(id) + "|"; if (sig == g_listSig[0] || !g_lists[0].ok()) return; g_listSig[0] = sig;
    clear(g_lists[0].o); forgetButtons(A_Kick);
    for (int id : ids) { UObject* r = line(g_lists[0].o); add(r, text(names[id].name, 15), {}, 1, 2); add(r, text(info(id), 12, GREY, false), {12, 2, 0, 0}, 1, 2, 1); if (S.host() && id) button(r, "REMOVE", A_Kick, std::to_string(id), false, 11); }
}
static void fillFriends() {                                                     // hosting: everybody online can be invited; otherwise: games to join
    if (!g_lists[1].ok()) return; const bool inviting = S.host(); if (!inviting && net::askPump()) g_tList = 0; if (S.now - g_tList > 3) { g_tList = S.now; g_friends = net::friends(!inviting); } const bool looking = !inviting && net::asking(); std::string sig = inviting ? "i" : looking ? "l" : "j";
    for (auto& f : g_friends) if (inviting || f.state != net::F_Online) { bool fresh = g_invited.count(std::to_string(f.id)) && S.now - g_invited[std::to_string(f.id)] < 20; sig += std::to_string(f.id) + f.name + char('0' + f.state) + (fresh ? "x" : "") + (f.asked ? "a" : "") + "|"; }
    if (!net::steamReady()) sig += "nosteam"; if (sig == g_listSig[1]) return; g_listSig[1] = sig; clear(g_lists[1].o); forgetButtons(inviting ? A_Invite : A_Join); int n = 0;
    for (auto& f : g_friends) {
        if (!inviting && f.state == net::F_Online) continue; std::string id = std::to_string(f.id); UObject* r = line(g_lists[1].o); n++; const bool idle = !inviting && f.state == net::F_InGame && f.asked;
        add(r, text(f.name, 15), {}, 1, 2); add(r, text(f.state == net::F_Hosting ? "hosting a game" : idle ? "playing, but not hosting" : f.state == net::F_InGame ? "playing Cash Cleaner Simulator" : "online", 12, f.state == net::F_Online || idle ? GREY : CYAN, false), {12, 2, 0, 0}, 1, 2, 1);
        if (!inviting) { if (f.state == net::F_Hosting) button(r, "JOIN", A_Join, id); } else if (g_invited.count(id) && S.now - g_invited[id] < 20) add(r, text("invited", 12, CYAN, false), {8, 4, 8, 4}, 3, 2); else button(r, "INVITE", A_Invite, id, f.state != net::F_Online);
    }
    g_empty = n ? "" : !net::steamReady() ? "Steam is not available. Friends on the same network can still join by address." : inviting ? "None of your Steam friends is online right now." : looking ? "Looking for friends who are hosting..." : "None of your Steam friends is hosting right now. Friends who are shown as offline on Steam do not appear here. If a friend invites you, click \"Play game\" in the Steam chat.";
    if (!n) para(g_lists[1].o, g_empty);
}
static UObject* scroll(UObject* parent, float maxHeight) {
    UObject *box = make("/Script/UMG.SizeBox"), *sc = make("/Script/UMG.ScrollBox"); if (!box || !sc) return nullptr; { Call c(box, "SetMaxDesiredHeight"); c.set("InMaxDesiredHeight", maxHeight); c.run(); } add(box, sc); add(parent, box); return sc;
}
static std::string localAddresses();

// ---- the panel
static int mode() { return S.role == Role::Host ? 3 : S.client() ? (S.phase == Phase::Live ? 4 : 5) : S.inGame ? 2 : 1; }          // 1 menu, 2 in the game alone, 3 hosting, 4 guest, 5 joining
static void fillBody() {
    std::string sig = std::to_string(mode()) + (S.allowAnyone ? "a" : "") + (g_direct ? "d" : "") + (net::steamReady() ? "s" : "") + (S.host() && net::shownOffline() ? "o" : "") + g_error; if (sig == g_sig || !g_body.ok()) return;
    if (g_ip.ok()) g_ipText = getText(g_ip.o); if (g_pw.ok()) g_pwText = getText(g_pw.o); g_ip = g_pw = g_lists[0] = g_lists[1] = Ref(); g_listSig[0] = g_listSig[1] = ""; g_sig = sig;
    UObject* b = g_body.o; clear(b); g_buttons.erase(std::remove_if(g_buttons.begin(), g_buttons.end(), [](const Button& k) { return k.act != A_Open && k.act != A_Close; }), g_buttons.end());
    if (!g_error.empty()) para(b, g_error, LIGHT);
    int m = mode(); if ((m == 1 || m == 2) && gameBuild() != TESTED_BUILD) para(b, "The game has been updated since this version of the mod was made. If something goes wrong, look for a newer version of the mod.", LIGHT);
    if (m == 1) {
        heading(b, "FRIENDS WHO ARE HOSTING"); g_lists[1] = scroll(b, 190);
        heading(b, "JOIN BY ADDRESS"); UObject* r = line(b); g_ip = input(r, g_ipText, "IP address, for example 192.168.1.20", 2); add(r, text(" ", 6), {}); g_pw = input(r, g_pwText, "password (if any)", 1); button(r, "JOIN", A_JoinIp);
        heading(b, "HOST A GAME"); para(b, "Load your save with PLAY, open the pause menu there and choose CO-OP. Your friends then join your workshop. Only you save the game.");
    } else if (m == 2) {
        heading(b, "HOST THIS GAME"); para(b, "Up to 7 friends can join this workshop and work with you. Money, quests and machines are shared. Only you save the game.");
        UObject* r = line(b); add(r, text(S.allowAnyone ? "Anyone with an invitation or your address may join" : "Steam friends and people you invite may join", 14, WHITE, false), {}, 1, 2, 1); button(r, "CHANGE", A_Anyone, "", false, 11);
        r = line(b); add(r, text(g_direct ? "Joining by IP address: on" : "Joining by IP address: off (only needed without Steam)", 14, WHITE, false), {}, 1, 2, 1); button(r, "CHANGE", A_Direct, "", false, 11);
        if (g_direct) { r = line(b); add(r, text("Password for joining by address:", 14, WHITE, false), {0, 0, 10, 0}, 1, 2); g_pw = input(r, g_pwText, "no password", 1); }
        r = line(b, {0, 14, 0, 0}); button(r, "START HOSTING", A_Host, "", true, 17, {0, 4, 0, 0});
    } else if (m == 3) {
        heading(b, "PLAYERS"); g_lists[0] = scroll(b, 170); heading(b, "INVITE FRIENDS"); g_lists[1] = scroll(b, 200);
        if (net::shownOffline()) para(b, "Steam shows you as offline, so your friends do not find this game in their list. Invite them, or set your Steam status to Online.", LIGHT);
        if (g_direct) para(b, "Join by address: " + localAddresses());
        UObject* r = line(b, {0, 14, 0, 0}); button(r, "STOP HOSTING", A_Stop, "", true, 14, {0, 0, 0, 0}); if (net::overlayEnabled()) button(r, "STEAM INVITE WINDOW", A_SteamWindow, "", false, 14);
    } else if (m == 4) { heading(b, "PLAYERS"); g_lists[0] = scroll(b, 260); para(b, "This is the host's game. Nothing is written to your own saves."); UObject* r = line(b, {0, 14, 0, 0}); button(r, "LEAVE", A_Stop, "", true, 14, {0, 0, 0, 0}); }
    else { UObject* r = line(b, {0, 14, 0, 0}); button(r, "CANCEL", A_Stop, "", true, 14, {0, 0, 0, 0}); }
}
static void openPanel(bool on) {
    if (g_shown == on) return; g_shown = on; if (!on) { g_error.clear(); g_sig.clear(); } show(g_panel.o, on ? V_Visible : V_Collapsed); g_tList = 0;
}

// ---- root
static UObject* gameButton(const char* cls, const std::string& label) {        // one of the game's own menu buttons
    static UObject* lib = find("/Script/UMG.Default__WidgetBlueprintLibrary"); UObject *c = findOrLoad(cls), *gi = ref<UObject*>(G.engine, "GameInstance"); if (!c || !lib || !gi) return nullptr;
    auto& l = ref<TArr<UObject*>>(gi, "LocalPlayers"); UObject* pc = l.num && l[0] ? ref<UObject*>(l[0], "PlayerController") : nullptr; if (!pc) return nullptr;
    Call k(lib, "Create"); k.set("WorldContextObject", pc); k.set("WidgetType", c); k.set("OwningPlayer", pc); k.run(); UObject* w = k.ret<UObject*>(); if (!w) return nullptr;
    if (FProperty* p = prop(w->cls, "Text")) { static UObject* tl = find("/Script/Engine.Default__KismetTextLibrary"); Call t(tl, "Conv_StringToText"); setFString(*static_cast<RawArray*>(t.ptr("InString")), label); t.run(); copyValue(p, reinterpret_cast<u8*>(w) + p->offset, t.buf + t.fn->retOffset); }
    if (UObject* lb = ref<UObject*>(w, "Label")) setText(lb, label); return w;
}
static bool build() {
    UObject* gi = G.engine ? ref<UObject*>(G.engine, "GameInstance") : nullptr; if (!gi) return false; g_buttons.clear(); g_toastList.clear(); g_sig = g_listSig[0] = g_listSig[1] = ""; g_ip = g_pw = g_lists[0] = g_lists[1] = Ref(); g_shown = false;
    static UObject* gs = find("/Script/Engine.Default__GameplayStatics"); { Call k(gs, "SpawnObject"); k.set("objectClass", find("/Script/UMG.UserWidget")); k.set("Outer", gi); k.run(); g_root = Ref(k.ret<UObject*>()); } if (!g_root.o) return false;
    UObject* tree = make("/Script/UMG.WidgetTree"); UObject* canvas = make("/Script/UMG.CanvasPanel"); if (!tree || !canvas) return false; ref<UObject*>(g_root.o, "WidgetTree") = tree; ref<UObject*>(tree, "RootWidget") = canvas; g_canvas = canvas; show(canvas, V_SelfGhost);
    { Call c(g_root.o, "AddToViewport"); c.set("ZOrder", i32(5000)); c.run(); } show(g_root.o, V_SelfGhost);
    UObject* t = column(); g_toasts = t; show(t, V_Ghost); anchor(add(canvas, t), {0.5, 0}, {0.5, 0}, {0, 26});
    // The panel: a dark box with a pink outline.
    UObject *p = frame(DARK, PINK, 3), *w = make("/Script/UMG.SizeBox"), *v = column(); if (!p || !w || !v) return false; { Call c(w, "SetWidthOverride"); c.set("InWidthOverride", 700.0f); c.run(); }
    add(p, w, {30, 22, 30, 28}); add(w, v); UObject* r = line(v, {}); add(r, text("JOINT LAUNDERING", 30), {}, 1, 2); add(r, text("version " CCS_VERSION, 11, GREY, false), {12, 8, 0, 0}, 1, 2, 1); button(r, "X", A_Close, "", false, 14); g_status = text("", 14, CYAN, false, true); add(v, g_status.o, {0, 2, 0, 0}); g_body = column(); add(v, g_body.o);
    // Behind it a shade over the whole screen that also keeps clicks away from the game's menu.
    UObject *shade = make("/Script/UMG.Border"), *over = make("/Script/UMG.Overlay"); if (!shade || !over) return false; put(shade, "BrushColor", "(R=0,G=0,B=0,A=0.7)"); add(over, shade); add(over, p, {}, 2, 2); g_panel = over; show(over, V_Collapsed);
    if (UObject* s = add(canvas, over)) { struct { V2 a, b; } full{{0, 0}, {1, 1}}; Call a(s, "SetAnchors"); a.set("InAnchors", full); a.run(); Call o(s, "SetOffsets"); o.set("InOffset", Pad{}); o.run(); }
    g_open = Ref(); return true;
}
static void openButton() {                                                      // the game's button classes exist only while its menus are loaded
    if (g_open.ok()) return; UObject* b = gameButton(g_menu == 1 ? "/Game/Core/UI/SystemMenu/W_SystemMenuButton2.W_SystemMenuButton2_C" : "/Game/Core/UI/SystemMenu/W_SystemMenuButton2.W_SystemMenuButton2_C", "Co-op"); if (!b) return;
    g_open = b; g_buttons.erase(std::remove_if(g_buttons.begin(), g_buttons.end(), [](const Button& k) { return k.act == A_Open; }), g_buttons.end()); g_buttons.push_back({b, A_Open, "", "CO-OP"}); add(g_canvas.o, b); g_placed = {};
}
// The screen in the units that widgets are measured in. The game chooses its scale so that there are at least 1280 x 800 of them: 1920 x 1080 and all larger screens of that shape have 1920 x 1080, 1280 x 720 has 1422 x 800.
static V2 screenUnits() {
    static UObject* lib = find("/Script/UMG.Default__WidgetLayoutLibrary"); if (!lib || !G.world) return {}; Call s(lib, "GetViewportSize"), k(lib, "GetViewportScale"); s.set("WorldContextObject", G.world); s.run(); k.set("WorldContextObject", G.world); k.run();
    if (!s.fn || !k.fn || !(k.ret<float>() > 0)) return {}; const V2 v = s.ret<V2>(); return {v.x / k.ret<float>(), v.y / k.ret<float>()};
}
// Next to the game's own buttons, which keep their distance to the middle (pause menu) or to the left edge (main menu) on every screen. The button shows 450 x 110 units around a point 11 above its middle.
static void placeOpen() {
    V2 z = screenUnits(); if (!(z.x > 0)) z = {1920, 1080}; if (z.x == g_placed.x && z.y == g_placed.y) return; g_placed = z; UObject* s = ref<UObject*>(g_open.o, "Slot"); double k = 1;
    if (g_menu == 1) anchor(s, {0, 0.5}, {0.5, 0.5}, {795, z.x < 1480 ? std::max(10.0, 506 - z.y / 2) : 10.0});      // right of PLAY, which ends at 548. On narrow screens the picture with the DLCs comes into the way, so below that (it ends at 422)
    else { k = std::clamp((z.x / 2 - 266) / 450, 0.5, 1.0); anchor(s, {0.5, 0.5}, {0.5, 0.5}, {252 + 225 * k, -113 + 11 * k}); }     // right of SETTINGS, which ends 222 from the middle, and smaller where there is no room
    Call c(g_open.o, "SetRenderScale"); c.set("Scale", V2{k, k}); c.run();
}

// ---- which menu of the game is open
static UObject* activeWidget(const char* cls) {
    UObject* c = find(cls); if (!c) return nullptr; i32 n = objectCount();
    for (i32 i = 0; i < n; i++) { UObject* o = byIndex(i); if (o && o->cls == c && !(o->flags & 0x30) && alive(o, i) && is(o, "IsActivated")) return o; } return nullptr;      // 0x30: class default or archetype
}
static int findMenu() {
    if (loadworld::atMenu()) return !loadworld::introRunning() && activeWidget("/Game/Core/UI/MainMenu/W_MainMenu.W_MainMenu_C") ? 1 : 0;
    if (S.inGame && G.pc && getBool(G.pc, "bShowMouseCursor")) return activeWidget("/Game/Core/UI/SystemMenu/W_SystemMenu.W_SystemMenu_C") ? 2 : 0; return 0;
}

// ---- actions
static void act(Act a, const std::string& arg) {
    std::string e; g_error.clear();
    switch (a) {
    case A_Open: openPanel(!g_shown); break;
    case A_Close: openPanel(false); break;
    case A_Host: g_pwText = g_pw.ok() ? getText(g_pw.o) : g_pwText; if (!hostStart(true, g_direct, PORT, g_direct ? g_pwText : "", e)) g_error = e; break;
    case A_Stop: leave(S.host() ? "You stopped hosting" : "You left the session"); break;
    case A_Join: for (auto& f : g_friends) if (std::to_string(f.id) == arg && !joinConnect(f.connect, "", e)) g_error = e; break;
    case A_JoinIp: {
        g_ipText = getText(g_ip.o); g_pwText = getText(g_pw.o); std::string h = g_ipText; h.erase(std::remove(h.begin(), h.end(), ' '), h.end()); int port = PORT; size_t c = h.rfind(':'); if (c != std::string::npos) { port = atoi(h.c_str() + c + 1); h.resize(c); }
        if (h.empty() || port < 1 || port > 65535) g_error = "Enter the address the host sees in its CO-OP panel."; else if (!joinTcp(h, u16(port), g_pwText, e)) g_error = e; break;
    }
    case A_Invite: if (net::invite(strtoull(arg.c_str(), nullptr, 10), connectString(true))) g_invited[arg] = S.now; else g_error = "Steam could not send the invitation."; break;
    case A_SteamWindow: net::openInvite(connectString(true)); break;
    case A_Kick: kick(u8(atoi(arg.c_str()))); break;
    case A_Anyone: S.allowAnyone = !S.allowAnyone; break;
    case A_Direct: g_direct = !g_direct; break;
    default: break;
    }
}
static void pollClicks() {
    std::vector<std::pair<Act, std::string>> todo;                              // actions rebuild the list
    for (size_t i = 0; i < g_buttons.size(); i++) {
        Button& b = g_buttons[i]; if (!b.w.ok()) { g_buttons.erase(g_buttons.begin() + ptrdiff_t(i--)); continue; }
        bool down = is(b.w.o, "IsPressed"); if (b.down && !down && is(b.w.o, "IsHovered")) todo.push_back({b.act, b.arg}); b.down = down;
    }
    for (auto& t : todo) act(t.first, t.second);
}

// ---- messages
static void addToast(const std::string& s) {
    if (!g_toasts.ok()) return; UObject* f = frame(DARK, PURPLE, 2); add(f, text(s, 14), {18, 7, 18, 8}); add(g_toasts.o, f, {0, 0, 0, 6}, 2); g_toastList.push_back({f, S.now});
}
static void pumpToasts() {
    std::string s; if (g_toasts.ok()) while (g_toastList.size() < 6 && takeNotice(s)) addToast(s);
    for (size_t i = 0; i < g_toastList.size();) {
        double age = S.now - g_toastList[i].t; UObject* w = g_toastList[i].w.ok() ? g_toastList[i].w.o : nullptr; if (w && age < 7) { if (age > 6) { Call c(w, "SetRenderOpacity"); c.set("InOpacity", float(7 - age)); c.run(); } i++; continue; }
        if (w) { Call c(w, "RemoveFromParent"); c.run(); } g_toastList.erase(g_toastList.begin() + ptrdiff_t(i));
    }
}

void reset() { net::askStop(); g_root = g_canvas = g_open = g_panel = g_body = g_status = g_toasts = g_lists[0] = g_lists[1] = g_ip = g_pw = Ref(); g_buttons.clear(); g_toastList.clear(); g_menu = 0; g_shown = false; g_sig.clear(); }
void shutdown() { if (g_root.ok()) { Call c(g_root.o, "RemoveFromParent"); c.run(); } reset(); }
void tick() {
    if (!G.engine || !G.world || !(S.inGame || loadworld::atMenu())) return;
    if (!g_root.ok() || (S.now - g_tBuild > 1 && !is(g_root.o, "IsInViewport"))) { if (S.now - g_tBuild < 1) return; g_tBuild = S.now; reset(); if (!build()) return; }
    if (g_root.ok() && S.now - g_tBuild > 1) g_tBuild = S.now;
    if (S.now - g_tMenu > 0.2) {
        g_tMenu = S.now; int m = findMenu(); if (m != g_menu) { g_menu = m; if (!m) openPanel(false); }
        static bool told = false; if (!S.client() || S.phase == Phase::Live) told = false; else if (!told && g_menu == 1) { told = true; openPanel(true); }       // joining by invitation: show how far it is
        if (g_menu) { openButton(); if (g_open.ok()) placeOpen(); show(g_open.o, g_shown ? V_Collapsed : V_SelfGhost); } else if (g_open.ok()) show(g_open.o, V_Collapsed);
        if (g_shown) { fillBody(); if (g_lists[0].ok()) fillPlayers(); if (g_lists[1].ok()) fillFriends(); static std::string last; std::string st = S.role == Role::None ? (S.status.empty() ? "" : S.status) : S.status; if (st != last || g_sig.empty()) { last = st; setText(g_status.o, st); } }
        if (!g_shown || S.host() || !g_lists[1].ok()) net::askStop();
    }
    if (g_menu) pollClicks(); pumpToasts();
}
std::string debug(const std::string& cmd, const std::string& arg) {             // tests: "list", "friends", "click" <label>[/arg][#n], "text" ip=<text> or pw=<text>, "toast" <text>
    std::string r; if (cmd == "toast") { notice(arg); return "ok"; }
    if (cmd == "text") { UObject* f = arg.rfind("ip=", 0) == 0 && g_ip.ok() ? g_ip.o : arg.rfind("pw=", 0) == 0 && g_pw.ok() ? g_pw.o : nullptr; if (!f) return "no such field"; setText(f, arg.substr(3)); return getText(f); }
    if (cmd == "click") { size_t h = arg.rfind('#'); int nth = h == std::string::npos ? 1 : atoi(arg.c_str() + h + 1); std::string l = arg.substr(0, h); for (auto& b : g_buttons) if ((b.label == l || b.label + "/" + b.arg == l) && --nth == 0) { Act a = b.act; std::string x = b.arg; act(a, x); g_tMenu = 0; return "clicked"; } return "no such button"; }
    if (cmd == "friends") { for (auto& f : g_friends) if (S.host() || f.state != net::F_Online) r += std::to_string(f.state) + (f.asked ? " asked " : " ") + f.name + "\n"; return r + "empty: " + g_empty; }
    r = "menu " + std::to_string(g_menu) + " panel " + std::to_string(g_shown) + " status " + S.status + "\n"; for (auto& b : g_buttons) r += b.label + (b.arg.empty() ? "" : "/" + b.arg) + "\n"; return r;
}
}

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
namespace coop::ui {
static std::string localAddresses() {                                           // of adapters that have a way out, so not those of virtual machines
    std::string r; ULONG n = 32 * 1024; std::vector<u8> buf(n); auto* a = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buf.data());
    static auto get = reinterpret_cast<ULONG(WINAPI*)(ULONG, ULONG, void*, IP_ADAPTER_ADDRESSES*, ULONG*)>(GetProcAddress(LoadLibraryW(L"iphlpapi.dll"), "GetAdaptersAddresses"));
    if (!get || get(AF_INET, GAA_FLAG_INCLUDE_GATEWAYS, nullptr, a, &n)) return "port " + std::to_string(PORT);
    for (; a; a = a->Next) { if (a->OperStatus != IfOperStatusUp || !a->FirstGatewayAddress) continue; for (auto* u = a->FirstUnicastAddress; u; u = u->Next) { char ip[64] = ""; inet_ntop(AF_INET, &reinterpret_cast<sockaddr_in*>(u->Address.lpSockaddr)->sin_addr, ip, sizeof ip); r += (r.empty() ? "" : " or ") + std::string(ip); } }
    return (r.empty() ? "port " : r + ", port ") + std::to_string(PORT);
}
}
