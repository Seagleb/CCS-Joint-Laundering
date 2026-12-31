#include "figure.h"
#include <algorithm>
#include <cmath>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

namespace coop::figure {
struct V2 { double x, y; }; struct Tangent { FVector x; bool flip; u8 pad[7]; }; static_assert(sizeof(Tangent) == 32);
struct Mesh { FVector joint; std::vector<FVector> pos, nrm; std::vector<Tangent> tan; std::vector<V2> uv; std::vector<i32> tri; std::vector<float> follow; };
struct Corner { float p[3], n[3], x[3], follow; bool flip; static FVector of(const float* f) { return {f[0], f[1], f[2]}; } };
struct Share { std::vector<i32> from, tri; std::vector<Corner> all; };           // a part of a piece that is drawn on its own: its corners in the piece, its triangles, and all about its corners in one row, because looking them up here and there takes longer than bending them
static Mesh g_mesh[FP_COUNT]; static Rgb g_color[MAX_PLAYERS]; static std::string g_dir; static bool g_ok = false, g_tried = false;
struct Tex { UObject* o = nullptr; i32 idx = 0, serial = 0; bool ok() const { return o && alive(o, idx) && serialOf(o) == serial; } };
static Share g_share[FP_COUNT][2][3]; static double g_half[FP_COUNT], g_thick[FP_COUNT];            // [upper or lower half][0: changes when the joint moves, 1: seldom changes, 2: the top of a limb, sewn to the body]; half: 0 = a stiff piece; thick: at the joint
constexpr double RAD = 3.14159265358979 / 180, TIGHT = 1; static double around(int i) { return i >= FP_SleeveL ? 10 : 13; }      // cm above and below the joint that are bent all the time
static float g_paint = 2;                                                        // this way of painting halves the light
static std::unordered_map<std::string, Tex> g_tex;                              // pictures in use, by file name

static std::string home() {                                                    // <mod>/crew next to <mod>/native
    static std::string d; if (!d.empty()) return d; HMODULE me = nullptr; GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&home), &me);
    wchar_t p[1024]; DWORD n = GetModuleFileNameW(me, p, 1024); std::string s = toU8(reinterpret_cast<const char16_t*>(p), n); size_t q = s.find_last_of("\\/"); return d = s.substr(0, q) + "\\..\\crew";
}
static bool read(const std::string& p, std::vector<u8>& o) {
    FILE* f = _wfopen(reinterpret_cast<const wchar_t*>(toU16(p).c_str()), L"rb"); if (!f) return false; fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET); o.resize(n > 0 ? size_t(n) : 0); size_t r = o.empty() ? 0 : fread(o.data(), 1, o.size(), f); fclose(f); return r == o.size() && r;
}
static void share(int i) {                                                      // which parts of a piece move on their own
    const Mesh& m = g_mesh[i]; g_half[i] = 0; for (auto& a : g_share[i]) for (auto& b : a) b = {}; if (m.pos.empty()) return; const bool arm = i == FP_SleeveL || i == FP_SleeveR, leg = i == FP_ThighL || i == FP_ThighR, cloth = i == FP_Hood || i == FP_Waist;
    if (arm || leg) { double low = 0; for (auto& p : m.pos) low = std::min(low, p.z); const double len = arm ? 30.3 : m.joint.z - g_mesh[i + FP_ShinL - FP_ThighL].joint.z; if (low > -len - 12) return; g_half[i] = len; g_thick[i] = 0; for (auto& p : m.pos) if (std::fabs(p.z + len) < 14) g_thick[i] = std::max(g_thick[i], std::hypot(p.x, p.y)); } else if (!cloth) return;      // 30.3: the game's upper arm
    std::vector<i32> at[2][3]; for (auto& a : at) for (auto& b : a) b.assign(m.pos.size(), -1);
    for (size_t t = 0; t < m.tri.size(); t += 3) {
        double mid = 0, gap = 1e9; bool moves = false, top = false; for (int c = 0; c < 3; c++) { const i32 v = m.tri[t + c]; const double d = -m.pos[v].z - g_half[i]; mid += d; gap = std::min(gap, std::fabs(d)); if (cloth) moves |= i == FP_Hood ? m.follow[v] < 0.999f : m.follow[v] > 0.001f; else top |= !m.follow.empty() && m.follow[v] < 0.999f; }
        const int h = !cloth && mid > 0, s = cloth ? !moves : top && !h ? 2 : gap > around(i); Share& k = g_share[i][h][s]; for (int c = 0; c < 3; c++) { const i32 v = m.tri[t + c]; i32& n = at[h][s][v]; if (n < 0) { n = i32(k.from.size()); k.from.push_back(v); } k.tri.push_back(n); }
    }
    for (auto& a : g_share[i]) for (auto& k : a) {      // from the top down: then the processor guesses right which of the three ways of bending comes next
        const size_t n = k.from.size(); std::vector<i32> order(n), place(n); for (size_t c = 0; c < n; c++) order[c] = i32(c); std::sort(order.begin(), order.end(), [&](i32 x, i32 y) { return m.pos[k.from[x]].z > m.pos[k.from[y]].z; });
        std::vector<i32> from(n); for (size_t c = 0; c < n; c++) { from[c] = k.from[order[c]]; place[order[c]] = i32(c); } k.from = std::move(from); for (auto& t : k.tri) t = place[t];
        for (i32 v : k.from) { const FVector &p = m.pos[v], &q = m.nrm[v], &x = m.tan[v].x; k.all.push_back({{float(p.x), float(p.y), float(p.z)}, {float(q.x), float(q.y), float(q.z)}, {float(x.x), float(x.y), float(x.z)}, m.follow.empty() ? 1 : m.follow[v], m.tan[v].flip}); }
    }
}
bool load(const std::string& dir, std::string& err) {
    std::vector<u8> d; if (!read(dir + "\\crew.bin", d)) { err = "cannot read " + dir + "\\crew.bin"; return false; }
    size_t at = 8; auto left = [&](size_t n) { return at + n <= d.size(); }; const bool v2 = d.size() >= 8 && !memcmp(d.data(), "CCF2", 4); const size_t each = v2 ? 52 : 48; const u32 pieces = d.size() < 8 || (memcmp(d.data(), "CCF1", 4) && !v2) ? 0 : *reinterpret_cast<u32*>(&d[4]); if (v2 ? pieces != FP_COUNT : pieces != FP_Hood && pieces != FP_Hips && pieces != FP_SleeveL) { err = "crew.bin is not a figure"; return false; }
    Mesh m[FP_COUNT]; m[FP_SleeveL].joint = {0.7, -20, 148}; m[FP_SleeveR].joint = {0.7, 20, 148};
    for (u32 c = 0; c < pieces; c++) {
        Mesh& k = m[c]; if (!left(36)) { err = "crew.bin is too short"; return false; } float j[3]; u32 n[2]; memcpy(j, &d[at + 16], 12); memcpy(n, &d[at + 28], 8); at += 36; const size_t v = n[0], t = n[1];
        if (v > 200000 || t > 200000 || !left(v * each + t * 12)) { err = "crew.bin is damaged"; return false; }
        auto* f = reinterpret_cast<const float*>(&d[at]); const float *p = f, *q = p + v * 3, *x = q + v * 3, *w = x + v * 3, *u = w + v, *e = u + v * 2; auto* i = reinterpret_cast<const u32*>(v2 ? e + v : e); at += v * each + t * 12;
        k.joint = {j[0], j[1], j[2]}; k.pos.resize(v); k.nrm.resize(v); k.tan.resize(v); k.uv.resize(v); k.tri.resize(t * 3);
        for (size_t c = 0; c < v; c++) { k.pos[c] = {p[c * 3], p[c * 3 + 1], p[c * 3 + 2]}; k.nrm[c] = {q[c * 3], q[c * 3 + 1], q[c * 3 + 2]}; k.tan[c] = {{x[c * 3], x[c * 3 + 1], x[c * 3 + 2]}, w[c] > 0.5f, {}}; k.uv[c] = {u[c * 2], u[c * 2 + 1]}; }
        if (v2) k.follow.assign(e, e + v);
        for (size_t c = 0; c < t * 3; c++) { if (i[c] >= v) { err = "crew.bin is damaged"; return false; } k.tri[c] = i32(i[c]); }
    }
    if (m[FP_Hips].pos.empty()) m[FP_Hips].joint = m[FP_Torso].joint; for (int k = 0; k < FP_COUNT; k++) g_mesh[k] = std::move(m[k]);
    for (int k = 0; k < FP_COUNT; k++) share(k);
    if (read(dir + "\\colors.txt", d)) { d.push_back(0); char* s = reinterpret_cast<char*>(d.data()); for (auto& c : g_color) { c.r = strtof(s, &s); c.g = strtof(s, &s); c.b = strtof(s, &s); c.a = 1; } }
    g_dir = dir; g_tex.clear(); return g_ok = true;
}
bool ready() { if (!g_tried) { g_tried = true; std::string e; if (!g_ok && !load(home(), e)) logf("the figure of the other players: %s", e.c_str()); } return g_ok; }
const FVector& joint(int i) { return g_mesh[i].joint; }
bool has(int i) { return !g_mesh[i].pos.empty(); }
bool soft(int i) { return g_half[i] > 0; }
double half(int i) { return g_half[i]; }
bool sewn(int i) { return g_half[i] > 0 && !g_share[i][0][2].from.empty(); }
bool wide(int i, double angle) { return (g_thick[i] + TIGHT) * std::tan(angle * RAD / 2) > around(i); }
Rgb color(int p) { ready(); return g_color[p % MAX_PLAYERS]; }

UObject* comp(UObject* actor, const char* cls, UObject* parent, const FVector& at, const FRotator& rot, const FVector& scale) {
    UObject* k = find(cls); if (!k) return nullptr; Call c(actor, "AddComponentByClass"); c.set("Class", k); c.setBool("bManualAttachment", parent != nullptr); c.set("RelativeTransform", FTransform{}); c.setBool("bDeferredFinish", false); c.run(); UObject* o = c.ret<UObject*>(); if (!o || !parent) return o;
    { Call m(o, "SetMobility"); m.set("NewMobility", u8(2)); m.run(); } { Call a(o, "K2_AttachToComponent"); a.set("Parent", parent); a.run(); }        // rules 0: keep relative
    { Call r(o, "K2_SetRelativeLocationAndRotation"); r.set("NewLocation", at); r.set("NewRotation", rot); r.setBool("bTeleport", true); r.run(); } { Call s(o, "SetRelativeScale3D"); s.set("NewScale3D", scale); s.run(); }
    if (func(o->cls, "SetCollisionEnabled")) { Call n(o, "SetCollisionEnabled"); n.set("NewType", u8(0)); n.run(); } return o;
}

UObject* copyOf(UObject* ctx, UObject* base) {
    static UObject *lib = find("/Script/Engine.Default__KismetMaterialLibrary"), *dyn = find("/Script/Engine.MaterialInstanceDynamic"); while (base && isA(base, static_cast<UClass*>(dyn))) base = ref<UObject*>(base, "Parent"); if (!lib || !base) return nullptr;      // a copy of a copy is not possible
    Call c(lib, "CreateDynamicMaterialInstance"); c.set("WorldContextObject", ctx); c.set("Parent", base); c.run(); return c.ret<UObject*>();
}
static UObject* dynamic(UObject* ctx, const char* path) { UObject* base = findOrLoad(path); if (!base) logf("the game has no %s", path); return copyOf(ctx, base); }
void paint(UObject* mat, const char* param, const Rgb& c) { Call v(mat, "SetVectorParameterValue"); v.set("ParameterName", name(param)); v.set("Value", c); v.run(); }
static void give(UObject* mat, const char* param, UObject* tex) { Call s(mat, "SetTextureParameterValue"); s.set("ParameterName", name(param)); s.set("Value", tex); s.run(); }
// Waits until the drawing thread has done everything it was told to do. It paints with the materials that the game thread names, and nothing keeps those alive but the objects that use them: when the game
// cleans up its memory before the thread is done, the material is gone and the game crashes (FMaterialInstanceResource::GetFallback, the parent has no proxy any more).
static void drawn(UObject* ctx, UObject* rt) { static UObject* lib = find("/Script/Engine.Default__KismetRenderingLibrary"); if (!lib || !ctx || !rt) return; Call c(lib, "ReadRenderTargetRawPixel"); c.set("WorldContextObject", ctx); c.set("TextureRenderTarget", rt); c.run(); }
void settled() { for (auto& e : g_tex) if (e.second.ok()) { drawn(G.world, e.second.o); return; } }
// A picture from the disk has no smaller versions of itself and would flicker from a distance. A render target makes them when a material is painted into it.
static UObject* texture(UObject* ctx, const char* file, bool srgb) {
    Tex& t = g_tex[file]; if (t.ok()) return t.o; t = {}; static UObject* lib = find("/Script/Engine.Default__KismetRenderingLibrary"); if (!lib) return nullptr; UObject *pic = nullptr, *rt = nullptr;
    { Call c(lib, "ImportFileAsTexture2D"); c.set("WorldContextObject", ctx); if (void* f = c.ptr("Filename")) setFString(*static_cast<RawArray*>(f), g_dir + "\\" + file); c.run(); pic = c.ret<UObject*>(); } if (!pic) { logf("cannot use the picture %s", file); return nullptr; }
    i32 w, h; { Call c(pic, "Blueprint_GetSizeX"); c.run(); w = c.ret<i32>(); } { Call c(pic, "Blueprint_GetSizeY"); c.run(); h = c.ret<i32>(); }
    { Call c(lib, "CreateRenderTarget2D"); c.set("WorldContextObject", ctx); c.set("Width", i32(8)); c.set("Height", i32(8)); c.set("Format", u8(srgb ? 3 : 2)); c.set("ClearColor", Rgb{0, 0, 0, 1}); c.setBool("bAutoGenerateMipMaps", true); c.run(); rt = c.ret<UObject*>(); } if (!rt) return nullptr;
    ref<u8>(rt, "Filter") = 3; ref<u8>(rt, "LODGroup") = 3; ref<u8>(rt, "MipsSamplerFilter") = 1;                      // default filter of the group Character: sharp at flat angles
    { Call c(lib, "ResizeRenderTarget2D"); c.set("TextureRenderTarget", rt); c.set("Width", w); c.set("Height", h); c.run(); }
    drawn(ctx, rt);                                                             // it has to make the new size first, otherwise the picture would be painted for the old one
    UObject* brush = dynamic(ctx, "/Interchange/gltf/MaterialInstances/MI_Unlit_Opaque.MI_Unlit_Opaque"); if (!brush) return nullptr; give(brush, "BaseColorTexture", pic); paint(brush, "BaseColorFactor", {g_paint, g_paint, g_paint, 1});
    { Call c(lib, "DrawMaterialToRenderTarget"); c.set("WorldContextObject", ctx); c.set("TextureRenderTarget", rt); c.set("Material", brush); c.run(); }
    drawn(ctx, rt);                                                             // nobody but us knows the brush
    t = {rt, rt->index, ensureSerial(rt)}; return rt;
}
UObject* material(UObject* actor, int player) {
    if (!ready() || !G.world) return nullptr; char f[32]; snprintf(f, sizeof f, "color_%d.jpg", player % MAX_PLAYERS); UObject *c0 = texture(G.world, f, true), *orm = texture(G.world, "orm.png", false), *n = texture(G.world, "normal.png", false); if (!c0 || !orm || !n) return nullptr;
    UObject* m = dynamic(actor, "/Interchange/gltf/MaterialInstances/MI_Default_Opaque.MI_Default_Opaque"); if (!m) return nullptr; give(m, "BaseColorTexture", c0); give(m, "MetallicRoughnessTexture", orm); give(m, "OcclusionTexture", orm); give(m, "NormalTexture", n); return m;
}
static bool g_dry = false; static double g_told = 0; static size_t g_sent = 0; Cost cost() { const Cost c{g_told, g_sent}; g_told = 0; g_sent = 0; return c; }
static std::vector<FVector> g_pos, g_nrm; static std::vector<Tangent> g_tan; static size_t g_n = 0; static void room(size_t n) { g_n = n; if (g_pos.size() < n) { g_pos.resize(n); g_nrm.resize(n); g_tan.resize(n); } }      // where the corners of a share are now
static void send(UObject* o, bool make, int section, const Share* k, const Mesh& m) {      // tells the engine; make: for the first time, with triangles and places in the picture
    if (g_dry) { g_sent += g_n; return; } const double t0 = now_ms(); static std::vector<V2> uv; Call c(o, make ? "CreateMeshSection_LinearColor" : "UpdateMeshSection_LinearColor"); auto arr = [&](const char* n, const void* d, size_t k) { if (auto* a = static_cast<RawArray*>(c.ptr(n))) *a = {static_cast<u8*>(const_cast<void*>(d)), i32(k), i32(k)}; };
    c.set("SectionIndex", i32(section)); arr("Vertices", g_pos.data(), g_n); arr("Normals", g_nrm.data(), g_n); arr("Tangents", g_tan.data(), g_n);
    if (make) { if (k) { uv.clear(); for (i32 v : k->from) uv.push_back(m.uv[v]); } const auto& t = k ? k->tri : m.tri; const auto& q = k ? uv : m.uv; arr("Triangles", t.data(), t.size()); arr("UV0", q.data(), q.size()); }
    c.run(); for (const char* n : {"Vertices", "Normals", "Tangents", "Triangles", "UV0"}) if (make || n[0] == 'V' || n[0] == 'N' || n[1] == 'a') arr(n, nullptr, 0);      // our memory, not the engine's
    g_told += now_ms() - t0; g_sent += g_n;
}
UObject* piece(UObject* actor, UObject* parent, int i, UObject* mat, int half) {
    UObject* o = comp(actor, "/Script/ProceduralMeshComponent.ProceduralMeshComponent", parent); if (!o) return nullptr; const Mesh& m = g_mesh[i]; int n = 0;
    auto finish = [&](int section) { Call s(o, "SetMaterial"); s.set("ElementIndex", i32(section)); s.set("Material", mat); s.run(); };
    for (int s = 0; s < 3; s++) if (const Share& k = g_share[i][half][s]; !k.from.empty()) { room(k.from.size()); for (size_t c = 0; c < g_n; c++) { const i32 v = k.from[c]; g_pos[c] = m.pos[v]; g_pos[c].z += half * g_half[i]; g_nrm[c] = m.nrm[v]; g_tan[c] = m.tan[v]; } send(o, true, s, &k, m); finish(s); n++; }
    if (!n) { room(m.pos.size()); std::copy(m.pos.begin(), m.pos.end(), g_pos.begin()); std::copy(m.nrm.begin(), m.nrm.end(), g_nrm.begin()); std::copy(m.tan.begin(), m.tan.end(), g_tan.begin()); send(o, true, 0, nullptr, m); finish(0); }
    { Call s(o, "SetReceivesDecals"); s.setBool("bNewReceivesDecals", false); s.run(); } return o;
}
struct Turn { double c, s; };
static Turn turnOf(double deg) {                                                 // cosine and sine from a table: exact to 0.000003, and several times faster. deg: -1440 and more
    static const struct Table { Turn t[1441]; Table() { for (int i = 0; i <= 1440; i++) t[i] = {std::cos(i * 0.25 * RAD), std::sin(i * 0.25 * RAD)}; } } all;
    const double x = (deg + 1440) * 4; const int n = int(x); const double f = x - n; const Turn &a = all.t[n % 1440], &b = all.t[n % 1440 + 1]; return {a.c + (b.c - a.c) * f, a.s + (b.s - a.s) * f};
}
struct Partly {                                                                  // a turn of which every corner does a part
    FVector ax{0, 0, 1}; double c[66], s[66];
    explicit Partly(const FQuat& q) {
        const double l = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z), full = 2 * std::atan2(l, std::fabs(q.w)), sign = q.w < 0 ? -1 : 1; if (l > 1e-9) ax = {q.x / l * sign, q.y / l * sign, q.z / l * sign};
        for (int i = 0; i < 66; i++) { c[i] = std::cos(full * i / 64); s[i] = std::sin(full * i / 64); }
    }
    struct Turn { const FVector& a; double c, s; FVector operator()(const FVector& p) const { const double d = (a.x * p.x + a.y * p.y + a.z * p.z) * (1 - c); return {p.x * c + (a.y * p.z - a.z * p.y) * s + a.x * d, p.y * c + (a.z * p.x - a.x * p.z) * s + a.y * d, p.z * c + (a.x * p.y - a.y * p.x) * s + a.z * d}; } };
    Turn at(double part) const { const double x = std::clamp(part, 0.0, 1.0) * 64, f = x - int(x); const int i = int(x); return {ax, c[i] + (c[i + 1] - c[i]) * f, s[i] + (s[i + 1] - s[i]) * f}; }
};
// Every thread of the cloth runs straight along the upper half, round the joint in a part of a circle, and straight along the lower half. Threads on the inside get a tight circle, so that the cloth creases there and does not go through itself.
// Both halves are drawn on their own, each in its own space. So the engine knows how they move, and only what is near the joint has to be sent again.
void bend(UObject* upper, UObject* lower, int i, double angle, double roll, double twist, const FQuat& body, int parts) {
    const Mesh& m = g_mesh[i]; const bool leg = i < FP_SleeveL; const double len = g_half[i], HOSE = leg ? 6 : 5, B = std::max(angle, 0.5) * RAD, k = std::tan(B / 2), R0 = HOSE / k, side = leg ? 180 : 0, cr = std::cos((side + roll) * RAD), sr = std::sin((side + roll) * RAD), cB = std::cos(B), sB = std::sin(B), end = leg ? 26 : 17, bow = B / RAD / 2;
    auto ease = [](double x) { x = std::clamp(x, 0.0, 1.0); return x * x * (3 - 2 * x); }; Turn table[201];
    auto around = [&](double t, double part) { const double e = (t < len ? -roll * (1 - part * ease((t - 3) / (len - 8))) : -twist * ease((t - len - 4) / end)) - side; return turnOf(e); };      // the top stays where it is, the joint is turned to the side it bends to, the cuff follows the hand
    for (int j = 0; j <= 200; j++) table[j] = around(j * 0.5 - 12, 1);
    const Partly root(body);
    for (int h = 0; h < 2; h++) for (int s = 0; s < 3; s++) {
        const Share& q = g_share[i][h][s]; UObject* o = h ? lower : upper; if (!(parts >> s & 1) || q.from.empty() || !o) continue; const size_t n = q.from.size(); room(n);
        for (size_t v = 0; v < n; v++) {
            const Corner& k0 = q.all[v]; const FVector p = Corner::of(k0.p), nr = Corner::of(k0.n), w = Corner::of(k0.x); const double t = -p.z, f = std::clamp((t + 12) * 2, 0.0, 199.99); const int j = int(f); const double g = f - j; double c = table[j].c + (table[j + 1].c - table[j].c) * g, z = table[j].s + (table[j + 1].s - table[j].s) * g; if (s == 2) { const Turn u = around(t, k0.follow); c = u.c; z = u.s; }      // the seam to the body does not turn with the arm
            const double a = p.x * c - p.y * z, b = p.x * z + p.y * c, r = std::max(R0 - a, TIGHT), T = (a + r) * k, d = t - len; double x, y, ct, st;      // a: towards the inside of the joint, b: sideways. x, y: in the plane of the limb, along a and up, from the joint
            if (d <= -T) { ct = 1; st = 0; x = a; y = -d; } else if (d >= T) { ct = cB; st = sB; x = d * sB + a * cB; y = -d * cB + a * sB; }
            else { const Turn e = turnOf(bow * (d + T) / T); ct = e.c; st = e.s; x = a + r - r * ct; y = T - r * st; }
            if (h) { const double x2 = x * cB + y * sB, c2 = ct * cB + st * sB; y = y * cB - x * sB; x = x2; st = st * cB - ct * sB; ct = c2; }      // seen from the lower half
            const double C = h ? (leg ? -1 : 1) : cr, Z = h ? 0 : sr; auto put = [&](const FVector& u) { const double ua = u.x * c - u.y * z, ub = u.x * z + u.y * c, X = ua * ct - u.z * st; return FVector{X * C - ub * Z, X * Z + ub * C, ua * st + u.z * ct}; };
            g_pos[v] = {x * C - b * Z, x * Z + b * C, h ? y : y - len}; g_nrm[v] = put(nr); g_tan[v] = {put(w), k0.flip, {}};
            if (s == 2) { const auto t = root.at(1 - k0.follow); g_pos[v] = t(g_pos[v]); g_nrm[v] = t(g_nrm[v]); g_tan[v].x = t(g_tan[v].x); }
        }
        send(o, false, s, nullptr, m);
    }
}
void nod(UObject* o, int i, const FQuat& turn) {                                 // each corner turns as much as it follows the other side
    const Mesh& m = g_mesh[i]; const Share& q = g_share[i][0][0]; const size_t n = q.from.size(); if (!n) return; room(n);
    const Partly part(turn); for (size_t v = 0; v < n; v++) { const Corner& k = q.all[v]; const auto t = part.at(i == FP_Hood ? 1 - k.follow : k.follow); g_pos[v] = t(Corner::of(k.p)); g_nrm[v] = t(Corner::of(k.n)); g_tan[v] = {t(Corner::of(k.x)), k.flip, {}}; }
    send(o, false, 0, nullptr, m);
}
std::string speed() {                                                            // how long the calculation takes at full speed, without the engine
    std::string s; char b[120]; g_dry = true; UObject* any = reinterpret_cast<UObject*>(1); const FQuat q{0.1, 0.05, 0, 0.99};
    for (int i : {int(FP_SleeveL), int(FP_ThighL)}) for (int parts : {1, 2, 4}) { if (!soft(i)) continue; cost(); const double t = now_ms(); for (int k = 0; k < 400; k++) bend(any, any, i, 60 + k * 0.1, 5, 10, q, parts); const double d = now_ms() - t; const Cost c = cost(); snprintf(b, sizeof b, "%s part %d: %.1f ns per corner\n", i == FP_SleeveL ? "sleeve" : "leg", parts, d * 1e6 / std::max<size_t>(c.corners, 1)); s += b; }
    cost(); const double t = now_ms(); for (int k = 0; k < 400; k++) nod(any, FP_Hood, q); const double d = now_ms() - t; snprintf(b, sizeof b, "hood: %.1f ns per corner\n", d * 1e6 / std::max<size_t>(cost().corners, 1)); g_dry = false; return s + b;
}
std::string debug() { std::string s = g_ok ? g_dir : "nothing loaded"; char b[80]; for (auto& m : g_mesh) { snprintf(b, sizeof b, "\n%zu corners, %zu triangles, joint %.1f %.1f %.1f", m.pos.size(), m.tri.size() / 3, m.joint.x, m.joint.y, m.joint.z); s += b; } return s; }
}
