#include "player.h"
#include "game.h"
#include "menu.h"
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

// Two filters in a row: sets off and arrives gently, like a limb.
struct Limb {
    Pose at, half;
    void Move(const Pose &to, float time, float dt)
    {
        const float k = 1 - expf(-dt / (time * 0.55f));
        half = { Slerp(half.q, to.q, k), half.p + (to.p - half.p) * k };
        at = { Slerp(at.q, half.q, k), at.p + (half.p - at.p) * k };
    }
};

// Never still, never the same twice; about -1 to 1.
static float Sway(float t, float seed)
{
    return 0.5f * sinf(t * 1.1f + seed) + 0.3f * sinf(t * 2.3f + seed * 2.7f) + 0.2f * sinf(t * 4.1f + seed * 5.3f);
}

static Quat LookAt(Vec3 d) { return Look(atan2f(-d.x, -d.z), atan2f(d.y, sqrtf(d.x * d.x + d.z * d.z))); }

static float g_clock;

static void MoveHead(VrFrame *frame, float yaw, float pitch, float time, float dt, Vec3 lean = {})
{
    static Limb head = { { { 0, 0, 0, 1 }, {} }, { { 0, 0, 0, 1 }, {} } };
    const float t = g_clock;
    // The neck turns the eyes round a point behind and below them.
    Quat q = Look(yaw + 0.010f * Sway(t, 1), pitch + 0.008f * Sway(t, 2));
    Vec3 neck = { 0, -0.10f, 0.08f };
    Vec3 p = neck - Rotate(q, neck) + Vec3{ 0.012f * Sway(t * 0.7f, 3), 0.005f * Sway(t * 0.8f, 4), 0.008f * Sway(t * 0.6f, 5) } + lean;
    head.Move({ q, p }, time, dt);
    for (int e = 0; e < 2; e++) frame->eye[e] = Compose(head.at, { { 0, 0, 0, 1 }, { e ? 0.032f : -0.032f, 0, 0 } });
}

// The options film: open the panel, go through its rows, change some, look at the other page, and back to the game.
struct Step { float seconds; int row; float x; bool click; };
static const Step kTour[] = {
    { 1.3f, 0, 0.45f, false }, { 1.0f, 0, 0.60f, true },  { 1.0f, 1, 0.55f, true },  { 0.6f, 2, 0.50f, false },
    { 1.0f, 3, 0.55f, false }, { 0.6f, 4, 0.50f, false }, { 0.9f, 5, 0.93f, true },  { 0.9f, 6, 0.62f, true },
    { 0.7f, 7, 0.55f, false }, { 0.6f, 8, 0.50f, false }, { 1.0f, 9, 0.45f, true },  { 0.7f, 0, 0.40f, false },
    { 0.6f, 2, 0.50f, false }, { 0.6f, 4, 0.55f, false }, { 0.6f, 6, 0.50f, false }, { 0.9f, ACT_COUNT + 1, 0.40f, true },
    { 1.3f, 11, 0.45f, true },
};

static bool Tour(VrFrame *frame, RawButtons *raw, Limb *gun, Limb *hand, float dt)
{
    static const bool wanted = IniInt("player", 0) == 2;
    static int step = -1;
    static float t;
    const int steps = sizeof kTour / sizeof *kTour;
    if (!wanted || step >= steps) return false;
    if (step < 0) {
        if (g_clock < 2.2f) return false;
        const int b = g_settings.bind[ACT_MENU];
        raw->down[b < B_COUNT][b % B_COUNT] = g_clock < 2.35f;
        if (!MenuIsOpen() || g_clock < 2.35f) return false;
        step = 0;
        t = 0;
    }
    t += dt;
    if (t > kTour[step].seconds) {
        t = 0;
        if (++step >= steps) return false;
    }
    const Step &s = kTour[step];
    const Vec3 on = { (2 * s.x - 1) * kMenuHalfWidth, (1 - 2 * (166.0f + 60 * s.row) / kMenuH) * kMenuHalfHeight, 0 };
    const Vec3 mark = Compose(MenuPose(), { { 0, 0, 0, 1 }, on }).p;
    const Vec3 place = { 0.18f, -0.30f, -0.60f };
    const float shake = 0.004f;
    Quat aim = Mul(LookAt(mark - gun->at.p), Look(shake * Sway(g_clock, 6), shake * Sway(g_clock, 7)));
    gun->Move({ aim, place }, 0.13f, dt);
    hand->Move({ { 0.7071f, 0, 0, 0.7071f }, { -0.2f, -0.5f, -0.25f } }, 0.15f, dt);
    raw->down[1][B_TRIGGER] = s.click && t > s.seconds * 0.62f && t < s.seconds * 0.62f + 0.09f;
    MoveHead(frame, atan2f(-mark.x, -mark.z) * 0.5f, atan2f(mark.y, -mark.z) * 0.55f, 0.16f, dt, { 0, -0.05f, -0.42f });
    return true;
}

void PlayerMove(VrFrame *frame, RawButtons *raw, float dt)
{
    static const Pose rest = { { 0, 0, 0, 1 }, { 0.14f, -0.2f, -0.42f } }, hang = { { 0.7071f, 0, 0, 0.7071f }, { -0.2f, -0.5f, -0.25f } };
    static Limb arm = { rest, rest }, other = { hang, hang };
    Pose &gun = arm.at, &hand = other.at;
    static float wait = 1.5f, reload = -1, yaw, pitch, late;
    static Vec3 mark = {}, aimed = { 0, 0, -3 };
    static bool haveMark;
    static int before = -1;
    g_clock += dt;
    const float clock = g_clock;
    memset(raw, 0, sizeof *raw);
    auto show = [&] {
        frame->hand[0] = frame->hand[1] = true;
        frame->aim[1] = frame->grip[1] = gun;
        frame->aim[0] = frame->grip[0] = hand;
    };
    show();
    if (Tour(frame, raw, &arm, &other, dt)) return show();
    GameGun g = GameHeld();
    if (g.model < 0) return;
    const Clip &c = WeaponClip(g.model);
    const bool tube = g.model == MODEL_PUMP || g.model == MODEL_AUTO_SHOTGUN;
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
    if (best) {
        // The eyes find somebody first, the gun comes a moment later.
        if (Length(*best - mark) > 0.6f) late = 0.16f;
        mark = *best;
    }
    if ((late -= dt) <= 0) aimed = mark;
    // Head and shoulders turn towards what is aimed at.
    float headYaw = haveMark ? atan2f(-mark.x, -mark.z) * 0.8f : 0, headPitch = haveMark ? atan2f(mark.y, Length(mark)) * 0.7f : 0;
    float headTime = 0.15f;

    Vec3 place = { 0.14f, -0.19f, -0.42f };
    if (reload < 0 && g.ammo <= 0 && g.capacity > 0) reload = 0;
    static Quat want = rest.q;
    float speed = 0.11f, leftSpeed = 0.10f;
    Vec3 left = { -0.2f, -0.5f, -0.25f };
    Quat leftTurn = { 0.7071f, 0, 0, 0.7071f };
    bool grab = false;
    if (reload >= 0) {
        reload += dt;
        if (byHand && tube) {
            // Three shells from the belt into the tube, one after the other with a closed hand, then the pump or handle.
            const float r = reload, each = 1.05f, first = 0.35f, rack = first + 3 * each, n = (r - first) / each;
            const Vec3 see = r < rack ? Vec3{ 0.0f, -0.24f, -0.50f } : Vec3{ 0.02f, -0.16f, -0.5f };
            if (r < rack + 1.0f) {
                headYaw = headYaw * 0.4f + atan2f(-see.x, -see.z) * 0.6f;
                headPitch = atan2f(see.y, -see.z) * 0.75f;
                headTime = 0.18f;
            }
            place = { 0.09f, -0.10f, -0.40f };
            want = r < rack ? Look(0.30f, 0.30f) : Look(0.05f, 0.12f);
            speed = 0.10f;
            leftSpeed = 0.085f;
            Pose own = Inverse(Reload::ShellInHand(c, { { 0, 0, 0, 1 }, {} }));
            auto shell = [&](Vec3 off) { return Compose(Compose(gun, { { 0, 0, 0, 1 }, off }), own); };
            auto handle = [&](float back) { return Compose(gun, { Mul({ 0, 0.3007f, 0, 0.9537f }, { 0, 0, 0.70711f, 0.70711f }), c.slide + Vec3{ -0.01f, -0.03f, back } }); };
            const float start = g.model == MODEL_PUMP ? 0 : c.travel;
            Pose to = { leftTurn, { -0.2f, -0.6f, -0.15f } };  // the belt
            if (r < rack) {
                const float in = n > 0 ? (n - floorf(n)) * each : 0;
                if (in > 0.42f) to = shell({ -0.03f, -0.15f, 0.07f });
                if (in > 0.72f) to = shell({ 0, -0.04f, 0.01f });
                grab = r > first + 0.30f;
            } else {
                const float s = r - rack;
                to = handle(start);
                if (s > 0.42f) grab = true;
                if (s > 0.52f) to = handle(c.travel + 0.03f);
                if (s > 0.80f) to = handle(g.model == MODEL_PUMP ? -0.02f : c.travel + 0.03f);
                if (s > 0.95f) grab = g.model == MODEL_PUMP && s < 1.1f;
                if (s > 1.15f) to = { { 0.7071f, 0, 0, 0.7071f }, left = { -0.2f, -0.5f, -0.25f } };
                if (s > 1.3f) reload = -1, wait = 0.3f;
            }
            left = to.p;
            leftTurn = to.q;
        } else if (byHand) {
            // Down at the gun, over to the belt, back to the gun, and up at the enemy again.
            Vec3 see = reload > 0.45f && reload < 1.25f ? Vec3{ -0.09f, -0.36f, -0.42f } : Vec3{ 0.02f, -0.14f, -0.42f };
            if (reload < 2.95f) {
                headYaw = headYaw * 0.4f + atan2f(-see.x, -see.z) * 0.6f;
                headPitch = atan2f(see.y, -see.z) * 0.75f;
                headTime = 0.18f;
            }
            // Up where it can be seen: turned to show the grip while the magazine goes in, straight for the slide.
            const bool slideTurn = reload > 2.0f;
            place = { 0.07f, slideTurn ? -0.12f : -0.09f, -0.42f };
            want = slideTurn ? Look(-0.12f, 0.12f) : Look(0.35f, 0.25f);
            speed = 0.10f;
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
            raw->down[1][B_TRIGGER] = reload > 0.35f && reload < 0.5f;
            if (reload > 1.3f && g.ammo > 0) reload = -1, wait = 0.25f;
            else if (reload > 2.5f) reload = 0;
        }
    }
    if ((reload < 0 || (!byHand && reload > 0.55f)) && best) {
        // An arm is never quite still.
        Vec3 d = aimed - gun.p;
        yaw = atan2f(-d.x, -d.z) + 0.009f * Sway(clock, 6);
        pitch = atan2f(d.y, sqrtf(d.x * d.x + d.z * d.z)) + 0.009f * Sway(clock, 7);
        want = Look(yaw, pitch);
    }
    if (reload < 0 || !byHand) place = Rotate(Look(headYaw * 0.6f, 0), place);
    place = place + Vec3{ 0.004f * Sway(clock, 8), 0.004f * Sway(clock, 9), 0 };
    arm.Move({ want, place }, speed, dt);
    other.Move({ leftTurn, left }, leftSpeed, dt);
    MoveHead(frame, headYaw, headPitch, headTime, dt);

    wait -= dt;
    if (reload < 0 && best) {
        Vec3 aim = Rotate(gun.q, { 0, 0, -1 }), d = mark - gun.p;
        d = d * (1 / Length(d));
        static float pull;
        if (pull > 0) {
            pull -= dt;
            raw->down[1][B_TRIGGER] = pull > 0;
        } else if (wait <= 0 && Dot(aim, d) > 0.9985f) {
            pull = g.model == MODEL_MACHINE_PISTOL ? 0.55f : 0.10f;  // that one in bursts
            wait = pull + 0.32f + 0.12f * sinf(clock * 7);
            raw->down[1][B_TRIGGER] = true;
        }
    }
    if (g.ammo != before) Log("player: %d rounds, %d characters, mark %.2f %.2f %.2f\n", g.ammo, (int)g_characters.size(), mark.x, mark.y, mark.z);
    before = g.ammo;
    raw->down[0][B_GRIP] = grab;
    show();
}
