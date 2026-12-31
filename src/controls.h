// What the player can change in the VR menu: reload mode, gun hand, and which button does what.
#pragma once
#include "vr.h"

enum Button {
    B_TRIGGER, B_GRIP, B_A, B_B, B_STICK_UP, B_STICK_DOWN, B_STICK_LEFT, B_STICK_RIGHT, B_STICK, B_PAD, B_COUNT
};

struct RawButtons {
    bool down[2][B_COUNT];  // left, right controller
};

enum Action {
    ACT_FIRE, ACT_RELOAD, ACT_GRAB, ACT_CHANGE, ACT_GRENADE, ACT_PAUSE, ACT_SKIP, ACT_RECENTRE, ACT_MENU, ACT_COUNT
};
extern const char *const kActionNames[ACT_COUNT];

enum { RELOAD_POINT, RELOAD_HANDS };  // shown as Arcade, Realistic
enum { CROSS_GAME, CROSS_TARGET, CROSS_LASER, CROSS_OFF };
enum { HAND_LEFT, HAND_RIGHT, HAND_EITHER };

// A binding is side * B_COUNT + button; side 0 is the hand with the gun, 1 the free hand.
struct Settings {
    int reload, gunHand;
    int waist;      // belt height, centimetres above the usual
    int vibration;
    int crosshair, flash;
    int lines;      // of the menus and the in-game display: 1080 or 1440; read once, at the start
    int distance;   // of the in-game display, metres
    int steady;     // the camera neither shakes nor bounces
    int bind[ACT_COUNT];
};
extern Settings g_settings;

bool SettingsNew();  // the player has never chosen anything
void SettingsLoad();
void SettingsSave();
void SettingsDefaultButtons();
void SettingsBind(int action, int binding);  // an action that had this button gets the old one in exchange
void BindingName(int binding, char *text, size_t size);

int GunHand(const RawButtons &raw);  // follows the hand that fires, if the player wants that
bool Pressed(const RawButtons &raw, int action, int gunHand);
RawButtons Newly(const RawButtons &raw, const RawButtons &before);  // down in raw and not in before
