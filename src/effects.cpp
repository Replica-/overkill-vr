#include "effects.h"
#include "controls.h"
#include <stdlib.h>

struct Case {
    float life;       // seconds left
    int part;
    float size;
    Pose pose;
    Vec3 speed, spin;  // metres and radians a second
};
static Case g_cases[24];
static int g_next;
static float g_since = 100;       // seconds since the last shot
static bool g_ejected = true;     // the case of the last shot is out
static int g_shape;               // of the flash
static float g_roll, g_size;
static WeaponItem g_flash;
static bool g_burning;

static float Rnd(float low, float high) { return low + (high - low) * rand() / RAND_MAX; }

// Size of the flash and of the case for every weapon; part of casings.owm: 0 pistol, 1 rifle, 2 shotgun.
static const struct {
    float flash;
    int part;
    float size;
} kShots[kWeaponCount] = {
    { 1, 0, 1 }, { 1, 0, 1 }, { 1.25f, 0, 1.15f }, { 1.35f, 2, 1 }, { 1.2f, 2, 1 },
    { 0.6f, 0, 0.65f }, { 0.9f, 1, 1 }, { 1.1f, 1, 1.1f }, { 0, -1, 0 },
};

static void Eject(int model, const Pose &held, Vec3 from, Vec3 speed)
{
    if (kShots[model].part < 0) return;
    Case &c = g_cases[g_next++ % 24];
    c = { 1.4f, kShots[model].part, kShots[model].size, Compose(held, { { 0, 0, 0, 1 }, from }), Rotate(held.q, speed),
          { Rnd(-9, 9), Rnd(-22, 22), Rnd(-14, 14) } };
}

static float Stroke(float t, float wait, float back, float home)  // 0 closed, 1 all the way back
{
    t -= wait;
    if (t < 0) return 0;
    if (t < back) return t / back;
    return fmaxf(1 - (t - back) / home, 0);
}

GunMotion EffectsUpdate(const GameGun &gun, const Pose &held, bool shot, float dt)
{
    static const float slow = IniFloat("effect_time", 1);  // tests: a flash long enough to be photographed
    const Shot &a = WeaponAction(gun.model);
    static void *last;
    static bool reloading;
    if (last != gun.id) {
        g_since = 100;
        g_ejected = true;
        reloading = gun.reloading;
    }
    last = gun.id;
    g_since += dt / slow;

    if (shot) {
        g_since = 0;
        g_ejected = false;
        g_shape = (g_shape + 1 + rand() % (PART_COUNT - 1)) % PART_COUNT;
        g_roll = Rnd(0, 3.14159f);
        g_size = Rnd(0.85f, 1.15f);
    }
    const bool pump = gun.model == MODEL_PUMP, revolver = gun.model == MODEL_REVOLVER;
    if (revolver) {  // keeps its cases until it is emptied for reloading
        g_ejected = true;
        if (gun.reloading && !reloading)
            for (int i = 0; i < 5; i++)
                Eject(gun.model, held, a.eject + Vec3{ Rnd(-0.017f, 0.017f), Rnd(-0.017f, 0.017f), 0.02f },
                      { Rnd(-0.15f, 0.15f), Rnd(-0.3f, 0.1f), Rnd(0.3f, 0.7f) });
    }
    reloading = gun.reloading;
    if (!g_ejected && g_since > (pump ? 0.28f : 0.015f)) {
        g_ejected = true;
        Eject(gun.model, held, a.eject, { Rnd(1.3f, 1.9f), Rnd(1.0f, 1.7f), Rnd(0.1f, 0.6f) });
    }
    for (Case &c : g_cases) {
        if (c.life <= 0) continue;
        c.life -= dt / slow;
        float step = dt / slow;
        c.speed.y -= 9.8f * step;
        c.pose.p = c.pose.p + c.speed * step;
        Quat turn = { c.spin.x * step / 2, c.spin.y * step / 2, c.spin.z * step / 2, 1 };
        Quat q = Mul(turn, c.pose.q);
        float n = 1 / sqrtf(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
        c.pose.q = { q.x * n, q.y * n, q.z * n, q.w * n };
    }

    const float burn = 0.05f;
    g_burning = g_settings.flash && g_since < burn && kShots[gun.model].flash > 0;
    if (g_burning) {
        float s = kShots[gun.model].flash * g_size * (0.8f + 0.5f * g_since / burn);
        Quat roll = { 0, 0, sinf(g_roll), cosf(g_roll) };
        g_flash = { MODEL_FLASH, g_shape, Compose(held, { roll, a.muzzle }) };
        g_flash.scale = { s, s, s };
        g_flash.fade = 1 - g_since / burn * 0.75f;
        g_flash.light = true;
    }
    float back = a.travel * (pump ? Stroke(g_since, 0.15f, 0.13f, 0.16f) : Stroke(g_since, 0, 0.022f, 0.055f));
    return { a.slide > 0 ? back : 0, back };
}

int EffectsItems(WeaponItem *items, int room)
{
    int n = 0;
    for (const Case &c : g_cases)
        if (c.life > 0 && n < room - 1) {
            WeaponItem &i = items[n++] = { MODEL_CASINGS, c.part, c.pose };
            i.scale = { c.size, c.size, c.size };
        }
    if (g_burning && n < room) items[n++] = g_flash;
    return n;
}
