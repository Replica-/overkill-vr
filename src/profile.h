// Measurements for development (profile=1): who sleeps, and what textures cost.
#pragma once
#include <d3d9.h>

void ProfileStart();
void ProfileSamples();  // profile_sample=1: from now on, where the calling thread spends its time
void ProfileCreate(double ms, IDirect3DTexture9 *texture);
void ProfileObjects(const char *file);  // writes every live player and weapon object of the game
void ProfileData(const char *file);     // the game's global variables, 0x966000 to 0x9F2000
void ProfileReport();  // one block per 120 frames
