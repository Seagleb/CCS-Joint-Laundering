// Minimal Unreal Engine 5.4 runtime access: layouts, reflection, calling UFunctions.
// Layout offsets come from UE4SS' MemberVariableLayout template for 5.04.
#pragma once
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>
#include <unordered_map>

namespace ue {

using u8 = uint8_t; using u16 = uint16_t; using u32 = uint32_t; using u64 = uint64_t;
using i16 = int16_t; using i32 = int32_t; using i64 = int64_t;

struct FName {
    u32 idx = 0, num = 0;
    bool operator==(const FName& o) const { return idx == o.idx && num == o.num; }
    bool none() const { return idx == 0 && num == 0; }
    u64 key() const { return (u64(num) << 32) | idx; }
};
struct FGuid {
    u32 a = 0, b = 0, c = 0, d = 0;
    bool operator==(const FGuid& o) const { return a == o.a && b == o.b && c == o.c && d == o.d; }
    bool operator!=(const FGuid& o) const { return !(*this == o); }
    bool valid() const { return (a | b | c | d) != 0; }
};
struct GuidHash { size_t operator()(const FGuid& g) const { return g.a * 0x9E3779B1u ^ (u64(g.b) << 17) ^ g.c ^ (u64(g.d) << 31); } };
struct FVector { double x = 0, y = 0, z = 0; };
struct FRotator { double pitch = 0, yaw = 0, roll = 0; };
struct FQuat { double x = 0, y = 0, z = 0, w = 1; };
struct FTransform { FQuat rot; FVector pos; double _p0 = 0; FVector scale{1, 1, 1}; double _p1 = 0; };
static_assert(sizeof(FTransform) == 96);

struct RawArray { u8* data = nullptr; i32 num = 0, max = 0; };           // TArray / FString storage
template <class T> struct TArr { T* data = nullptr; i32 num = 0, max = 0; T& operator[](i32 i) { return data[i]; } };

struct UStruct; struct UClass; struct UFunction; struct FProperty; struct FField;

struct UObject {
    void** vt; u32 flags; i32 index; UClass* cls; FName name; UObject* outer;
};
static_assert(sizeof(UObject) == 0x28);
struct UField : UObject { UField* next; };                                 // 0x28
struct UStruct : UField {                                                  // 0x30
    u8 _chain[0x10];                                                       // 0x30 FStructBaseChain
    UStruct* super;                                                        // 0x40
    UField* children;                                                      // 0x48
    FField* childProps;                                                    // 0x50
    i32 size; i32 align;                                                   // 0x58
    RawArray script;                                                       // 0x60
    FProperty* propLink; FProperty* refLink; FProperty* dtorLink; FProperty* pcLink; // 0x70
    u8 _r[0x20];                                                           // 0x90
};
static_assert(sizeof(UStruct) == 0xB0);
struct UScriptStruct : UStruct { u32 structFlags; bool prepared; void* cppOps; };
typedef void (*NativeFunc)(UObject* ctx, void* stack, void* result);
struct UFunction : UStruct {
    u32 funcFlags; u8 numParms; u8 _p; u16 parmsSize; u16 retOffset; u16 rpc; u16 rpcResp; u16 _p2;
    FProperty* firstInit; UFunction* evFunc; i32 evOffset; i32 _p3; NativeFunc func;   // func @ 0xD8
};
static_assert(offsetof(UFunction, func) == 0xD8);
struct UClass : UStruct { u8 _c0[0x24]; u32 classFlags; u64 castFlags; u8 _c1[0x30]; UObject* cdo; };
static_assert(offsetof(UClass, cdo) == 0x110);

struct FFieldClass { FName name; u64 id; u64 castFlags; };
struct FField { void** vt; FFieldClass* cls; void* owner; FField* next; FName name; u32 flags; u32 _p; };
static_assert(sizeof(FField) == 0x30);
struct FProperty : FField {
    i32 dim; i32 elemSize; u64 pflags; u16 rep; u16 cond; i32 offset;
    FProperty* linkNext; FProperty* nextRef; FProperty* dtorNext; FProperty* pcNext; FName repNotify;
    union {                                                                // 0x70
        struct { u8 fieldSize, byteOffset, byteMask, fieldMask; } b;
        UObject* objClass;       // object/class/interface: PropertyClass
        UScriptStruct* strct;    // struct
        FProperty* a;            // map key / set element / enum underlying
        u64 arrFlags;
    };
    union { FProperty* c; UObject* meta; };                                // 0x78 map value / array inner / enum / metaclass
    i32 mapLayout[6];                                                      // 0x80
    template <class T> T& at(void* container) const { return *reinterpret_cast<T*>(static_cast<u8*>(container) + offset); }
};
static_assert(offsetof(FProperty, offset) == 0x44 && offsetof(FProperty, b) == 0x70);

enum : u64 {
    CPF_Parm = 0x80, CPF_OutParm = 0x100, CPF_ReturnParm = 0x400, CPF_Transient = 0x2000, CPF_ZeroCtor = 0x200, CPF_InstancedRef = 0x80000,
    CPF_ConstParm = 0x2, CPF_SaveGame = 0x1000000, CPF_POD = 0x40000000, CPF_NoDtor = 0x1000000000ull,
};
enum : u32 { STRUCT_POD = 0x2000, FUNC_Native = 0x400 };

enum class PT : u8 { Unknown, Bool, I8, I16, I32, I64, U8, U16, U32, U64, F32, F64, Name, Str, Text, Object, Class, SoftObject, SoftClass,
    WeakObject, LazyObject, Interface, Struct, Array, Map, Set, Enum, Delegate, Multicast, FieldPath, Optional };
PT ptype(const FProperty* p);

// ---- services resolved from UE4SS.dll
bool init(std::string& err);
bool ready();
void* alloc(size_t n, u32 align = 0); void dealloc(void* p); void* resize(void* p, size_t n, u32 align = 0);

const std::string& str(FName n);                    // cached utf8
FName name(std::string_view s);                     // cached
UObject* find(const char* path);                    // StaticFindObject by full path ("/Script/Mod.Class", "/Script/Mod.Class:Func")
UObject* findOrLoad(const std::string& path);       // also loads assets/classes from disk
std::string path(const UObject* o);                 // "/Game/x/Y.Y_C" or with ':' sub paths
std::string objName(const UObject* o);
bool isA(const UObject* o, const UStruct* cls);
bool classIs(const UStruct* c, const UStruct* base);
bool alive(const UObject* o, i32 index = -1);       // pointer still registered in GUObjectArray and not garbage
i32 serialOf(const UObject* o); i32 ensureSerial(const UObject* o);  // the second one assigns a number when the object has none yet (as a weak pointer would)
UObject* byIndex(i32 idx);
i32 objectCount();

FProperty* prop(const UStruct* s, std::string_view nm);              // own + inherited, cached
UFunction* func(const UStruct* c, std::string_view nm);              // most derived first, cached
template <class T> T& ref(void* obj, std::string_view nm) {          // property by name on a UObject
    FProperty* p = prop(static_cast<UObject*>(obj)->cls, nm);
    static thread_local T dummy; if (!p) { dummy = T{}; return dummy; }
    return p->at<T>(obj);
}
bool getBool(void* obj, std::string_view nm); void setBool(void* obj, std::string_view nm, bool v);

void processEvent(UObject* o, UFunction* f, void* parms);
void setProcessEventSlot(int s); int processEventSlot(); void clearCaches();

void initStruct(const UStruct* s, void* dst); void destroyStruct(const UStruct* s, void* dst); void copyStruct(const UScriptStruct* s, void* dst, const void* src);
void destroyValue(const FProperty* p, void* v); void initValue(const FProperty* p, void* v); void copyValue(const FProperty* p, void* dst, const void* src);
bool identical(const FProperty* p, const void* a, const void* b);
u32 hashValue(const FProperty* p, const void* v);
void exportText(const FProperty* p, const void* v, std::u16string& out); bool importText(const FProperty* p, void* v, const std::u16string& in);

std::string utf8(const RawArray& fstr); void setFString(RawArray& fstr, std::string_view utf8);
std::u16string toU16(std::string_view s); std::string toU8(const char16_t* s, size_t n);

// Calling a UFunction by name with named parameters.
struct Call {
    UObject* obj; UFunction* fn; u8* buf = nullptr; alignas(16) u8 local[512]; bool ok = false;
    Call(UObject* o, const char* fname);
    ~Call();
    Call(const Call&) = delete;
    FProperty* p(std::string_view n) const;
    template <class T> Call& set(std::string_view n, const T& v) { if (FProperty* q = p(n)) q->at<T>(buf) = v; return *this; }
    Call& setBool(std::string_view n, bool v);
    Call& setCopy(std::string_view n, const void* src);             // deep copy with the property's own copier
    void* ptr(std::string_view n) const { FProperty* q = p(n); return q ? buf + q->offset : nullptr; }
    template <class T> T get(std::string_view n) const { FProperty* q = p(n); return q ? q->at<T>(buf) : T{}; }
    bool getBool(std::string_view n) const;
    Call& run();
    template <class T> T ret() const { return fn ? *reinterpret_cast<T*>(buf + fn->retOffset) : T{}; }
    bool retBool() const { return fn && fn->retOffset != 0xFFFF && buf[fn->retOffset]; }
};
void logf(const char* fmt, ...);                 // to coop.log, without IP addresses, Steam IDs and invitations
void keepOutOfLog(const std::string& s);          // this text, too: an address that somebody typed
double now_ms();                                                         // high resolution clock
}
