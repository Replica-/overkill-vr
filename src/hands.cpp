#include "hands.h"
#include "game.h"
#include "menu.h"
#include "reload.h"
#include <mmsystem.h>
#include <stdio.h>
#include <string.h>

static Reload g_reload[kWeaponCount];   // every gun remembers whether its magazine is in
static WeaponItem g_items[kMaxItems];
static int g_itemCount;
static bool g_recentre, g_paused;       // paused: by opening the menu
static int g_escape;                    // frames the pause key is still held
static char g_folder[MAX_PATH];

void HandsStart()
{
    SettingsLoad();
    HMODULE self = nullptr;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       (LPCSTR)&HandsStart, &self);
    GetModuleFileNameA(self, g_folder, sizeof g_folder);
    if (char *slash = strrchr(g_folder, '\\')) slash[1] = 0;
}

static void Sound(const char *name)
{
    Log("sound %s\n", name);
    static const bool silent = IniInt("headless", 0) != 0;
    char path[MAX_PATH + 40];
    snprintf(path, sizeof path, "%soverkill_vr\\%s.wav", g_folder, name);
    if (!silent) PlaySoundA(path, nullptr, SND_FILENAME | SND_ASYNC | SND_NODEFAULT);
}

static void Buzz(int hand, float strength, float seconds)
{
    if (g_settings.vibration) XrHaptic(hand, strength, seconds);
}

static float Seconds()
{
    static LARGE_INTEGER freq, last;
    if (!freq.QuadPart) QueryPerformanceFrequency(&freq);
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    float dt = last.QuadPart ? (float)(now.QuadPart - last.QuadPart) / freq.QuadPart : 0;
    last = now;
    return fminf(dt, 0.05f);
}

static void Add(int model, int part, const Pose &pose)
{
    if (g_itemCount < kMaxItems) g_items[g_itemCount++] = { model, part, pose };
}

int HandsItems(WeaponItem *items)
{
    memcpy(items, g_items, g_itemCount * sizeof *items);
    return g_itemCount;
}

bool HandsWantRecentre()
{
    bool r = g_recentre;
    g_recentre = false;
    return r;
}

static void Handle(unsigned ev, int gunHand, const GameGun &gun)
{
    if (ev & EV_EJECT) {
        GameSetAmmo(gun.ammo > 0 ? 1 : 0);
        Sound("eject");
        Buzz(gunHand, 0.5f, 0.05f);
    }
    if (ev & EV_TAKE) {
        Sound("take");
        Buzz(!gunHand, 0.4f, 0.04f);
    }
    if (ev & EV_SEAT) {
        Sound("insert");
        Buzz(gunHand, 0.9f, 0.06f);
        Buzz(!gunHand, 0.9f, 0.06f);
    }
    if (ev & EV_SLIDE) Buzz(!gunHand, 0.3f, 0.03f);
    if (ev & EV_RACK) {
        Sound("rack");
        Buzz(!gunHand, 0.8f, 0.05f);
    }
    if (ev & EV_READY) GameSetAmmo(gun.capacity);
}

void HandsUpdate(const VrFrame &frame, const RawButtons &raw, bool immersive, VrButtons *out)
{
    float dt = Seconds();
    int h = GunHand(raw), other = !h;
    VrButtons was = *out;
    *out = {};
    out->hand = h;
    g_itemCount = 0;
    GameGun gun = GameHeld();
    static const int shown = IniInt("weapon", -1);  // tests: always this model
    if (shown >= 0) gun.model = shown;

    // The menu can always be reached by holding both thumbsticks in, whatever the buttons are set to.
    static float both;
    both = raw.down[0][B_STICK] && raw.down[1][B_STICK] ? both + dt : 0;
    static bool menuBefore;
    bool menu = Pressed(raw, ACT_MENU, h) || both > 1;
    if (menu && !menuBefore && !MenuIsOpen()) {
        MenuOpen(frame.eye[0]);
        g_paused = immersive && gun.model >= 0 && !GamePaused();
        if (g_paused) g_escape = 12;
        Log("menu opened\n");
    }
    menuBefore = menu;
    if (MenuIsOpen()) {
        int pointer = frame.hand[h] ? h : other;
        MenuResult r = MenuUpdate(frame.aim[pointer], raw, pointer);
        if (r == MENU_RECENTRE) g_recentre = true;
        if (r != MENU_NOTHING) {
            if (g_paused) g_escape = 12;  // go on playing
            Log("menu closed\n");
        }
    }
    static bool settle;  // the click that closed the menu is not a shot
    bool any = false;
    for (auto &side : raw.down)
        for (bool b : side) any |= b;
    if (MenuIsOpen()) settle = true;
    else if (!any) settle = false;

    bool physical = g_settings.reload == RELOAD_HANDS && gun.model >= 0 && gun.capacity > 0 &&
                    WeaponClip(gun.model).travel > 0;
    GameHoldReload(physical);
    if (!settle) {
        out->fire = frame.hand[h] && Pressed(raw, ACT_FIRE, h);
        out->reload = Pressed(raw, ACT_RELOAD, h);
        out->grenade = Pressed(raw, ACT_GRENADE, h);
        out->change = Pressed(raw, ACT_CHANGE, h);
        out->menu = Pressed(raw, ACT_PAUSE, h);
        out->skip = Pressed(raw, ACT_SKIP, h);
        static float hold;
        float held = Pressed(raw, ACT_RECENTRE, h) ? hold + dt : 0;
        if (held > 0.6f && hold <= 0.6f) g_recentre = true;
        hold = held;
    }
    out->manual = physical;
    if (g_escape > 0) {
        g_escape--;
        out->menu = g_escape > 4;
    }
    bool shot = out->fire && !was.fire;
    if (shot && physical && gun.ammo <= 0) {
        Sound("dry");
        Buzz(h, 0.3f, 0.02f);
    } else if (shot) {
        Buzz(h, 0.8f, 0.06f);
    }

    if (!immersive || gun.model < 0 || !frame.hand[h]) return;
    // The gun sits in the palm and points where the controller points.
    Pose held = { frame.aim[h].q, frame.grip[h].p };
    Reload &r = g_reload[gun.model];
    static void *weapon[kWeaponCount];
    if (weapon[gun.model] != gun.id) {  // a new level hands out new guns
        weapon[gun.model] = gun.id;
        r = Reload();
    }
    if (!physical) {
        r = Reload();
        Add(gun.model, PART_BODY, held);
        Add(gun.model, PART_MAGAZINE, held);
        Add(gun.model, PART_SLIDE, held);
        return;
    }
    const Clip &c = WeaponClip(gun.model);
    ReloadInput in = { held, frame.grip[other], frame.hand[other], !settle && Pressed(raw, ACT_GRAB, h), out->reload,
                       (frame.eye[0].p + frame.eye[1].p) * 0.5f + Vec3{ 0, -0.62f + g_settings.waist * 0.01f, 0 },
                       gun.ammo, dt };
    Handle(r.Step(c, in), h, gun);
    Add(gun.model, PART_BODY, held);
    Add(gun.model, PART_SLIDE, Compose(held, { { 0, 0, 0, 1 }, { 0, 0, r.slide } }));
    if (r.magIn) Add(gun.model, PART_MAGAZINE, held);
    if (r.carrying) Add(gun.model, PART_MAGAZINE, r.mag);
    if (r.falling) Add(gun.model, PART_MAGAZINE, r.fall);
    if (in.tracked) {
        Add(other ? MODEL_GLOVE_RIGHT : MODEL_GLOVE_LEFT, PART_BODY, in.hand);
        if (!r.magIn && !r.carrying) {  // where the next magazine hangs
            Vec3 f = Rotate(frame.eye[0].q, { 0, 0, -1 });
            float turn = atan2f(-f.x, -f.z) / 2;
            Quat q = { 0, sinf(turn), 0, cosf(turn) };
            Pose belt = { q, in.waist + Rotate(q, { other ? 0.2f : -0.2f, 0, -0.16f }) };
            Add(gun.model, PART_MAGAZINE, Reload::InHand(c, Compose(belt, { { 0.70711f, 0, 0, 0.70711f }, {} })));
        }
    }
}
