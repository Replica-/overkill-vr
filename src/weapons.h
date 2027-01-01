// Draws the held weapon into a finished eye image (Direct3D 11).
#pragma once
#include "vr.h"
#include <d3d11.h>

#include "reload.h"

const int kWeaponCount = 9, kModelCount = 14, kMaxItems = 48;
enum { MODEL_REVOLVER = 2, MODEL_PUMP, MODEL_AUTO_SHOTGUN, MODEL_MACHINE_PISTOL };
enum { MODEL_GLOVE_LEFT = kWeaponCount, MODEL_GLOVE_RIGHT, MODEL_CASINGS, MODEL_FLASH, MODEL_POINTER };
enum { PART_BODY, PART_MAGAZINE, PART_SLIDE, PART_BOLT, PART_COUNT };

struct WeaponItem {
    int model, part;
    Pose pose;
    Vec3 scale = { 1, 1, 1 };
    float fade = 1;      // brightness of things that glow
    float cover = 0;     // how much a glowing thing hides what is behind it: 0 light, 1 paint
    float back = 0;      // moved back by this much inside its gun, which hides what leaves the opening
    bool light = false;  // shines on the other models
};

// What a shot does, model space.
struct Shot {
    Vec3 muzzle, eject;  // where the flash and the empty cases come from
    float travel;        // how far the bolt goes back
    float slide;         // 1: the slide goes with it
};

const Clip &WeaponClip(int model);  // how its magazine and slide move
const Shot &WeaponAction(int model);

bool WeaponsStart(ID3D11Device *device, ID3D11DeviceContext *context, UINT width, UINT height);

// scene: the finished eye image; the weapon is lit by and mirrors a blurred copy of it.
void WeaponsDraw(ID3D11Texture2D *scene, ID3D11RenderTargetView *target, const Pose &eye, const Fov &fov,
                 const WeaponItem *items, int count);
