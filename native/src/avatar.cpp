#include "avatar.h"
#include "figure.h"
#include "objects.h"
#include "ui.h"
#include <algorithm>
#include <cmath>

namespace coop::avatar {
using namespace figure;
constexpr double BACK = -14, HOVER = 2.15, EYE = 170, SQUAT = 66, RAD = 3.14159265358979 / 180;       // the game has the shoulders behind the eyes; how far it keeps a player above the floor; height of a standing player's eyes; how far they go down at most

struct Foot { FVector at, from; double yaw = 0, pitch = 0, fromYaw = 0, fromPitch = 0, step = -1; FVector gap; };      // ankle in the world; step: 0..1 while it is set down somewhere else; gap: fades out when the player starts walking
struct Av {
    UObject* actor = nullptr; i32 idx = 0, serial = 0; UObject *part[FP_COUNT] = {}, *low[4] = {}, *arms = nullptr, *label = nullptr; double labelAt = 0; std::string tag; double retry = 0;
    bool known = false, shown = false, play = false, moving = false, placed = false; Pose to, at; u32 t = 0; double tIn = 0, speed = 0, vx = 0, vy = 0, phase = 0, way = 0, curl[2] = {-999, -999}, hold[2] = {}, bent[4][3] = {}, coarse = 0.6; bool wide_[4] = {}; FQuat root[4], nodded[2]; Foot foot[2]; FVector lo, hi, bar, side, push, seen; bool onBar = false;      // lo, hi: what is carried; bar, side: the handle of the cart that is pushed; hold: how far each hand has got to it; push: shown so far from the true place, seen: where
    bool ok() const { return actor && alive(actor, idx) && serialOf(actor) == serial; }
};
static std::unordered_map<int, Av> g_av; static bool g_tags = true; static double g_ms = 0, g_told = 0, g_corners = 0;      // what a frame costs, all figures together; how much of that the engine takes for the cloth, for how many corners

// ---- a little vector arithmetic
static FVector operator+(const FVector& a, const FVector& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
static FVector operator-(const FVector& a, const FVector& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
static FVector operator*(const FVector& a, double k) { return {a.x * k, a.y * k, a.z * k}; }
static double dot(const FVector& a, const FVector& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static FVector cross(const FVector& a, const FVector& b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
static FVector unit(const FVector& a) { double n = std::sqrt(dot(a, a)); return n > 1e-9 ? a * (1 / n) : FVector{0, 0, 1}; }
static double mix(double a, double b, double k) { return a + (b - a) * k; }
static double turned(double a, double b, double k) { return a + std::remainder(b - a, 360.0) * k; }
static FVector yawed(const FVector& v, double deg) { double c = std::cos(deg * RAD), s = std::sin(deg * RAD); return {v.x * c - v.y * s, v.x * s + v.y * c, v.z}; }
static FVector turned(const FQuat& q, const FVector& v) { const FVector u{q.x, q.y, q.z}, t = cross(u, v) * 2; return v + t * q.w + cross(u, t); }
static FQuat then(const FQuat& a, const FQuat& b) { return {b.w * a.x + b.x * a.w + b.y * a.z - b.z * a.y, b.w * a.y - b.x * a.z + b.y * a.w + b.z * a.x, b.w * a.z + b.x * a.y - b.y * a.x + b.z * a.w, b.w * a.w - b.x * a.x - b.y * a.y - b.z * a.z}; }      // first a, then b
static FQuat back(const FQuat& q) { return {-q.x, -q.y, -q.z, q.w}; }
static FQuat about(const FVector& axis, double deg) { const double s = std::sin(deg * RAD / 2); return {axis.x * s, axis.y * s, axis.z * s, std::cos(deg * RAD / 2)}; }
static FQuat fromTo(const FVector& a, const FVector& b) { FVector c = cross(a, b); double w = 1 + dot(a, b); if (w < 1e-6) { c = unit(cross(a, std::fabs(a.x) < 0.8 ? FVector{1, 0, 0} : FVector{0, 1, 0})); w = 0; } const double n = std::sqrt(dot(c, c) + w * w); return {c.x / n, c.y / n, c.z / n, w / n}; }      // the shortest way, both unit
static FQuat align(const FVector& d0, const FVector& h0, const FVector& d, const FVector& h) { const FQuat q = fromTo(d0, d); const FVector k = turned(q, h0); return then(q, about(d, std::atan2(dot(cross(k, h), d), dot(k, h)) / RAD)); }      // d0 onto d, and h0 as near to h as possible
static double apart(const FQuat& a, const FQuat& b) { return 2 * std::acos(std::min(1.0, std::fabs(a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w))) / RAD; }      // degrees
struct Axes { FVector x, y, z; FVector of(const FVector& v) const { return x * v.x + y * v.y + z * v.z; } };
static Axes axes(const FRotator& r) {                                             // as Unreal does it
    double sp = std::sin(r.pitch * RAD), cp = std::cos(r.pitch * RAD), sy = std::sin(r.yaw * RAD), cy = std::cos(r.yaw * RAD), sr = std::sin(r.roll * RAD), cr = std::cos(r.roll * RAD);
    return {{cp * cy, cp * sy, sp}, {sr * sp * cy - cr * sy, sr * sp * sy + cr * cy, -sr * cp}, {-(cr * sp * cy + sr * sy), cy * sr - cr * sp * sy, cr * cp}};
}
static FRotator rotator(const Axes& a) {
    FRotator r; r.pitch = std::atan2(a.x.z, std::hypot(a.x.x, a.x.y)) / RAD; r.yaw = std::atan2(a.x.y, a.x.x) / RAD; FVector s{-std::sin(r.yaw * RAD), std::cos(r.yaw * RAD), 0}; r.roll = std::atan2(dot(a.z, s), dot(a.y, s)) / RAD; return r;
}
static Axes frame(const FVector& up, const FVector& front) { Axes a; a.z = unit(up); a.x = unit(front - a.z * dot(front, a.z)); a.y = cross(a.z, a.x); return a; }
static FRotator between(const Axes& rest, const Axes& now) {                       // the turn that brings one frame onto the other
    auto t = [&](const FVector& v) { return now.of({dot(rest.x, v), dot(rest.y, v), dot(rest.z, v)}); }; return rotator({t({1, 0, 0}), t({0, 1, 0}), t({0, 0, 1})});
}

static void shift(UObject* c, const FVector& p, const FRotator& r) { Call k(c, "K2_SetRelativeLocationAndRotation"); k.set("NewLocation", p); k.set("NewRotation", r); k.setBool("bTeleport", true); k.run(); }
static void turn(UObject* c, const FRotator& r) { Call k(c, "K2_SetRelativeRotation"); k.set("NewRotation", r); k.setBool("bTeleport", true); k.run(); }

// ---- the arms: the gloved ones every player sees of himself, all joints set by hand. The figure's space: x forward, y right, z up, the body's axis in the middle, z = 0 the floor
struct Bone { FName n; FVector at; FQuat rot; };
enum { B_Upper, B_Lower, B_Twist, B_Hand, B_Finger, B_COUNT = B_Finger + 15 };      // fingers: thumb, index, middle, ring, little one, three joints each
static struct Rig { Bone b[2][B_COUNT]; FVector d1[2], d2[2], hinge[2], knuckles[2]; double l1 = 0, l2 = 0; } g_rig;      // the pose the mesh was made in: directions of the two halves, axes of elbow and fingers, lengths
struct Reach { FVector at, pole; double twist = 0, flex = 0, curl = 0; };         // where the wrist goes, where the elbow points, thumb outwards, hand bent back, fingers closed (degrees)
static bool readRig(UObject* c) {
    static const char* N[] = {"upperarm", "lowerarm", "lowerarm_twist_01", "hand", "thumb_01", "thumb_02", "thumb_03", "index_01", "index_02", "index_03", "middle_01", "middle_02", "middle_03", "ring_01", "ring_02", "ring_03", "pinky_01", "pinky_02", "pinky_03"}; static_assert(sizeof N / sizeof *N == B_COUNT); Rig& r = g_rig;
    for (int k = 0; k < 2; k++) {
        Bone* b = r.b[k]; for (int i = 0; i < B_COUNT; i++) { b[i].n = name(std::string(N[i]) + (k ? "_r" : "_l")); Call g(c, "GetBoneTransformByName"); g.set("BoneName", b[i].n); g.set("BoneSpace", u8(1)); g.run(); const FTransform t = g.ret<FTransform>(); b[i].at = t.pos; b[i].rot = t.rot; }      // 1: the component's space
        const FVector u = b[B_Lower].at - b[B_Upper].at, f = b[B_Hand].at - b[B_Lower].at, middle = b[B_Finger + 6].at, line = unit(b[B_Finger + 3].at - b[B_Finger + 12].at); r.l1 = std::sqrt(dot(u, u)); r.l2 = std::sqrt(dot(f, f)); if (r.l1 < 10 || r.l2 < 10) return false;
        r.d1[k] = unit(u); r.d2[k] = unit(f); r.hinge[k] = unit(cross(r.d1[k], r.d2[k])); r.knuckles[k] = line * (dot(cross(middle - b[B_Hand].at, b[B_Finger + 7].at - middle), line) < 0 ? -1 : 1);
    }
    return true;
}
static void bone(Av& a, const Bone& b, const FVector& at, const FQuat& rot) { FTransform t; t.pos = at; t.rot = rot; Call c(a.arms, "SetBoneTransformByName"); c.set("BoneName", b.n); c.set("InTransform", t); c.set("BoneSpace", u8(1)); c.run(); }
static FVector stretch(const FVector& from, const Reach& to, FVector& elbow, FVector& wrist) {      // where elbow and wrist come to lie; returns the elbow's axis
    const Rig& r = g_rig; const FVector way = to.at - from, n = unit(way); double d = std::sqrt(dot(way, way)); const double full = r.l1 + r.l2, soft = full * 0.86, most = full * 0.985; if (d > soft) d = most - (most - soft) * std::exp((soft - d) / (most - soft)); d = std::max(d, 16.0);
    const FVector bend = unit(to.pole - n * dot(to.pole, n)); const double along = (r.l1 * r.l1 - r.l2 * r.l2 + d * d) / (2 * d), out = std::sqrt(std::max(0.0, r.l1 * r.l1 - along * along)); elbow = from + n * along + bend * out; wrist = from + n * d; return cross(bend, n);
}
// Cloth over an elbow or a knee. from: shoulder or hip; q: how the upper half is turned; body: how chest or hips are, to which it is sewn; d1, d2: where the halves point; inside: where the joint bends to, across the upper half. The mesh is only sent again when it has changed enough, and both halves always fit together.
static void limb(Av& a, int i, int n, const FVector& from, const FQuat& q, const FQuat& body, const FVector& d1, const FVector& d2, const FVector& inside, double twist) {
    const bool leg = i < FP_SleeveL; const FVector f = turned(back(q), inside); double *old = a.bent[n], now[3] = {std::acos(std::clamp(dot(d1, d2), -1.0, 1.0)) / RAD, std::remainder(std::atan2(f.y, f.x) / RAD - (leg ? 180 : 0), 360.0), twist};
    const bool w = wide(i, now[0]), all = w || a.wide_[n] || std::fabs(now[1] - old[1]) + std::fabs(now[2] - old[2]) > 0.4 + a.coarse; if (!all) { now[1] = old[1]; now[2] = old[2]; }
    int parts = 0; if (all ? w != a.wide_[n] || std::fabs(now[0] - old[0]) + std::fabs(now[1] - old[1]) + std::fabs(now[2] - old[2]) > a.coarse : std::fabs(now[0] - old[0]) > a.coarse) { std::copy(now, now + 3, old); a.wide_[n] = w; parts = all ? Joint | Rest | Top : Joint; }
    if (sewn(i)) { const FQuat t = then(body, back(q)); if (apart(t, a.root[n]) > a.coarse / 2) { a.root[n] = t; parts |= Top; } }
    if (parts) bend(a.part[i], a.low[n], i, old[0], old[1], old[2], a.root[n], parts);
    const double B = old[0] * RAD, R = old[1] * RAD, c = std::cos(B), s = std::sin(B), k = leg ? -1 : 1; const FVector x = turned(q, {k * std::cos(R) * c * k, k * std::sin(R) * c * k, s * k}), z = turned(q, {-k * std::cos(R) * s, -k * std::sin(R) * s, c}); shift(a.low[n], from + turned(q, {0, 0, -half(i)}), rotator({x, cross(z, x), z}));
}
static void arm(Av& a, int k, const FVector& from, const Reach& to, const FQuat& chest) {
    const Rig& r = g_rig; const Bone* b = r.b[k]; FVector elbow, wrist; const FVector hinge = stretch(from, to, elbow, wrist), d1 = unit(elbow - from), d2 = unit(wrist - elbow);
    const FQuat q1 = align(r.d1[k], r.hinge[k], d1, hinge), q2 = align(r.d2[k], r.hinge[k], d2, hinge); const double twist = k ? -to.twist : to.twist; FQuat h = then(q2, about(d2, twist)); h = then(h, about(turned(h, r.knuckles[k]), -to.flex));
    bone(a, b[B_Upper], from, then(b[B_Upper].rot, q1)); bone(a, b[B_Lower], elbow, then(b[B_Lower].rot, q2)); bone(a, b[B_Twist], elbow + turned(q2, b[B_Twist].at - b[B_Lower].at), then(b[B_Twist].rot, then(q2, about(d2, twist * 0.55)))); bone(a, b[B_Hand], wrist, then(b[B_Hand].rot, h));
    if (UObject* o = a.part[FP_SleeveL + k]) {
        const FQuat q = fromTo({0, 0, -1}, d1); shift(o, from, toRot(q)); if (soft(FP_SleeveL + k)) limb(a, FP_SleeveL + k, k, from, q, chest, d1, d2, cross(hinge, d1), twist * 0.55);
    }
    if (std::fabs(a.curl[k] - to.curl) < 1.5) return; a.curl[k] = to.curl;           // the fingers keep their pose relative to the hand
    for (int f = 0; f < 5; f++) {
        const Bone* j = b + B_Finger + f * 3; const FVector s1 = j[1].at - j[0].at, s2 = j[2].at - j[1].at, u = unit(s1), axis = f ? unit(r.knuckles[k] - u * dot(r.knuckles[k], u)) : unit(cross(s1, s2)); const double c = to.curl * (f ? 1 : 0.45), g[3] = {c, c * 1.15, c * 0.8}; FVector p = j[0].at; double sum = 0;
        for (int i = 0; i < 3; i++) { sum += g[i]; const FQuat q = about(axis, sum); bone(a, j[i], wrist + turned(h, p - b[B_Hand].at), then(then(j[i].rot, q), h)); if (i < 2) p = p + turned(q, j[i + 1].at - j[i].at); }
    }
}
static Reach swing(const FVector& from, int k, double fwd, double out, double bend, double in) {      // from the angles: upper arm forwards and outwards, elbow, forearm inwards
    const double s = k ? 1 : -1, F = fwd * RAD, O = out * RAD, B = bend * RAD; const FVector d1{std::sin(F) * std::cos(O), s * std::sin(O), -std::cos(F) * std::cos(O)}, in0{std::cos(in * RAD), -s * std::sin(in * RAD), 0}, f = unit(in0 - d1 * dot(in0, d1));
    Reach r; r.at = from + d1 * (g_rig.l1 + g_rig.l2 * std::cos(B)) + f * (g_rig.l2 * std::sin(B)); r.pole = f * -1; return r;
}
static Reach mix(const Reach& a, const Reach& b, double k) { return {a.at + (b.at - a.at) * k, a.pole + (b.pole - a.pole) * k, mix(a.twist, b.twist, k), mix(a.flex, b.flex, k), mix(a.curl, b.curl, k)}; }
// What the player carries, as boxes in the figure's space. The game holds a single small thing in front of the right shoulder and everything else in the middle.
static bool holding(int id, const Av& a, const FVector& origin, FVector& lo, FVector& hi) {
    lo = {1e9, 1e9, 1e9}; hi = {-1e9, -1e9, -1e9}; auto add = [&](const FVector& c, const FVector& h) { lo = {std::min(lo.x, c.x - h.x), std::min(lo.y, c.y - h.y), std::min(lo.z, c.z - h.z)}; hi = {std::max(hi.x, c.x + h.x), std::max(hi.y, c.y + h.y), std::max(hi.z, c.z + h.z)}; };
    if (a.shown) { if (!(a.at.flags & F_Carry) || a.at.flags & F_Push) return false; const bool one = a.at.flags & F_One; const double t = a.at.pitch * (one ? 0.94 : 0.5) * RAD; const FVector o = one ? FVector{45, 20, -15} : FVector{36, 0, -16}; add({-BACK + o.x * std::cos(t) - o.z * std::sin(t), o.y, a.at.eye + o.z * std::cos(t) + o.x * std::sin(t)}, one ? FVector{9, 7, 11} : FVector{15, 21, 14}); return true; }      // as measured in the game
    const FVector ax = yawed({1, 0, 0}, a.at.yaw), ay = yawed({0, 1, 0}, a.at.yaw);
    for (auto& g : objects::inHands()) if (Obj* r = objects::get(g)) if (r->owner == id && r->held && objects::valid(*r) && r->root) {
        const FTransform& x = worldXf(r->root); FVector m, e[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}; double n = 0;      // middle and half sides
        if (func(r->root->cls, "GetLocalBounds")) { Call c(r->root, "GetLocalBounds"); c.run(); const FVector p = c.get<FVector>("Min"), q = c.get<FVector>("Max"), h = (q - p) * 0.5, k = (p + q) * 0.5; m = x.pos + turned(x.rot, {k.x * x.scale.x, k.y * x.scale.y, k.z * x.scale.z}); e[0] = turned(x.rot, {h.x * x.scale.x, 0, 0}); e[1] = turned(x.rot, {0, h.y * x.scale.y, 0}); e[2] = turned(x.rot, {0, 0, h.z * x.scale.z}); n = h.x + h.y + h.z; }
        if (n < 0.5) { Call c(r->o, "GetActorBounds"); c.setBool("bOnlyCollidingComponents", false); c.setBool("bIncludeFromChildActors", false); c.run(); m = c.get<FVector>("Origin"); const FVector h = c.get<FVector>("BoxExtent"); e[0] = {h.x, 0, 0}; e[1] = {0, h.y, 0}; e[2] = {0, 0, h.z}; n = h.x + h.y + h.z; }
        m = m - origin; if (n < 0.5 || dot(m, m) > 300.0 * 300.0) continue; auto wide = [&](const FVector& d) { return std::fabs(dot(d, e[0])) + std::fabs(dot(d, e[1])) + std::fabs(dot(d, e[2])); }; add({dot(m, ax), dot(m, ay), m.z}, {wide(ax), wide(ay), wide({0, 0, 1})});
    }
    return hi.x > lo.x;
}

// The handle of the cart that somebody pushes: its middle, and half of it to the right, in the world.
static bool handle(int id, const Av& a, const FVector& from, FVector& at, FVector& half) {
    const FVector near = from + yawed({40, 0, 110}, a.at.yaw); double best = 170; for (auto& g : objects::carts()) if (Obj* r = objects::get(g)) if (objects::valid(*r)) {
        UObject* h = nullptr; for (const char* n : {"HandleMesh", "Art_Handle"}) if (!h && prop(r->o->cls, n)) h = ref<UObject*>(r->o, n); if (!h) continue;
        const FTransform& x = worldXf(h); const double d = std::sqrt(dist2(x.pos, near)) + (r->owner == id || a.shown ? 0 : 60); if (d >= best + 60 || !func(h->cls, "GetLocalBounds")) continue;      // the origin of the part is not the middle of the bar
        Call c(h, "GetLocalBounds"); c.run(); const FVector p = c.get<FVector>("Min"), q = c.get<FVector>("Max"), m = (p + q) * 0.5, e = (q - p) * 0.5, v = x.pos + turned(x.rot, {m.x * x.scale.x, m.y * x.scale.y, m.z * x.scale.z}); const double w = std::sqrt(dist2(v, near)) + (r->owner == id || a.shown ? 0 : 60); if (w >= best) continue;
        best = w; at = v; half = turned(x.rot, {0, e.y * x.scale.y, 0});
    }
    return best < 170;
}

// ---- building
static void drop(Av& a) { if (a.ok()) { { Call c(a.actor, "K2_DestroyActor"); c.run(); } settled(); } a.actor = a.arms = a.label = nullptr; std::fill(a.part, a.part + FP_COUNT, nullptr); std::fill(a.low, a.low + 4, nullptr); a.placed = false; a.hold[0] = a.hold[1] = 0; }
static bool build(int id, Av& a) {
    static UObject* gs = find("/Script/Engine.Default__GameplayStatics"); UObject* cls = find("/Script/Engine.Actor"); if (!gs || !cls || !G.pawn || !ready()) return false;
    a.curl[0] = a.curl[1] = -999; for (auto& b : a.bent) b[0] = b[1] = -999; for (auto& q : a.root) q = {0, 0, 0, 0}; a.nodded[0] = a.nodded[1] = {0, 0, 0, 0}; FTransform t; t.pos = a.at.feet; { Call c(gs, "BeginDeferredActorSpawnFromClass"); c.set("WorldContextObject", G.pawn); c.set("ActorClass", cls); c.set("SpawnTransform", t); c.set("CollisionHandlingOverride", u8(1)); c.run(); a.actor = c.ret<UObject*>(); } if (!a.actor) return false;
    { Call c(gs, "FinishSpawningActor"); c.set("Actor", a.actor); c.set("SpawnTransform", t); c.run(); } a.idx = a.actor->index; a.serial = ensureSerial(a.actor);
    const char* SCENE = "/Script/Engine.SceneComponent"; UObject *root = comp(a.actor, SCENE, nullptr), *mid = root ? comp(a.actor, SCENE, root, {BACK, 0, 0}) : nullptr, *mat = material(a.actor, id); if (!mid) { drop(a); return false; }
    for (int i = 0; i < FP_COUNT; i++) if (has(i) && !(a.part[i] = piece(a.actor, i == FP_Head ? a.part[FP_Torso] : i == FP_Hood ? a.part[FP_Head] : mid, i, mat))) { drop(a); return false; }
    for (int n = 0; n < 4; n++) if (const int i = n < 2 ? FP_SleeveL + n : FP_ThighL + n - 2; soft(i) && !(a.low[n] = piece(a.actor, mid, i, mat, 1))) { drop(a); return false; }
    const FVector &hip = joint(FP_Torso), &neck = joint(FP_Head); { Call c(a.part[FP_Head], "K2_SetRelativeLocationAndRotation"); c.set("NewLocation", FVector{neck.x - hip.x, neck.y - hip.y, neck.z - hip.z}); c.setBool("bTeleport", true); c.run(); }
    UObject* own = ref<UObject*>(G.pawn, "Arms"); UObject* mesh = own ? ref<UObject*>(own, "SkinnedAsset") : nullptr;      // the arms every player sees of himself
    if (mesh && (a.arms = comp(a.actor, "/Script/Engine.PoseableMeshComponent", mid))) {
        { Call c(a.arms, "SetSkinnedAssetAndUpdate"); c.set("NewMesh", mesh); c.setBool("bReinitPose", true); c.run(); } { Call c(a.arms, "SetBoundsScale"); c.set("NewBoundsScale", 2.5f); c.run(); }      // the bounds are those of the outstretched arms
        if (!readRig(a.arms)) { logf("the arms are not what they were"); { Call c(a.arms, "SetVisibility"); c.setBool("bNewVisibility", false); c.run(); } a.arms = nullptr; }
        if (a.arms && soft(FP_SleeveL) && soft(FP_SleeveR)) {      // the figure has long sleeves of its own: of the game's arms only the gloves are shown
            i32 lods, mats; { Call c(a.arms, "GetNumLODs"); c.run(); lods = c.ret<i32>(); } { Call c(a.arms, "GetNumMaterials"); c.run(); mats = c.ret<i32>(); }
            for (i32 l = 0; mats > 1 && l < lods; l++) { Call c(a.arms, "ShowMaterialSection"); c.set("MaterialID", i32(0)); c.set("SectionIndex", i32(0)); c.setBool("bShow", false); c.set("LODIndex", l); c.run(); }
        }
        Call g(own, "GetMaterial"); g.set("ElementIndex", i32(0)); g.run(); UObject* cloth = a.arms ? copyOf(a.actor, g.ret<UObject*>()) : nullptr; if (cloth) { Rgb k = color(id); paint(cloth, "ColorGreen", k); paint(cloth, "ColorRed", {0.045f, 0.045f, 0.05f, 1}); for (const char* n : {"MR_Green", "MR_Red"}) paint(cloth, n, {0, 0.72f, 0, 1}); paint(cloth, "MR_Black", {0, 0.52f, 0, 1}); Call m(a.arms, "SetMaterial"); m.set("ElementIndex", i32(0)); m.set("Material", cloth); m.run(); }      // the sleeves: yellow, white and shiny in the game (MR: metal, roughness)
    }
    a.tag = playerName(u8(id)); char col[80]; const Rgb k = color(id); snprintf(col, sizeof col, "R=%.2f,G=%.2f,B=%.2f,A=1", 0.35f + k.r * 0.65f, 0.35f + k.g * 0.65f, 0.35f + k.b * 0.65f);
    if (auto* w = g_tags ? static_cast<UObject*>(ui::nameTag(a.tag, col)) : nullptr) if (UObject* c = a.label = comp(a.actor, "/Script/UMG.WidgetComponent", mid, {2, 0, a.labelAt = neck.z + 53})) {
        { Call s(c, "SetWidgetSpace"); s.set("NewSpace", u8(1)); s.run(); } { Call s(c, "SetDrawAtDesiredSize"); s.setBool("bInDrawAtDesiredSize", true); s.run(); } { Call s(c, "SetWidget"); s.set("Widget", w); s.run(); }      // 1: on the screen, always readable
    }
    logf("the figure of %s is there", a.tag.c_str()); return true;
}

// ---- walking. All in the figure's own space: x forward, y right, z up, the body's axis in the middle, z = 0 the floor
struct Step { FVector at; double pitch; };                                        // ankle; pitch > 0: toes up
static FVector rolled(double pitch) { double a = std::fabs(pitch) * RAD, s = std::sin(a), c = std::cos(a), h = joint(FP_FootL).z; return pitch < 0 ? FVector{12 - 12 * c + h * s, 0, 12 * s + h * c - h} : FVector{5 * c - h * s - 5, 0, 5 * s + h * c - h}; }      // the ankle when the foot stands on its ball or its heel
static double cycle(double v) { return 70 + 0.38 * v; }                          // cm from one step of the left foot to its next one
static double onFloor(double v) { return std::clamp(70 / cycle(v), 0.24, 0.64); }      // the part of a cycle in which a foot is on the floor: its way there must not get longer than the legs allow, so faster means more time in the air
static Step gait(double u, double v, const FVector& dir) {
    const double D = onFloor(v), F = cycle(v) * D, run = std::clamp((v - 200) / 300, 0.0, 1.0), ahead = std::max(0.0, dir.x); double x, up = 0, p;
    if (u < D) { double s = u / D; x = F * (0.4 - s); p = s < 0.18 ? 16 * (1 - s / 0.18) : s > 0.5 ? -52 * std::pow((s - 0.5) / 0.5, 1.4) : 0; }
    else { double s = (u - D) / (1 - D), e = s * s * (3 - 2 * s); x = F * (-0.6 + e); up = mix(7, 24, run) * std::sin(3.14159265 * std::pow(s, 0.85)); p = -52 * std::pow(1 - s, 2) * (1 + 1.2 * s) + 16 * s * s * s; }
    p *= 0.25 + 0.75 * ahead; FVector r = rolled(p); return {{dir.x * x + r.x, dir.y * x * 0.55, up + r.z}, p};
}
static FVector leg(Av& a, int side, const FVector& hip, const FVector& ankle, const FRotator& foot, const FQuat& seat) {      // thigh and shin so that the ankle gets where it should be, the knee to the front
    const FVector &h0 = joint(FP_ThighL + side), &k0 = joint(FP_ShinL + side), &a0 = joint(FP_FootL + side); const double l1 = std::sqrt(dot(k0 - h0, k0 - h0)), l2 = std::sqrt(dot(a0 - k0, a0 - k0));
    FVector way = ankle - hip; const double full = std::sqrt(dot(way, way)), d = std::clamp(full, std::fabs(l1 - l2) + 6, (l1 + l2) * 0.9985); const FVector n = unit(way), front = yawed({1, side ? 0.12 : -0.12, 0.0}, foot.yaw * 0.6), bend = unit(front - n * dot(front, n));
    const double along = (l1 * l1 - l2 * l2 + d * d) / (2 * d), out = std::sqrt(std::max(0.0, l1 * l1 - along * along)); const FVector knee = hip + n * along + bend * out, end = hip + n * d;
    const FRotator up = between(frame(h0 - k0, {1, 0, 0}), frame(hip - knee, bend + n * 0.3)); shift(a.part[FP_ThighL + side], hip, up);
    if (soft(FP_ThighL + side)) { const FVector d1 = unit(knee - hip), b = bend * -1; limb(a, FP_ThighL + side, 2 + side, hip, toQuat(up), seat, d1, unit(end - knee), unit(b - d1 * dot(b, d1)), 0); }
    if (a.part[FP_ShinL + side]) shift(a.part[FP_ShinL + side], knee, between(frame(k0 - a0, {1, 0, 0}), frame(knee - end, bend - n * 0.3))); const FVector shin = unit(knee - end); const double lean = std::atan2(dot(shin, yawed({1, 0, 0}, foot.yaw)), shin.z) / RAD; shift(a.part[FP_FootL + side], end, {std::clamp(foot.pitch, -lean - 28, -lean + 34), foot.yaw, foot.roll}); return knee;      // an ankle does not bend further
}
static struct Camera { FVector at, dir{1, 0, 0}; double half = 180; } g_camera;      // what the player sees; half: the angle from the middle of the picture to its corner
static void look() {
    UObject* m = G.pc ? ref<UObject*>(G.pc, "PlayerCameraManager") : nullptr; if (!m || !alive(m)) return; { Call c(m, "GetCameraLocation"); c.run(); g_camera.at = c.ret<FVector>(); } { Call c(m, "GetCameraRotation"); c.run(); g_camera.dir = axes(c.ret<FRotator>()).x; }
    Call c(m, "GetFOVAngle"); c.run(); g_camera.half = std::atan(1.2 * std::tan(std::clamp(double(c.ret<float>()), 5.0, 165.0) / 2 * RAD)) / RAD + 4;
}
static void move(int id, Av& a) {
    const double dt = std::clamp(S.dt, 0.001, 0.1), k = 1 - std::exp(-dt * 18); Pose& p = a.at; const Pose& to = a.to; bool jumped = !a.placed;
    if (dist2(p.feet, to.feet) > 500.0 * 500.0) { p = to; jumped = true; }          // ladder, teleport
    p.feet = p.feet + (to.feet - p.feet) * k; p.yaw = float(turned(p.yaw, to.yaw, k)); p.pitch += (to.pitch - p.pitch) * float(k); p.eye += (to.eye - p.eye) * float(k); p.flags = to.flags;
    // Whoever pushes a cart is shown behind its handle. In truth the game lets them run up into it, and only they themselves do not see that.
    const FVector up{0, 0, a.shown ? 0 : HOVER}, stand = p.feet - up + yawed({BACK, 0, 0}, p.yaw); FVector lo, hi, at, half, d; const bool full = holding(id, a, stand, lo, hi), cart = (p.flags & F_Carry) && !full, grip = cart && handle(id, a, stand, at, half);
    if (grip) { const FVector h = yawed(at - stand, -p.yaw); const double z = 139 - h.z; d = {std::clamp(h.x - 16 - std::sqrt(std::max(47.0 * 47.0 - z * z, 900.0)), -90.0, 30.0), std::clamp(h.y, -50.0, 50.0), 0}; }      // so far that the arms are a little bent
    a.push = jumped ? d : a.push + (d - a.push) * (1 - std::exp(-dt * (grip ? 14 : 7))); const FVector seen = p.feet + yawed(a.push, p.yaw), old = jumped ? seen : a.seen; a.seen = seen;
    if (!a.shown) { const double q = 1 - std::exp(-dt * 10); a.vx += ((seen.x - old.x) / dt - a.vx) * q; a.vy += ((seen.y - old.y) / dt - a.vy) * q; a.speed = std::hypot(a.vx, a.vy); if (a.speed < 3) a.speed = 0; else a.way = std::atan2(a.vy, a.vx) / RAD - p.yaw; a.phase = std::fmod(a.phase + a.speed * dt / cycle(a.speed), 1.0); }
    if (a.play) a.phase = std::fmod(a.phase + a.speed * dt / cycle(a.speed), 1.0);
    const double v = a.speed, walk = std::clamp(v / 140, 0.0, 1.0), run = std::clamp((v - 250) / 250, 0.0, 1.0), low = std::clamp((EYE - p.eye) / SQUAT, 0.0, 1.0), D = onFloor(v), u = a.phase, shove = a.onBar ? a.hold[1] : 0; const bool air = p.flags & F_Air; const FVector dir = yawed({1, 0, 0}, a.way);
    // the body: squatting is hips down and back and the back bent forwards, so that the eyes stay above the feet
    const FVector &hip = joint(FP_Torso); const double tall = EYE - hip.z, bend = 32 * low, drop = std::max(0.0, low * SQUAT - tall * (1 - std::cos(bend * RAD)) + BACK * std::sin(bend * RAD)), back = 0.6 * (tall * std::sin(bend * RAD) + BACK * (1 - std::cos(bend * RAD)));
    const double bob = air ? 2 : -(1 - run) * walk * 1.2 - run * (2.5 + 3.6 * std::cos(12.566 * (u - D / 2))) + std::sin(S.now * 1.7 + id) * 0.35 * (1 - walk), sway = -1.7 * walk * std::cos(6.2832 * (u - D / 2)) + std::sin(S.now * 0.6 + id) * 0.8 * (1 - walk);
    const double lean = bend + (3 * walk + 6 * run) * dir.x + shove * (4 + 5 * walk); const FRotator body{-lean, -5 * walk * std::cos(6.2832 * u) * dir.x, 1.4 * walk * std::cos(6.2832 * (u - D / 2)) + 3 * run * dir.y}; const Axes ax = axes(body); FVector pelvis{hip.x - back, sway, hip.z - drop + bob};
    const FRotator seat = has(FP_Hips) ? FRotator{-lean * 0.3, -body.yaw * 0.5, body.roll * 0.5} : body; const Axes sx = axes(seat); auto thigh = [&](int i) { return pelvis + ax.of(joint(FP_Hips) - hip) + sx.of(joint(FP_ThighL + i) - joint(FP_Hips)); };      // belt, seat and shirt tail lean much less than the chest: the back bends at the waist
    const FVector ground = seen - up; { Call c(a.actor, "K2_SetActorLocationAndRotation"); c.set("NewLocation", ground); c.set("NewRotation", FRotator{0, p.yaw, 0}); c.setBool("bTeleport", true); c.run(); }
    // the feet: following the steps while walking, standing where they are otherwise
    const FVector origin = ground + yawed({BACK, 0, 0}, p.yaw); auto world = [&](const FVector& q) { return origin + yawed(q, p.yaw); }; auto local = [&](const FVector& q) { return yawed(q - origin, -p.yaw); }; const bool go = v > 25 || air; FVector knee[2];
    for (int i = 0; i < 2; i++) {
        Foot& f = a.foot[i]; const FVector& r = joint(FP_FootL + i); const double s = i ? 1 : -1; const FVector rest{r.x - 3 * low, r.y + s * (1.2 + 4 * low), r.z + 1.3 * low}; const double heel = -6 * low; Step g{{0, 0, 0}, heel};
        if (air) g = {{i ? 9.0 : -10.0, 0, i ? 16.0 : 9.0}, -28}; else if (walk > 0) { Step w = gait(std::fmod(u + i * 0.5, 1.0), v, dir); g = {w.at * walk, mix(heel, w.pitch, walk)}; }
        const FVector want = world(rest + g.at); const double toes = s * 7 * (1 - walk), wantYaw = p.yaw + toes;
        if (jumped) f = {want, want, wantYaw, g.pitch, 0, 0, -1, {}};
        else if (go) { if (!a.moving) { f.gap = f.at - want; f.step = -1; } f.gap = f.gap * std::exp(-dt * 11); f.at = want + f.gap; f.yaw = turned(f.yaw, wantYaw, 1 - std::exp(-dt * 15)); f.pitch = g.pitch; }
        else {
            if (f.step < 0 && a.foot[1 - i].step < 0 && (a.moving || dist2(f.at, want) > 13.0 * 13.0 || std::fabs(std::remainder(wantYaw - f.yaw, 360.0)) > 32 || std::fabs(f.pitch - g.pitch) > 9 || std::fabs(f.at.z - want.z) > 2.5)) { f.step = 0; f.from = f.at; f.fromYaw = f.yaw; f.fromPitch = f.pitch; }
            if (f.step >= 0) { f.step = std::min(1.0, f.step + dt / 0.26); const double e = f.step * f.step * (3 - 2 * f.step); f.at = f.from + (want - f.from) * e; f.at.z += std::sin(3.14159 * f.step) * std::min(7.0, 2 + 0.3 * std::sqrt(dist2(f.from, want))); f.yaw = turned(f.fromYaw, wantYaw, e); f.pitch = mix(f.fromPitch, g.pitch, e); if (f.step >= 1) f.step = -1; }
        }
    }
    a.moving = go; a.placed = true; double sink = 0; const double reach = (joint(FP_ThighL).z - joint(FP_FootL).z) * 0.997;
    for (int i = 0; i < 2; i++) { const FVector way = thigh(i) - local(a.foot[i].at); const double flat = way.x * way.x + way.y * way.y; sink = std::max(sink, way.z - std::sqrt(std::max(reach * reach - flat, 900.0))); }      // a long step pulls the body down
    pelvis.z -= std::min(sink, 14.0); shift(a.part[FP_Torso], pelvis, body); if (a.part[FP_Hips]) shift(a.part[FP_Hips], pelvis + ax.of(joint(FP_Hips) - hip), seat); const FRotator look{std::clamp(lean * 0.9 + p.pitch * 0.75, -55.0, 55.0), -body.yaw, -body.roll * 0.7}; turn(a.part[FP_Head], look);
    auto cloth = [&](int i, int n, const FQuat& q) { if (a.part[i] && apart(q, a.nodded[n]) > a.coarse / 2) nod(a.part[i], i, a.nodded[n] = q); };      // the hood lies between chest and head, the waist of the shirt between chest and hips
    if (a.part[FP_Waist]) shift(a.part[FP_Waist], pelvis + ax.of(joint(FP_Hips) - hip), body); cloth(FP_Hood, 0, avatar::back(toQuat(look))); cloth(FP_Waist, 1, then(toQuat(seat), avatar::back(toQuat(body))));
    const double above = (pelvis + ax.of(joint(FP_Head) - hip)).z + 53; if (a.label && std::fabs(above - a.labelAt) > 0.7) shift(a.label, {2, 0, a.labelAt = above}, {});
    for (int i = 0; i < 2; i++) knee[i] = leg(a, i, thigh(i), local(a.foot[i].at), {a.foot[i].pitch, std::remainder(a.foot[i].yaw - p.yaw, 360.0), 0}, toQuat(seat));
    if (!a.arms) return;
    const FVector eyes = ground + FVector{0, 0, 90} - g_camera.at; const double far = std::sqrt(dot(eyes, eyes)); const bool aside = std::acos(std::clamp(dot(unit(eyes), g_camera.dir), -1.0, 1.0)) / RAD > g_camera.half + std::asin(std::min(1.0, 120 / std::max(far, 1.0))) / RAD;
    a.coarse = aside ? 30 : std::clamp(far / mix(1200, 300, std::clamp((v - 60) / 240, 0.0, 1.0)), 0.15, 8.0);      // from far away nobody sees every little movement of the cloth, least of all on somebody who runs, and outside the picture nobody sees any
    if (full) { lo = lo - a.push; hi = hi - a.push; } const bool one = full && hi.y - lo.y < 34 && (lo.y + hi.y) / 2 > 8; const double amp = (dir.x < 0 ? -0.2 : 0.2) + dir.x * 0.8;
    if (full) { const double q = a.hold[1] < 0.02 ? 1 : 1 - std::exp(-dt * 16); a.lo = a.lo + (lo - a.lo) * q; a.hi = a.hi + (hi - a.hi) * q; } else if (cart) { a.lo = {40, -17, 84}; a.hi = {58, 17, 112}; }
    if (full || cart) a.onBar = grip; if (grip) { FVector w = yawed(half, -p.yaw); const double n = std::sqrt(dot(w, w)); w = unit(w) * (w.y < 0 ? -1 : 1); if (w.y < 0.5) w = {w.x < 0 ? -0.866 : 0.866, 0.5, 0}; a.side = w * std::clamp(n - 7, 6.0, 17.0); a.bar = yawed(at - origin, -p.yaw); }      // even when the cart still stands across
    for (int i = 0; i < 2; i++) {
        const double s = i ? 1 : -1, w = -std::cos(6.2832 * (u + i * 0.5)) * amp, idle = std::sin(S.now * 1.7 + id) * 0.8; const FVector from = pelvis + ax.of(joint(FP_SleeveL + i) - hip);      // each arm swings against the leg of its side
        Reach g = swing(from, i, mix(mix(3 + idle, -1 + w * (12 + v * 0.045), walk), -12 + w * 36, run), mix(10.5, 13, run), mix(mix(17 - idle, 24 + 9 * w, walk), 92 + 12 * w, run), mix(12, 30, run)); g.twist = mix(16, 40, run); g.flex = 3; g.curl = mix(19, 40, run);
        if (low > 0) g = mix(g, {knee[i] + FVector{3, s * 1.5, 9}, {-0.6, s * 0.9, -0.1}, 5, 22, 4}, low * (1 - 0.55 * walk));
        if (air) { Reach f = swing(from, i, i ? 6 : 26, 30, 42, 5); f.twist = 20; f.curl = 12; g = f; }
        const bool take = cart || (full && (i || !one)); a.hold[i] = std::clamp(a.hold[i] + (take ? dt : -dt) / 0.18, 0.0, 1.0); if (a.shown) a.hold[i] = take;
        if (a.hold[i] > 0) {
            const FVector c = (a.lo + a.hi) * 0.5, h = (a.hi - a.lo) * 0.5; const bool single = a.hi.y - a.lo.y < 34 && c.y > 8; Reach t;
            if (a.onBar) { t = {a.bar + a.side * s + FVector{-7.5, 0, 7}, {-0.25, s * 0.55, -0.8}, -62, 0, 42}; FVector e, w; stretch(from, t, e, w); t.flex = std::clamp(-6 - std::asin(unit(w - e).z) / RAD, -50.0, 25.0); }      // the hand lies level on the bar, whatever its height
            else if (single) t = {{c.x - 9, c.y + 2, a.lo.z - 2}, {-0.25, s * 0.5, -0.85}, 82, 12, 20}; else t = {{c.x - 8 - 0.2 * h.x, c.y + s * (std::min(h.y, 44.0) + 3), c.z - 0.55 * h.z}, {-0.3, s * 0.65, -0.75}, 72, 4, -6};
            g = mix(g, t, a.hold[i] * a.hold[i] * (3 - 2 * a.hold[i]));
        }
        arm(a, i, from, g, toQuat(body));
    }
}

void put(u8 id, u32 t, const Pose& p) {
    if (id == S.me || id >= 64) return; Av& a = g_av[id]; if (a.known && i32(t - a.t) <= 0 && S.now - a.tIn < 3) return;      // came too late
    a.t = t; a.tIn = S.now; a.to = p; if (!a.known) { a.at = p; a.known = true; }
}
const Pose* latest(u8 id) { auto it = g_av.find(id); return it != g_av.end() && it->second.known && !it->second.shown ? &it->second.to : nullptr; }
void tick() {
    if (g_av.empty()) return; const double t0 = now_ms(); look();
    for (auto& e : g_av) {
        Av& a = e.second; if (!a.known) continue;
        if (a.ok() && a.tag != playerName(u8(e.first))) drop(a);
        if (!a.ok()) { if (S.now < a.retry) continue; a.retry = S.now + 3; a.at = a.to; a.placed = false; if (!build(e.first, a)) continue; }
        move(e.first, a);
    }
    const Cost c = cost(); g_ms += (now_ms() - t0 - g_ms) * 0.03; g_told += (c.told - g_told) * 0.03; g_corners += (double(c.corners) - g_corners) * 0.03;
}
void remove(u8 id) { auto it = g_av.find(id); if (it == g_av.end()) return; if (G.ok()) drop(it->second); g_av.erase(it); }
void reset() { for (auto& e : g_av) { Av& a = e.second; a.actor = a.arms = a.label = nullptr; std::fill(a.part, a.part + FP_COUNT, nullptr); std::fill(a.low, a.low + 4, nullptr); a.retry = 0; a.placed = false; } }
void shutdown() { if (G.ok()) for (auto& e : g_av) drop(e.second); g_av.clear(); }
std::string debug() {
    std::string s; char b[240]; snprintf(b, sizeof b, "%.3f ms per frame, %.3f of it for the engine to take %.0f corners\n", g_ms, g_told, g_corners); s = b; for (auto& e : g_av) { const Av& a = e.second; snprintf(b, sizeof b, "id=%d there=%d feet=%.1f %.1f %.1f yaw=%.1f pitch=%.1f eye=%.1f speed=%.0f flags=%d age=%.2f name=%s\n", e.first, a.ok(), a.at.feet.x, a.at.feet.y, a.at.feet.z, a.at.yaw, a.at.pitch, a.at.eye, a.speed, a.at.flags, S.now - a.tIn, a.tag.c_str()); s += b; } return s;
}
std::string show(const std::string& lines) {                                        // each line: id x y z yaw pitch eye flags speed way phase (below 0: they walk on the spot). An empty text takes them away
    for (auto it = g_av.begin(); it != g_av.end();) if (it->second.shown) { if (G.ok()) drop(it->second); it = g_av.erase(it); } else ++it;
    g_tags = lines.empty(); int n = 0; for (size_t i = 0; i < lines.size();) {
        size_t e = lines.find('\n', i); if (e == std::string::npos) e = lines.size(); std::string l = lines.substr(i, e - i); i = e + 1; int id, fl; double x, y, z; float yaw, pitch, eye; double sp, way, ph;
        if (sscanf(l.c_str(), "%d %lf %lf %lf %f %f %f %d %lf %lf %lf", &id, &x, &y, &z, &yaw, &pitch, &eye, &fl, &sp, &way, &ph) != 11 || id < 0 || id >= 64 || (g_av.count(id) && !g_av[id].shown)) continue;
        Av& a = g_av[id]; a.shown = a.known = true; a.to = a.at = {{x, y, z}, yaw, pitch, eye, u8(fl)}; a.tIn = S.now; a.speed = sp; a.way = way; a.phase = std::fabs(ph); a.play = ph < 0; n++;
    }
    return std::to_string(n) + " figures";
}
}
