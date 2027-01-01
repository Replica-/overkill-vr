// Plays the hands-on reload with made-up hands, for the geometry of every weapon with a magazine.
#include <stdio.h>
#include <string.h>
#include <initializer_list>
#include "../src/reload.h"

void Log(const char *, ...) {}
static int failures;
static void Check(bool ok, const char *what, const char *gun)
{
    if (!ok) { printf("FAIL %s: %s\n", gun, what); failures++; }
}

static Clip Load(const char *name)
{
    char path[260];
    snprintf(path, sizeof path, "assets/weapons/%s.owm", name);
    Clip c = {};
    if (FILE *f = fopen(path, "rb")) {
        fseek(f, 4 + 8 + 32, SEEK_SET);
        if (fread(&c, sizeof c, 1, f) != 1) c = {};
        fclose(f);
    }
    return c;
}

static float Side(Vec3 a) { return Length(a); }

int main()
{
    for (const char *name : { "magnum", "gold_magnum", "machine_pistol", "assault_rifle" }) {
        Clip c = Load(name);
        Check(c.travel > 0, "has a magazine", name);
        // Gun held out front, turned and tilted, so that no axis is special.
        Pose gun = { Mul({ 0, 0.17365f, 0, 0.98481f }, { 0.1305f, 0, 0, 0.99144f }), { 0.1f, -0.25f, -0.45f } };
        const Vec3 waist = { 0, -0.62f, 0 };
        Pose away = { { 0, 0, 0, 1 }, { -0.4f, 0.3f, -0.3f } };
        // The hand pose that puts the magazine a given way out of the well.
        Vec3 out = c.well - c.top;
        float depth = Length(out);
        out = out * (1 / depth);
        auto at = [&](float along) {
            Pose mag = Compose(gun, { { 0, 0, 0, 1 }, out * along });
            Pose local = Reload::InHand(c, { { 0, 0, 0, 1 }, { 0, 0, 0 } });
            return Compose(mag, Inverse(local));
        };
        auto slideAt = [&](float back) { return Compose(gun, { { 0, 0, 0, 1 }, c.slide + Vec3{ 0, 0, back } }); };

        for (int empty = 0; empty < 2; empty++) {
            Reload r;
            int ammo = empty ? 0 : 5;
            auto step = [&](Pose hand, bool grab, bool eject) {
                return r.Step(c, { gun, hand, true, grab, eject, waist, ammo, 1 / 90.0f });
            };
            Check(step(away, false, false) == 0, "quiet at rest", name);
            unsigned ev = step(away, false, true);
            Check(ev == EV_EJECT && !r.magIn && r.falling, "button drops the magazine", name);
            if (ammo) ammo = 1;
            Check(step(away, false, true) == 0, "held button does nothing more", name);
            Check(step(away, true, false) == 0 && !r.carrying, "no magazine away from the belt", name);
            for (int i = 0; i < 12; i++) step(away, false, false);
            Pose belt = { { 0, 0, 0, 1 }, waist + Vec3{ -0.2f, 0.05f, -0.1f } };
            Check(step(belt, true, false) == EV_TAKE && r.carrying, "magazine from the belt", name);
            Check(step(at(depth + 0.15f), true, false) == 0 && !r.guiding, "still loose below the gun", name);
            Vec3 where = r.mag.p - Compose(gun, { { 0, 0, 0, 1 }, out * (depth + 0.15f) }).p;
            Check(Side(where) < 1e-3f, "magazine drawn where the hand holds it", name);
            Check(step(at(depth + 0.02f), true, false) == 0 && r.guiding, "top finds the well", name);
            ev = step(at(0.005f), true, false);
            Check((ev & EV_SEAT) && r.magIn, "pushing seats it", name);
            Check(!!(ev & EV_READY) == !empty, "ready at once only with a round in the chamber", name);
            Check(r.needRack == !!empty, "an empty gun wants to be racked", name);
            step(slideAt(0), false, false);
            Check(step(slideAt(0), true, false) == EV_SLIDE, "hand finds the slide", name);
            Check(step(slideAt(c.travel * 0.5f), true, false) == 0, "half way is not enough", name);
            Check(step(slideAt(c.travel), true, false) == EV_RACK, "slide all the way back", name);
            ev = 0;
            for (int i = 0; i < 10; i++) ev |= step(slideAt(c.travel), false, false);
            Check(!!(ev & EV_READY) == !!empty && !r.needRack && r.slide == 0, "slide home loads the round", name);
        }
        // A gun that locks open: the slide stays back, and one tug on it loads the new magazine.
        {
            Reload r;
            int ammo = 0;
            auto step = [&](Pose hand, bool grab, bool eject) {
                return r.Step(c, { gun, hand, true, grab, eject, waist, ammo, 1 / 90.0f, true });
            };
            for (int i = 0; i < 10; i++) step(away, false, false);
            Check(r.slide == c.travel, "empty gun locks open", name);
            step(away, false, true);
            for (int i = 0; i < 12; i++) step(away, false, false);
            step({ { 0, 0, 0, 1 }, waist }, true, false);
            step(at(depth + 0.02f), true, false);
            Check(step(at(0.005f), true, false) == EV_SEAT && r.slide == c.travel, "stays open with a new magazine", name);
            step(slideAt(c.travel), false, false);
            unsigned ev = step(slideAt(c.travel), true, false);
            Check((ev & EV_SLIDE) && (ev & EV_RACK), "hand finds the locked slide", name);
            ev = 0;
            for (int i = 0; i < 10; i++) ev |= step(slideAt(c.travel), false, false);
            Check((ev & EV_READY) && r.slide < 0.001f + c.travel * 0.3f, "letting go loads the round", name);
            ammo = 8;
            for (int i = 0; i < 10; i++) step(away, false, false);
            Check(r.slide == 0, "closed when loaded", name);
        }
        // Ready beforehand: a fresh magazine is taken while the old one is still in, and goes in by itself.
        {
            Reload r;
            int ammo = 5;
            auto step = [&](Pose hand, bool grab, bool eject) {
                return r.Step(c, { gun, hand, true, grab, eject, waist, ammo, 1 / 90.0f });
            };
            auto beside = [&](float along, float aside) {
                Pose p = at(along);
                Vec3 across = Cross(out, Vec3{ 1, 0, 0 });
                p.p = p.p + Rotate(gun.q, across * (aside / Length(across)));
                return p;
            };
            Check(step({ { 0, 0, 0, 1 }, waist }, true, false) == EV_TAKE && r.magIn, "taken with one still in", name);
            for (int i = 0; i < 20; i++) step(at(depth * 0.5f), true, false);
            Check(r.carrying && !r.guiding && r.magIn, "a full gun takes no second one", name);
            step(beside(depth + 0.07f, 0.07f), true, true);
            Check(!r.magIn && r.carrying && !r.guiding, "the old one falls first", name);
            unsigned ev = 0;
            for (int i = 0; i < 40; i++) ev |= step(beside(depth + 0.07f, 0.07f), true, false);
            Check((ev & EV_SEAT) && (ev & EV_READY) && r.magIn, "snaps in from near the gun", name);
            Check(!r.slideHeld, "the hand that loaded does not catch the slide", name);
        }
        // Closing the hand first and then coming to the slide takes it as well, from up to 14 cm.
        {
            Reload r;
            auto step = [&](Pose hand, bool grab) {
                return r.Step(c, { gun, hand, true, grab, false, waist, 5, 1 / 90.0f });
            };
            step(away, true);
            Pose hold = slideAt(0);
            hold.p = hold.p + Rotate(gun.q, { 0, 0.13f, 0 });
            Check(step(hold, true) == EV_SLIDE, "slide from 13 cm", name);
            hold.p = hold.p + Rotate(gun.q, { 0, 0, c.travel });
            Check(step(hold, true) == EV_RACK && fabsf(r.slide - c.travel) < 1e-4f, "it follows the hand", name);
            unsigned ev = 0;
            for (int i = 0; i < 10; i++) ev |= step(hold, false);
            Check(ev == EV_HOME && r.slide == 0, "and snaps forward", name);
        }
        // Letting go of the magazine loses it; a new one has to be fetched.
        Reload r;
        auto step = [&](Pose hand, bool grab, bool eject) {
            return r.Step(c, { gun, hand, true, grab, eject, waist, 0, 1 / 90.0f });
        };
        step(away, false, true);
        step({ { 0, 0, 0, 1 }, waist }, true, false);
        step(away, false, false);
        Check(!r.carrying && !r.magIn && r.falling, "a dropped magazine is gone", name);
        step(at(0.005f), true, false);
        Check(!r.magIn, "an empty hand loads nothing", name);
    }
    // Shotguns: shells go into the tube one at a time.
    for (const char *name : { "pump_shotgun", "auto_shotgun" }) {
        Clip c = Load(name);
        Check(c.travel > 0, "can be loaded by hand", name);
        Pose gun = { Mul({ 0, 0.17365f, 0, 0.98481f }, { 0.1305f, 0, 0, 0.99144f }), { 0.1f, -0.25f, -0.45f } };
        const Vec3 waist = { 0, -0.62f, 0 };
        const Pose away = { { 0, 0, 0, 1 }, { -0.5f, 0.3f, -0.1f } }, belt = { { 0, 0, 0, 1 }, waist + Vec3{ -0.2f, 0.05f, -0.1f } };
        Pose port = Compose(Compose(gun, { { 0, 0, 0, 1 }, { 0, -0.05f, 0 } }), Inverse(Reload::ShellInHand(c, { { 0, 0, 0, 1 }, {} })));
        auto slideAt = [&](float back) { return Compose(gun, { { 0, 0, 0, 1 }, c.slide + Vec3{ 0, 0, back } }); };
        for (int locks = 0; locks < 2; locks++) {
            Reload r;
            int ammo = 4;
            auto step = [&](Pose hand, bool grab, int frames = 1) {
                unsigned all = 0;
                for (int i = 0; i < frames; i++) {
                    unsigned ev = r.StepTube(c, { gun, hand, true, grab, false, waist, ammo, 1 / 90.0f, !!locks, 6 });
                    if (ev & EV_READY) ammo = r.rounds;
                    all |= ev;
                }
                return all;
            };
            Check(step(away, false, 5) == 0 && r.slide == 0, "quiet at rest", name);
            Check(step(belt, true) == EV_TAKE && r.carrying, "a shell from the belt", name);
            Check(step(away, true, 30) == 0 && r.carrying, "stays in the hand", name);
            Check((step(port, true, 30) & EV_READY) && ammo == 5 && !r.carrying, "goes in, one more round", name);
            Check(!r.slideHeld, "the hand that loaded does not catch the handle", name);
            Check(step(belt, true) == EV_TAKE, "the closed hand takes the next", name);
            step(port, true, 30);
            Check(ammo == 6, "six in the tube", name);
            step(belt, true);
            step(port, true, 60);
            Check(ammo == 6 && r.carrying, "a full tube takes no more", name);
            step(port, false);
            Check(!r.carrying && r.falling && ammo == 6, "let go: it falls", name);
            ammo = 0;  // shot empty
            step(away, false, 10);
            Check(r.slide == (locks ? c.travel : 0), "locks open only where it should", name);
            for (int i = 0; i < 2; i++) {
                step(belt, true);
                step(port, true, 30);
                step(away, false);
            }
            Check(ammo == 0 && r.pending == 2, "two in the tube, none in the chamber", name);
            step(slideAt(r.slide), false);
            unsigned ev = step(slideAt(r.slide), true);
            Check(ev & EV_SLIDE, "hand finds the pump", name);
            ev |= step(slideAt(c.travel), true, 3);
            Check((ev & EV_RACK) && ammo == 0, "pulled back", name);
            ev = step(slideAt(c.travel), false, 12);
            Check((ev & EV_HOME) && ammo == 2 && !r.pending && !r.needRack, "forward again: loaded", name);
            step(away, false, 10);
            Check(r.slide == 0, "closed", name);
            step(belt, true);
            step(port, true, 30);
            Check(ammo == 3, "topping up needs no pump", name);
        }
    }
    printf(failures ? "%d failed\n" : "reload: all passed\n", failures);
    return failures != 0;
}
