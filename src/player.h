// Test runs only: a player for the films. Aims at the nearest character, shoots, and reloads the way that is chosen.
#pragma once
#include "controls.h"
#include <vector>

extern std::vector<Vec3> g_characters;  // about the chest of everybody in view, metres from the player (proxy.cpp)
void PlayerMove(VrFrame *frame, RawButtons *raw, float dt);
