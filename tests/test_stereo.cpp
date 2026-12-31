// Checks the per-eye matrix maths against a camera built the ordinary way.
#include <string.h>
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

    // The game draws scenery twice in the same place, from different matrices. Seen from an eye a metre from its camera
    // the two must agree in depth about as well as they do in the game itself, or the black first one shows.
    Pose far_ = { { 0, sinf(h), 0, cosf(h) }, { 0.6f, 0.5f, -0.6f } };
    float worst = 0, usual = 0;  // steps of a 24-bit depth buffer
    for (int n = 0; n < 2000; n++) {
        const float turn = n * 0.0031f, c = cosf(turn), sn = sinf(turn);
        const double wp[3] = { 1900.0 + n % 37, 300.0 + n % 11, 2000.0 + n % 53 }, pt[3] = { n % 71 - 35.0, n % 29 - 14.0, n % 83 - 41.0 };
        // Camera 5 m or so from the vertex, looking at it along its turned z axis.
        const double cam[3] = { wp[0] - 500 * sn, wp[1] - 20, wp[2] - 500 * c };
        const double r[9] = { c, 0, -sn, 0, 1, 0, sn, 0, c };
        double z[2], z0[2];
        for (int k = 0; k < 2; k++) {
            float one[16];
            for (int j = 0; j < 4; j++) {
                double col[3];
                for (int i = 0; i < 3; i++)
                    col[i] = j < 3 ? r[i * 3 + j]
                                   : r[i * 3] * ((k ? wp[0] : 0) - cam[0]) + r[i * 3 + 1] * ((k ? wp[1] : 0) - cam[1]) + r[i * 3 + 2] * ((k ? wp[2] : 0) - cam[2]);
                one[j] = (float)(a * col[0]), one[4 + j] = (float)(b * col[1]);
                one[8 + j] = (float)(A * col[2] + (j == 3 ? B : 0)), one[12 + j] = (float)col[2];
            }
            GameProj own = {};
            ReadProjection(one, &own);
            if (fabsf(own.B - g.B) > 0.01f * fabsf(g.B)) printf("FAIL lens %g\n", own.B), failures++;
            EyeMatrix(g, far_, f, units, m);
            Transform(m, one, out);
            double p[4];
            for (int i = 0; i < 4; i++) {
                p[i] = out[i * 4 + 3];
                for (int j = 0; j < 3; j++) p[i] += (double)out[i * 4 + j] * (pt[j] + (k ? 0 : wp[j]));
            }
            z[k] = p[2] / p[3];
            for (int i = 2; i < 4; i++) {
                p[i] = one[i * 4 + 3];
                for (int j = 0; j < 3; j++) p[i] += (double)one[i * 4 + j] * (pt[j] + (k ? 0 : wp[j]));
            }
            z0[k] = p[2] / p[3];
        }
        worst = fmaxf(worst, (float)(fabs(z[0] - z[1]) * 16777216));
        usual = fmaxf(usual, (float)(fabs(z0[0] - z0[1]) * 16777216));
    }
    printf("same place, two matrices: at most %.1f depth steps apart, in the game %.1f\n", worst, usual);
    if (worst > 3 * usual) printf("FAIL depth\n"), failures++;

    // A crowd of stretched characters must not make the scenery's lens be read anew in the middle of a frame.
    Lenses lenses;
    GameProj scenery = {};
    for (int i = 0; i < 3000; i++) {
        const float r = (float)((i * 7919) % 1000) / 1000 - 0.5f;
        if (i % 3) {
            lenses.Same({ 0.8391f * (1 + 0.03f * r), 1.491733f * (1 + 0.005f * r), 1.000278f, -5.0014f, true });
            continue;
        }
        GameProj got = lenses.Same({ 0.8390996f * (1 + 2e-5f * r), 1.491733f, 1.000278f, -5.0014f + 4e-4f * r, true });
        if (!i) scenery = got;
        if (memcmp(&got, &scenery, sizeof got)) { printf("FAIL the lens changes, %d\n", i), failures++; break; }
        got = lenses.Same({ 0.8390996f, 1.491733f, 1.000278f, -5.301147f, true });
        if (fabsf(got.B + 5.301147f) > 1e-5f) { printf("FAIL the other lens is lost\n"), failures++; break; }
    }

    printf(failures ? "%d failures\n" : "stereo maths: all checks pass\n", failures);
    return failures != 0;
}
