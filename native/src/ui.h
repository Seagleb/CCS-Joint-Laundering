// In-game menus and messages.
#pragma once
#include <string>
namespace coop::ui {
void tick();                                                   // every frame, also without a session
void reset();                                                  // the map changed: every widget is gone
void shutdown();                                               // the mod is unloaded
void* nameTag(const std::string& name, const char* color);       // a UserWidget (ue::UObject*) with one line of text; color as "R=1,G=1,B=1,A=1"
std::string debug(const std::string& cmd, const std::string& arg);
}
