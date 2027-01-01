#include "hands.h"
#include "effects.h"
#include "game.h"
#include "menu.h"
#include "record.h"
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
    HMODULE self = nullptr;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       (LPCSTR)&HandsStart, &self);
    GetModuleFileNameA(self, g_folder, sizeof g_folder);
    if (char *slash = strrchr(g_folder, '\\')) slash[1] = 0;
}

static void Sound(const char *name)
{
    Log("sound %s at %.3f\n", name, RecordSeconds());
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

static WeaponItem *Add(int model, int part, const Pose &pose, float back = 0)
{
    static WeaponItem spare;
    WeaponItem *i = g_itemCount < kMaxItems ? &g_items[g_itemCount++] : &spare;
    *i = { model, part, pose };
    i->back = back;
    return i;
}

static Pose g_ray;
static bool g_haveRay;

bool GunRay(Pose *ray)
{
    *ray = g_ray;
    return g_haveRay;
}

// Laser or crosshair where the barrel points.
static void AddPointer(const Pose &eye)
{
    if (g_settings.crosshair != CROSS_TARGET && g_settings.crosshair != CROSS_LASER) return;
    float reach = AimDistance();
    bool hit = reach > 0;
    if (!hit) reach = 50;
    Vec3 at = g_ray.p + Rotate(g_ray.q, { 0, 0, -reach });
    float away = Length(at - eye.p);
    if (g_settings.crosshair == CROSS_LASER) {
        WeaponItem *beam = Add(MODEL_POINTER, PART_SLIDE, g_ray);
        beam->scale = { 0.0024f, 0.0024f, reach };
        beam->fade = 0.75f;
        if (!hit) return;
    }
    float s = away * (g_settings.crosshair == CROSS_LASER ? 0.006f : 0.022f);
    WeaponItem *mark = Add(MODEL_POINTER, g_settings.crosshair == CROSS_LASER ? PART_MAGAZINE : PART_BODY, { eye.q, at });
    mark->scale = { s, s, s };
    mark->cover = 1;
    mark->fade = 0.9f;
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

static void Handle(unsigned ev, int gunHand, const GameGun &gun, int rounds)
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
    if (ev & EV_HOME) {
        Sound("slam");
        Buzz(gunHand, 0.7f, 0.04f);
    }
    if (ev & EV_READY) GameSetAmmo(rounds);
}

void HandsUpdate(const VrFrame &frame, const RawButtons &all, bool immersive, VrButtons *out)
{
    float dt = Seconds();
    // What was held while the menu was open counts again once it has been let go: closing it is not a shot.
    static RawButtons held0;
    for (int i = 0; i < 2; i++)
        for (int b = 0; b < B_COUNT; b++) held0.down[i][b] = all.down[i][b] && (held0.down[i][b] || MenuIsOpen());
    RawButtons raw = Newly(all, held0);
    int h = GunHand(all), other = !h;
    VrButtons was = *out;
    *out = {};
    out->hand = h;
    g_itemCount = 0;
    g_haveRay = false;
    GameGun gun = GameHeld();
    static const int shown = IniInt("weapon", -1);  // tests: always this model
    if (shown >= 0) gun.model = shown;

    // The menu can always be reached by holding both thumbsticks in, whatever the buttons are set to.
    static float both;
    both = all.down[0][B_STICK] && all.down[1][B_STICK] ? both + dt : 0;
    static bool menuBefore;
    bool menu = Pressed(raw, ACT_MENU, h) || both > 1;
    // The first time of all it opens by itself, once the player is there.
    static const bool greet = SettingsNew() && (IniInt("vr", 1) == 1 || IniInt("welcome", 0));
    static bool welcomed;
    static float present;
    if (greet && !welcomed && frame.hand[h] && XrWorn()) present += dt;
    if (((menu && !menuBefore) || (present > 2.5f && !welcomed)) && !MenuIsOpen()) {
        MenuOpen(frame.eye[0]);
        g_paused = immersive && gun.model >= 0 && !GamePaused();
        welcomed = true;
        if (g_paused) g_escape = 12;
        Log("menu opened\n");
    }
    menuBefore = menu;
    if (MenuIsOpen()) {
        static int pointer = -1;  // the hand that pulls the trigger points
        static bool pulled[2];
        if (pointer < 0) pointer = h;
        for (int i = 0; i < 2; i++) {
            if (all.down[i][B_TRIGGER] && !pulled[i]) pointer = i;
            pulled[i] = all.down[i][B_TRIGGER];
        }
        if (!frame.hand[pointer]) pointer = !pointer;
        MenuResult r = MenuUpdate(frame.aim[pointer], all, h);
        if (r == MENU_RECENTRE) g_recentre = true;
        if (r != MENU_NOTHING) {
            if (g_paused) g_escape = 12;  // go on playing
            Log("menu closed\n");
        }
    }
    bool physical = g_settings.reload == RELOAD_HANDS && gun.model >= 0 && gun.capacity > 0 &&
                    WeaponClip(gun.model).travel > 0;
    GameHoldReload(physical);
    if (!MenuIsOpen()) {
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
    }
    // The game says when the gun really went off: a round is gone.
    static void *gunBefore;
    static int ammoBefore;
    bool fired = gun.model >= 0 && gun.id == gunBefore && gun.ammo < ammoBefore && !gun.reloading &&
                 (gun.ammo > 0 || ammoBefore <= 2);  // reloading empties it as well
    if (gun.model >= 0 && gun.capacity <= 0) {  // the minigun counts no rounds: it fires while the trigger is held
        static float wait;
        wait = out->fire ? wait - dt : 0;
        fired = out->fire && wait <= 0 && immersive && !GamePaused();
        if (fired) wait += 0.07f;
    }
    gunBefore = gun.id;
    ammoBefore = gun.ammo;
    if (fired) Buzz(h, 0.8f, 0.06f);

    if (!immersive || gun.model < 0 || !frame.hand[h]) return;
    // The gun sits in the palm and points where the controller points.
    Pose held = { frame.aim[h].q, frame.grip[h].p };
    const Shot &action = WeaponAction(gun.model);
    GunMotion moved = EffectsUpdate(gun, held, fired, dt);
    if (fired) Log("shot, %d left\n", gun.ammo);
    const Clip &c = WeaponClip(gun.model);
    // An empty gun with a magazine stays open.
    const bool tube = gun.model == MODEL_PUMP || gun.model == MODEL_AUTO_SHOTGUN;
    bool open = gun.ammo <= 0 && gun.capacity > 0 && c.travel > 0 && gun.model != MODEL_PUMP;
    g_ray = { held.q, held.p + Rotate(held.q, action.muzzle) };
    g_haveRay = true;
    if (!MenuIsOpen()) AddPointer({ frame.eye[0].q, (frame.eye[0].p + frame.eye[1].p) * 0.5f });
    g_itemCount += EffectsItems(g_items + g_itemCount, kMaxItems - g_itemCount - 8);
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
        Add(gun.model, PART_SLIDE, held, open && action.slide > 0 ? c.travel : moved.slide);
        Add(gun.model, PART_BOLT, held, open ? action.travel : moved.bolt);
        return;
    }
    // While there is something to grab the free hand's trigger does it too, and throws no grenade.
    ReloadInput in = { held, frame.grip[other], frame.hand[other], false, out->reload,
                       (frame.eye[0].p + frame.eye[1].p) * 0.5f + Vec3{ 0, -0.62f + g_settings.waist * 0.01f, 0 },
                       gun.ammo, dt, tube ? gun.model != MODEL_PUMP : action.slide > 0, gun.capacity };
    static bool grabBefore, triggerGrabs;
    bool trigger = raw.down[other][B_TRIGGER];
    if (!trigger) triggerGrabs = false;
    else if (!r.magIn || r.carrying || open || Reload::AtBelt(in) || r.AtSlide(c, in)) triggerGrabs = true;
    if (triggerGrabs && g_settings.bind[ACT_GRENADE] == B_COUNT + B_TRIGGER) out->grenade = false;
    bool grab = Pressed(raw, ACT_GRAB, h) || triggerGrabs;
    in.grab = grab;
    unsigned happened = tube ? r.StepTube(c, in) : r.Step(c, in);
    if (grab && !grabBefore && !r.carrying && !r.slideHeld) {
        Vec3 d = in.hand.p - in.waist;
        Log("grabbed nothing: %.2f m above the belt, %.2f m from the body, clip %s\n", d.y, sqrtf(d.x * d.x + d.z * d.z),
            r.magIn ? "in" : "out");
    }
    grabBefore = grab;
    Handle(happened, h, gun, tube ? r.rounds : gun.capacity);
    ammoBefore = GameHeld().ammo;  // rounds taken out by hand were not fired
    Add(gun.model, PART_BODY, held);
    Add(gun.model, PART_SLIDE, held, fmaxf(r.slide, moved.slide));
    float pull = r.slide / c.travel;
    Add(gun.model, PART_BOLT, held, fmaxf(action.travel * (open && !r.closing && !r.slideHeld ? 1 : pull), moved.bolt));
    if (r.magIn && !tube) Add(gun.model, PART_MAGAZINE, held);
    if (r.carrying) Add(gun.model, PART_MAGAZINE, r.mag);
    if (r.falling) Add(gun.model, PART_MAGAZINE, r.fall);
    if (in.tracked) {
        // The glove closes on what it has got hold of: over the slide, or round the magazine as it goes in.
        static float onto;
        static Pose last;
        Pose hand = in.hand;
        auto inHand = [&](const Pose &p) { return tube ? Reload::ShellInHand(c, p) : Reload::InHand(c, p); };
        if (r.slideHeld && tube) {  // from below: palm up, the arm coming from the side and behind
            Quat under = Mul({ 0, other ? -0.3007f : 0.3007f, 0, 0.9537f }, { 0, 0, other ? -0.70711f : 0.70711f, 0.70711f });
            last = Compose(held, { under, c.slide + Vec3{ 0, 0, r.slide } });
        } else if (r.slideHeld) {
            // From above, knuckles across, thumb towards the player, the wrist 35 degrees back.
            Quat over = Mul({ 0, other ? -0.3007f : 0.3007f, 0, 0.9537f }, { 0.70711f, other ? 0.70711f : -0.70711f, 0, 0 });
            last = Compose(held, { over, c.slide + Vec3{ 0, 0, r.slide } });
        } else if (r.guiding) {
            last = Compose(r.mag, Inverse(inHand({ { 0, 0, 0, 1 }, {} })));
        }
        onto = r.slideHeld || r.guiding ? fminf(onto + dt / 0.08f, 1) : fmaxf(onto - dt / 0.12f, 0);
        if (onto > 0) {
            float s = hand.q.x * last.q.x + hand.q.y * last.q.y + hand.q.z * last.q.z + hand.q.w * last.q.w < 0 ? -onto : onto;
            float k = 1 - onto;
            Quat q = { hand.q.x * k + last.q.x * s, hand.q.y * k + last.q.y * s, hand.q.z * k + last.q.z * s,
                       hand.q.w * k + last.q.w * s };
            float n = 1 / sqrtf(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w + 1e-9f);
            hand = { { q.x * n, q.y * n, q.z * n, q.w * n }, hand.p * k + last.p * onto };
        }
        Add(other ? MODEL_GLOVE_RIGHT : MODEL_GLOVE_LEFT, PART_BODY, hand);
        if (!r.carrying) {  // where the next magazine hangs
            Vec3 f = Rotate(frame.eye[0].q, { 0, 0, -1 });
            float turn = atan2f(-f.x, -f.z) / 2;
            Quat q = { 0, sinf(turn), 0, cosf(turn) };
            Pose belt = { q, in.waist + Rotate(q, { other ? 0.2f : -0.2f, 0, -0.16f }) };
            Add(gun.model, PART_MAGAZINE, inHand(Compose(belt, { { 0.70711f, 0, 0, 0.70711f }, {} })));
        }
    }
}
