#include "figure.h"
#include <algorithm>
#include <cmath>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

namespace coop::figure {
struct V2 { double x, y; }; struct Tangent { FVector x; bool flip; u8 pad[7]; }; static_assert(sizeof(Tangent) == 32);
struct Mesh { FVector joint; std::vector<FVector> pos, nrm; std::vector<Tangent> tan; std::vector<V2> uv; std::vector<i32> tri; };
static Mesh g_mesh[FP_COUNT]; static Rgb g_color[MAX_PLAYERS]; static std::string g_dir; static bool g_ok = false, g_tried = false;
struct Tex { UObject* o = nullptr; i32 idx = 0, serial = 0; bool ok() const { return o && alive(o, idx) && serialOf(o) == serial; } };
static float g_paint = 2;                                                        // this way of painting halves the light
static std::unordered_map<std::string, Tex> g_tex;                              // pictures in use, by file name

static std::string home() {                                                    // <mod>/crew next to <mod>/native
    static std::string d; if (!d.empty()) return d; HMODULE me = nullptr; GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&home), &me);
    wchar_t p[1024]; DWORD n = GetModuleFileNameW(me, p, 1024); std::string s = toU8(reinterpret_cast<const char16_t*>(p), n); size_t q = s.find_last_of("\\/"); return d = s.substr(0, q) + "\\..\\crew";
}
static bool read(const std::string& p, std::vector<u8>& o) {
    FILE* f = _wfopen(reinterpret_cast<const wchar_t*>(toU16(p).c_str()), L"rb"); if (!f) return false; fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET); o.resize(n > 0 ? size_t(n) : 0); size_t r = o.empty() ? 0 : fread(o.data(), 1, o.size(), f); fclose(f); return r == o.size() && r;
}
bool load(const std::string& dir, std::string& err) {
    std::vector<u8> d; if (!read(dir + "\\crew.bin", d)) { err = "cannot read " + dir + "\\crew.bin"; return false; }
    size_t at = 8; auto left = [&](size_t n) { return at + n <= d.size(); }; const u32 pieces = d.size() < 8 || memcmp(d.data(), "CCF1", 4) ? 0 : *reinterpret_cast<u32*>(&d[4]); if (pieces != FP_COUNT && pieces != FP_Hips && pieces != FP_SleeveL) { err = "crew.bin is not a figure"; return false; }
    Mesh m[FP_COUNT]; m[FP_SleeveL].joint = {0.7, -20, 148}; m[FP_SleeveR].joint = {0.7, 20, 148};
    for (u32 c = 0; c < pieces; c++) {
        Mesh& k = m[c]; if (!left(36)) { err = "crew.bin is too short"; return false; } float j[3]; u32 n[2]; memcpy(j, &d[at + 16], 12); memcpy(n, &d[at + 28], 8); at += 36; const size_t v = n[0], t = n[1];
        if (v > 200000 || t > 200000 || !left(v * 48 + t * 12)) { err = "crew.bin is damaged"; return false; }
        auto* f = reinterpret_cast<const float*>(&d[at]); const float *p = f, *q = p + v * 3, *x = q + v * 3, *w = x + v * 3, *u = w + v; auto* i = reinterpret_cast<const u32*>(u + v * 2); at += v * 48 + t * 12;
        k.joint = {j[0], j[1], j[2]}; k.pos.resize(v); k.nrm.resize(v); k.tan.resize(v); k.uv.resize(v); k.tri.resize(t * 3);
        for (size_t c = 0; c < v; c++) { k.pos[c] = {p[c * 3], p[c * 3 + 1], p[c * 3 + 2]}; k.nrm[c] = {q[c * 3], q[c * 3 + 1], q[c * 3 + 2]}; k.tan[c] = {{x[c * 3], x[c * 3 + 1], x[c * 3 + 2]}, w[c] > 0.5f, {}}; k.uv[c] = {u[c * 2], u[c * 2 + 1]}; }
        for (size_t c = 0; c < t * 3; c++) { if (i[c] >= v) { err = "crew.bin is damaged"; return false; } k.tri[c] = i32(i[c]); }
    }
    if (pieces < FP_COUNT) m[FP_Hips].joint = m[FP_Torso].joint; for (int k = 0; k < FP_COUNT; k++) g_mesh[k] = std::move(m[k]);
    if (read(dir + "\\colors.txt", d)) { d.push_back(0); char* s = reinterpret_cast<char*>(d.data()); for (auto& c : g_color) { c.r = strtof(s, &s); c.g = strtof(s, &s); c.b = strtof(s, &s); c.a = 1; } }
    g_dir = dir; g_tex.clear(); return g_ok = true;
}
bool ready() { if (!g_tried) { g_tried = true; std::string e; if (!g_ok && !load(home(), e)) logf("the figure of the other players: %s", e.c_str()); } return g_ok; }
const FVector& joint(int i) { return g_mesh[i].joint; }
bool has(int i) { return !g_mesh[i].pos.empty(); }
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
// A picture from the disk has no smaller versions of itself and would flicker from a distance. A render target makes them when a material is painted into it.
static UObject* texture(UObject* ctx, const char* file, bool srgb) {
    Tex& t = g_tex[file]; if (t.ok()) return t.o; t = {}; static UObject* lib = find("/Script/Engine.Default__KismetRenderingLibrary"); if (!lib) return nullptr; UObject *pic = nullptr, *rt = nullptr;
    { Call c(lib, "ImportFileAsTexture2D"); c.set("WorldContextObject", ctx); if (void* f = c.ptr("Filename")) setFString(*static_cast<RawArray*>(f), g_dir + "\\" + file); c.run(); pic = c.ret<UObject*>(); } if (!pic) { logf("cannot use the picture %s", file); return nullptr; }
    i32 w, h; { Call c(pic, "Blueprint_GetSizeX"); c.run(); w = c.ret<i32>(); } { Call c(pic, "Blueprint_GetSizeY"); c.run(); h = c.ret<i32>(); }
    { Call c(lib, "CreateRenderTarget2D"); c.set("WorldContextObject", ctx); c.set("Width", i32(8)); c.set("Height", i32(8)); c.set("Format", u8(srgb ? 3 : 2)); c.set("ClearColor", Rgb{0, 0, 0, 1}); c.setBool("bAutoGenerateMipMaps", true); c.run(); rt = c.ret<UObject*>(); } if (!rt) return nullptr;
    ref<u8>(rt, "Filter") = 3; ref<u8>(rt, "LODGroup") = 3; ref<u8>(rt, "MipsSamplerFilter") = 1;                      // default filter of the group Character: sharp at flat angles
    { Call c(lib, "ResizeRenderTarget2D"); c.set("TextureRenderTarget", rt); c.set("Width", w); c.set("Height", h); c.run(); }
    { Call c(lib, "ReadRenderTargetRawPixel"); c.set("WorldContextObject", ctx); c.set("TextureRenderTarget", rt); c.run(); }      // waits until the drawing thread has made the new size, otherwise the picture would be painted for the old one
    UObject* brush = dynamic(ctx, "/Interchange/gltf/MaterialInstances/MI_Unlit_Opaque.MI_Unlit_Opaque"); if (!brush) return nullptr; give(brush, "BaseColorTexture", pic); paint(brush, "BaseColorFactor", {g_paint, g_paint, g_paint, 1});
    { Call c(lib, "DrawMaterialToRenderTarget"); c.set("WorldContextObject", ctx); c.set("TextureRenderTarget", rt); c.set("Material", brush); c.run(); }
    t = {rt, rt->index, ensureSerial(rt)}; return rt;
}
UObject* material(UObject* actor, int player) {
    if (!ready() || !G.world) return nullptr; char f[32]; snprintf(f, sizeof f, "color_%d.jpg", player % MAX_PLAYERS); UObject *c0 = texture(G.world, f, true), *orm = texture(G.world, "orm.png", false), *n = texture(G.world, "normal.png", false); if (!c0 || !orm || !n) return nullptr;
    UObject* m = dynamic(actor, "/Interchange/gltf/MaterialInstances/MI_Default_Opaque.MI_Default_Opaque"); if (!m) return nullptr; give(m, "BaseColorTexture", c0); give(m, "MetallicRoughnessTexture", orm); give(m, "OcclusionTexture", orm); give(m, "NormalTexture", n); return m;
}
UObject* piece(UObject* actor, UObject* parent, int i, UObject* mat) {
    UObject* o = comp(actor, "/Script/ProceduralMeshComponent.ProceduralMeshComponent", parent); if (!o) return nullptr; Mesh& m = g_mesh[i];
    Call c(o, "CreateMeshSection_LinearColor"); auto arr = [&](const char* n, void* d, size_t k) { if (auto* a = static_cast<RawArray*>(c.ptr(n))) *a = {static_cast<u8*>(d), i32(k), i32(k)}; };
    arr("Vertices", m.pos.data(), m.pos.size()); arr("Triangles", m.tri.data(), m.tri.size()); arr("Normals", m.nrm.data(), m.nrm.size()); arr("UV0", m.uv.data(), m.uv.size()); arr("Tangents", m.tan.data(), m.tan.size()); c.run();
    for (const char* n : {"Vertices", "Triangles", "Normals", "UV0", "Tangents"}) arr(n, nullptr, 0);       // our memory, not the engine's
    { Call s(o, "SetMaterial"); s.set("ElementIndex", i32(0)); s.set("Material", mat); s.run(); } { Call s(o, "SetReceivesDecals"); s.setBool("bNewReceivesDecals", false); s.run(); } return o;
}
std::string debug() { std::string s = g_ok ? g_dir : "nothing loaded"; char b[80]; for (auto& m : g_mesh) { snprintf(b, sizeof b, "\n%zu corners, %zu triangles, joint %.1f %.1f %.1f", m.pos.size(), m.tri.size() / 3, m.joint.x, m.joint.y, m.joint.z); s += b; } return s; }
}
