#include "lua_bridge.h"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
static void (*cCtor)(void*, lua_State*); static int (*cTop)(const void*);
static bool (*cIsStr)(const void*, int); static bool (*cIsNum)(const void*, int); static bool (*cIsNil)(const void*, int); static bool (*cIsBool)(const void*, int);
struct SV { const char* p; size_t n; };
static SV* (*cStr)(const void*, SV*, int); static int64_t (*cInt)(const void*, int); static double (*cNum)(const void*, int); static bool (*cBool)(const void*, int);
static void (*pStr)(const void*, const char*, size_t); static void (*pInt)(const void*, int64_t); static void (*pNum)(const void*, double); static void (*pBool)(const void*, bool); static void (*pNil)(const void*);
bool luaInit(std::string& err) {
    if (cCtor) return true;
    HMODULE m = GetModuleHandleW(L"UE4SS.dll"); if (!m) { err = "UE4SS.dll is not loaded"; return false; }
#define S(v, n) v = reinterpret_cast<decltype(v)>(GetProcAddress(m, n)); if (!v) err += std::string("missing export ") + n + "\n";
    S(cTop, "?get_stack_size@Lua@LuaMadeSimple@RC@@QEBAHXZ") S(cIsStr, "?is_string@Lua@LuaMadeSimple@RC@@QEBA_NH@Z") S(cIsNum, "?is_number@Lua@LuaMadeSimple@RC@@QEBA_NH@Z")
    S(cIsNil, "?is_nil@Lua@LuaMadeSimple@RC@@QEBA_NH@Z") S(cIsBool, "?is_bool@Lua@LuaMadeSimple@RC@@QEBA_NH@Z")
    S(cStr, "?get_string@Lua@LuaMadeSimple@RC@@QEBA?AV?$basic_string_view@DU?$char_traits@D@std@@@std@@H@Z") S(cInt, "?get_integer@Lua@LuaMadeSimple@RC@@QEBA_JH@Z")
    S(cNum, "?get_number@Lua@LuaMadeSimple@RC@@QEBANH@Z") S(cBool, "?get_bool@Lua@LuaMadeSimple@RC@@QEBA_NH@Z")
    S(pStr, "?set_string@Lua@LuaMadeSimple@RC@@QEBAXPEBD_K@Z") S(pInt, "?set_integer@Lua@LuaMadeSimple@RC@@QEBAX_J@Z") S(pNum, "?set_number@Lua@LuaMadeSimple@RC@@QEBAXN@Z")
    S(pBool, "?set_bool@Lua@LuaMadeSimple@RC@@QEBAX_N@Z") S(pNil, "?set_nil@Lua@LuaMadeSimple@RC@@QEBAXXZ")
    S(cCtor, "??0Lua@LuaMadeSimple@RC@@QEAA@PEAUlua_State@@@Z")
#undef S
    if (!err.empty()) { cCtor = nullptr; return false; }
    return true;
}
L::L(lua_State* s) { if (!cCtor) { std::string e; luaInit(e); } cCtor(obj, s); }
int L::top() const { return cTop(obj); }
bool L::isStr(int i) const { return cIsStr(obj, i); } bool L::isNum(int i) const { return cIsNum(obj, i); }
bool L::isNil(int i) const { return cTop(obj) < i || cIsNil(obj, i); } bool L::isBool(int i) const { return cIsBool(obj, i); }
// lua_tostring stops at the first zero in get_string(), so binary strings must not be passed in through str(); Lua sends those hex/ints instead.
std::string L::str(int i) { if (isNil(i) || !cIsStr(obj, i)) return {}; SV s{}; cStr(obj, &s, i); return std::string(s.p, s.n); }
int64_t L::integer(int i) { return isNil(i) ? 0 : cInt(obj, i); }
double L::number(int i) { return isNil(i) ? 0 : cNum(obj, i); }
bool L::boolean(int i) { return isNil(i) ? false : cBool(obj, i); }
void L::push(std::string_view s) { pStr(obj, s.data(), s.size()); }
void L::push(int64_t v) { pInt(obj, v); } void L::push(double v) { pNum(obj, v); } void L::pushBool(bool v) { pBool(obj, v); } void L::pushNil() { pNil(obj); }
