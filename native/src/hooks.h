// Intercepts UFunctions by replacing UFunction::Func. Works for blueprint events and timer callbacks (always
// started through ProcessEvent) and for native functions, whether they are called by the engine or by blueprint code.
#pragma once
#include "ue.h"

namespace ue {
struct HookCall {
    UObject* self; UFunction* fn; u8* parms;                      // parameter block, laid out like for ProcessEvent
    bool block = false;                                           // set in `pre` to skip the original
    void* user = nullptr; void* result = nullptr;                 // result: where the caller wants the return value (calls through ProcessEvent)
    void* arg(std::string_view n) const { FProperty* p = prop(fn, n); return p ? parms + p->offset : nullptr; }
    template <class T> T& a(std::string_view n) const { static thread_local T d; void* q = arg(n); if (!q) { d = T{}; return d; } return *static_cast<T*>(q); }
    void* ret() const { return fn->retOffset == 0xFFFF ? nullptr : result ? result : parms + fn->retOffset; }
};
using HookFn = void (*)(HookCall&);
bool hook(UFunction* fn, HookFn pre, HookFn post = nullptr, void* user = nullptr);     // one hook per function; again = replace
bool hook(const char* cls, const char* fname, HookFn pre, HookFn post = nullptr, void* user = nullptr);
bool isHooked(UFunction* fn);
void unhookAll();
void pruneHooks();                                                // forget functions whose class was unloaded
int hookCount(); std::string hookList();

// A delegate that calls native code: bound to a function of a class default object that the game never uses itself.
struct Delegate { i32 idx = -1, serial = 0; FName fn; };
Delegate makeSink(const char* cls, const char* fname, HookFn f);
}
