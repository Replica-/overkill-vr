// What is known about the game's own memory (HOTD_NG.exe, the Steam version).
#pragma once
#include <windows.h>

bool GameKnown();         // false: another version of the exe; nothing below does anything
SIZE GameSize();          // the resolution it thinks in; 0 when unknown
void GameStayAwake();     // no pause when another window (the VR dashboard) has the focus
struct GameGun {
    int model;            // index into kWeaponFiles, -1 none or unknown
    int ammo, capacity;   // rounds left, size of a magazine
    bool reloading;
    void *id;             // changes when the game makes a new one
};
GameGun GameHeld();       // what player 1 holds
void GameSetAmmo(int rounds);
void GameHoldReload(bool hold);  // true: the game may not reload player 1's gun, the hands do it
bool GamePaused();
// Scenery to draw: half angles sideways and up or down, radians; 0: as the game's own camera sees it
void GameLookWide(float side, float up);
// Off: the game's camera no longer shakes when the player is hit, sways or bobs with each step.
void GameCameraShake(bool on);
bool GameCamera(float *matrices);  // 48 numbers: what the engine draws with at the moment
void GameLoadout(int first, int second);  // weapons at the start of a level (index in the game's list, -1 none)
void GameJoin();          // gives player 1 the mouse when a level was started without the menus
void GameFreeRunning();   // no 60 fps limiter: the headset sets the pace
