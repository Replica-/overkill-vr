// Per-eye matrices. The game uploads object-to-clip matrices (cWVP, registers c0-c3,
// one register per row). Its own projection can be read back out of any rigid object's
// matrix, so a draw can be moved to an eye without knowing the game's camera:
//     eye clip = eyeProjection * eyeView * inverse(gameProjection) * cWVP
#pragma once
#include "vr.h"

// clip.x = a * x, clip.y = b * y, clip.z = A * z + B, clip.w = z   (z forward)
struct GameProj {
    float a, b, A, B;
    bool valid;
};

inline float Dot3(const float *a, const float *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

inline bool IsPerspective(const float *m) { return Dot3(m + 12, m + 12) > 1e-8f; }

// Reads the projection out of m if the object is rigid or evenly scaled.
inline bool ReadProjection(const float *m, GameProj *out)
{
    float x = sqrtf(Dot3(m, m)), y = sqrtf(Dot3(m + 4, m + 4)), w = sqrtf(Dot3(m + 12, m + 12));
    if (w < 1e-4f || x < 1e-4f || y < 1e-4f) return false;
    const float eps = 2e-3f;
    if (fabsf(Dot3(m, m + 4)) > eps * x * y || fabsf(Dot3(m, m + 12)) > eps * x * w ||
        fabsf(Dot3(m + 4, m + 12)) > eps * y * w)
        return false;
    float ratio = x / y;                // the game always renders 16:9
    if (fabsf(ratio - 9.0f / 16.0f) > 0.01f) return false;
    out->a = x / w;
    out->b = y / w;
    out->A = Dot3(m + 8, m + 12) / (w * w);
    out->B = m[11] - out->A * m[15];
    out->valid = fabsf(out->B) > 1e-5f;
    return out->valid;
}

// The lens as read from one matrix is rounded a little differently from the next, and things in the same place would come
// out at different depths: holes in walls and floors. So one reading stands for all that are practically the same.
struct Lenses {
    GameProj known[8] = {};
    unsigned used[8] = {}, clock = 0;

    GameProj Same(const GameProj &p)
    {
        // Characters are stretched a little by their movement, and that shows as a lens of their own. Only what is
        // exactly 16:9 tells the lens; the others get the one that comes nearest.
        const bool exact = fabsf(p.b * 9 / (p.a * 16) - 1) < 1e-4f;
        const float limit = exact ? 1e-3f : 0.03f;
        int best = -1, oldest = 0;
        float miss = limit;
        clock++;
        for (int i = 0; i < 8; i++) {
            const GameProj &k = known[i];
            if (used[i] < used[oldest]) oldest = i;
            if (!k.valid || fabsf(p.A - k.A) > 1e-5f || fabsf(p.B - k.B) > 0.01f * fabsf(k.B)) continue;
            float m = fmaxf(fabsf(p.a / k.a - 1), fabsf(p.b / k.b - 1));
            if (m < miss) miss = m, best = i;
        }
        if (best < 0) {
            if (!exact) return p;
            known[best = oldest] = p;
        }
        used[best] = clock;
        return known[best];
    }
};

// Row-major matrix for one eye, from (x, y, w, 1) of the game's clip space to the eye's clip space.
// units = game units per metre. The game's depth is not used: worked back from it, places come out a little different
// from one object to the next, the more the further the eye is from the game's camera. The game draws its scenery twice
// in the same place, first black, and then the black showed.
// The third row holds (k, 0, 0, B): depth is made from the finished w, z = k * w + B, for the same reason. k = 1 (no far
// plane) and a B that adds to any distance without rounding make z and w agree to the last bit.
inline void EyeMatrix(const GameProj &g, const Pose &eye, const Fov &f, float units, float out[16])
{
    // inverse game projection: view = (cx/a, cy/b, cw, 1)
    float inv[16] = { 1 / g.a, 0, 0, 0, 0, 1 / g.b, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };

    // Inverse eye pose, mirrored from OpenXR's -z forward to the game's +z forward.
    Quat c = Conj(eye.q);
    Vec3 ax = Rotate(c, { 1, 0, 0 }), ay = Rotate(c, { 0, 1, 0 }), az = Rotate(c, { 0, 0, 1 });
    Vec3 t = Rotate(c, eye.p) * -units;
    float view[16] = { ax.x, ay.x, -az.x, t.x, ax.y, ay.y, -az.y, t.y, -ax.z, -ay.z, az.z, -t.z, 0, 0, 0, 1 };

    float sx = 2 / (f.r - f.l), sy = 2 / (f.u - f.d);
    float proj[16] = { sx, 0, -(f.r + f.l) / (f.r - f.l), 0, 0, sy, -(f.u + f.d) / (f.u - f.d), 0,
                       0, 0, g.A, g.B, 0, 0, 1, 0 };

    float tmp[16];
    auto mul = [](const float *l, const float *r, float *o) {
        for (int i = 0; i < 4; i++)
            for (int j = 0; j < 4; j++)
                o[i * 4 + j] = l[i * 4] * r[j] + l[i * 4 + 1] * r[4 + j] + l[i * 4 + 2] * r[8 + j] +
                               l[i * 4 + 3] * r[12 + j];
    };
    mul(view, inv, tmp);
    mul(proj, tmp, out);
    out[8] = fabsf(g.A - 1) < 5e-4f ? 1 : g.A;
    out[9] = out[10] = 0;
    out[11] = roundf(g.B * 512) / 512;
}

inline void Transform(const float eye[16], const float *wvp, float *out)
{
    for (int i = 0; i < 4; i += i == 1 ? 2 : 1)  // rows 0, 1 and 3
        for (int j = 0; j < 4; j++)
            out[i * 4 + j] = eye[i * 4] * wvp[j] + eye[i * 4 + 1] * wvp[4 + j] + eye[i * 4 + 2] * wvp[12 + j] +
                             (j == 3 ? eye[i * 4 + 3] : 0);
    for (int j = 0; j < 4; j++) out[8 + j] = eye[8] * out[12 + j] + (j == 3 ? eye[11] : 0);
}
