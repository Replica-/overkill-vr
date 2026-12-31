// Turns controller state into what the game gets and what is drawn in the player's hands.
#pragma once
#include "controls.h"
#include "weapons.h"

void HandsStart();
// raw: buttons this frame; immersive: the player is in the world, not at a cinema screen
void HandsUpdate(const VrFrame &frame, const RawButtons &raw, bool immersive, VrButtons *out);
bool HandsWantRecentre();                 // true once per request
int HandsItems(WeaponItem *items);        // models to draw, at most kMaxItems
