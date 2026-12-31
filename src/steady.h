// Takes the bounce out of the game's camera. The camera is rigged to a walking, stumbling body; in a
// headset that is unpleasant. No game or headset code in here, so tests\test_steady.cpp can play it.
#pragma once
#include "vr.h"

struct Steady {
    // Raw camera to steady camera, in the raw camera's own frame (OpenXR axes, metres).
    Pose shift = { { 0, 0, 0, 1 }, {} };
    bool started = false;
    Vec3 pos = {}, speed = {}, before = {};
    float rise = 0;  // height after the first of two filters
    Quat turn = { 0, 0, 0, 1 }, halfway = turn, turnBefore = turn;

    void Reset() { *this = Steady(); }

    static float Dot4(Quat a, Quat b) { return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w; }
    static Quat Towards(Quat a, Quat b, float k)  // the short way round
    {
        float s = Dot4(a, b) < 0 ? -k : k, r = 1 - k;
        Quat q = { a.x * r + b.x * s, a.y * r + b.y * s, a.z * r + b.z * s, a.w * r + b.w * s };
        float n = 1 / sqrtf(Dot4(q, q));
        return { q.x * n, q.y * n, q.z * n, q.w * n };
    }

    // raw: the game's camera in its world, metres; y is up
    void Step(const Pose &raw, float dt)
    {
        const float kPlace = 0.25f, kHeight = 0.22f, kTurn = 0.10f;  // seconds
        const float kFar = 0.15f, kAngle = 40 * 0.0174533f;          // never further from the game's camera
        Vec3 d = raw.p - before;
        // A cut: further in one frame than anybody runs, or a sudden turn.
        bool cut = !started || d.x * d.x + d.y * d.y + d.z * d.z > 0.35f * 0.35f || fabsf(Dot4(raw.q, turnBefore)) < 0.9914f;  // 15 degrees
        before = raw.p;
        turnBefore = raw.q;
        if (cut) {
            pos = raw.p;
            speed = {};
            rise = raw.p.y;
            turn = halfway = raw.q;
            started = true;
        } else if (dt > 0) {
            // Along the ground: follows a steady walk without falling behind.
            float t = expf(-dt / kPlace), a = 1 - t * t, b = (1 - t) * (1 - t) / dt;
            Vec3 next = pos + speed * dt, miss = raw.p - next;
            speed = speed + miss * b;
            next = next + miss * a;
            // Height: twice smoothed, that is where the steps are.
            float h = 1 - expf(-dt / kHeight);
            rise += (raw.p.y - rise) * h;
            next.y = pos.y + (rise - pos.y) * h;
            pos = next;
            // Twice, so that it also starts and stops gently; harder the further it is behind.
            float behind = 2 * acosf(fminf(fabsf(Dot4(turn, raw.q)), 1)) / (25 * 0.0174533f);
            float k = 1 - expf(-dt / kTurn * (1 + behind * behind));
            halfway = Towards(halfway, raw.q, k);
            turn = Towards(turn, halfway, k);
            auto hold = [&](float &v, float r) { v = fminf(fmaxf(v, r - kFar), r + kFar); };
            hold(pos.x, raw.p.x);
            hold(pos.y, raw.p.y);
            hold(pos.z, raw.p.z);
            float off = 2 * acosf(fminf(fabsf(Dot4(turn, raw.q)), 1));
            if (off > kAngle) turn = Towards(raw.q, turn, kAngle / off);
        }
        shift = Compose(Inverse(raw), { turn, pos });
    }
};
