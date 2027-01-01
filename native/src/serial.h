// Reflection-driven serializer. Both peers run the same game build, so values are written in property
// order without tags. Names and paths go through a per-message string table; objects by GUID or path.
#pragma once
#include "ue.h"

namespace ue {

struct FInstancedStruct { UScriptStruct* type = nullptr; u8* mem = nullptr; };

struct Writer {
    std::vector<u8> b;
    FGuid self{};                                    // the thing whose state this is, if it lies in the world: a part of it that is only known by its name is written as a part of this one
    std::unordered_map<std::string, u32> strs;
    void raw(const void* p, size_t n) { size_t o = b.size(); b.resize(o + n); if (n) memcpy(b.data() + o, p, n); }
    template <class T> void pod(const T& v) { raw(&v, sizeof v); }
    void u8_(u8 v) { b.push_back(v); }
    void var(u64 v) { while (v >= 0x80) { b.push_back(u8(v | 0x80)); v >>= 7; } b.push_back(u8(v)); }
    void svar(i64 v) { var((u64(v) << 1) ^ u64(v >> 63)); }
    void str(std::string_view s) { var(s.size()); raw(s.data(), s.size()); }
    void sym(std::string_view s);                    // interned string
    void name(FName n);
    void obj(const UObject* o);
    void value(const FProperty* p, const void* v);   // one element (dim handled by prop())
    void prop(const FProperty* p, const void* container);
    void strct(const UStruct* s, const void* v);
    void inst(const FInstancedStruct& i);
};

struct Reader {
    const u8* p; const u8* e; bool bad = false;
    std::vector<std::string> strs;
    Reader(const void* d, size_t n) : p(static_cast<const u8*>(d)), e(p + n) {}
    size_t left() const { return size_t(e - p); }
    bool raw(void* d, size_t n) { if (bad || left() < n) { bad = true; memset(d, 0, n); return false; } memcpy(d, p, n); p += n; return true; }
    template <class T> T pod() { T v; raw(&v, sizeof v); return v; }
    u8 u8_() { return pod<u8>(); }
    u64 var() { u64 v = 0; for (int s = 0; s < 64; s += 7) { u8 c = u8_(); if (bad) return 0; v |= u64(c & 0x7F) << s; if (!(c & 0x80)) return v; } bad = true; return 0; }
    i64 svar() { u64 v = var(); return i64(v >> 1) ^ -i64(v & 1); }
    std::string str() { u64 n = var(); if (bad || n > left()) { bad = true; return {}; } std::string s(reinterpret_cast<const char*>(p), n); p += n; return s; }
    const std::string& sym();
    FName name();
    UObject* obj();
    void value(const FProperty* p, void* v);
    void prop(const FProperty* p, void* container);
    void strct(const UStruct* s, void* v);
    void inst(FInstancedStruct& i);
};

// Canonical content hash: equal content gives equal hashes in different processes.
u64 hashBytes(const void* d, size_t n, u64 seed = 0);
u64 hashStr(FName n);
u64 deepHash(const FProperty* p, const void* v);
u64 deepHashProp(const FProperty* p, const void* container);
u64 deepHashStruct(const UStruct* s, const void* v);
u64 deepHashInst(const FInstancedStruct& i);
inline u64 mix(u64 a, u64 b) { a ^= b + 0x9E3779B97F4A7C15ull + (a << 6) + (a >> 2); return a * 0xff51afd7ed558ccdull ^ (a >> 32); }

// Raw containers
template <class F> void eachSetSlot(const void* set, i32 stride, F f) {        // f(element pointer, index)
    const u8* s = static_cast<const u8*>(set);
    u8* data = *reinterpret_cast<u8* const*>(s); i32 num = *reinterpret_cast<const i32*>(s + 8);
    const u32* inl = reinterpret_cast<const u32*>(s + 0x10); const u32* sec = *reinterpret_cast<u32* const*>(s + 0x20);
    const u32* bits = sec ? sec : inl;
    for (i32 i = 0; i < num; i++) if (bits[i >> 5] >> (i & 31) & 1) f(data + i64(i) * stride, i);
}
i32 setCount(const void* set);
void clearSet(void* set, const FProperty* key, const FProperty* val, const i32* layoutSet, i32 valueOffset);
void buildSet(void* set, i32 n, const i32* layoutSet);                         // allocates n slots, all marked used, no hash yet
void rehashSet(void* set, const FProperty* key, const i32* layoutSet);
void arrayResize(RawArray& a, const FProperty* inner, i32 n);                  // keeps existing values
void* mapFind(void* map, const FProperty* mapProp, const void* key);           // returns the value address or null

// Supplied by the object layer: GUID <-> interactive object
extern bool (*g_objToGuid)(const UObject* o, FGuid& out);
extern UObject* (*g_guidToObj)(const FGuid& g);
}
