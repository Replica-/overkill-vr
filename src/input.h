// Controller -> the game's own mouse input (input.cpp).
#pragma once
#include "vr.h"

const char *OutDir();

void InputPointer(float *x, float *y);  // where the game was told the pointer is, 0..1
void InputStart(HWND window);  // hooks the cursor and DirectInput calls of the game
void InputClick(float x, float y);       // press there once, instead of what the hands do
void InputPollTest();          // reads <out>\input.txt, used by automated tests

// a, b: x and y scale of the game's projection. immersive: aim through the game camera;
// otherwise aim at the cinema screen.
void InputFrame(const VrFrame &frame, const Pose &shift, const VrButtons &buttons, float a, float b, bool immersive);

// The cinema screen: centred straight ahead of the origin.
const float kCinemaDistance = 3.0f, kCinemaHalfWidth = 2.0f;
