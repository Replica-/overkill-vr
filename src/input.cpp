// The game aims with GetCursorPos, reads mouse buttons through DirectInput and keys from
// window messages. All three are answered here with what the controller does, so the game code is untouched.

#include "input.h"
#include "hooks.h"
#include "game.h"
#include "controls.h"
#define DIRECTINPUT_VERSION 0x0800
#include <dinput.h>
#include <stdio.h>
#include <string.h>

static HWND g_window;
static bool g_active;                 // the controller (or a test) owns the pointer
static float g_x = 0.5f, g_y = 0.5f;  // pointer, 0..1 across the client area
static BYTE g_mouse[3];               // left, right, middle: 0x80 while held
static LONG g_wheel;                  // wheel movement not yet read by the game
static bool g_keys[256];              // virtual keys held

static BOOL(WINAPI *o_GetCursorPos)(POINT *);

// The game works in its own resolution, whatever size the window really has.
static POINT Pixel()
{
    SIZE s = GameSize();
    if (!s.cx) {
        RECT r = {};
        GetClientRect(g_window, &r);
        s = { r.right, r.bottom };
    }
    return { (LONG)(g_x * s.cx), (LONG)(g_y * s.cy) };
}

static unsigned g_cursorCalls, g_mouseCalls;

static BOOL WINAPI h_GetCursorPos(POINT *p)
{
    g_cursorCalls++;
    if (!g_active || !p) return o_GetCursorPos(p);
    *p = Pixel();
    return ClientToScreen(g_window, p);
}

typedef HRESULT(STDMETHODCALLTYPE *GetDeviceState_t)(IUnknown *, DWORD, void *);
static GetDeviceState_t o_GetDeviceState, o_GetKeyState;

static HRESULT STDMETHODCALLTYPE h_GetDeviceState(IUnknown *device, DWORD size, void *data)
{
    HRESULT hr = o_GetDeviceState(device, size, data);
    static DWORD seen[4];
    for (DWORD &s : seen) {
        if (s == size) break;
        if (!s) {
            s = size;
            Log("game reads an input device of %lu bytes (%08lx)\n", size, hr);
            break;
        }
    }
    g_mouseCalls++;
    if (!g_active || !data) return hr;
    // Without the focus the call fails; then only the controller counts.
    if (size == sizeof(DIMOUSESTATE) || size == sizeof(DIMOUSESTATE2)) {
        if (FAILED(hr)) memset(data, 0, size);
        auto m = (DIMOUSESTATE *)data;
        for (int i = 0; i < 3; i++) m->rgbButtons[i] |= g_mouse[i];
        static POINT last;
        POINT now = Pixel();
        m->lX = now.x - last.x;
        m->lY = now.y - last.y;
        last = now;
        m->lZ += g_wheel;
        g_wheel = 0;
        return DI_OK;
    }
    return hr;
}

static HRESULT STDMETHODCALLTYPE h_GetKeyState(IUnknown *device, DWORD size, void *data)
{
    HRESULT hr = o_GetKeyState(device, size, data);
    if (!g_active || !data || size != 256) return hr;
    if (FAILED(hr)) memset(data, 0, size);
    for (int i = 1; i < 256; i++)
        if (g_keys[i]) ((BYTE *)data)[MapVirtualKeyA(i, MAPVK_VK_TO_VSC) & 0xFF] = 0x80;
    return DI_OK;
}

void InputPointer(float *x, float *y)
{
    *x = g_x;
    *y = g_y;
}

void InputStart(HWND window)
{
    g_window = window;
    if (o_GetCursorPos) return;
    o_GetCursorPos = (BOOL(WINAPI *)(POINT *))PatchImport("USER32.dll", "GetCursorPos", 0, (void *)h_GetCursorPos);
    if (!o_GetCursorPos) o_GetCursorPos = GetCursorPos;

    // All devices of one kind share a method table, so hooking throw-away ones covers the
    // game's own no matter when it creates them.
    static const GUID iid = { 0xBF798030, 0x483A, 0x4DA2, { 0xAA, 0x99, 0x5D, 0x64, 0xED, 0x36, 0x97, 0x00 } };
    static const GUID mouse = { 0x6F1D2B60, 0xD5A0, 0x11CF, { 0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0, 0 } };
    HMODULE lib = GetModuleHandleA("dinput8.dll");
    auto create = lib ? (HRESULT(WINAPI *)(HINSTANCE, DWORD, REFIID, void **, IUnknown *))
                            GetProcAddress(lib, "DirectInput8Create")
                      : nullptr;
    IDirectInput8A *di = nullptr;
    IDirectInputDevice8A *dev = nullptr;
    if (create && SUCCEEDED(create(GetModuleHandleA(nullptr), DIRECTINPUT_VERSION, iid, (void **)&di, nullptr)) &&
        SUCCEEDED(di->CreateDevice(mouse, &dev, nullptr))) {
        HookMethod(dev, 9, h_GetDeviceState, &o_GetDeviceState);
        Log("DirectInput hooked\n");
    } else {
        Log("DirectInput could not be hooked\n");
    }
    if (dev) dev->Release();
    static const GUID keyboard = { 0x6F1D2B61, 0xD5A0, 0x11CF, { 0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0, 0 } };
    dev = nullptr;
    if (di && SUCCEEDED(di->CreateDevice(keyboard, &dev, nullptr))) {
        if ((*(void ***)dev)[9] != (void *)h_GetDeviceState) HookMethod(dev, 9, h_GetKeyState, &o_GetKeyState);
        Log("keyboard %s\n", o_GetKeyState ? "hooked" : "shares the mouse's methods");
        dev->Release();
    }
    if (di) di->Release();
}

static void Key(int vk, bool down)
{
    if (g_keys[vk] == down) return;
    g_keys[vk] = down;
    LPARAM scan = (LPARAM)MapVirtualKeyA(vk, MAPVK_VK_TO_VSC) << 16 | 1;
    PostMessageA(g_window, down ? WM_KEYDOWN : WM_KEYUP, vk, down ? scan : scan | 0xC0000000);
}

static bool g_test;

void InputPollTest()
{
    // "x y buttons key": pointer 0..1, buttons 1 left 2 right 4 middle 8 wheel up 16 wheel down, one
    // virtual key (0 none)
    char path[MAX_PATH];
    static int tick;
    if (++tick % 18 == 0 && IniInt("profile", 0)) {
        RECT r = {};
        GetClientRect(g_window, &r);
        BYTE *base = (BYTE *)GetModuleHandleA(nullptr) - 0x400000;
        Log("  input: test %d pointer %.2f %.2f, cursor read %u times, mouse %u, client %ldx%ld, game buttons %08lx size %ux%u\n",
            g_test, g_x, g_y, g_cursorCalls, g_mouseCalls, r.right, r.bottom, *(DWORD *)(base + 0x9D3888),
            *(WORD *)(base + 0x9C366C), *(WORD *)(base + 0x9C366E));
        BYTE *pads = *(BYTE **)(base + 0x99B700), *users = *(BYTE **)(base + 0x99B748);
        BYTE *types = users ? *(BYTE **)(users + 0x228) : nullptr;
        if (pads && types)
            Log("  pads %02x %02x %02x %02x | %02x %02x %02x %02x, control types %lu %lu, flags %02x %02x\n", pads[0x5c],
                pads[0x5d], pads[0x5e], pads[0x5f], pads[0x60], pads[0x61], pads[0x62], pads[0x63],
                *(DWORD *)(types + 0x1644), *(DWORD *)(types + 0x1650), users[0x217], users[0x219]);
        if (pads) {
            Log("  block");
            for (int i = 0; i < 0xC0; i += 4) Log(" %lx", *(DWORD *)(pads + i));
            Log("\n");
        }
        g_cursorCalls = g_mouseCalls = 0;
    }
    snprintf(path, sizeof path, "%s\\input.txt", OutDir());
    FILE *f = fopen(path, "r");
    if (!f) {  // hands the pointer back to the controller
        if (g_test) {
            g_test = g_active = false;
            for (int i = 1; i < 256; i++) Key(i, false);
            memset(g_mouse, 0, sizeof g_mouse);
        }
        return;
    }
    float x, y;
    int buttons, key;
    if (fscanf(f, "%f %f %d %d", &x, &y, &buttons, &key) == 4) {
        g_test = g_active = true;
        g_x = x;
        g_y = y;
        static int before;
        if (buttons & ~before & 8) g_wheel += WHEEL_DELTA;
        if (buttons & ~before & 16) g_wheel -= WHEEL_DELTA;
        before = buttons;
        for (int i = 0; i < 3; i++) g_mouse[i] = (buttons >> i) & 1 ? 0x80 : 0;
        for (int i = 1; i < 256; i++) Key(i, i == key);
    }
    fclose(f);
}

static int g_click;  // frames left of a press that the mod makes
static float g_clickX, g_clickY;

void InputClick(float x, float y)
{
    g_clickX = x;
    g_clickY = y;
    g_click = 60;
}

void InputFrame(const VrFrame &frame, const Pose &shift, const VrButtons &b, float a, float bScale, bool immersive)
{
    if (g_click > 0) {  // point, press, let go
        g_click--;
        g_active = true;
        g_x = g_clickX;
        g_y = g_clickY;
        g_mouse[0] = g_click >= 15 && g_click < 35 ? 0x80 : 0;
        return;
    }
    if (g_test) return;
    int h = b.hand;
    g_active = frame.active && frame.hand[h];
    if (!g_active) return;

    Vec3 dir = Rotate(frame.aim[h].q, { 0, 0, -1 }), from = frame.aim[h].p;
    bool off = false;  // pointing outside the picture
    if (immersive) {
        // Where the shot lands at a typical distance, seen from the game camera.
        static const float range = IniFloat("aim_distance", 6);
        Vec3 hit = from + dir * range;
        Pose ray;
        if (g_settings.crosshair != CROSS_GAME && GunRay(&ray)) {
            // Exactly what the barrel points at, however far that is.
            float reach = AimDistance();
            hit = ray.p + Rotate(ray.q, { 0, 0, -(reach > 0 ? reach : 50) });
        }
        hit = Compose(shift, { {}, hit }).p;  // the game aims with its own camera
        if (hit.z < -0.2f) {
            g_x = 0.5f + 0.5f * a * hit.x / -hit.z;
            g_y = 0.5f - 0.5f * bScale * hit.y / -hit.z;
        }
        off = hit.z >= -0.2f || fabsf(g_x - 0.5f) > 0.51f || fabsf(g_y - 0.5f) > 0.51f;
    } else if (dir.z < -0.05f) {
        float t = (kCinemaDistance + from.z) / -dir.z;
        Vec3 hit = from + dir * t;
        g_x = 0.5f + 0.5f * hit.x / kCinemaHalfWidth;
        g_y = 0.5f - 0.5f * hit.y / (kCinemaHalfWidth * 9 / 16);
    }
    g_x = fminf(fmaxf(g_x, 0), 1);
    g_y = fminf(fmaxf(g_y, 0), 1);

    // A light gun reloads when it is fired, or a button is pressed, off the screen.
    g_mouse[0] = b.fire && !off ? 0x80 : 0;
    g_mouse[1] = b.grenade ? 0x80 : 0;
    g_mouse[2] = off && !b.manual && (b.reload || b.fire) ? 0x80 : 0;
    Key('Q', b.change);
    Key(VK_ESCAPE, b.menu);
    Key(VK_RETURN, b.skip);
}
