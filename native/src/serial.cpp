#include "serial.h"

namespace ue {
bool (*g_objToGuid)(const UObject*, FGuid&) = nullptr;
UObject* (*g_guidToObj)(const FGuid&) = nullptr;

// ---- per-struct facts
enum class Kind : u8 { Props, Raw, Inst, Opaque };
struct SInfo { Kind k; std::vector<const FProperty*> props; bool tags = false; const FProperty* part = nullptr; };      // part: see partName
static std::unordered_map<const UStruct*, SInfo> g_info;
static bool numeric(PT t) { return t >= PT::I8 && t <= PT::F64; }
static const SInfo& info(const UStruct* s) {
    auto it = g_info.find(s); if (it != g_info.end()) return it->second;
    SInfo r; r.k = Kind::Props; const std::string n = objName(s); r.tags = n == "GameplayTagContainer";
    if (n == "InstancedStruct") r.k = Kind::Inst;
    else if (n == "DateTime" || n == "Timespan") r.k = Kind::Raw;
    else {
        // base class properties first, declaration order
        std::vector<const UStruct*> chain; for (const UStruct* c = s; c; c = c->super) chain.push_back(c);
        i32 covered = 0; bool raw = true;
        for (size_t i = chain.size(); i--;) for (FField* f = chain[i]->childProps; f; f = f->next) {
            const FProperty* p = static_cast<const FProperty*>(f); PT t = ptype(p);
            if (t == PT::Unknown || t == PT::Delegate || t == PT::Multicast || t == PT::FieldPath || t == PT::Optional || t == PT::LazyObject || t == PT::Interface) { raw = false; continue; }
            r.props.push_back(p); covered += p->elemSize * p->dim;
            bool rp = numeric(t) || t == PT::Enum || (t == PT::Bool && p->b.fieldMask == 0xFF) || (t == PT::Struct && info(p->strct).k == Kind::Raw);
            raw = raw && rp;
        }
        if (r.props.empty()) r.k = Kind::Opaque;
        else if (raw && covered == s->size) r.k = Kind::Raw;
    }
    if (n == "StickerState" && s->size == 0x90) { const FProperty *a = prop(s, "ParentComponent"), *b = prop(s, "stickerTag"); if (a && b && a->offset == 8 && b->offset == 0x20) r.part = a; }
    if (r.k == Kind::Opaque && s->size > 1) logf("serializer: struct %s has no reflected fields, skipped", n.c_str());
    return g_info.emplace(s, std::move(r)).first->second;
}
static bool rawElem(const FProperty* p) {
    PT t = ptype(p); return numeric(t) || t == PT::Enum || (t == PT::Bool && p->b.fieldMask == 0xFF) || (t == PT::Struct && info(p->strct).k == Kind::Raw);
}

// A sticker on a thing knows the part of the thing that it is on. In a state that reference is empty, and the name of the part stands right behind it, in a member that reflection does not show. The game looks for
// the part when it loads the state; if there is no name, it draws the sticker at the origin of the world. So the name travels in place of the reference.
static RawArray& partName(const FProperty* p, const void* v) { return *reinterpret_cast<RawArray*>(const_cast<u8*>(static_cast<const u8*>(v)) + p->offset + 8); }

struct SoftPtr { i32 wi, ws; FName pkg, asset; RawArray sub; };
struct WeakPtr { i32 idx, serial; };
static UObject* weakGet(const WeakPtr& w) { UObject* o = w.serial ? byIndex(w.idx) : nullptr; return o && serialOf(o) == w.serial ? o : nullptr; }

// ---- containers
i32 setCount(const void* set) { const u8* s = static_cast<const u8*>(set); return *reinterpret_cast<const i32*>(s + 8) - *reinterpret_cast<const i32*>(s + 0x34); }
struct SetL { i32 next, index, size; };                  // hashNextId offset, hashIndex offset, element size
static SetL layoutOf(const i32* l) { return {l[0], l[1], l[2]}; }
void clearSet(void* set, const FProperty* key, const FProperty* val, const i32* ls, i32 vo) {
    u8* s = static_cast<u8*>(set); SetL l = layoutOf(ls);
    eachSetSlot(set, l.size, [&](u8* e, i32) { destroyValue(key, e); if (val) destroyValue(val, e + vo); });
    dealloc(*reinterpret_cast<void**>(s)); dealloc(*reinterpret_cast<void**>(s + 0x20)); dealloc(*reinterpret_cast<void**>(s + 0x40));
    memset(s, 0, 0x50); *reinterpret_cast<i32*>(s + 0x2C) = 128; *reinterpret_cast<i32*>(s + 0x30) = -1;
}
void buildSet(void* set, i32 n, const i32* ls) {
    u8* s = static_cast<u8*>(set); SetL l = layoutOf(ls); if (n <= 0) return;
    u8* d = static_cast<u8*>(alloc(size_t(n) * l.size, 16)); memset(d, 0, size_t(n) * l.size);
    *reinterpret_cast<u8**>(s) = d; *reinterpret_cast<i32*>(s + 8) = n; *reinterpret_cast<i32*>(s + 0xC) = n;
    i32 words = (n + 31) / 32; u32* bits = reinterpret_cast<u32*>(s + 0x10); i32 maxBits = 128;
    if (words > 4) { bits = static_cast<u32*>(alloc(size_t(words) * 4)); *reinterpret_cast<u32**>(s + 0x20) = bits; maxBits = words * 32; }
    memset(bits, 0, size_t(words) * 4); for (i32 i = 0; i < n; i++) bits[i >> 5] |= 1u << (i & 31);
    *reinterpret_cast<i32*>(s + 0x28) = n; *reinterpret_cast<i32*>(s + 0x2C) = maxBits;
    *reinterpret_cast<i32*>(s + 0x30) = -1; *reinterpret_cast<i32*>(s + 0x34) = 0;
}
void rehashSet(void* set, const FProperty* key, const i32* ls) {
    u8* s = static_cast<u8*>(set); SetL l = layoutOf(ls); i32 n = setCount(set);
    dealloc(*reinterpret_cast<void**>(s + 0x40)); *reinterpret_cast<void**>(s + 0x40) = nullptr; *reinterpret_cast<i32*>(s + 0x48) = 0;
    if (!n) return;
    i32 hs = 1; if (n >= 4) { u32 want = u32(n) / 2 + 8; hs = 1; while (u32(hs) < want) hs <<= 1; }
    i32* h = reinterpret_cast<i32*>(s + 0x38);
    if (hs > 1) { h = static_cast<i32*>(alloc(size_t(hs) * 4)); *reinterpret_cast<i32**>(s + 0x40) = h; }
    for (i32 i = 0; i < hs; i++) h[i] = -1;
    *reinterpret_cast<i32*>(s + 0x48) = hs;
    eachSetSlot(set, l.size, [&](u8* e, i32 i) {
        i32 b = i32(hashValue(key, e) & u32(hs - 1));
        *reinterpret_cast<i32*>(e + l.index) = b; *reinterpret_cast<i32*>(e + l.next) = h[b]; h[b] = i;
    });
}
void arrayResize(RawArray& a, const FProperty* inner, i32 n) {
    i32 sz = inner->elemSize;
    for (i32 i = n; i < a.num; i++) destroyValue(inner, a.data + i64(i) * sz);
    if (n > a.max || (n == 0 && a.data)) {
        if (n == 0) { dealloc(a.data); a.data = nullptr; a.max = 0; }
        else { a.data = static_cast<u8*>(resize(a.data, size_t(n) * sz)); a.max = n; }
    }
    for (i32 i = a.num; i < n; i++) initValue(inner, a.data + i64(i) * sz);
    a.num = n;
}
void* mapFind(void* map, const FProperty* mp, const void* key) {
    u8* s = static_cast<u8*>(map); const i32* ml = mp->mapLayout; SetL l = layoutOf(ml + 1);
    if (setCount(map) <= 0) return nullptr;
    i32 hs = *reinterpret_cast<i32*>(s + 0x48); if (hs <= 0) return nullptr;
    i32* sec = *reinterpret_cast<i32**>(s + 0x40); i32* h = sec ? sec : reinterpret_cast<i32*>(s + 0x38);
    u8* data = *reinterpret_cast<u8**>(s);
    for (i32 i = h[hashValue(mp->a, key) & u32(hs - 1)]; i != -1;) {
        u8* e = data + i64(i) * l.size; if (identical(mp->a, e, key)) return e + ml[0];
        i = *reinterpret_cast<i32*>(e + l.next);
    }
    return nullptr;
}

// ---- writer
void Writer::sym(std::string_view s) {
    auto it = strs.find(std::string(s));
    if (it != strs.end()) { var(it->second + 1); return; }
    u32 id = u32(strs.size()); strs.emplace(std::string(s), id); var(0); str(s);
}
void Writer::name(FName n) { sym(ue::str(n)); }
void Writer::obj(const UObject* o) {
    FGuid g;
    if (!o || !alive(o)) { u8_(0); return; }
    if (g_objToGuid && g_objToGuid(o, g)) { u8_(2); pod(g); return; }
    if (o->outer && g_objToGuid && g_objToGuid(o->outer, g)) { u8_(3); pod(g); name(o->name); return; }
    u8_(1); sym(path(o));
}
void Writer::inst(const FInstancedStruct& i) {
    if (!i.type || !i.mem) { sym(""); return; }
    sym(path(i.type)); strct(i.type, i.mem);
}
void Writer::strct(const UStruct* s, const void* v) {
    const SInfo& n = info(s);
    switch (n.k) {
    case Kind::Raw: raw(v, s->size); break;
    case Kind::Inst: inst(*static_cast<const FInstancedStruct*>(v)); break;
    case Kind::Opaque: break;
    case Kind::Props: for (auto* p : n.props) if (p == n.part && !*reinterpret_cast<UObject* const*>(static_cast<const u8*>(v) + p->offset) && partName(p, v).num > 1) { u8_(3); pod(self); sym(utf8(partName(p, v))); } else prop(p, v); break;
    }
}
void Writer::prop(const FProperty* p, const void* c) {
    const u8* b0 = static_cast<const u8*>(c) + p->offset;
    for (i32 i = 0; i < p->dim; i++) value(p, b0 + i64(i) * p->elemSize);
}
void Writer::value(const FProperty* p, const void* v) {
    const u8* c = static_cast<const u8*>(v);
    switch (ptype(p)) {
    case PT::Bool: u8_((c[p->b.byteOffset] & p->b.fieldMask) != 0); break;
    case PT::I8: case PT::I16: case PT::I32: case PT::I64: case PT::U8: case PT::U16: case PT::U32: case PT::U64: case PT::F32: case PT::F64: case PT::Enum: raw(v, p->elemSize); break;
    case PT::Name: name(*static_cast<const FName*>(v)); break;
    case PT::Str: str(utf8(*static_cast<const RawArray*>(v))); break;
    case PT::Text: { std::u16string t; exportText(p, v, t); str(toU8(t.data(), t.size())); break; }
    case PT::Object: case PT::Class: obj(*static_cast<UObject* const*>(v)); break;
    case PT::WeakObject: obj(weakGet(*static_cast<const WeakPtr*>(v))); break;
    case PT::SoftObject: case PT::SoftClass: { auto& s = *static_cast<const SoftPtr*>(v); name(s.pkg); name(s.asset); str(utf8(s.sub)); break; }
    case PT::Struct: strct(p->strct, v); break;
    case PT::Array: {
        auto& a = *static_cast<const RawArray*>(v); const FProperty* in = p->c; var(u64(a.num));
        if (rawElem(in)) raw(a.data, size_t(a.num) * in->elemSize); else for (i32 i = 0; i < a.num; i++) value(in, a.data + i64(i) * in->elemSize);
        break; }
    case PT::Set: { const i32* l = reinterpret_cast<const i32*>(&p->c); var(u64(setCount(v))); eachSetSlot(v, l[2], [&](u8* e, i32) { value(p->a, e); }); break; }
    case PT::Map: { const i32* l = p->mapLayout; var(u64(setCount(v))); eachSetSlot(v, l[3], [&](u8* e, i32) { value(p->a, e); value(p->c, e + l[0]); }); break; }
    default: break;
    }
}

// ---- reader
const std::string& Reader::sym() {
    static const std::string none; u64 i = var(); if (bad) return none;
    if (i == 0) { strs.push_back(str()); return strs.back(); }
    if (i > strs.size()) { bad = true; return none; }
    return strs[i - 1];
}
FName Reader::name() { return ue::name(sym()); }
UObject* Reader::obj() {
    switch (u8_()) {
    case 0: return nullptr;
    case 1: return findOrLoad(sym());
    case 2: { FGuid g = pod<FGuid>(); return g_guidToObj && !bad ? g_guidToObj(g) : nullptr; }
    case 3: { FGuid g = pod<FGuid>(); FName n = name(); UObject* o = g_guidToObj && !bad ? g_guidToObj(g) : nullptr;
        if (!o) return nullptr; return find((path(o) + "." + ue::str(n)).c_str()); }
    default: bad = true; return nullptr;
    }
}
void Reader::inst(FInstancedStruct& i) {
    std::string t = sym(); UScriptStruct* s = t.empty() ? nullptr : static_cast<UScriptStruct*>(findOrLoad(t));
    if (!t.empty() && !s) { bad = true; logf("reader: unknown struct %s", t.c_str()); return; }
    if (i.type != s) {
        if (i.mem) { if (i.type) destroyStruct(i.type, i.mem); dealloc(i.mem); }
        i.type = s; i.mem = nullptr;
        if (s) { i.mem = static_cast<u8*>(alloc(s->size > 0 ? s->size : 1, 16)); initStruct(s, i.mem); }
    }
    if (s) strct(s, i.mem);
}
void Reader::strct(const UStruct* s, void* v) {
    const SInfo& n = info(s);
    switch (n.k) {
    case Kind::Raw: raw(v, s->size); break;
    case Kind::Inst: inst(*static_cast<FInstancedStruct*>(v)); break;
    case Kind::Opaque: break;
    case Kind::Props: for (auto* p : n.props) {
        if (p != n.part) prop(p, v); else { const u8 k = u8_(); if (k == 2 || k == 3) pod<FGuid>(); if (k == 1 || k == 3) { const std::string& t = sym(); if (k == 3 && !bad) setFString(partName(p, v), t); } if (k > 3) bad = true; }
        if (bad) return; } break;
    }
}
void Reader::prop(const FProperty* p, void* c) {
    u8* b0 = static_cast<u8*>(c) + p->offset;
    for (i32 i = 0; i < p->dim && !bad; i++) value(p, b0 + i64(i) * p->elemSize);
}
void Reader::value(const FProperty* p, void* v) {
    u8* c = static_cast<u8*>(v); if (bad) return;
    switch (ptype(p)) {
    case PT::Bool: { bool x = u8_() != 0; u8& y = c[p->b.byteOffset]; if (p->b.fieldMask == 0xFF) y = x; else y = u8((y & ~p->b.fieldMask) | (x ? p->b.fieldMask : 0)); break; }
    case PT::I8: case PT::I16: case PT::I32: case PT::I64: case PT::U8: case PT::U16: case PT::U32: case PT::U64: case PT::F32: case PT::F64: case PT::Enum: raw(v, p->elemSize); break;
    case PT::Name: *static_cast<FName*>(v) = name(); break;
    case PT::Str: setFString(*static_cast<RawArray*>(v), str()); break;
    case PT::Text: { std::string t = str(); if (!bad) { if (t.empty()) { destroyValue(p, v); initValue(p, v); } else importText(p, v, toU16(t)); } break; }
    case PT::Object: case PT::Class: { UObject* o = obj(); if (!bad) *static_cast<UObject**>(v) = o; break; }
    case PT::WeakObject: { UObject* o = obj(); auto& w = *static_cast<WeakPtr*>(v);
        i32 s = o ? ensureSerial(o) : 0; if (o && s) w = {o->index, s}; else w = {-1, 0}; break; }
    case PT::SoftObject: case PT::SoftClass: { auto& s = *static_cast<SoftPtr*>(v); s.pkg = name(); s.asset = name(); setFString(s.sub, str()); s.wi = -1; s.ws = 0; break; }
    case PT::Struct: strct(p->strct, v); break;
    case PT::Array: {
        auto& a = *static_cast<RawArray*>(v); const FProperty* in = p->c; u64 n = var();
        if (n > left() + 1 && !(n < 100000 && in->elemSize == 0)) { bad = true; return; }
        arrayResize(a, in, i32(n));
        if (rawElem(in)) raw(a.data, size_t(n) * in->elemSize); else for (u64 i = 0; i < n && !bad; i++) value(in, a.data + i * in->elemSize);
        break; }
    case PT::Set: {
        const i32* l = reinterpret_cast<const i32*>(&p->c); u64 n = var(); if (n > left()) { bad = true; return; }
        clearSet(v, p->a, nullptr, l, 0); buildSet(v, i32(n), l);
        eachSetSlot(v, l[2], [&](u8* e, i32) { initValue(p->a, e); value(p->a, e); }); rehashSet(v, p->a, l); break; }
    case PT::Map: {
        const i32* l = p->mapLayout; u64 n = var(); if (n > left()) { bad = true; return; }
        clearSet(v, p->a, p->c, l + 1, l[0]); buildSet(v, i32(n), l + 1);
        eachSetSlot(v, l[3], [&](u8* e, i32) { initValue(p->a, e); initValue(p->c, e + l[0]); value(p->a, e); value(p->c, e + l[0]); }); rehashSet(v, p->a, l + 1); break; }
    default: break;
    }
}

// ---- hashing
u64 hashBytes(const void* d, size_t n, u64 h) {
    const u8* p = static_cast<const u8*>(d); h ^= 0x9E3779B97F4A7C15ull + n;
    while (n >= 8) { u64 w; memcpy(&w, p, 8); h = (h ^ w) * 0x9FB21C651E98DF25ull; h ^= h >> 32; p += 8; n -= 8; }
    u64 w = 0; if (n) memcpy(&w, p, n); h = (h ^ w) * 0x9FB21C651E98DF25ull; return h ^ (h >> 29);
}
u64 hashStr(FName n) {
    static std::unordered_map<u64, u64> m; auto it = m.find(n.key()); if (it != m.end()) return it->second;
    std::string s = str(n); for (char& c : s) if (c >= 'A' && c <= 'Z') c += 32;
    u64 h = hashBytes(s.data(), s.size(), 77); m.emplace(n.key(), h); return h;
}
static u64 hashObj(const UObject* o) {
    FGuid g; if (!o || !alive(o)) return 1;
    if (g_objToGuid && g_objToGuid(o, g)) return hashBytes(&g, 16, 2);
    if (o->outer && g_objToGuid && g_objToGuid(o->outer, g)) return mix(hashBytes(&g, 16, 3), hashStr(o->name));
    std::string p = path(o); return hashBytes(p.data(), p.size(), 4);
}
u64 deepHashInst(const FInstancedStruct& i) { return i.type && i.mem ? mix(hashStr(i.type->name), deepHashStruct(i.type, i.mem)) : 5; }
u64 deepHashStruct(const UStruct* s, const void* v) {
    const SInfo& n = info(s);
    if (n.tags) { auto& t = *static_cast<const TArr<FName>*>(v); u64 h = 8; for (i32 i = 0; i < t.num; i++) h += mix(10, hashStr(t.data[i])); return h; }      // tags are a set: the game takes some away and adds them again, so their order is not the same on every PC
    switch (n.k) {
    case Kind::Raw: return hashBytes(v, s->size, 6);
    case Kind::Inst: return deepHashInst(*static_cast<const FInstancedStruct*>(v));
    case Kind::Opaque: return 7;
    default: { u64 h = 8; for (auto* p : n.props) h = mix(h, deepHashProp(p, v)); return h; }
    }
}
u64 deepHashProp(const FProperty* p, const void* c) {
    const u8* b0 = static_cast<const u8*>(c) + p->offset; if (p->dim == 1) return deepHash(p, b0);
    u64 h = 9; for (i32 i = 0; i < p->dim; i++) h = mix(h, deepHash(p, b0 + i64(i) * p->elemSize)); return h;
}
u64 deepHash(const FProperty* p, const void* v) {
    const u8* c = static_cast<const u8*>(v);
    switch (ptype(p)) {
    case PT::Bool: return (c[p->b.byteOffset] & p->b.fieldMask) ? 11 : 12;
    case PT::I8: case PT::I16: case PT::I32: case PT::I64: case PT::U8: case PT::U16: case PT::U32: case PT::U64: case PT::F32: case PT::F64: case PT::Enum: return hashBytes(v, p->elemSize, 13);
    case PT::Name: return hashStr(*static_cast<const FName*>(v));
    case PT::Str: { auto& a = *static_cast<const RawArray*>(v); return hashBytes(a.data, a.num > 1 ? size_t(a.num - 1) * 2 : 0, 14); }
    case PT::Text: { std::u16string t; exportText(p, v, t); return hashBytes(t.data(), t.size() * 2, 15); }
    case PT::Object: case PT::Class: return hashObj(*static_cast<UObject* const*>(v));
    case PT::WeakObject: return hashObj(weakGet(*static_cast<const WeakPtr*>(v)));
    case PT::SoftObject: case PT::SoftClass: { auto& s = *static_cast<const SoftPtr*>(v); return mix(hashStr(s.pkg), hashStr(s.asset)); }
    case PT::Struct: return deepHashStruct(p->strct, v);
    case PT::Array: { auto& a = *static_cast<const RawArray*>(v); const FProperty* in = p->c; if (rawElem(in)) return hashBytes(a.data, size_t(a.num) * in->elemSize, 16);
        u64 h = 17 + u64(a.num); for (i32 i = 0; i < a.num; i++) h = mix(h, deepHash(in, a.data + i64(i) * in->elemSize)); return h; }
    case PT::Set: { const i32* l = reinterpret_cast<const i32*>(&p->c); u64 h = 18; eachSetSlot(v, l[2], [&](u8* e, i32) { h += deepHash(p->a, e); }); return h; }
    case PT::Map: { const i32* l = p->mapLayout; u64 h = 19; eachSetSlot(v, l[3], [&](u8* e, i32) { h += mix(deepHash(p->a, e), deepHash(p->c, e + l[0])); }); return h; }
    default: return 20;
    }
}
}
