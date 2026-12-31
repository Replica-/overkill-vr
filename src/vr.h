// Shared between the Direct3D 9 side (proxy.cpp) and the headset side (xr.cpp).
#pragma once
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <math.h>

void Log(const char *fmt, ...);
void IniText(const char *key, char *text, DWORD size);
int IniInt(const char *key, int fallback);
float IniFloat(const char *key, float fallback);
void ScreenSize(UINT *w, UINT *h);  // of the HUD and the cinema screen; the game itself uses 1920x1080

struct Vec3 { float x, y, z; };
struct Quat { float x, y, z, w; };
struct Pose { Quat q; Vec3 p; };        // OpenXR axes: x right, y up, -z forward, metres
struct Fov { float l, r, u, d; };       // tangents; l and d are negative

inline Vec3 operator+(Vec3 a, Vec3 b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
inline Vec3 operator-(Vec3 a, Vec3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
inline Vec3 operator*(Vec3 a, float s) { return { a.x * s, a.y * s, a.z * s }; }
inline Vec3 Cross(Vec3 a, Vec3 b)
{
    return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x };
}
inline Quat Conj(Quat q) { return { -q.x, -q.y, -q.z, q.w }; }
inline Quat Mul(Quat a, Quat b)
{
    return { a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
             a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z };
}
inline Vec3 Rotate(Quat q, Vec3 v)
{
    Vec3 u = { q.x, q.y, q.z };
    Vec3 t = Cross(u, v) * 2.0f;
    return v + t * q.w + Cross(u, t);
}
// Pose b, given in the frame of a, expressed in the parent frame of a.
inline Pose Compose(Pose a, Pose b) { return { Mul(a.q, b.q), a.p + Rotate(a.q, b.p) }; }
inline Pose Inverse(Pose a)
{
    Quat c = Conj(a.q);
    return { c, Rotate(c, a.p) * -1.0f };
}

// Everything the renderer needs to know for one frame. Poses are relative to the
// recentred origin, which stands for the game camera.
struct VrFrame {
    bool active;       // eye images are wanted this frame
    Pose eye[2];
    Fov fov[2];
    bool hand[2];      // left, right: tracked
    Pose aim[2], grip[2];
};

// What the renderer hands back when the frame is complete.
struct VrImages {
    HANDLE eye[2];     // shared handles of the finished eye images
    HANDLE hud;        // transparent HUD, premultiplied alpha
    HANDLE canvas;     // the game's complete flat picture
    bool immersive;    // false: show the canvas on a cinema screen
    bool loading;      // show the loading screen instead
    bool late;         // these are the pictures of the frame before
    float tanX, tanY;  // half-angle tangents of the game camera
    const char *save;  // tests: write the finished eye images to <save>_left.bmp, _right.bmp
};

// The barrel of the gun in the hand, from its muzzle along -z; false: none is held.
bool GunRay(Pose *ray);
// How far along it the world begins, in metres, measured a few frames ago; 0: nothing there.
float AimDistance();

struct VrButtons {
    bool fire, reload, change, grenade, menu, skip;
    bool manual;       // the hands do the reloading: reload is only the magazine button
    int hand;          // hand that holds the gun: 0 left, 1 right
};

bool XrStart();                                  // false: no headset; stay flat
void XrEyeSize(UINT *w, UINT *h);
const VrFrame &XrFrame();                        // frame being rendered now
const VrButtons &XrButtons();
void XrSubmit(const VrImages &images);           // ends this frame and starts the next
bool XrWorn();                                   // the headset is on somebody's head
bool XrReadPixel(HANDLE shared, float *value);    // of a 1x1 R32F texture, some frames late; false: not yet
void XrHaptic(int hand, float strength, float seconds);
