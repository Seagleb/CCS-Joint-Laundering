// The model of the other players: ten or eleven rigid pieces and their textures from the folder "crew" (made by figure/pack.py).
#pragma once
#include "session.h"

namespace coop::figure {
enum Piece : u8 { FP_Torso, FP_Head, FP_ThighL, FP_ThighR, FP_ShinL, FP_ShinR, FP_FootL, FP_FootR, FP_SleeveL, FP_SleeveR, FP_Hips, FP_COUNT };
struct Rgb { float r = 1, g = 1, b = 1, a = 1; };
bool ready();                                                  // the files are read; tries once by itself
bool load(const std::string& dir, std::string& err);           // another folder (development)
const FVector& joint(int piece);                               // where the piece turns, from the feet: x forward, y right, z up
bool has(int piece);                                           // a model may come without sleeves, and with its hips as a part of the torso
Rgb color(int player);                                         // linear light
UObject* comp(UObject* actor, const char* cls, UObject* parent, const FVector& at = {}, const FRotator& rot = {}, const FVector& scale = {1, 1, 1});     // a new component without collision
UObject* material(UObject* actor, int player);                 // null = the game's material or a picture is missing
UObject* piece(UObject* actor, UObject* parent, int i, UObject* material);
UObject* copyOf(UObject* actor, UObject* material); void paint(UObject* material, const char* param, const Rgb& c);      // a copy of one of the game's materials, to be given other colours
std::string debug();
}
