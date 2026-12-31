// Walks a made-up camera and looks at what Steady makes of it.
#include <stdio.h>
#include "../src/steady.h"

void Log(const char *, ...) {}
static int failures;
static void Check(bool ok, const char *what)
{
    if (!ok) { printf("FAIL %s\n", what); failures++; }
}
static Pose Apply(const Pose &raw, const Steady &s) { return Compose(raw, s.shift); }

int main()
{
    const float dt = 1 / 90.0f;
    {   // a walk at 1.5 m/s with 5 cm steps, twice a second
        Steady s;
        float low = 9, high = -9, behind = 0;
        for (int i = 0; i < 900; i++) {
            float t = i * dt;
            Pose raw = { { 0, 0, 0, 1 }, { 0, 1.6f + 0.05f * fabsf(sinf(3.14159f * 2 * t)), -1.5f * t } };
            s.Step(raw, dt);
            Pose out = Apply(raw, s);
            if (i < 300) continue;
            low = fminf(low, out.p.y);
            high = fmaxf(high, out.p.y);
            behind = fmaxf(behind, fabsf(out.p.z - raw.p.z));
        }
        Check(high - low < 0.012f, "steps of 5 cm become less than 12 mm");
        Check(behind < 0.01f, "a steady walk is not left behind");
    }
    {   // a cut is a cut
        Steady s;
        for (int i = 0; i < 90; i++) s.Step({ { 0, 0, 0, 1 }, { 0, 0, 0 } }, dt);
        Pose there = { { 0, 0.7071f, 0, 0.7071f }, { 40, 2, 3 } };
        s.Step(there, dt);
        Pose out = Apply(there, s);
        Check(fabsf(out.p.x - 40) < 1e-3f && fabsf(out.q.y - 0.7071f) < 1e-3f, "jumps with a cut");
    }
    {   // a fall and a fast turn: never far from the game's camera
        Steady s;
        float away = 0, angle = 0;
        for (int i = 0; i < 90; i++) {
            float a = 0.5f * 3 * i * dt;
            Pose raw = { { 0, sinf(a), 0, cosf(a) }, { 0, -6 * i * dt, 0 } };
            s.Step(raw, dt);
            away = fmaxf(away, fabsf(Apply(raw, s).p.y - raw.p.y));
            angle = fmaxf(angle, 2 * asinf(fabsf(s.shift.q.y)) * 57.3f);
        }
        Check(away < 0.151f, "at most 15 cm away");
        Check(angle < 40.1f, "at most 40 degrees away");
    }
    {   // the game whips round, 180 degrees in 0.4 s, while every eighth frame is missed: no snapping
        Steady s;
        float before = 0, last = 0, jerk = 0;
        for (int i = 0; i < 120; i++) {
            int frames = i % 8 == 3 ? 2 : 1;
            i += frames - 1;
            float t = fminf(fmaxf((i / 60.0f - 0.5f) / 0.4f, 0), 1), a = 3.14159f * t * t * (3 - 2 * t);
            Pose raw = { { 0, sinf(a / 2), 0, cosf(a / 2) }, {} };
            s.Step(raw, frames / 60.0f);
            Quat q = Apply(raw, s).q;
            float at = 2 * atan2f(q.y, q.w) * 57.3f, step = (at - before) / frames;
            jerk = fmaxf(jerk, fabsf(step - last));
            before = at;
            last = step;
        }
        Check(jerk < 6, "a fast turn stays smooth when frames are missed");
    }
    printf(failures ? "%d failed\n" : "steady: all passed\n", failures);
    return failures != 0;
}
