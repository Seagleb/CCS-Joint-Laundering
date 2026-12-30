// Talks to UE4SS' statically linked Lua through its exported LuaMadeSimple wrapper.
#pragma once
#include <cstdint>
#include <string>
#include <string_view>
struct lua_State;
struct L {                                      // cheap wrapper, one per call
    alignas(16) unsigned char obj[2048];       // RC::LuaMadeSimple::Lua, roughly 600 bytes; too small a buffer overwrites the stack
    explicit L(lua_State* s);
    int top() const; bool isStr(int i = 1) const; bool isNum(int i = 1) const; bool isNil(int i = 1) const; bool isBool(int i = 1) const;
    // these consume the argument at index i (LuaMadeSimple semantics), so read arguments in order with the default index
    std::string str(int i = 1); int64_t integer(int i = 1); double number(int i = 1); bool boolean(int i = 1);
    void push(std::string_view s); void push(int64_t v); void push(double v); void pushBool(bool v); void pushNil();
};
bool luaInit(std::string& err);
