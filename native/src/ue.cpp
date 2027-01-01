#include "ue.h"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdio>
#include <cstdarg>
#include <algorithm>
#include <mutex>

namespace ue {

// ---- logging (shared by the whole DLL, goes to coop.log)
// Players attach that file to public bug reports. So every line loses its IP addresses, Steam IDs and invitations here, whoever wrote it. The players' names stay, they tell who did what.
static std::vector<std::string> g_private;
void keepOutOfLog(const std::string& s) { if (!s.empty() && std::find(g_private.begin(), g_private.end(), s) == g_private.end()) g_private.push_back(s); }
static bool digit(char c) { return c >= '0' && c <= '9'; }
static bool inWord(char c) { return digit(c) || ((c | 32) >= 'a' && (c | 32) <= 'z'); }
static size_t isPrivate(const char* p, const char*& as) {                       // how many characters from here on, and what to write instead
    auto num = [&](size_t i) { size_t k = i; while (digit(p[k])) k++; return k - i; }; size_t n = 0;
    if (!strncmp(p, "+ccscoop ", 9)) { as = "(invitation)"; n = 9 + num(9); size_t k = n + 1; if (p[n] == ' ') while (digit(p[k]) || (p[k] >= 'a' && p[k] <= 'f')) k++; return k > n + 1 && !inWord(p[k]) ? k : n; }     // Steam ID and key
    as = "(Steam ID)"; if (!strncmp(p, "7656119", 7) && num(0) == 17) return 17; if (!strncmp(p, "[U:1:", 5) && num(5) && p[5 + num(5)] == ']') return 6 + num(5);
    as = "(address)"; for (auto& s : g_private) if (!strncmp(p, s.c_str(), s.size()) && !inWord(p[s.size()])) return s.size();
    for (int i = 0; i < 4; i++) { const size_t k = num(n); if (!k || k > 3 || atoi(p + n) > 255 || (i < 3 && p[n + k] != '.')) return 0; n += k + (i < 3); }          // the game's version, 1.7.5.1419, is none
    return inWord(p[n]) || (p[n] == '.' && digit(p[n + 1])) ? 0 : n;
}
static std::string clean(const char* p) {
    std::string o; const char* as = ""; char before = 0;
    while (*p) { const size_t n = inWord(before) || before == '.' ? 0 : isPrivate(p, as); if (n) { o += as; p += n; before = ')'; } else o += before = *p++; } return o;
}
static FILE* g_log = nullptr;
void logf(const char* fmt, ...) {
    char b[2048]; va_list a; va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a);
    if (!g_log) {
        HMODULE self = nullptr;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)&logf, &self);
        wchar_t p[MAX_PATH]; GetModuleFileNameW(self, p, MAX_PATH);
        std::wstring w = p; w = w.substr(0, w.find_last_of(L"\\/")) + L"\\..\\coop.log";
        g_log = _wfopen(w.c_str(), L"w");
    }
    if (g_log) {
        SYSTEMTIME t; GetLocalTime(&t);
        fprintf(g_log, "%02d:%02d:%02d.%03d %s\n", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds, clean(b).c_str()); fflush(g_log);
    }
}

double now_ms() { static double f = 0; LARGE_INTEGER c; if (!f) { QueryPerformanceFrequency(&c); f = double(c.QuadPart) / 1000; } QueryPerformanceCounter(&c); return double(c.QuadPart) / f; }

// ---- UE4SS exports
static void* (*pMalloc)(size_t, u32); static void (*pFree)(void*); static void* (*pRealloc)(void*, size_t, u32);
static void (*pFNameCtor)(FName*, const wchar_t*, int, void*);
static void (*pInitStruct)(const UStruct*, void*, int); static void (*pDestroyStruct)(const UStruct*, void*, int);
static void (*pCopyStruct)(const UScriptStruct*, void*, const void*, int);
static void (*pDestroyValue)(const FProperty*, void*); static void (*pInitValue)(const FProperty*, void*); static void (*pCopyValue)(const FProperty*, void*, const void*);
static bool (*pIdentical)(const FProperty*, const void*, const void*, u32); static u32 (*pHash)(const FProperty*, const void*);
static void (*pExport)(const FProperty*, RawArray*, const void*, const void*, UObject*, int, UObject*);
static const wchar_t* (*pImport)(const FProperty*, const wchar_t*, void*, UObject*, int, void*);
static u8** g_objArrayPtr; static void (*pNameToString)(const FName*, RawArray*);
static constexpr int VT_ProcessEvent = 77 - 0;    // fixed up in init()
static int g_vtPE = 0; static bool g_ready = false;

struct ObjItem { UObject* o; i32 flags; i32 cluster; i32 serial; i32 _p; };
static ObjItem* item(i32 i) {
    u8* a = *g_objArrayPtr; if (!a) return nullptr;
    a += 0x10; ObjItem** chunks = *reinterpret_cast<ObjItem***>(a); i32 num = *reinterpret_cast<i32*>(a + 0x14);
    if (i < 0 || i >= num) return nullptr;
    ObjItem* c = chunks[i >> 16]; return c ? c + (i & 0xFFFF) : nullptr;
}
i32 objectCount() { u8* a = *g_objArrayPtr; return a ? *reinterpret_cast<i32*>(a + 0x24) : 0; }
UObject* byIndex(i32 i) { ObjItem* it = item(i); return it && it->o && !(it->flags & ((1 << 21) | (1 << 28) | (1 << 29))) ? it->o : nullptr; }
i32 serialOf(const UObject* o) { ObjItem* it = o ? item(o->index) : nullptr; return it ? it->serial : 0; }
i32 ensureSerial(const UObject* o) { ObjItem* it = o ? item(o->index) : nullptr; if (!it) return 0; if (!it->serial) InterlockedCompareExchange(reinterpret_cast<volatile long*>(&it->serial), 0x40000000 | (o->index & 0xFFFFFF), 0); return it->serial; }
bool alive(const UObject* o, i32 index) {
    if (!o) return false;
    if (index < 0) index = o->index;
    ObjItem* it = item(index);
    return it && it->o == o && !(it->flags & ((1 << 21) | (1 << 28) | (1 << 29)));
}

template <class T> static bool sym(HMODULE m, const char* n, T& out, std::string& err) {
    out = reinterpret_cast<T>(GetProcAddress(m, n)); if (!out) err += std::string("missing export ") + n + "\n"; return out != nullptr;
}

bool ready() { return g_ready; }
bool init(std::string& err) {
    if (g_ready) return true;
    HMODULE m = GetModuleHandleW(L"UE4SS.dll"); if (!m) { err = "UE4SS.dll is not loaded"; return false; }
    sym(m, "?Malloc@FMemory@Unreal@RC@@SAPEAX_KI@Z", pMalloc, err);
    sym(m, "?Free@FMemory@Unreal@RC@@SAXPEAX@Z", pFree, err);
    sym(m, "?Realloc@FMemory@Unreal@RC@@SAPEAXPEAX_KI@Z", pRealloc, err);
    sym(m, "??0FName@Unreal@RC@@QEAA@PEB_WW4EFindName@12@PEAX@Z", pFNameCtor, err);
    sym(m, "?InitializeStruct@UStruct@Unreal@RC@@QEBAXPEAXH@Z", pInitStruct, err);
    sym(m, "?DestroyStruct@UStruct@Unreal@RC@@QEBAXPEAXH@Z", pDestroyStruct, err);
    sym(m, "?CopyScriptStruct@UScriptStruct@Unreal@RC@@QEAAXPEAXPEBXH@Z", pCopyStruct, err);
    sym(m, "?DestroyValue@FProperty@Unreal@RC@@QEBAXPEAX@Z", pDestroyValue, err);
    sym(m, "?InitializeValue@FProperty@Unreal@RC@@QEBAXPEAX@Z", pInitValue, err);
    sym(m, "?CopyCompleteValue@FProperty@Unreal@RC@@QEBAXPEAXPEBX@Z", pCopyValue, err);
    sym(m, "?Identical@FProperty@Unreal@RC@@QEAA_NPEBX0I@Z", pIdentical, err);
    sym(m, "?GetValueTypeHash@FProperty@Unreal@RC@@QEBAIPEBX@Z", pHash, err);
    sym(m, "?ExportTextItem_Direct@FProperty@Unreal@RC@@QEBAXAEAVFString@23@PEBX1PEAVUObject@23@H2@Z", pExport, err);
    sym(m, "?ImportText_Direct@FProperty@Unreal@RC@@QEBAPEB_WPEB_WPEAXPEAVUObject@23@HPEAVFOutputDevice@23@@Z", pImport, err);
    sym(m, "?GUObjectArray@Unreal@RC@@3PEAVFUObjectArray@12@EA", g_objArrayPtr, err);
    void** fn = nullptr; sym(m, "?ToStringInternal@FName@Unreal@RC@@2V?$Function@$$A6AXPEBVFName@Unreal@RC@@AEAVFStringOut@23@@Z@3@A", fn, err);
    if (!err.empty()) return false;
    pNameToString = reinterpret_cast<decltype(pNameToString)>(*fn);
    if (!pNameToString || !*g_objArrayPtr) { err = "UE4SS has not finished scanning"; return false; }
    // ProcessEvent slot: position in UE4SS' VTableLayout template for 5.04 (71st entry of UObject on top of UObjectBase/Utility).
    g_vtPE = VT_ProcessEvent;
    g_ready = true;
    return true;
}
void setProcessEventSlot(int s) { g_vtPE = s; }
int processEventSlot() { return g_vtPE; }

void* alloc(size_t n, u32 al) { return pMalloc(n, al); }
void dealloc(void* p) { if (p) pFree(p); }
void* resize(void* p, size_t n, u32 al) { return pRealloc(p, n, al); }

// ---- strings
std::string toU8(const char16_t* s, size_t n) {
    std::string o; o.reserve(n);
    for (size_t i = 0; i < n; i++) {
        u32 c = s[i];
        if (c >= 0xD800 && c < 0xDC00 && i + 1 < n && s[i + 1] >= 0xDC00 && s[i + 1] < 0xE000) c = 0x10000 + ((c - 0xD800) << 10) + (s[++i] - 0xDC00);
        if (c < 0x80) o += char(c);
        else if (c < 0x800) { o += char(0xC0 | c >> 6); o += char(0x80 | (c & 63)); }
        else if (c < 0x10000) { o += char(0xE0 | c >> 12); o += char(0x80 | ((c >> 6) & 63)); o += char(0x80 | (c & 63)); }
        else { o += char(0xF0 | c >> 18); o += char(0x80 | ((c >> 12) & 63)); o += char(0x80 | ((c >> 6) & 63)); o += char(0x80 | (c & 63)); }
    }
    return o;
}
std::u16string toU16(std::string_view s) {
    std::u16string o; o.reserve(s.size());
    for (size_t i = 0; i < s.size();) {
        u8 c = s[i]; u32 v; int n;
        if (c < 0x80) { v = c; n = 1; } else if (c < 0xE0) { v = c & 31; n = 2; } else if (c < 0xF0) { v = c & 15; n = 3; } else { v = c & 7; n = 4; }
        for (int k = 1; k < n && i + k < s.size(); k++) v = v << 6 | (u8(s[i + k]) & 63);
        i += n;
        if (v >= 0x10000) { v -= 0x10000; o += char16_t(0xD800 + (v >> 10)); o += char16_t(0xDC00 + (v & 1023)); } else o += char16_t(v);
    }
    return o;
}
std::string utf8(const RawArray& f) { return f.num > 1 ? toU8(reinterpret_cast<char16_t*>(f.data), f.num - 1) : std::string(); }
void setFString(RawArray& f, std::string_view s) {
    if (s.empty()) { dealloc(f.data); f = {}; return; }
    std::u16string w = toU16(s); i32 n = i32(w.size()) + 1;
    f.data = static_cast<u8*>(resize(f.data, n * 2)); memcpy(f.data, w.c_str(), n * 2); f.num = f.max = n;
}

static std::unordered_map<u64, std::string> g_nameStr; static std::unordered_map<std::string, FName> g_strName;
const std::string& str(FName n) {
    auto it = g_nameStr.find(n.key()); if (it != g_nameStr.end()) return it->second;
    static RawArray buf; pNameToString(&n, &buf);
    return g_nameStr.emplace(n.key(), utf8(buf)).first->second;
}
FName name(std::string_view s) {
    if (s.empty() || s == "None") return {};
    auto it = g_strName.find(std::string(s)); if (it != g_strName.end()) return it->second;
    std::u16string w = toU16(s); FName n; pFNameCtor(&n, reinterpret_cast<const wchar_t*>(w.c_str()), 1, nullptr);
    g_strName.emplace(std::string(s), n); return n;
}

// ---- objects
std::string objName(const UObject* o) { return o ? str(o->name) : "None"; }
std::string path(const UObject* o) {
    if (!o) return "None";
    if (!o->outer) return str(o->name);
    std::string p = path(o->outer);
    bool outerIsPackage = !o->outer->outer;
    bool colon = !outerIsPackage && o->outer->outer && !o->outer->outer->outer;
    p += colon ? ':' : '.'; p += str(o->name); return p;
}
static std::unordered_map<std::string, std::pair<UObject*, i32>> g_found;
UObject* find(const char* cp) {
    std::string p = cp;
    auto it = g_found.find(p);
    if (it != g_found.end() && alive(it->second.first, it->second.second)) return it->second.first;
    size_t cut = p.find_last_of(".:"); FName last = name(cut == std::string::npos ? p : p.substr(cut + 1));
    UObject* best = nullptr;
    for (i32 i = 0, n = objectCount(); i < n; i++) {
        ObjItem* t = item(i); if (!t || !t->o || !(t->o->name == last)) continue;
        if (t->flags & ((1 << 21) | (1 << 28) | (1 << 29))) continue;
        if (path(t->o) == p) { best = t->o; break; }
    }
    if (best) g_found[p] = {best, best->index};
    return best;
}
struct SoftPtr { i32 wi = -1, ws = 0; FName pkg, asset; RawArray sub; };
static_assert(sizeof(SoftPtr) == 0x28);
static UObject* findOrLoad2(const std::string& p);
static std::unordered_map<std::string, unsigned long long> g_missing;
UObject* findOrLoad(const std::string& p) {
    { auto m = g_missing.find(p); if (m != g_missing.end()) { if (GetTickCount64() - m->second < 10000) return nullptr; g_missing.erase(m); } }
    UObject* r = findOrLoad2(p); if (!r && !p.empty() && p != "None") g_missing[p] = GetTickCount64(); return r;
}
static UObject* findOrLoad2(const std::string& p) {
    if (p.empty() || p == "None") return nullptr;
    if (UObject* o = find(p.c_str())) return o;
    if (p.rfind("/Script/", 0) == 0) return nullptr;
    size_t dot = p.find('.'); if (dot == std::string::npos) return nullptr;
    UObject* lib = find("/Script/Engine.Default__KismetSystemLibrary"); if (!lib) return nullptr;
    size_t col = p.find(':');
    SoftPtr sp; sp.pkg = name(p.substr(0, dot)); sp.asset = name(p.substr(dot + 1, col == std::string::npos ? std::string::npos : col - dot - 1));
    bool isCls = p.size() > 2 && p.compare(p.size() - 2, 2, "_C") == 0;
    Call c(lib, isCls ? "LoadClassAsset_Blocking" : "LoadAsset_Blocking"); if (!c.fn) return nullptr;
    c.set(isCls ? "AssetClass" : "Asset", sp); c.run();
    UObject* r = c.ret<UObject*>();
    if (r) g_found[p] = {r, r->index};
    return r;
}
bool classIs(const UStruct* c, const UStruct* base) { for (; c; c = c->super) if (c == base) return true; return false; }
bool isA(const UObject* o, const UStruct* cls) { return o && cls && classIs(o->cls, cls); }

// ---- reflection
PT ptype(const FProperty* p) {
    static std::unordered_map<const FFieldClass*, PT> m;
    auto it = m.find(p->cls); if (it != m.end()) return it->second;
    static const std::unordered_map<std::string, PT> t = {
        {"BoolProperty", PT::Bool}, {"Int8Property", PT::I8}, {"Int16Property", PT::I16}, {"IntProperty", PT::I32}, {"Int64Property", PT::I64},
        {"ByteProperty", PT::U8}, {"UInt16Property", PT::U16}, {"UInt32Property", PT::U32}, {"UInt64Property", PT::U64}, {"FloatProperty", PT::F32},
        {"DoubleProperty", PT::F64}, {"NameProperty", PT::Name}, {"StrProperty", PT::Str}, {"TextProperty", PT::Text}, {"ObjectProperty", PT::Object},
        {"ClassProperty", PT::Class}, {"SoftObjectProperty", PT::SoftObject}, {"SoftClassProperty", PT::SoftClass}, {"WeakObjectProperty", PT::WeakObject},
        {"LazyObjectProperty", PT::LazyObject}, {"InterfaceProperty", PT::Interface}, {"StructProperty", PT::Struct}, {"ArrayProperty", PT::Array},
        {"MapProperty", PT::Map}, {"SetProperty", PT::Set}, {"EnumProperty", PT::Enum}, {"DelegateProperty", PT::Delegate},
        {"MulticastInlineDelegateProperty", PT::Multicast}, {"MulticastSparseDelegateProperty", PT::Multicast}, {"FieldPathProperty", PT::FieldPath},
        {"OptionalProperty", PT::Optional}};
    auto k = t.find(str(p->cls->name)); PT v = k == t.end() ? PT::Unknown : k->second; m.emplace(p->cls, v); return v;
}
struct PKey { const void* s; u64 n; bool operator==(const PKey& o) const { return s == o.s && n == o.n; } };
struct PHash { size_t operator()(const PKey& k) const { return (size_t(k.s) >> 4) * 31 + k.n * 0x9E3779B97F4A7C15ull; } };
static std::unordered_map<PKey, FProperty*, PHash> g_props; static std::unordered_map<PKey, UFunction*, PHash> g_funcs;
FProperty* prop(const UStruct* s, std::string_view nm) {
    if (!s) return nullptr;
    FName n = name(nm); PKey k{s, n.key()}; auto it = g_props.find(k); if (it != g_props.end()) return it->second;
    FProperty* r = nullptr;
    for (const UStruct* c = s; c && !r; c = c->super) for (FField* f = c->childProps; f; f = f->next) if (f->name == n) { r = static_cast<FProperty*>(f); break; }
    g_props.emplace(k, r); return r;
}
UFunction* func(const UStruct* s, std::string_view nm) {
    if (!s) return nullptr;
    FName n = name(nm); PKey k{s, n.key()}; auto it = g_funcs.find(k); if (it != g_funcs.end()) return it->second;
    static UStruct* fcls = nullptr; if (!fcls) fcls = static_cast<UStruct*>(find("/Script/CoreUObject.Function"));
    UFunction* r = nullptr;
    for (const UStruct* c = s; c && !r; c = c->super) for (UField* f = c->children; f; f = f->next) if (f->name == n && classIs(f->cls, fcls)) { r = static_cast<UFunction*>(f); break; }
    g_funcs.emplace(k, r); return r;
}
void clearCaches() { g_props.clear(); g_funcs.clear(); g_found.clear(); }
static bool rdBool(const FProperty* p, const void* c) { return (static_cast<const u8*>(c)[p->offset + p->b.byteOffset] & p->b.fieldMask) != 0; }
static void wrBool(const FProperty* p, void* c, bool v) { u8& x = static_cast<u8*>(c)[p->offset + p->b.byteOffset]; x = u8((x & ~p->b.fieldMask) | (v ? p->b.byteMask & p->b.fieldMask : 0)); if (p->b.fieldMask == 0xFF) x = v; }
bool getBool(void* o, std::string_view n) { FProperty* p = prop(static_cast<UObject*>(o)->cls, n); return p && rdBool(p, o); }
void setBool(void* o, std::string_view n, bool v) { FProperty* p = prop(static_cast<UObject*>(o)->cls, n); if (p) wrBool(p, o, v); }

void initStruct(const UStruct* s, void* d) { pInitStruct(s, d, 1); }
void destroyStruct(const UStruct* s, void* d) { pDestroyStruct(s, d, 1); }
void copyStruct(const UScriptStruct* s, void* d, const void* src) { pCopyStruct(s, d, src, 1); }
void destroyValue(const FProperty* p, void* v) { if (!(p->pflags & CPF_NoDtor)) pDestroyValue(p, v); }
void initValue(const FProperty* p, void* v) { if (p->pflags & CPF_ZeroCtor) memset(v, 0, size_t(p->elemSize) * p->dim); else pInitValue(p, v); }
void copyValue(const FProperty* p, void* d, const void* s) { pCopyValue(p, d, s); }
bool identical(const FProperty* p, const void* a, const void* b) { return pIdentical(p, a, b, 0); }
u32 hashValue(const FProperty* p, const void* v) { return pHash(p, v); }
void exportText(const FProperty* p, const void* v, std::u16string& out) {
    RawArray s; pExport(p, &s, v, nullptr, nullptr, 0, nullptr);
    if (s.num > 1) out.assign(reinterpret_cast<char16_t*>(s.data), s.num - 1); else out.clear();
    dealloc(s.data);
}
bool importText(const FProperty* p, void* v, const std::u16string& in) { return pImport(p, reinterpret_cast<const wchar_t*>(in.c_str()), v, nullptr, 0, nullptr) != nullptr; }

void processEvent(UObject* o, UFunction* f, void* parms) {
    reinterpret_cast<void (*)(UObject*, UFunction*, void*)>(o->vt[g_vtPE])(o, f, parms);
}

// ---- Call
Call::Call(UObject* o, const char* n) : obj(o), fn(o ? func(o->cls, n) : nullptr) {
    if (!fn) { if (o) logf("no function %s on %s", n, objName(o->cls).c_str()); return; }
    buf = fn->parmsSize <= sizeof local ? local : static_cast<u8*>(::malloc(fn->parmsSize));
    memset(buf, 0, fn->parmsSize);
    for (FField* f = fn->childProps; f; f = f->next) {
        FProperty* p = static_cast<FProperty*>(f);
        if ((p->pflags & CPF_Parm) && !(p->pflags & CPF_ZeroCtor)) initValue(p, buf + p->offset);
    }
}
Call::~Call() {
    if (!fn) return;
    for (FField* f = fn->childProps; f; f = f->next) {
        FProperty* p = static_cast<FProperty*>(f);
        if ((p->pflags & CPF_Parm) && !(p->pflags & CPF_NoDtor)) destroyValue(p, buf + p->offset);
    }
    if (buf != local) ::free(buf);
}
FProperty* Call::p(std::string_view n) const { FProperty* q = fn ? prop(fn, n) : nullptr; if (fn && !q) logf("no param %.*s on %s", int(n.size()), n.data(), objName(fn).c_str()); return q; }
Call& Call::setBool(std::string_view n, bool v) { if (FProperty* q = p(n)) wrBool(q, buf, v); return *this; }
bool Call::getBool(std::string_view n) const { FProperty* q = p(n); return q && rdBool(q, buf); }
Call& Call::setCopy(std::string_view n, const void* src) { if (FProperty* q = p(n)) copyValue(q, buf + q->offset, src); return *this; }
Call& Call::run() { if (fn && obj) { processEvent(obj, fn, buf); ok = true; } return *this; }
}
