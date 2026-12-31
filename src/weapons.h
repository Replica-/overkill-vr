// Draws the held weapon into a finished eye image (Direct3D 11).
#pragma once
#include "vr.h"
#include <d3d11.h>

#include "reload.h"

const int kWeaponCount = 9, kModelCount = 11, kMaxItems = 8;
enum { MODEL_GLOVE_LEFT = kWeaponCount, MODEL_GLOVE_RIGHT };
enum { PART_BODY, PART_MAGAZINE, PART_SLIDE, PART_COUNT };

struct WeaponItem {
    int model, part;
    Pose pose;
};

const Clip &WeaponClip(int model);  // how its magazine and slide move

bool WeaponsStart(ID3D11Device *device, ID3D11DeviceContext *context, UINT width, UINT height);

// scene: the finished eye image; the weapon is lit by and mirrors a blurred copy of it.
void WeaponsDraw(ID3D11Texture2D *scene, ID3D11RenderTargetView *target, const Pose &eye, const Fov &fov,
                 const WeaponItem *items, int count);
