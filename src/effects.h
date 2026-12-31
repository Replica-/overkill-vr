// What a shot does to the gun in the hand: moving slide, flying cases, muzzle flash.
#pragma once
#include "game.h"
#include "weapons.h"

struct GunMotion {
    float slide, bolt;  // how far back, metres
};
// held: pose of the gun; shot: it went off this frame
GunMotion EffectsUpdate(const GameGun &gun, const Pose &held, bool shot, float dt);
int EffectsItems(WeaponItem *items, int room);  // cases in the air and the flash
