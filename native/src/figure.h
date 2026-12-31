// The model of the other players: up to 13 pieces and their textures from the folder "crew" (made by figure/pack.py). Most are stiff. Sleeves and trouser legs that go on below the elbow or knee bend with the limb, and their
// tops are sewn to chest and hips; the hood lies between chest and head, the waist of the shirt between chest and hips: every corner there follows both sides, as much as the model says (its "follow").
#pragma once
#include "session.h"

namespace coop::figure {
enum Piece : u8 { FP_Torso, FP_Head, FP_ThighL, FP_ThighR, FP_ShinL, FP_ShinR, FP_FootL, FP_FootR, FP_SleeveL, FP_SleeveR, FP_Hips, FP_Hood, FP_Waist, FP_COUNT };
struct Rgb { float r = 1, g = 1, b = 1, a = 1; };
bool ready();                                                  // the files are read; tries once by itself
bool load(const std::string& dir, std::string& err);           // another folder (development)
const FVector& joint(int piece);                               // where the piece turns, from the feet: x forward, y right, z up
bool has(int piece);                                           // a model may come without sleeves, and with its hips as a part of the torso
Rgb color(int player);                                         // linear light
UObject* comp(UObject* actor, const char* cls, UObject* parent, const FVector& at = {}, const FRotator& rot = {}, const FVector& scale = {1, 1, 1});     // a new component without collision
UObject* material(UObject* actor, int player);                 // null = the game's material or a picture is missing
void settled();                                                // after a figure was taken away: waits until nothing is drawn with its material any more
UObject* piece(UObject* actor, UObject* parent, int i, UObject* material, int half = 0);      // half 1: the lower half of a limb that bends; it has its own origin at the elbow or knee
bool soft(int piece);                                          // a sleeve or trouser leg that bends. It is modelled on a limb that hangs straight down
double half(int piece);                                        // its length down to the elbow or knee
bool wide(int piece, double angle);                            // the bend is so sharp that the cloth moves far away from the joint too
bool sewn(int piece);                                          // the top of the limb follows the body
enum { Joint = 1, Rest = 2, Top = 4 };                         // the parts of a limb that are sent on their own: around the elbow or knee, everything else, what is sewn to the body
void bend(UObject* upper, UObject* lower, int i, double angle, double roll, double twist, const FQuat& body, int parts);      // degrees: the elbow or knee; where it bends to, seen from the upper half (0 = an elbow forwards, a knee backwards); the cuff against the elbow. body: how chest or hips are turned against the upper half
void nod(UObject* piece, int i, const FQuat& turn);            // hood: how the chest is turned against the head; waist: the hips against the chest
UObject* copyOf(UObject* actor, UObject* material); void paint(UObject* material, const char* param, const Rgb& c);      // a copy of one of the game's materials, to be given other colours
struct Cost { double told; size_t corners; }; Cost cost();      // since the last question: time the engine took to accept moved corners, and how many
std::string debug(); std::string speed();
}
