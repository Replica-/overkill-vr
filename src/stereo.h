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

// Row-major clip-to-clip matrix for one eye. units = game units per metre.
inline void EyeMatrix(const GameProj &g, const Pose &eye, const Fov &f, float units, float out[16])
{
    // inverse game projection: view = (cx/a, cy/b, cw, (cz - A*cw)/B)
    float inv[16] = { 1 / g.a, 0, 0, 0, 0, 1 / g.b, 0, 0, 0, 0, 0, 1, 0, 0, 1 / g.B, -g.A / g.B };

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
}

inline void Transform(const float eye[16], const float *wvp, float *out)
{
    for (int i = 0; i < 4; i++)
        for (int j = 0; j < 4; j++)
            out[i * 4 + j] = eye[i * 4] * wvp[j] + eye[i * 4 + 1] * wvp[4 + j] + eye[i * 4 + 2] * wvp[8 + j] +
                             eye[i * 4 + 3] * wvp[12 + j];
}
