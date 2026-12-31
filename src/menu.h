// The options panel that floats in front of the player.
#pragma once
#include "controls.h"

const int kMenuW = 1024, kMenuH = 960;
const float kMenuHalfWidth = 0.62f, kMenuHalfHeight = kMenuHalfWidth * kMenuH / kMenuW;

const int kHintW = 1024, kHintH = 64;      // the line under the cinema screen

enum MenuResult { MENU_NOTHING, MENU_CLOSE, MENU_RECENTRE };

void MenuOpen(const Pose &head);
bool MenuIsOpen();
const Pose &MenuPose();                    // centre of the panel, facing the player
// aim: ray of the pointing hand; gunHand: whose trigger clicks
MenuResult MenuUpdate(const Pose &aim, const RawButtons &raw, int gunHand);
const DWORD *MenuPixels();                 // BGRA, kMenuW x kMenuH
const int kLoadW = 1024, kLoadH = 256;     // shown until the game has a picture
const DWORD *LoadingPixels();              // BGRA, kLoadW x kLoadH
const DWORD *HintPixels();                 // BGRA, kHintW x kHintH: how to get here
