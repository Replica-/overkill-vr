#include "controls.h"
#include "input.h"
#include <stdio.h>
#include <string.h>

const char *const kActionNames[ACT_COUNT] = {
    "Fire", "Reload / drop magazine", "Grab (magazine, slide)", "Change weapon", "Grenade",
    "Pause / back", "Skip scene", "Recentre view (hold)", "This menu",
};
static const char *const kActionKeys[ACT_COUNT] = { "fire", "reload", "grab", "change", "grenade", "pause", "skip", "recentre", "menu" };
static const char *const kButtonNames[B_COUNT] = { "trigger", "grip", "A", "B", "stick up", "stick down", "stick left",
                                                   "stick right", "stick press", "trackpad" };
static const int kFree = B_COUNT;  // added to a button: on the free hand
static const int kDefaults[ACT_COUNT] = { B_TRIGGER, B_A, kFree + B_GRIP, B_STICK_UP, kFree + B_TRIGGER, B_B,
                                          kFree + B_A, kFree + B_STICK, kFree + B_B };

Settings g_settings = { RELOAD_POINT, HAND_RIGHT, 0, 1, CROSS_GAME, 1, 1080, 6, 1 };

static const char *File()
{
    static char path[MAX_PATH];
    if (path[0]) return path;
    if (IniInt("vr", 1) == 2) {  // tests must not touch the player's own settings
        snprintf(path, sizeof path, "%s\\controls.ini", OutDir());
        return path;
    }
    HMODULE self = nullptr;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)&File,
                       &self);
    GetModuleFileNameA(self, path, sizeof path);
    char *slash = strrchr(path, '\\');
    snprintf(slash + 1, path + sizeof path - slash - 1, "overkill_vr\\controls.ini");
    return path;
}

void SettingsDefaultButtons() { memcpy(g_settings.bind, kDefaults, sizeof kDefaults); }

static int Read(const char *section, const char *key, int fallback, int low, int high)
{
    int v = (int)GetPrivateProfileIntA(section, key, fallback, File());
    return v < low || v > high ? fallback : v;
}

static void Write(const char *section, const char *key, int value)
{
    char text[16];
    snprintf(text, sizeof text, "%d", value);
    if (!WritePrivateProfileStringA(section, key, text, File())) Log("cannot save %s (%lu)\n", File(), GetLastError());
}

bool SettingsNew() { return GetFileAttributesA(File()) == INVALID_FILE_ATTRIBUTES; }

void SettingsLoad()
{
    Settings &s = g_settings;
    s.reload = Read("options", "reload", IniInt("reload", RELOAD_POINT), 0, 1);
    s.gunHand = Read("options", "gun_hand", HAND_RIGHT, 0, 2);
    s.waist = Read("options", "waist", 0, -40, 40);
    s.vibration = Read("options", "vibration", 1, 0, 1);
    s.crosshair = Read("options", "crosshair", IniInt("crosshair", CROSS_GAME), 0, 3);
    s.flash = Read("options", "flash", 1, 0, 1);
    s.lines = Read("options", "screen_height", IniInt("screen_height", 1080), 720, 2160);
    s.distance = Read("options", "hud_distance", (int)IniFloat("hud_distance", 6), 1, 30);
    s.steady = Read("options", "steady_camera", IniInt("steady_camera", 1), 0, 1);
    SettingsDefaultButtons();
    bool used[2 * B_COUNT] = {}, clash = false;
    for (int i = 0; i < ACT_COUNT; i++) {
        s.bind[i] = Read("buttons", kActionKeys[i], kDefaults[i], 0, 2 * B_COUNT - 1);
        clash |= used[s.bind[i]];
        used[s.bind[i]] = true;
    }
    if (clash) {
        Log("two actions share a button in %s: using the usual buttons\n", File());
        SettingsDefaultButtons();
    }
}

void SettingsSave()
{
    const Settings &s = g_settings;
    Write("options", "reload", s.reload);
    Write("options", "gun_hand", s.gunHand);
    Write("options", "waist", s.waist);
    Write("options", "vibration", s.vibration);
    Write("options", "crosshair", s.crosshair);
    Write("options", "flash", s.flash);
    Write("options", "screen_height", s.lines);
    Write("options", "hud_distance", s.distance);
    Write("options", "steady_camera", s.steady);
    for (int i = 0; i < ACT_COUNT; i++) Write("buttons", kActionKeys[i], s.bind[i]);
}

void SettingsBind(int action, int binding)
{
    for (int i = 0; i < ACT_COUNT; i++)
        if (g_settings.bind[i] == binding) g_settings.bind[i] = g_settings.bind[action];
    g_settings.bind[action] = binding;
}

void BindingName(int binding, char *text, size_t size)
{
    snprintf(text, size, "%s, %s", binding >= B_COUNT ? "Free hand" : "Gun hand", kButtonNames[binding % B_COUNT]);
}

int GunHand(const RawButtons &raw)
{
    static int hand = 1;
    if (g_settings.gunHand != HAND_EITHER) return hand = g_settings.gunHand;
    int b = g_settings.bind[ACT_FIRE] % B_COUNT;
    if (raw.down[!hand][b] && !raw.down[hand][b]) hand = !hand;
    return hand;
}

RawButtons Newly(const RawButtons &raw, const RawButtons &before)
{
    RawButtons r;
    for (int h = 0; h < 2; h++)
        for (int b = 0; b < B_COUNT; b++) r.down[h][b] = raw.down[h][b] && !before.down[h][b];
    return r;
}

bool Pressed(const RawButtons &raw, int action, int gunHand)
{
    int b = g_settings.bind[action];
    return raw.down[b >= B_COUNT ? !gunHand : gunHand][b % B_COUNT];
}
