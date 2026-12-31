// Checks the per-eye matrix maths against a camera built the ordinary way.
#include <stdio.h>
#include "../src/stereo.h"

void Log(const char *, ...) {}
static int failures;
static void Near(const char *what, float got, float want, float tol)
{
    if (fabsf(got - want) > tol) {
        printf("FAIL %s: got %g, want %g\n", what, got, want);
        failures++;
    }
}

int main()
{
    // Game camera: 60 degree wide view, near 5, far 20000, 100 units per metre.
    const float a = 1.732f, b = a * 16 / 9, A = 20000.0f / 19995.0f, B = -5 * A, units = 100;
    // Object with rotation and scale 2 placed at (30, -20, 400) in view space.
    const float s = 2, co = 0.8f, si = 0.6f, pos[3] = { 30, -20, 400 };
    float mv[12] = { s * co, 0, s * si, pos[0], 0, s, 0, pos[1], -s * si, 0, s * co, pos[2] };
    float wvp[16];
    for (int j = 0; j < 4; j++) {
        wvp[j] = a * mv[j];
        wvp[4 + j] = b * mv[4 + j];
        wvp[8 + j] = A * mv[8 + j] + (j == 3 ? B : 0);
        wvp[12 + j] = mv[8 + j];
    }
    GameProj g = {};
    if (!ReadProjection(wvp, &g)) { printf("FAIL projection not recognised\n"); failures++; }
    Near("a", g.a, a, 1e-3f);
    Near("b", g.b, b, 1e-3f);
    Near("A", g.A, A, 1e-4f);
    Near("B", g.B, B, 2e-2f);

    // Eye turned 20 degrees left, 3 cm right, 5 cm up, 10 cm forward; lopsided lens.
    float h = 20 * 3.14159265f / 180 / 2;
    Pose eye = { { 0, sinf(h), 0, cosf(h) }, { 0.03f, 0.05f, -0.10f } };
    Fov f = { -1.3f, 0.9f, 1.1f, -1.2f };
    float m[16], out[16];
    EyeMatrix(g, eye, f, units, m);
    Transform(m, wvp, out);

    // Same vertex, worked out in OpenXR space.
    const float v[4] = { 5, -7, 11, 1 };
    float vs[3], clip[4];
    for (int i = 0; i < 3; i++)
        vs[i] = mv[i * 4] * v[0] + mv[i * 4 + 1] * v[1] + mv[i * 4 + 2] * v[2] + mv[i * 4 + 3];
    Vec3 world = { vs[0] / units, vs[1] / units, -vs[2] / units };
    Vec3 e = Rotate(Conj(eye.q), world - eye.p);
    float tx = e.x / -e.z, ty = e.y / -e.z;
    for (int i = 0; i < 4; i++)
        clip[i] = out[i * 4] * v[0] + out[i * 4 + 1] * v[1] + out[i * 4 + 2] * v[2] + out[i * 4 + 3];
    Near("ndc x", clip[0] / clip[3], (2 * tx - f.r - f.l) / (f.r - f.l), 1e-3f);
    Near("ndc y", clip[1] / clip[3], (2 * ty - f.u - f.d) / (f.u - f.d), 1e-3f);
    Near("depth w", clip[3], -e.z * units, 0.05f);
    Near("ndc z", clip[2] / clip[3], A + B / (-e.z * units), 1e-3f);

    printf(failures ? "%d failures\n" : "stereo maths: all checks pass\n", failures);
    return failures != 0;
}
