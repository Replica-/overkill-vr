// Reloading by hand: drop the magazine, take a fresh one from the waist, push it in, and work the
// slide if the gun had run dry. Shotguns take single shells into the tube instead, at any time, and an empty one
// wants its pump or handle worked once. No game or headset code in here, so tests\test_reload.cpp can play it.
#pragma once
#include "vr.h"

// How a weapon's parts move; points in model space (metres, -z forward, y up).
struct Clip {
    Vec3 top;      // top of the seated magazine
    Vec3 well;     // the same point as it leaves the well
    Vec3 hold;     // where the hand holds the magazine
    Vec3 slide;    // where the hand grips the slide or charging handle
    float travel;  // how far that goes back; 0: this weapon has no magazine
};

struct ReloadInput {
    Pose gun;
    Pose hand;     // grip pose of the free hand
    bool tracked;  // the free hand is seen
    bool grab;     // it closes
    bool eject;    // magazine button
    Vec3 waist;    // on the body's axis, at belt height
    int ammo;      // rounds the game says are left
    float dt;
    bool locks;    // the slide stays back when the gun is empty
    int capacity;  // rounds that fit, for a gun loaded shell by shell
};

enum ReloadEvent {
    EV_EJECT = 1,   // magazine out: only a chambered round is left
    EV_TAKE = 2,    // fresh magazine in the hand
    EV_SEAT = 4,    // magazine clicked in
    EV_SLIDE = 8,   // slide gripped
    EV_RACK = 16,   // slide all the way back
    EV_READY = 32,  // loaded: the game may have a full magazine
    EV_HOME = 64,   // slide forward again
};

inline float Dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline float Length(Vec3 a) { return sqrtf(Dot(a, a)); }

// Turn that takes the right-angled directions u, f to U, F (all unit length).
inline Quat TurnTo(Vec3 u, Vec3 f, Vec3 U, Vec3 F)
{
    Vec3 r = Cross(u, f), R = Cross(U, F);
    auto m = [&](float Vec3::*i, float Vec3::*j) { return U.*i * u.*j + F.*i * f.*j + R.*i * r.*j; };
    float xx = m(&Vec3::x, &Vec3::x), yy = m(&Vec3::y, &Vec3::y), zz = m(&Vec3::z, &Vec3::z);
    // Largest component first, so nothing is divided by almost nothing.
    float w = 1 + xx + yy + zz, x = 1 + xx - yy - zz, y = 1 - xx + yy - zz, z = 1 - xx - yy + zz;
    float a = m(&Vec3::z, &Vec3::y) - m(&Vec3::y, &Vec3::z), b = m(&Vec3::x, &Vec3::z) - m(&Vec3::z, &Vec3::x),
          c = m(&Vec3::y, &Vec3::x) - m(&Vec3::x, &Vec3::y);
    float d = m(&Vec3::x, &Vec3::y) + m(&Vec3::y, &Vec3::x), e = m(&Vec3::x, &Vec3::z) + m(&Vec3::z, &Vec3::x),
          g = m(&Vec3::y, &Vec3::z) + m(&Vec3::z, &Vec3::y);
    Quat q;
    if (w >= x && w >= y && w >= z) q = { a, b, c, w };
    else if (x >= y && x >= z) q = { x, d, e, a };
    else if (y >= z) q = { d, y, g, b };
    else q = { e, g, z, c };
    float n = 1 / sqrtf(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    return { q.x * n, q.y * n, q.z * n, q.w * n };
}

struct Reload {
    bool magIn = true, needRack = false;
    bool carrying = false, guiding = false;  // in the free hand; its top already in the well
    bool falling = false, slideHeld = false, pulled = false;
    bool closing = false;  // the slide has been let go to load the first round
    bool reaching = false; // the hand closed on nothing: it takes the first thing it comes to
    bool grabBefore = false, ejectBefore = false;
    float slide = 0, slideFrom = 0, fallTime = 0;
    float toGo = 0;        // how far the guided magazine still has to go
    bool more = false;     // still closed after a shell went in: it takes the next one at the belt
    int pending = 0;       // shells in the tube of a gun that has not been pumped yet
    int rounds = 0;        // at EV_READY: what a gun loaded shell by shell now holds
    Pose mag = {}, fall = {};  // where to draw the carried and the falling magazine
    Vec3 fallSpeed = {};

    // The magazine stands in the fist: top out at the thumb, bullets towards the knuckles.
    static Pose InHand(const Clip &c, const Pose &hand)
    {
        Vec3 up = c.top - c.well;
        up = up * (1 / Length(up));
        Vec3 front = Vec3{ 0, 0, -1 } + up * up.z;  // forward, square to up
        front = front * (1 / Length(front));
        Quat q = TurnTo(up, front, { 0, 0, -1 }, { 0, -1, 0 });
        return Compose(hand, { q, Rotate(q, c.hold) * -1.0f });
    }

    static bool AtBelt(const ReloadInput &in)
    {
        Vec3 d = in.hand.p - in.waist;
        return d.y < 0.25f && d.y > -0.45f && sqrtf(d.x * d.x + d.z * d.z) < 0.45f;
    }

    bool AtSlide(const Clip &c, const ReloadInput &in) const
    {
        return Length(Compose(Inverse(in.gun), in.hand).p - (c.slide + Vec3{ 0, 0, slide })) < 0.14f;
    }

    void Drop(const Pose &from, Vec3 speed)
    {
        falling = true;
        fall = from;
        fallSpeed = speed;
        fallTime = 0;
    }

    void Fall(float dt)
    {
        if (!falling) return;
        fallSpeed.y -= 9.8f * dt;
        fall.p = fall.p + fallSpeed * dt;
        fallTime += dt;
        if (fallTime > 1.2f) falling = false;
    }

    unsigned MoveSlide(const Clip &c, const ReloadInput &in, Vec3 hand, bool let, float rest)
    {
        unsigned ev = 0;
        if (slideHeld) {
            slide = fminf(fmaxf(hand.z - slideFrom, 0), c.travel);
            if (slide > 0.65f * c.travel && !pulled) {
                pulled = true;
                ev |= EV_RACK;
            }
            if (let || Length(hand - c.slide) > c.travel + 0.35f) {
                slideHeld = false;
                closing = needRack;
            }
        } else if (slide < rest) {
            slide = fminf(slide + in.dt * c.travel / 0.02f, rest);
        } else {
            slide = fmaxf(slide - in.dt * c.travel / 0.05f, rest);
        }
        if (pulled && slide < 0.3f * c.travel) {  // forward again
            pulled = false;
            ev |= EV_HOME;
            if (needRack) ev |= EV_READY;
            needRack = false;
        }
        return ev;
    }

    // A shell lies on top of the fist, under the thumb, and points away from the arm.
    static Pose ShellInHand(const Clip &c, const Pose &hand)
    {
        const Quat q = { -0.70711f, 0, 0, 0.70711f };
        return Compose(hand, { q, Vec3{ 0, -0.02f, -0.04f } - Rotate(q, c.hold) });
    }

    // A gun with a tube under the barrel. c.hold is the middle of a shell lying in the opening.
    unsigned StepTube(const Clip &c, const ReloadInput &in)
    {
        unsigned ev = 0;
        bool grab = in.grab && in.tracked;
        bool press = grab && !grabBefore, let = !grab && grabBefore;
        grabBefore = grab;
        reaching = grab && (reaching || press);
        more = grab && more;
        Pose toGun = Inverse(in.gun);
        Vec3 hand = Compose(toGun, in.hand).p;
        Fall(in.dt);

        if (in.ammo > 0) {
            closing = needRack = false;
            if (pending) {  // the game filled it up by itself
                rounds = in.ammo + pending < in.capacity ? in.ammo + pending : in.capacity;
                pending = 0;
                ev |= EV_READY;
            }
        }
        const float rest = in.locks && in.ammo <= 0 && !closing ? c.travel : 0;
        if (reaching && !carrying && AtSlide(c, in)) {
            slideHeld = true;
            reaching = pulled = false;
            slideFrom = hand.z - slide;
            ev |= EV_SLIDE;
        } else if ((reaching || more) && !carrying && !slideHeld && AtBelt(in)) {
            carrying = true;
            guiding = reaching = more = false;
            ev |= EV_TAKE;
        }
        ev |= MoveSlide(c, in, hand, let, rest);
        if (ev & EV_HOME && ev & EV_READY) {
            rounds = pending;
            pending = 0;
        }

        if (carrying) {
            mag = ShellInHand(c, in.hand);
            Pose rel = Compose(toGun, mag);
            Vec3 d = rel.p + Rotate(rel.q, c.hold) - c.hold;
            if (!guiding && Length(d) < 0.11f && in.ammo + pending < in.capacity) {
                guiding = true;
                toGo = 1;
            }
            if (guiding) {  // up into the opening, then forward into the tube
                toGo -= in.dt / 0.18f;
                float up = fminf(fmaxf(toGo * 2 - 1, 0), 1), on = fminf(fmaxf(1 - toGo * 2, 0), 1);
                mag = Compose(in.gun, { { 0, 0, 0, 1 }, { 0, -0.038f * up, 0.01f * up - 0.075f * on } });
            }
            if (guiding && (let || toGo <= 0)) {
                carrying = guiding = false;
                more = grab;
                ev |= EV_SEAT;
                if (in.ammo > 0) {
                    rounds = in.ammo + 1;
                    ev |= EV_READY;
                } else {
                    pending++;
                    needRack = true;
                }
            } else if (let) {
                carrying = false;
                Drop(mag, {});
            }
        }
        return ev;
    }

    unsigned Step(const Clip &c, const ReloadInput &in)
    {
        unsigned ev = 0;
        bool grab = in.grab && in.tracked;
        bool press = grab && !grabBefore, let = !grab && grabBefore;
        bool eject = in.eject && !ejectBefore;
        grabBefore = grab;
        reaching = grab && (reaching || press);
        ejectBefore = in.eject;

        Vec3 out = c.well - c.top;
        float depth = Length(out);
        out = out * (1 / depth);
        Pose toGun = Inverse(in.gun);
        Vec3 hand = Compose(toGun, in.hand).p;

        Fall(in.dt);
        if (eject && magIn && !slideHeld) {
            magIn = closing = false;
            Drop(in.gun, Rotate(in.gun.q, out) * 1.2f);
            ev |= EV_EJECT;
        }

        if (in.ammo > 0) closing = false;
        const float rest = in.locks && in.ammo <= 0 && !closing ? c.travel : 0;
        if (reaching && magIn && !carrying && AtSlide(c, in)) {
            slideHeld = true;
            reaching = false;
            pulled = false;
            slideFrom = hand.z - slide;
            ev |= EV_SLIDE;
        } else if (reaching && !carrying && AtBelt(in)) {  // also before the old magazine is out
            carrying = true;
            guiding = reaching = false;
            ev |= EV_TAKE;
        }

        ev |= MoveSlide(c, in, hand, let, rest);

        if (carrying) {
            mag = InHand(c, in.hand);
            Pose rel = Compose(toGun, mag);
            Vec3 d = rel.p + Rotate(rel.q, c.top) - c.top;
            float along = Dot(d, out), side = Length(d - out * along);  // along: 0 seated, depth at the opening
            bool free = !magIn && !(falling && fallTime < 0.12f);  // the old one is out of the way
            if (guiding && (side > 0.17f || along > depth + 0.16f)) guiding = false;
            if (free && !guiding && Dot(Rotate(rel.q, out), out) > 0.4f && side < 0.09f && along < depth + 0.09f &&
                along > -0.06f) {
                guiding = true;
                toGo = along;
            }
            if (guiding) {  // near enough: it goes in by itself, or faster if it is pushed
                toGo = fminf(toGo - in.dt * (depth + 0.09f) / 0.15f, along);
                mag = Compose(in.gun, { { 0, 0, 0, 1 }, out * fmaxf(toGo, 0) });
            }
            if (guiding && (let || toGo < 0.01f)) {
                carrying = guiding = false;
                magIn = true;
                needRack = in.ammo <= 0;
                ev |= EV_SEAT | (needRack ? 0 : EV_READY);
            } else if (let) {
                carrying = guiding = false;
                Drop(mag, {});
            }
        }
        return ev;
    }
};
