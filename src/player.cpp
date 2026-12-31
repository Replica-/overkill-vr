#include "player.h"
#include "game.h"
#include "reload.h"
#include "weapons.h"
#include <algorithm>
#include <string.h>

std::vector<Vec3> g_characters;

static Quat Slerp(Quat a, Quat b, float k)
{
    float d = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w, s = d < 0 ? -k : k, r = 1 - k;
    Quat q = { a.x * r + b.x * s, a.y * r + b.y * s, a.z * r + b.z * s, a.w * r + b.w * s };
    float n = 1 / sqrtf(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    return { q.x * n, q.y * n, q.z * n, q.w * n };
}

static Quat Look(float yaw, float pitch)
{
    return Mul({ 0, sinf(yaw / 2), 0, cosf(yaw / 2) }, { sinf(pitch / 2), 0, 0, cosf(pitch / 2) });
}

void PlayerMove(VrFrame *frame, RawButtons *raw, float dt)
{
    static Pose gun = { { 0, 0, 0, 1 }, { 0.14f, -0.2f, -0.42f } }, hand = { { 0.7071f, 0, 0, 0.7071f }, { -0.2f, -0.5f, -0.25f } };
    static float wait = 1.5f, reload = -1, clock, yaw, pitch;
    static Vec3 mark = {};
    static bool haveMark;
    static int before = -1;
    clock += dt;
    memset(raw, 0, sizeof *raw);
    GameGun g = GameHeld();
    if (g.model < 0) return;
    const Clip &c = WeaponClip(g.model);
    const bool byHand = g_settings.reload == RELOAD_HANDS && c.travel > 0;

    // Whom to shoot at: stay with one, else the nearest that stands in front.
    const Vec3 *best = nullptr;
    float least = 1e9f;
    for (const Vec3 &t : g_characters) {
        if (t.z > -0.6f || t.z > -1.05f * fabsf(t.x) || t.y < -1.3f) continue;
        float score = Length(t) + (haveMark ? 1.5f * fminf(Length(t - mark), 3) : 0);
        if (score < least) least = score, best = &t;
    }
    haveMark = best != nullptr;
    if (best) mark = *best;

    Vec3 place = { 0.14f, -0.19f, -0.42f };
    if (reload < 0 && g.ammo <= 0 && g.capacity > 0) reload = 0;
    Quat want = gun.q;
    float speed = 0.09f;
    Vec3 left = { -0.2f, -0.5f, -0.25f };
    Quat leftTurn = { 0.7071f, 0, 0, 0.7071f };
    bool grab = false;
    if (reload >= 0) {
        reload += dt;
        if (byHand) {
            // Up where it can be seen: turned to show the grip while the magazine goes in, straight for the slide.
            const bool slideTurn = reload > 2.0f;
            place = { 0.07f, slideTurn ? -0.12f : -0.09f, -0.42f };
            want = slideTurn ? Look(-0.12f, 0.12f) : Look(0.35f, 0.25f);
            speed = 0.08f;
            Vec3 out = c.well - c.top;
            float depth = Length(out);
            out = out * (1 / depth);
            Pose own = Inverse(Reload::InHand(c, { { 0, 0, 0, 1 }, {} }));
            auto clip = [&](float along) { return Compose(Compose(gun, { { 0, 0, 0, 1 }, out * along }), own); };
            auto slide = [&](float back) { return Compose(gun, { Mul({ 0, 0.3007f, 0, 0.9537f }, { 0.70711f, -0.70711f, 0, 0 }), c.slide + Vec3{ -0.02f, 0.05f, back } }); };
            const float r = reload;
            raw->down[1][B_A] = r > 0.30f && r < 0.45f;
            Pose to = { leftTurn, { -0.2f, -0.6f, -0.15f } };  // the belt
            if (r > 0.75f) grab = true;
            if (r > 0.9f) to = clip(depth + 0.16f);
            if (r > 1.55f) to = clip(depth * 0.5f);
            if (r > 2.0f) grab = false;
            if (r > 2.05f) to = slide(c.travel);
            if (r > 2.55f) grab = true;
            if (r > 2.7f) to = slide(c.travel + 0.04f);
            if (r > 3.0f) grab = false;
            if (r > 3.15f) to = { leftTurn, left };
            left = to.p;
            leftTurn = to.q;
            if (r > 3.3f) reload = -1, wait = 0.35f;
        } else {
            // Down and out of the picture, a pull, and up again.
            if (reload < 0.55f) want = Look(-0.25f, -1.0f);
            else if (best) want = gun.q;
            raw->down[1][B_TRIGGER] = reload > 0.35f && reload < 0.5f;
            if (reload > 1.3f && g.ammo > 0) reload = -1, wait = 0.25f;
            else if (reload > 2.5f) reload = 0;
        }
    }
    if ((reload < 0 || (!byHand && reload > 0.55f)) && best) {
        // An arm is never quite still.
        Vec3 d = mark - gun.p;
        yaw = atan2f(-d.x, -d.z) + 0.006f * sinf(clock * 2.1f);
        pitch = atan2f(d.y, sqrtf(d.x * d.x + d.z * d.z)) + 0.006f * sinf(clock * 2.9f);
        want = Look(yaw, pitch);
    }
    const float k = 1 - expf(-dt / speed), kl = 1 - expf(-dt / 0.09f);
    gun.p = gun.p + (place - gun.p) * k;
    gun.q = Slerp(gun.q, want, k);
    hand.p = hand.p + (left - hand.p) * kl;
    hand.q = Slerp(hand.q, leftTurn, kl);

    wait -= dt;
    if (reload < 0 && best) {
        Vec3 aim = Rotate(gun.q, { 0, 0, -1 }), d = mark - gun.p;
        d = d * (1 / Length(d));
        static float pull;
        if (pull > 0) {
            pull -= dt;
            raw->down[1][B_TRIGGER] = pull > 0;
        } else if (wait <= 0 && Dot(aim, d) > 0.9985f) {
            pull = 0.10f;
            wait = 0.42f + 0.12f * sinf(clock * 7);
            raw->down[1][B_TRIGGER] = true;
        }
    }
    if (g.ammo != before) Log("player: %d rounds, %d characters, mark %.2f %.2f %.2f\n", g.ammo, (int)g_characters.size(), mark.x, mark.y, mark.z);
    before = g.ammo;
    raw->down[0][B_GRIP] = grab;
    frame->hand[0] = frame->hand[1] = true;
    frame->aim[1] = frame->grip[1] = gun;
    frame->aim[0] = frame->grip[0] = hand;
}
