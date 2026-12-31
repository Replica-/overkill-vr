// The options panel that floats in front of the player.
#pragma once
#include "controls.h"

const int kMenuW = 1024, kMenuH = 960;
const float kMenuHalfWidth = 0.62f, kMenuHalfHeight = kMenuHalfWidth * kMenuH / kMenuW;

enum MenuResult { MENU_NOTHING, MENU_CLOSE, MENU_RECENTRE };

void MenuOpen(const Pose &head);
bool MenuIsOpen();
const Pose &MenuPose();                    // centre of the panel, facing the player
// aim: ray of the pointing hand; gunHand: whose trigger clicks
MenuResult MenuUpdate(const Pose &aim, const RawButtons &raw, int gunHand);
const DWORD *MenuPixels();                 // BGRA, kMenuW x kMenuH
