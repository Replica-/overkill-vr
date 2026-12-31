// d3d9.dll proxy for The House of the Dead: Overkill / The Typing of the Dead (32-bit).
//
// The game draws one flat picture:
//   shadow map -> scene (1280x720) -> bloom chain -> canvas (1920x1080, scene + HUD) -> window
// For VR every render target from the scene to the canvas gets a left and a right copy and
// each draw is repeated per eye with a corrected matrix (stereo.h). HUD draws go to a
// transparent layer of their own. Cutscenes and menus stay flat, on a cinema screen.

#include "stereo.h"
#include <d3d9.h>
#include <d3dcompiler.h>
#include <mmsystem.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>
#include "hooks.h"
#include "game.h"
#include "controls.h"
#include "input.h"
#include "profile.h"
#include "reload.h"
#include "steady.h"
#include "player.h"
#include "record.h"

static HMODULE g_self, g_real;
static char g_ini[MAX_PATH], g_testIni[MAX_PATH], g_out[MAX_PATH];
static FILE *g_log, *g_trace;
static unsigned g_frame, g_draw, g_captures;
static bool g_vr;  // images for a headset (or the simulator) are produced

void Log(const char *fmt, ...)
{
    if (!g_log) return;
    va_list a;
    va_start(a, fmt);
    vfprintf(g_log, fmt, a);
    va_end(a);
    fflush(g_log);
}

// Test settings, when there are any, come before the user's.
void IniText(const char *key, char *text, DWORD size)
{
    text[0] = 0;
    if (g_testIni[0]) GetPrivateProfileStringA("overkill_vr", key, "", text, size, g_testIni);
    if (!text[0]) GetPrivateProfileStringA("overkill_vr", key, "", text, size, g_ini);
}

float IniFloat(const char *key, float fallback)
{
    char text[32];
    IniText(key, text, sizeof text);
    return text[0] ? (float)atof(text) : fallback;
}

int IniInt(const char *key, int fallback)
{
    char text[32];
    IniText(key, text, sizeof text);
    return text[0] ? atoi(text) : fallback;
}

const char *OutDir() { return g_out; }

void ScreenSize(UINT *w, UINT *h)
{
    static const int height = g_settings.lines;
    *h = (UINT)(height < 720 ? 720 : height > 2160 ? 2160 : height) & ~1u;
    *w = (*h * 16 / 9 + 1) & ~1u;
}

#define HOOKED(ret, name, ...)                             \
    typedef ret(STDMETHODCALLTYPE *name##_t)(__VA_ARGS__); \
    static name##_t o_##name;                              \
    static ret STDMETHODCALLTYPE h_##name(__VA_ARGS__)

typedef IDirect3DDevice9 Dev;

HOOKED(HRESULT, SetRenderTarget, Dev *dev, DWORD i, IDirect3DSurface9 *s);
HOOKED(HRESULT, SetDepthStencilSurface, Dev *dev, IDirect3DSurface9 *s);
HOOKED(HRESULT, SetViewport, Dev *dev, const D3DVIEWPORT9 *v);
HOOKED(HRESULT, SetTexture, Dev *dev, DWORD stage, IDirect3DBaseTexture9 *t);
HOOKED(HRESULT, SetVertexShaderConstantF, Dev *dev, UINT reg, const float *data, UINT count);
HOOKED(HRESULT, Clear, Dev *dev, DWORD n, const D3DRECT *r, DWORD flags, D3DCOLOR c, float z, DWORD st);
HOOKED(HRESULT, StretchRect, Dev *dev, IDirect3DSurface9 *s, const RECT *sr, IDirect3DSurface9 *d,
       const RECT *dr, D3DTEXTUREFILTERTYPE f);
HOOKED(HRESULT, CreateTexture, Dev *dev, UINT w, UINT h, UINT l, DWORD u, D3DFORMAT f, D3DPOOL p,
       IDirect3DTexture9 **t, HANDLE *sh);

// ---- twin render targets ----------------------------------------------------

enum Kind { SCENE, POST, CANVAS };

struct Twin {
    Kind kind;
    UINT w, h;    // size the game knows
    UINT rw, rh;  // real size of the copies
    // SCENE, POST: left, right. CANVAS: complete picture, HUD layer.
    IDirect3DTexture9 *tex[2];
    IDirect3DSurface9 *surf[2];
    HANDLE share[2];
    // SCENE is drawn here, the eyes side by side, so that going from eye to eye is only another viewport:
    // switching targets for every object costs more than drawing it. Split() copies the halves to surf.
    IDirect3DSurface9 *wide;
    bool fresh;   // wide has something that surf has not
};

static std::map<void *, Twin *> g_twinOf;  // by game texture, game surface and copy surface
static std::map<std::pair<unsigned, IDirect3DSurface9 *>, IDirect3DSurface9 *> g_depth;  // (size and eye, the game's own)
static Twin *g_canvas;
static IDirect3DTexture9 *g_finalTex[2];
static IDirect3DSurface9 *g_finalSurf[2];
static HANDLE g_finalShare[2];
static UINT g_eyeW, g_eyeH;
static IDirect3DQuery9 *g_done;

// State as the game set it; the device may hold a copy's state instead.
static struct {
    IDirect3DSurface9 *rt, *ds;
    D3DVIEWPORT9 vp;
    Twin *twin;
    IDirect3DBaseTexture9 *tex[16];
    Twin *texTwin[16];
    float wvp[16];
} g_game;

static GameProj g_proj;
static float g_eyeMatrix[2][16];
static bool g_immersive;             // this frame is drawn per eye
static unsigned g_perspectiveDraws;  // in the scene, this frame
static bool g_eyeImage;              // eye images were completed this frame
static bool g_hudOld;                // the HUD layer still holds the frame before
static double g_firstFrame;
static char g_saveBase[MAX_PATH];    // set for one frame when a capture wants the eye images
static double g_msGpu, g_msPresent, g_msAim, g_msDraw;
static unsigned g_splits;            // copies out of a wide target
static unsigned g_drawn;             // draws since the last fps line  // time spent waiting, since the last fps line

static double Now()
{
    static LARGE_INTEGER f;
    LARGE_INTEGER t;
    if (!f.QuadPart) QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&t);
    return 1000.0 * t.QuadPart / f.QuadPart;
}

static Twin *Find(void *p)
{
    auto it = g_twinOf.find(p);
    return it == g_twinOf.end() ? nullptr : it->second;
}

static IDirect3DTexture9 *g_depthTex;
static float g_aimDistance;

float AimDistance() { return g_aimDistance; }

static IDirect3DSurface9 *DepthFor(Dev *dev, UINT w, UINT h, int side, IDirect3DSurface9 *own = nullptr)
{
    IDirect3DSurface9 *&s = g_depth[{ (w << 17) | (h << 1) | side, own }];
    if (!s && !g_depthTex && !side && w == 2 * g_eyeW && h == g_eyeH && IniInt("aim_depth", 1)) {  // one that a shader can read, to find what the gun points at
        if (SUCCEEDED(o_CreateTexture(dev, w, h, 1, D3DUSAGE_DEPTHSTENCIL, (D3DFORMAT)MAKEFOURCC('I', 'N', 'T', 'Z'),
                                      D3DPOOL_DEFAULT, &g_depthTex, nullptr)))
            g_depthTex->GetSurfaceLevel(0, &s);
        else
            Log("depth cannot be read: aiming at a fixed distance\n");
    }
    if (!s && FAILED(dev->CreateDepthStencilSurface(w, h, D3DFMT_D24S8, D3DMULTISAMPLE_NONE, 0, FALSE, &s, nullptr)))
        Log("depth %ux%u failed\n", w, h);
    return s;
}

static bool MakeTarget(Dev *dev, UINT w, UINT h, D3DFORMAT f, bool shared, IDirect3DTexture9 **t,
                       IDirect3DSurface9 **s, HANDLE *share)
{
    *share = nullptr;
    HRESULT hr = o_CreateTexture(dev, w, h, 1, D3DUSAGE_RENDERTARGET, f, D3DPOOL_DEFAULT, t, shared ? share : nullptr);
    if (FAILED(hr)) {
        Log("target copy %ux%u fmt=%d failed: %08lx\n", w, h, f, hr);
        return false;
    }
    (*t)->GetSurfaceLevel(0, s);
    return true;
}

static void AddTwin(Dev *dev, IDirect3DTexture9 *game, UINT w, UINT h, D3DFORMAT f)
{
    if (w == h) return;  // shadow map: the same for both eyes
    Twin *t = new Twin{};
    t->kind = w == 1280 && h == 720 ? SCENE : w >= 1920 ? CANVAS : POST;
    t->w = t->rw = w;
    t->h = t->rh = h;
    if (t->kind == SCENE) {
        t->rw = g_eyeW;
        t->rh = g_eyeH;
    } else if (t->kind == CANVAS) {
        ScreenSize(&t->rw, &t->rh);
    }
    bool shared = t->kind == CANVAS;
    if (shared) f = D3DFMT_A8R8G8B8;
    for (int i = 0; i < 2; i++)
        if (!MakeTarget(dev, t->rw, t->rh, f, shared, &t->tex[i], &t->surf[i], &t->share[i])) return;
    if (t->kind == SCENE && FAILED(dev->CreateRenderTarget(2 * t->rw, t->rh, f, D3DMULTISAMPLE_NONE, 0, FALSE, &t->wide, nullptr))) {
        Log("no room for a wide target\n");
        return;
    }
    IDirect3DSurface9 *s = nullptr;
    game->GetSurfaceLevel(0, &s);
    g_twinOf[game] = g_twinOf[s] = g_twinOf[t->surf[0]] = g_twinOf[t->surf[1]] = t;
    s->Release();
    if (t->kind == CANVAS) {
        // The game sometimes makes a second one, as large as its window. The one it draws to counts.
        if (!g_canvas) g_canvas = t;
        for (int i = 0; i < 2; i++)
            if (!g_finalSurf[i]) MakeTarget(dev, g_eyeW, g_eyeH, D3DFMT_A8R8G8B8, true, &g_finalTex[i], &g_finalSurf[i], &g_finalShare[i]);
    }
    Log("twin %s %ux%u -> %ux%u\n", t->kind == SCENE ? "scene" : t->kind == CANVAS ? "canvas" : "post", w, h,
        t->rw, t->rh);
}

// ---- drawing ----------------------------------------------------------------

// What the device really has, to leave out calls that change nothing.
static struct {
    IDirect3DSurface9 *rt, *ds;
    D3DVIEWPORT9 vp;
    bool wvpStale;  // c0-c3 hold an eye's matrix or an old one
} g_bound;

static void Target(Dev *dev, IDirect3DSurface9 *rt, IDirect3DSurface9 *ds)
{
    if (rt != g_bound.rt) {
        o_SetRenderTarget(dev, 0, rt);  // also resets the viewport
        g_bound.vp.Width = 0;
        g_bound.rt = rt;
    }
    if (ds != g_bound.ds) o_SetDepthStencilSurface(dev, ds);
    g_bound.ds = ds;
}

static void View(Dev *dev, const D3DVIEWPORT9 &v)
{
    if (!memcmp(&v, &g_bound.vp, sizeof v)) return;
    o_SetViewport(dev, &v);
    g_bound.vp = v;
}

static RECT Half(const Twin *t, int side)
{
    return { (LONG)(side * t->rw), 0, (LONG)((side + 1) * t->rw), (LONG)t->rh };
}

static void Split(Dev *dev, Twin *t)
{
    if (!t->fresh) return;
    t->fresh = false;
    g_splits++;
    for (int e = 0; e < (g_immersive ? 2 : 1); e++) {
        RECT r = Half(t, e);
        o_StretchRect(dev, t->wide, &r, t->surf[e], nullptr, D3DTEXF_NONE);
    }
}

static void Bind(Dev *dev, IDirect3DSurface9 *rt, IDirect3DSurface9 *ds, UINT w, UINT h, UINT rw, UINT rh,
                 UINT left = 0)
{
    Target(dev, rt, ds);
    D3DVIEWPORT9 v = g_game.vp;
    if (w != rw || h != rh) {
        v.X = v.X * rw / w;
        v.Y = v.Y * rh / h;
        v.Width = v.Width * rw / w;
        v.Height = v.Height * rh / h;
    }
    v.X += left;
    View(dev, v);
}

static void BindTwin(Dev *dev, Twin *t, int side)
{
    if (t->kind == SCENE) {
        Bind(dev, t->wide, DepthFor(dev, 2 * t->rw, t->rh, 0, g_game.ds), t->w, t->h, t->rw, t->rh, side * t->rw);
        t->fresh = true;
        return;
    }
    Bind(dev, t->surf[side], DepthFor(dev, t->rw, t->rh, side), t->w, t->h, t->rw, t->rh);
}

static void BindGame(Dev *dev)
{
    Target(dev, g_game.rt, g_game.ds);
    View(dev, g_game.vp);
}

// Which texture slots the pixel shader in use reads. The game leaves old ones bound.
static DWORD SlotsRead(Dev *dev)
{
    static std::map<IDirect3DPixelShader9 *, DWORD> known;
    IDirect3DPixelShader9 *ps = nullptr;
    dev->GetPixelShader(&ps);
    if (!ps) return ~0u;
    auto it = known.find(ps);
    if (it == known.end()) {  // keeps the shader, so that its address is not used again
        DWORD mask = 0;
        UINT size = 0;
        ps->GetFunction(nullptr, &size);
        std::vector<DWORD> code(size / 4);
        if (code.size() < 2 || FAILED(ps->GetFunction(code.data(), &size)) || (code[0] & 0xFFFF) < 0x200)
            mask = ~0u;
        else
            for (size_t i = 1; i < code.size() && code[i] != 0xFFFF;) {
                DWORD op = code[i] & 0xFFFF;
                if (op == D3DSIO_COMMENT) {
                    i += 1 + ((code[i] >> 16) & 0x7FFF);
                    continue;
                }
                if (op == D3DSIO_DCL && i + 2 < code.size()) {
                    DWORD r = code[i + 2], type = ((r >> 28) & 7) | ((r >> 8) & 0x18);
                    if (type == D3DSPR_SAMPLER) mask |= 1u << (r & 15);
                }
                i += 1 + ((code[i] >> 24) & 15);
            }
        it = known.emplace(ps, mask).first;
    } else
        ps->Release();
    return it->second;
}

static bool UseTextures(Dev *dev, int side)
{
    bool any = false;
    for (DWORD i = 0; i < 16; i++)
        if (Twin *t = g_game.texTwin[i]) {
            if (t->fresh && t != g_game.twin && (SlotsRead(dev) >> i & 1)) {
                Split(dev, t);
                static int shown;
                if (g_splits > 20 * 120 && shown++ < 40)
                    Log("  copy for slot %lu, target %ux%u kind %d, view %lux%lu\n", i, g_game.twin ? g_game.twin->w : 0,
                        g_game.twin ? g_game.twin->h : 0, g_game.twin ? g_game.twin->kind : -1, g_game.vp.Width, g_game.vp.Height);
            }
            o_SetTexture(dev, i, t->tex[t->kind == CANVAS ? 0 : side]);
            any = true;
        }
    return any;
}

static void RestoreTextures(Dev *dev)
{
    for (DWORD i = 0; i < 16; i++)
        if (g_game.texTwin[i]) o_SetTexture(dev, i, g_game.tex[i]);
}

static Steady g_steady;  // moves the player off the game's camera a little

static void UpdateEyes()
{
    static const float units = IniFloat("units_per_metre", 100);
    const VrFrame &f = XrFrame();
    for (int e = 0; e < 2; e++) EyeMatrix(g_proj, Compose(g_steady.shift, f.eye[e]), f.fov[e], units, g_eyeMatrix[e]);
}

// Has the game draw all the scenery the eyes can see, not only what its own narrower camera does.
static void LookWide()
{
    static const bool on = IniInt("wide_view", 1) != 0;
    if (!on) return;
    if (!g_immersive) return GameLookWide(0, 0);
    const VrFrame &f = XrFrame();
    float side = 0, up = 0;
    for (int e = 0; e < 2; e++)
        for (int i = 0; i < 4; i++) {  // the corners of the picture; the centre of an edge can lie further out
            for (float k : { 1.0f, 0.0f }) {
                Vec3 v = Rotate(Mul(g_steady.shift.q, f.eye[e].q), { (i & 1 ? f.fov[e].r : f.fov[e].l) * (i & 2 ? k : 1),
                                              (i & 2 ? f.fov[e].u : f.fov[e].d) * (i & 2 ? 1 : k), -1 });
                side = fmaxf(side, atan2f(fabsf(v.x), -v.z));
                up = fmaxf(up, atan2f(fabsf(v.y), -v.z));
            }
        }
    const float room = 0.10f, most = 1.48f;  // the head goes on turning until the picture is shown
    GameLookWide(fminf(side + room, most), fminf(up + room, most));
}

static bool g_cameraSeen;  // this frame
static Lenses g_lenses;

static void SeeCamera()
{
    g_cameraSeen = true;
    static double last;
    float dt = last ? fminf((float)(Now() - last) / 1000, 0.05f) : 0, c[48];
    last = Now();
    if (!g_immersive || !g_settings.steady || !GameCamera(c)) {
        g_steady.Reset();
    } else {
        // The columns of the first matrix are the camera's right, up and forward; the second begins with its place.
        static const float units = IniFloat("units_per_metre", 100);
        Quat q = TurnTo({ 1, 0, 0 }, { 0, 1, 0 }, { c[0], c[4], -c[8] }, { c[1], c[5], -c[9] });
        g_steady.Step({ q, { c[16] / units, c[17] / units, -c[18] / units } }, dt);
    }
    UpdateEyes();
    static FILE *log = IniInt("camera_log", 0) ? fopen((std::string(g_out) + "\\camera.bin").c_str(), "wb") : nullptr;
    float m[60] = { (float)Now(), (float)g_immersive, g_proj.a, g_proj.b };
    memcpy(m + 52, &g_steady.shift, sizeof g_steady.shift);
    if (log && GameCamera(m + 4)) fwrite(m, sizeof m, 1, log);
}

// Films: where the characters are. The bones carry the chest of the figure as it was modelled to about where it is now.
static Vec3 g_chest;
static bool g_haveChest;
static std::vector<Vec3> g_seen;

static void SeeBones(const float *b, UINT rows)
{
    g_chest = {};
    const UINT n = rows / 3;
    for (UINT i = 0; i < n; i++, b += 12)
        g_chest = g_chest + Vec3{ b[1] * 130 + b[3], b[5] * 130 + b[7], b[9] * 130 + b[11] } * (1.0f / n);
    g_haveChest = true;
}

static void SeeCharacter()
{
    g_haveChest = false;
    const float *m = g_game.wvp;
    float v[4];
    for (int i = 0; i < 4; i++) v[i] = m[i * 4] * g_chest.x + m[i * 4 + 1] * g_chest.y + m[i * 4 + 2] * g_chest.z + m[i * 4 + 3];
    Vec3 p = { v[0] / g_proj.a / 100, v[1] / g_proj.b / 100, -v[3] / 100 };
    p = Compose(Inverse(g_steady.shift), { {}, p }).p;
    for (auto &o : g_seen)
        if (Length(o - p) < 0.5f) return;
    g_seen.push_back(p);
}

static bool g_reloading;         // the game plays its own reload
static unsigned g_reloadFrame;   // the last frame without that
static UINT g_part[3];           // what is drawn: first index, base vertex, triangles

// While reloading the game shows arms and a gun hung just before the camera; the player has their own. They are
// what was not there before: a monster at arm's length was.
static bool GameArms(Dev *dev)
{
    struct Seen { unsigned first, last; bool arm; };
    static std::unordered_map<unsigned long long, Seen> seen;
    IDirect3DVertexBuffer9 *vb = nullptr;
    UINT offset, stride;
    dev->GetStreamSource(0, &vb, &offset, &stride);
    if (vb) vb->Release();
    unsigned long long key = (UINT_PTR)vb;
    for (UINT v : { offset, g_part[0], g_part[1], g_part[2] }) key = (key ^ v) * 0x100000001B3ull;
    if (seen.size() > 20000) seen.clear();
    auto [i, fresh] = seen.try_emplace(key, Seen{ g_frame, g_frame, false });
    if (!fresh && g_frame - i->second.last > 60) i->second.first = g_frame;
    i->second.last = g_frame;
    if (!g_reloading) return false;
    const float *m = g_game.wvp;
    if (m[15] > 250) i->second.first = 0, i->second.arm = false;  // comes from further away
    if (!(m[15] > -50 && m[15] < 130 && fabsf(m[3]) < 130 && fabsf(m[7]) < 130)) return false;
    i->second.arm |= i->second.first + 15 > g_reloadFrame;
    return i->second.arm;
}

static void GameMatrix(Dev *dev)
{
    if (g_bound.wvpStale) o_SetVertexShaderConstantF(dev, 0, g_game.wvp, 4);
    g_bound.wvpStale = false;
}

// For every puddle the game copies the whole scene to a second target, then draws the puddle with it. As long as
// only such surfaces were drawn since the last copy, that one still does: they lie beside each other.
static struct {
    Twin *from, *to;
    IDirect3DPixelShader9 *ps;
    bool good;       // `to` holds the scene as it was before the first puddle
    bool held;       // the game cleared `to` since; not done yet
    DWORD flags, stencil;
    D3DCOLOR colour;
    float z;
} g_copy;
static bool g_oneTriangle;  // this draw is a single triangle from memory: how the game covers a whole target
static unsigned g_saved;    // copies left out since the last fps line

static void ClearAll(Dev *dev, Twin *t, DWORD flags, D3DCOLOR c, float z, DWORD stencil)
{
    BindTwin(dev, t, 0);
    View(dev, { 0, 0, 2 * t->rw, t->rh, 0, 1 });
    o_Clear(dev, 0, nullptr, flags, c, z, stencil);
}

static void EndCopy(Dev *dev)
{
    if (g_copy.held) ClearAll(dev, g_copy.to, g_copy.flags, g_copy.colour, g_copy.z, g_copy.stencil);
    g_copy.held = g_copy.good = false;
}

// Before a draw to t. True: leave it out, its result is there already.
static bool SameCopy(Dev *dev, Twin *t)
{
    static const bool on = IniInt("one_copy", 1) != 0;
    Twin *from = g_game.texTwin[0];
    if (on && g_oneTriangle && t->kind == SCENE && from && from != t && from->kind == SCENE) {
        IDirect3DPixelShader9 *ps = nullptr;
        dev->GetPixelShader(&ps);
        if (ps) ps->Release();
        if (g_copy.good && g_copy.held && g_copy.to == t && g_copy.from == from && g_copy.ps == ps) {
            g_copy.held = false;
            g_saved++;
            return true;
        }
        EndCopy(dev);
        g_copy.from = from;
        g_copy.to = t;
        g_copy.ps = ps;
        g_copy.good = true;
        return false;
    }
    if (!g_copy.good) return false;
    if (t == g_copy.from && !g_copy.held)
        for (DWORD i = 0; i < 16; i++)
            if (g_game.texTwin[i] == g_copy.to && (SlotsRead(dev) >> i & 1)) return false;  // a puddle
    if (t == g_copy.from || t == g_copy.to || g_copy.held) EndCopy(dev);
    return false;
}

static std::vector<GameProj> g_frameLenses;  // changes in this frame
static unsigned g_behind;  // depth-only draws, for the log

template <class F> static HRESULT DrawScene(Dev *dev, F draw)
{
    Twin *t = g_game.twin;
    if (SameCopy(dev, t)) return D3D_OK;
    bool move = false;
    if (t->kind == SCENE && IsPerspective(g_game.wvp)) {
        g_perspectiveDraws++;
        GameProj p = {};
        if (ReadProjection(g_game.wvp, &p)) {
            p = g_lenses.Same(p);
            if (!g_proj.valid || memcmp(&p, &g_proj, sizeof p)) {
                g_proj = p;
                g_frameLenses.push_back(p);
                UpdateEyes();
            }
        }
        if (g_proj.valid && !g_cameraSeen) SeeCamera();
        move = g_immersive && g_proj.valid;
        if (move && GameArms(dev)) return D3D_OK;
        if (move && g_haveChest) SeeCharacter();
    }
    if (!move) GameMatrix(dev);
    // The game first fills in the depth of walls and floors, without colour, then draws them in the very same place.
    // The first is moved back by 64 steps of the depth buffer, so that rounding never lets it win: that left holes.
    DWORD colour = 0xF;
    if (move) dev->GetRenderState(D3DRS_COLORWRITEENABLE, &colour);
    const bool behind = !(colour & 7);
    if (behind) g_behind++;
    HRESULT hr = D3D_OK;
    static int last;  // begin with the eye that was drawn last: half as many changes
    const int eyes = g_immersive ? 2 : 1;
    for (int i = 0; i < eyes; i++) {
        const int e = eyes == 2 ? last ^ i : 0;
        if (i == eyes - 1) last = e;
        UseTextures(dev, e);
        BindTwin(dev, t, e);
        if (move) {
            float m[16];
            Transform(g_eyeMatrix[e], g_game.wvp, m);
            for (int j = 0; behind && j < 4; j++) m[8 + j] += m[12 + j] * (1 / 262144.0f);
            o_SetVertexShaderConstantF(dev, 0, m, 4);
        }
        hr = draw();
    }
    if (move) g_bound.wvpStale = true;
    RestoreTextures(dev);
    return hr;
}

// Where a flat quad lands on the canvas, -1..1.
struct Box {
    float x0, y0, x1, y1;
};

static Box BoxOf(D3DPRIMITIVETYPE t, UINT prims, const void *v, UINT stride)
{
    Box b = { 1e9f, 1e9f, -1e9f, -1e9f };
    UINT n = t == D3DPT_TRIANGLELIST ? prims * 3 : prims + 2;
    for (UINT i = 0; i < n && i < 64; i++) {
        auto p = (const float *)((const BYTE *)v + i * stride);
        const float *m = g_game.wvp;
        float x = m[0] * p[0] + m[1] * p[1] + m[2] * p[2] + m[3], y = m[4] * p[0] + m[5] * p[1] + m[6] * p[2] + m[7];
        b.x0 = fminf(b.x0, x);
        b.x1 = fmaxf(b.x1, x);
        b.y0 = fminf(b.y0, y);
        b.y1 = fmaxf(b.y1, y);
    }
    return b;
}

// The canvas holds the game's status displays, and effects that only make sense on a flat
// screen: film dirt and scratches, letterbox bars, fades.
enum Flat { STATUS, FILM, BAR, FADE, CROSS };
static Flat g_flat;
static bool g_letterbox;  // bars are in view: a cutscene

static Flat Sort(D3DPRIMITIVETYPE t, UINT prims, const void *v, UINT stride)
{
    if (t != D3DPT_TRIANGLEFAN && (t != D3DPT_TRIANGLESTRIP || prims != 2)) return STATUS;
    Box b = BoxOf(t, prims, v, stride);
    if (t == D3DPT_TRIANGLEFAN) {
        // The crosshair is a fan as well: larger than a speck, or right where the player points.
        float x, y;
        InputPointer(&x, &y);
        bool pointed = fabsf((b.x0 + b.x1) / 2 - (2 * x - 1)) < 0.02f && fabsf((b.y0 + b.y1) / 2 - (1 - 2 * y)) < 0.03f;
        if (pointed && g_settings.crosshair != CROSS_GAME) return CROSS;
        return b.y1 - b.y0 < 1 && (b.x1 - b.x0 > 0.12f || pointed) ? STATUS : FILM;
    }
    if (b.x0 > -0.999f || b.x1 < 0.999f) return STATUS;
    if (b.y0 < -0.999f && b.y1 > 0.999f) return FADE;
    if (b.x0 > -1.02f) return STATUS;
    if (b.y0 < 0.97f && b.y1 > -0.97f) g_letterbox = true;
    return BAR;
}

// Follows the barrel through the left eye's depth picture until it goes behind something.
static const char kAimShader[] = R"(
sampler2D depth : register(s0);
float4 from : register(c0);   // eye space, metres; w: game units per metre
float4 dir : register(c1);
float4 lens : register(c2);   // tangents to texture coordinates
float4 proj : register(c3);   // A, B
void vs(float4 p : POSITION, out float4 o : POSITION) { o = p; }
float behind(float t) {
    float3 q = from.xyz + dir.xyz * t;
    float z = max(-q.z, 0.01);
    float2 uv = q.xy / z * lens.xz + lens.yw;
    if (q.z > -0.05 || any(uv < 0) || any(uv > float2(0.5, 1))) return -1;
    float d = tex2Dlod(depth, float4(uv, 0, 0)).r - proj.x;
    float w = abs(d) < 1e-7 ? 1e6 : proj.y / d / from.w;
    return z - (w > 0 ? w : 1e6);
}
float4 ps() : COLOR {
    float t = 0.05, last = 0.05, found = 0;
    for (int i = 0; i < 72; i++) {
        float b = behind(t);
        if (found == 0 && b > 0 && b < max(0.6, (t - last) * 2)) found = t;
        if (found == 0) { last = t; t = t * 1.085 + 0.01; }
    }
    if (found > 0)
        for (int k = 0; k < 7; k++) {
            float mid = (last + found) / 2;
            if (behind(mid) > 0) found = mid; else last = mid;
        }
    return found;
}
)";

static void DrawPlain(Dev *dev, const float *corners);  // one triangle, past the hooks

static void MeasureAim(Dev *dev)
{
    static IDirect3DVertexShader9 *vs;
    static IDirect3DPixelShader9 *ps;
    static IDirect3DTexture9 *tex[3];
    static IDirect3DSurface9 *spot[3];
    static HANDLE share[3];
    static IDirect3DStateBlock9 *state;
    static bool failed;
    static unsigned n;
    Pose ray;
    if (g_settings.crosshair == CROSS_GAME || !g_immersive || !g_depthTex || !g_proj.valid || failed || !GunRay(&ray)) {
        g_aimDistance = 0;
        n = 0;
        return;
    }
    if (!ps) {
        failed = true;
        ID3DBlob *v = nullptr, *p = nullptr, *err = nullptr;
        if (FAILED(D3DCompile(kAimShader, sizeof kAimShader - 1, "aim", nullptr, nullptr, "vs", "vs_3_0", 0, 0, &v, &err)) ||
            FAILED(D3DCompile(kAimShader, sizeof kAimShader - 1, "aim", nullptr, nullptr, "ps", "ps_3_0", 0, 0, &p, &err))) {
            Log("aim shader: %s\n", err ? (char *)err->GetBufferPointer() : "?");
            return;
        }
        dev->CreateVertexShader((DWORD *)v->GetBufferPointer(), &vs);
        dev->CreatePixelShader((DWORD *)p->GetBufferPointer(), &ps);
        v->Release();
        p->Release();
        for (int i = 0; i < 3; i++)
            if (!MakeTarget(dev, 1, 1, D3DFMT_R32F, true, &tex[i], &spot[i], &share[i])) return;
        if (!vs || !ps || FAILED(dev->CreateStateBlock(D3DSBT_ALL, &state)))
            return;
        failed = false;
    }
    // The headset's device fetches the answer of two frames ago. Reading it back here (GetRenderTargetData)
    // makes the driver work in step with the game and costs half the frame rate, waiting for it or not.
    double before = Now();
    const unsigned slot = n % 3;
    if (n >= 3) XrReadPixel(share[(n + 1) % 3], &g_aimDistance);
    n++;
    static const float units = IniFloat("units_per_metre", 100);
    const VrFrame &frame = XrFrame();
    const Fov &f = frame.fov[0];
    Pose r = Compose(Inverse(frame.eye[0]), ray);
    Vec3 d = Rotate(r.q, { 0, 0, -1 });
    const float c[16] = { r.p.x, r.p.y, r.p.z, units, d.x, d.y, d.z, 0, 0.5f / (f.r - f.l), -0.5f * f.l / (f.r - f.l),
                          -1 / (f.u - f.d), f.u / (f.u - f.d), g_proj.A, g_proj.B, 0, 0 };
    state->Capture();
    Target(dev, spot[slot], nullptr);
    static const DWORD states[][2] = {
        { D3DRS_ZENABLE, 0 }, { D3DRS_ALPHABLENDENABLE, 0 }, { D3DRS_ALPHATESTENABLE, 0 }, { D3DRS_CULLMODE, D3DCULL_NONE },
        { D3DRS_SCISSORTESTENABLE, 0 }, { D3DRS_STENCILENABLE, 0 }, { D3DRS_COLORWRITEENABLE, 15 },
        { D3DRS_SRGBWRITEENABLE, 0 }, { D3DRS_FILLMODE, D3DFILL_SOLID }, { D3DRS_CLIPPLANEENABLE, 0 },
    };
    for (auto &s : states) dev->SetRenderState((D3DRENDERSTATETYPE)s[0], s[1]);
    o_SetTexture(dev, 0, g_depthTex);
    dev->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_POINT);
    dev->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
    dev->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
    dev->SetSamplerState(0, D3DSAMP_SRGBTEXTURE, 0);
    dev->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
    dev->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
    dev->SetVertexShader(vs);
    dev->SetPixelShader(ps);
    dev->SetPixelShaderConstantF(0, c, 4);
    dev->SetFVF(D3DFVF_XYZ);
    static const float tri[9] = { -1, -1, 0.5f, -1, 3, 0.5f, 3, -1, 0.5f };
    DrawPlain(dev, tri);
    o_SetTexture(dev, 0, nullptr);
    state->Apply();
    g_bound.vp.Width = 0;
    g_msAim += Now() - before;
}

template <class F> static HRESULT DrawCanvas(Dev *dev, F draw)
{
    if (g_canvas != g_game.twin) {
        g_canvas = g_game.twin;
        g_hudOld = true;
        Log("the game draws its screen at %ux%u\n", g_canvas->w, g_canvas->h);
    }
    if (g_hudOld) {
        // The game paints its scene over the old picture and never clears it; this layer has no scene.
        g_hudOld = false;
        MeasureAim(dev);
        Target(dev, g_canvas->surf[1], nullptr);
        View(dev, { 0, 0, g_canvas->rw, g_canvas->rh, 0, 1 });
        o_Clear(dev, 0, nullptr, D3DCLEAR_TARGET, 0, 1, 0);
    }
    GameMatrix(dev);
    BindTwin(dev, g_canvas, 0);
    bool scene = UseTextures(dev, 0);
    HRESULT hr = draw();
    DWORD blend = 0;
    dev->GetRenderState(D3DRS_ALPHABLENDENABLE, &blend);
    if (g_immersive && ((scene && !blend) || (blend && g_flat == FADE))) {
        for (int e = 0; e < 2; e++) {
            Bind(dev, g_finalSurf[e], nullptr, g_canvas->w, g_canvas->h, g_eyeW, g_eyeH);
            UseTextures(dev, e);
            draw();
        }
        g_eyeImage = true;
    } else if (g_immersive && blend && g_flat == STATUS) {
        // Ordinary blending into a transparent layer; alpha adds up as coverage.
        DWORD sep = 0, sa = 0, da = 0, op = 0, dst = 0;
        dev->GetRenderState(D3DRS_DESTBLEND, &dst);
        if (dst == D3DBLEND_INVSRCALPHA || dst == D3DBLEND_ONE) {
            dev->GetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, &sep);
            dev->GetRenderState(D3DRS_SRCBLENDALPHA, &sa);
            dev->GetRenderState(D3DRS_DESTBLENDALPHA, &da);
            dev->GetRenderState(D3DRS_BLENDOPALPHA, &op);
            dev->SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, TRUE);
            dev->SetRenderState(D3DRS_BLENDOPALPHA, D3DBLENDOP_ADD);
            dev->SetRenderState(D3DRS_SRCBLENDALPHA, dst == D3DBLEND_ONE ? D3DBLEND_ZERO : D3DBLEND_ONE);
            dev->SetRenderState(D3DRS_DESTBLENDALPHA, dst);
            BindTwin(dev, g_canvas, 1);
            draw();
            dev->SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, sep);
            dev->SetRenderState(D3DRS_SRCBLENDALPHA, sa);
            dev->SetRenderState(D3DRS_DESTBLENDALPHA, da);
            dev->SetRenderState(D3DRS_BLENDOPALPHA, op);
        }
    }
    RestoreTextures(dev);
    return hr;
}

static void TraceDraw(Dev *dev, const char *kind, UINT prims);

// The game blurs the whole picture whenever its camera turns quickly, on for one picture and off for the next. In a
// headset that is a flicker. One shader works out how blurred each place is; the last of its four settings is how much.
static bool IsBlurShader(IDirect3DPixelShader9 *ps)
{
    static std::unordered_map<IDirect3DPixelShader9 *, bool> known;
    auto [i, fresh] = known.try_emplace(ps, false);
    UINT n = 0;
    if (fresh) ps->AddRef();  // kept, so that no other shader gets this address
    if (fresh && SUCCEEDED(ps->GetFunction(nullptr, &n)) && n) {
        std::string code(n, 0);
        ps->GetFunction(code.data(), &n);
        i->second = code.find("cDoFSettings") != std::string::npos;
        if (i->second) Log("the game's blur is off\n");
    }
    return i->second;
}

static void NoBlur(Dev *dev)
{
    static const bool off = IniInt("game_blur", 0) == 0;
    IDirect3DPixelShader9 *ps = nullptr;
    if (!off || !g_immersive || FAILED(dev->GetPixelShader(&ps)) || !ps) return;
    float c[4];
    if (IsBlurShader(ps) && SUCCEEDED(dev->GetPixelShaderConstantF(5, c, 1)) && c[3] != 0) {
        c[3] = 0;
        dev->SetPixelShaderConstantF(5, c, 1);
    }
    ps->Release();
}

template <class F> static HRESULT Draw(Dev *dev, const char *kind, UINT prims, F draw)
{
    if (g_trace) TraceDraw(dev, kind, prims);
    if (!g_vr) return draw();
    static const bool timed = IniInt("profile_draws", 0) != 0;
    struct Timer {
        double from = timed ? Now() : 0;
        ~Timer() { if (timed) g_msDraw += Now() - from; g_drawn++; }
    } timer;
    if (g_game.twin && g_game.twin->kind == POST) NoBlur(dev);
    if (g_game.twin) return g_game.twin->kind == CANVAS ? DrawCanvas(dev, draw) : DrawScene(dev, draw);
    GameMatrix(dev);
    BindGame(dev);
    bool any = UseTextures(dev, 0);
    HRESULT hr = draw();
    if (any) RestoreTextures(dev);
    return hr;
}

// ---- captures for analysis ----------------------------------------------------

static void SaveSurface(Dev *dev, IDirect3DSurface9 *src, const char *name)
{
    char path[MAX_PATH];
    snprintf(path, sizeof path, "%s\\%s_%03u.bmp", g_out, name, g_captures);
    D3DSURFACE_DESC d;
    if (!src || FAILED(src->GetDesc(&d))) return;
    IDirect3DSurface9 *plain = nullptr, *sys = nullptr;
    HRESULT hr = dev->CreateRenderTarget(d.Width, d.Height, D3DFMT_A8R8G8B8, D3DMULTISAMPLE_NONE, 0, FALSE, &plain,
                                         nullptr);
    if (SUCCEEDED(hr)) hr = o_StretchRect(dev, src, nullptr, plain, nullptr, D3DTEXF_NONE);
    if (SUCCEEDED(hr))
        hr = dev->CreateOffscreenPlainSurface(d.Width, d.Height, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, &sys, nullptr);
    if (SUCCEEDED(hr)) hr = dev->GetRenderTargetData(plain, sys);
    D3DLOCKED_RECT lr;
    if (SUCCEEDED(hr) && SUCCEEDED(hr = sys->LockRect(&lr, nullptr, D3DLOCK_READONLY))) {
        if (FILE *f = fopen(path, "wb")) {
            BITMAPFILEHEADER fh = {};
            BITMAPINFOHEADER ih = {};
            ih.biSize = sizeof ih;
            ih.biWidth = (LONG)d.Width;
            ih.biHeight = -(LONG)d.Height;
            ih.biPlanes = 1;
            ih.biBitCount = 32;
            fh.bfType = 0x4D42;
            fh.bfOffBits = sizeof fh + sizeof ih;
            fh.bfSize = fh.bfOffBits + d.Width * d.Height * 4;
            fwrite(&fh, sizeof fh, 1, f);
            fwrite(&ih, sizeof ih, 1, f);
            for (UINT y = 0; y < d.Height; y++) fwrite((BYTE *)lr.pBits + y * lr.Pitch, 4, d.Width, f);
            fclose(f);
        }
        sys->UnlockRect();
    }
    if (FAILED(hr)) Log("saving %s failed: %08lx\n", name, hr);
    if (sys) sys->Release();
    if (plain) plain->Release();
}

template <class S> static void DumpShader(S *shader, const char *kind)
{
    static std::set<void *> dumped;
    if (!shader || !dumped.insert(shader).second) return;
    UINT size = 0;
    if (FAILED(shader->GetFunction(nullptr, &size)) || !size) return;
    BYTE *code = new BYTE[size];
    if (SUCCEEDED(shader->GetFunction(code, &size))) {
        char path[MAX_PATH];
        snprintf(path, sizeof path, "%s\\shaders\\%s_%p.bin", g_out, kind, (void *)shader);
        if (FILE *f = fopen(path, "wb")) {
            fwrite(code, 1, size, f);
            fclose(f);
        }
    }
    delete[] code;
}

static void TraceSurface(const char *what, DWORD index, IDirect3DSurface9 *s)
{
    if (!g_trace) return;
    D3DSURFACE_DESC d = {};
    if (s) s->GetDesc(&d);
    fprintf(g_trace, "%s %lu %p %ux%u fmt=%d ms=%d\n", what, index, (void *)s, d.Width, d.Height, d.Format,
            d.MultiSampleType);
}

static void TraceDraw(Dev *dev, const char *kind, UINT prims)
{
    IDirect3DVertexShader9 *vs = nullptr;
    IDirect3DPixelShader9 *ps = nullptr;
    dev->GetVertexShader(&vs);
    dev->GetPixelShader(&ps);
    DWORD z = 0, zw = 0, blend = 0, src = 0, dst = 0;
    dev->GetRenderState(D3DRS_ZENABLE, &z);
    dev->GetRenderState(D3DRS_ZWRITEENABLE, &zw);
    dev->GetRenderState(D3DRS_ALPHABLENDENABLE, &blend);
    dev->GetRenderState(D3DRS_SRCBLEND, &src);
    dev->GetRenderState(D3DRS_DESTBLEND, &dst);
    fprintf(g_trace, "draw %u %s prims=%u vs=%p ps=%p z=%lu zw=%lu blend=%lu src=%lu dst=%lu tex0=%p\n", g_draw++,
            kind, prims, (void *)vs, (void *)ps, z, zw, blend, src, dst, (void *)g_game.tex[0]);
    if (g_game.tex[0] && g_game.tex[0]->GetType() == D3DRTYPE_TEXTURE) {
        D3DSURFACE_DESC d = {};
        ((IDirect3DTexture9 *)g_game.tex[0])->GetLevelDesc(0, &d);
        fprintf(g_trace, "  tex0 %ux%u levels=%lu fmt=%d usage=%lx pool=%d\n", d.Width, d.Height,
                g_game.tex[0]->GetLevelCount(), d.Format, d.Usage, d.Pool);
    }
    GameProj own;
    if (IsPerspective(g_game.wvp) && ReadProjection(g_game.wvp, &own))
        fprintf(g_trace, "  lens A=%.8g B=%.7g eye %.6g %.6g %.6g shift %.4f %.4f %.4f\n", own.A, own.B, g_eyeMatrix[0][3],
                g_eyeMatrix[0][7], g_eyeMatrix[0][11], g_steady.shift.p.x, g_steady.shift.p.y, g_steady.shift.p.z);
    DWORD more[8] = {};
    static const D3DRENDERSTATETYPE which[8] = { D3DRS_COLORWRITEENABLE, D3DRS_ZFUNC, D3DRS_DEPTHBIAS, D3DRS_SLOPESCALEDEPTHBIAS,
                                                 D3DRS_STENCILENABLE, D3DRS_ALPHATESTENABLE, D3DRS_CULLMODE, D3DRS_FILLMODE };
    for (int i = 0; i < 8; i++) dev->GetRenderState(which[i], &more[i]);
    fprintf(g_trace, "  state colour=%lx zfunc=%lu bias=%lx slope=%lx stencil=%lu atest=%lu cull=%lu fill=%lu\n", more[0], more[1],
            more[2], more[3], more[4], more[5], more[6], more[7]);
    fputs("  tex", g_trace);
    for (int i = 1; i < 8; i++) fprintf(g_trace, " %p", (void *)g_game.tex[i]);
    static float now[32][4], before[32][4];
    dev->GetPixelShaderConstantF(0, now[0], 32);
    for (int i = 0; i < 32; i++)
        if (memcmp(now[i], before[i], 16))
            fprintf(g_trace, " p%d=%.4g,%.4g,%.4g,%.4g", i, now[i][0], now[i][1], now[i][2], now[i][3]);
    memcpy(before, now, sizeof now);
    fputc('\n', g_trace);
    DumpShader(vs, "vs");
    DumpShader(ps, "ps");
    if (vs) vs->Release();
    if (ps) ps->Release();
}

// ---- device hooks ---------------------------------------------------------------

static void FixPresent(D3DPRESENT_PARAMETERS *pp)
{
    if (!pp) return;
    Log("present params: %ux%u fmt=%d windowed=%d interval=%x swap=%d\n", pp->BackBufferWidth, pp->BackBufferHeight,
        pp->BackBufferFormat, pp->Windowed, pp->PresentationInterval, pp->SwapEffect);
    pp->Windowed = TRUE;
    pp->FullScreen_RefreshRateInHz = 0;
    // The headset sets the pace; waiting for the monitor as well would halve the rate.
    if (g_vr) pp->PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;
}

static void DropShadow()
{
    if (g_game.rt) g_game.rt->Release();
    if (g_game.ds) g_game.ds->Release();
    g_game.rt = g_game.ds = nullptr;
    g_game.twin = nullptr;
}

static void ReadShadow(Dev *dev)
{
    DropShadow();
    dev->GetRenderTarget(0, &g_game.rt);
    dev->GetDepthStencilSurface(&g_game.ds);
    dev->GetViewport(&g_game.vp);
    g_bound = {};
    g_bound.wvpStale = true;
    g_copy = {};
}

HOOKED(HRESULT, Reset, Dev *dev, D3DPRESENT_PARAMETERS *pp)
{
    FixPresent(pp);
    DropShadow();
    HRESULT hr = o_Reset(dev, pp);
    Log("Reset -> %08lx\n", hr);
    if (g_vr && SUCCEEDED(hr)) ReadShadow(dev);
    return hr;
}

// The headset side reads the surfaces from another device: wait until they are drawn.
static void WaitFor(IDirect3DQuery9 *q)
{
    double start = Now();
    while (q && q->GetData(nullptr, 0, D3DGETDATA_FLUSH) == S_FALSE && Now() - start < 100) YieldProcessor();
    g_msGpu += Now() - start;
}

// Copies of the finished pictures (left, right, HUD) of the last two frames. Showing the frame before lets
// the graphics card finish this one while the game already works on the next.
static struct Shot {
    IDirect3DTexture9 *tex[3];
    IDirect3DSurface9 *surf[3];
    HANDLE share[3];
    IDirect3DQuery9 *drawn;
    bool full;
} g_shots[2];
static int g_shotNow;

// True: the pictures of the frame before are complete and should be shown.
static bool KeepShot(Dev *dev, bool immersive)
{
    static const bool on = IniInt("overlap", 1) != 0;
    static bool failed;
    g_shotNow = !g_shotNow;
    Shot &s = g_shots[g_shotNow];
    s.full = false;
    if (!on || failed || !immersive) return false;
    IDirect3DSurface9 *from[3] = { g_finalSurf[0], g_finalSurf[1], g_canvas->surf[1] };
    for (int i = 0; i < 3; i++) {
        UINT w = i < 2 ? g_eyeW : g_canvas->rw, h = i < 2 ? g_eyeH : g_canvas->rh;
        if (!s.surf[i] && !MakeTarget(dev, w, h, D3DFMT_A8R8G8B8, true, &s.tex[i], &s.surf[i], &s.share[i])) failed = true;
        if (failed || FAILED(o_StretchRect(dev, from[i], nullptr, s.surf[i], nullptr, D3DTEXF_NONE))) return false;
    }
    if (!s.drawn && FAILED(dev->CreateQuery(D3DQUERYTYPE_EVENT, &s.drawn))) return false;
    s.drawn->Issue(D3DISSUE_END);
    s.drawn->GetData(nullptr, 0, D3DGETDATA_FLUSH);  // start now
    s.full = true;
    Shot &before = g_shots[!g_shotNow];
    if (before.full) WaitFor(before.drawn);
    return before.full;
}

// The headset shows the loading screen until the House of the Dead menu is there.
static bool g_menuDone = strstr(GetCommandLineA(), "worldname:") != nullptr, g_cover = !g_menuDone;

// The game always opens its Typing menu; House of the Dead has its own, one press away. Looks at a
// small copy of the picture for the two logos of the Typing menu (82 and 25 or more points match
// there, none on other screens) and presses the entry, once; before that it clicks the company logos away.
// Only in VR, however the game was started.
static void OpenShootingMenu(Dev *dev)
{
    static bool &done = g_menuDone;
    static int tries;
    static IDirect3DSurface9 *mini, *sys;
    if (done || g_frame % 45) return;
    const UINT W = 128, H = 72;
    if (!mini && (FAILED(dev->CreateRenderTarget(W, H, D3DFMT_A8R8G8B8, D3DMULTISAMPLE_NONE, 0, FALSE, &mini, nullptr)) ||
                   FAILED(dev->CreateOffscreenPlainSurface(W, H, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, &sys, nullptr)))) {
        done = true;
        return;
    }
    D3DLOCKED_RECT lr;
    if (FAILED(o_StretchRect(dev, g_canvas->surf[0], nullptr, mini, nullptr, D3DTEXF_NONE)) ||
        FAILED(dev->GetRenderTargetData(mini, sys)) || FAILED(sys->LockRect(&lr, nullptr, D3DLOCK_READONLY)))
        return;
    int title = 0, entry = 0;
    auto at = [&](UINT x, UINT y) { return (const BYTE *)lr.pBits + y * lr.Pitch + x * 4; };  // b, g, r
    for (UINT y = 5; y < 11; y++)
        for (UINT x = 3; x < 24; x++) title += at(x, y)[2] > 140 && at(x, y)[1] > 100 && at(x, y)[0] < 70;
    for (UINT y = 59; y < 65; y++)
        for (UINT x = 89; x < 107; x++) entry += at(x, y)[2] > 130 && at(x, y)[1] < 50 && at(x, y)[0] < 50;
    sys->UnlockRect();
    if (title > 40 && entry > 12 && tries < 4) {
        tries++;
        InputClick(0.76f, 0.85f);
        Log("opening the House of the Dead menu\n");
    } else if (tries) {
        done = true;  // from here on the menus are the player's
        Log("House of the Dead menu reached\n");
    } else if (g_cover && g_frame % 90 == 0) {
        InputClick(0.5f, 0.02f);  // nothing of any menu is there
    }
}

static void FinishVrFrame(Dev *dev)
{
    if (!g_canvas) return;
    bool immersive = g_immersive && g_eyeImage;
    bool late = KeepShot(dev, immersive);
    if (!late) {
        if (!g_done) dev->CreateQuery(D3DQUERYTYPE_EVENT, &g_done);
        if (g_done) g_done->Issue(D3DISSUE_END);
        WaitFor(g_done);
    }
    VrImages im = {};
    im.late = late;
    im.eye[0] = late ? g_shots[!g_shotNow].share[0] : g_finalShare[0];
    im.eye[1] = late ? g_shots[!g_shotNow].share[1] : g_finalShare[1];
    im.hud = late ? g_shots[!g_shotNow].share[2] : g_canvas->share[1];
    im.canvas = g_canvas->share[0];
    im.immersive = immersive;
    static double coverStart = Now();
    if (g_cover && (g_menuDone || immersive || Now() - coverStart > 60000)) g_cover = false;
    im.loading = g_cover;
    im.tanX = g_proj.valid ? 1 / g_proj.a : 1;
    im.tanY = g_proj.valid ? 1 / g_proj.b : 0.5625f;
    im.save = g_saveBase[0] ? g_saveBase : nullptr;
    static const bool free = IniInt("free_running", 1) != 0;
    if (free) GameFreeRunning();
    GameStayAwake();
    if (g_immersive) GameJoin();
    g_reloading = GameHeld().reloading;
    if (!g_reloading) g_reloadFrame = g_frame;
    static const int first = IniInt("weapon1", -1), second = IniInt("weapon2", -1);
    static bool playing;
    playing |= g_perspectiveDraws > 0;
    if (first > 0 && !playing) GameLoadout(first, second);
    XrSubmit(im);
    g_saveBase[0] = 0;

    if (!g_immersive) OpenShootingMenu(dev);

    // Decide how the next frame is drawn.
    static const int cinema = IniInt("cinema", 0);  // 0 automatic, 1 always, 2 never
    bool world = g_perspectiveDraws > 8 && g_proj.valid;
    // The bars slide in and out; the screen comes at once and goes after they are gone.
    static int cutscene;
    cutscene = g_letterbox ? 10 : cutscene ? cutscene - 1 : 0;
    g_letterbox = false;
    bool next = world && XrFrame().active && !GamePaused() && (cinema == 2 || (cinema == 0 && !cutscene));
    if (next != g_immersive) Log("frame %u: %s (a=%g)\n", g_frame, next ? "immersive" : "cinema", g_proj.a);
    g_immersive = next;
    g_perspectiveDraws = 0;
    g_eyeImage = false;
    g_hudOld = true;
    if (g_proj.valid) UpdateEyes();
    static const bool lens = IniInt("trace_lens", 0) != 0;
    if (lens && g_immersive) {
        std::vector<GameProj> own;
        for (auto &p : g_frameLenses) {
            bool seen = false;
            for (auto &o : own) seen |= !memcmp(&o, &p, sizeof p);
            if (!seen) own.push_back(p);
        }
        Log("lenses %u at %.3f:", (unsigned)own.size(), RecordSeconds());
        for (auto &p : own) Log(" %.6g/%.7g/%.7g", p.a, p.b, p.B);
        Log("\n");
    }
    g_frameLenses.clear();
    g_cameraSeen = false;
    g_characters.swap(g_seen);
    g_seen.clear();
    LookWide();
    GameCameraShake(!g_settings.steady || !g_vr);
    InputFrame(XrFrame(), g_steady.shift, g_cover ? VrButtons() : XrButtons(), g_proj.a, g_proj.b, g_immersive);
}

HOOKED(HRESULT, Present, Dev *dev, const RECT *s, const RECT *d, HWND w, const RGNDATA *r)
{
    if (g_vr) EndCopy(dev);
    static double lastFrame, worst;
    static unsigned slow;  // frames too long for 90 Hz
    double took = lastFrame ? Now() - lastFrame : 0;
    lastFrame = Now();
    worst = took > worst ? took : worst;
    slow += took > 1000 / 90.0 + 0.5;
    char path[MAX_PATH];
    if (g_trace) {
        fclose(g_trace);
        g_trace = nullptr;
        IDirect3DSurface9 *bb = nullptr;
        if (SUCCEEDED(dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &bb))) {
            SaveSurface(dev, bb, "frame");
            bb->Release();
        }
        if (g_vr) snprintf(g_saveBase, sizeof g_saveBase, "%s\\eye_%03u", g_out, g_captures);
        if (g_vr && g_immersive) SaveSurface(dev, g_canvas->surf[1], "hud");
        if (IniInt("objects", 0)) {
            snprintf(path, sizeof path, "%s\\objects_%03u.txt", g_out, g_captures);
            ProfileObjects(path);
            snprintf(path, sizeof path, "%s\\data_%03u.bin", g_out, g_captures);
            ProfileData(path);
        }
        Log("capture %u done at frame %u, %u draws, immersive=%d a=%g b=%g\n", g_captures, g_frame, g_draw,
            g_immersive, g_proj.a, g_proj.b);
        g_captures++;
    }
    double before = Now();
    if (!g_firstFrame) g_firstFrame = before;
    static const bool sample = IniInt("profile_sample", 0) != 0;
    if (sample) ProfileSamples();
    HRESULT hr = o_Present(dev, s, d, w, r);
    g_msPresent += Now() - before;
    if (g_vr) FinishVrFrame(dev);
    g_frame++;
    static IDirect3DTexture9 *extra;
    if (g_vr && g_frame == 30 && IniInt("test_canvas", 0))  // tests: the game sometimes makes a second screen
        dev->CreateTexture(2560, 1440, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &extra, nullptr);
    static double mark = Now();
    if (g_frame % 120 == 0) {
        double ms = (Now() - mark) / 120;
        Log("frame %u: %.1f fps, %.2f ms = gpu wait %.2f + present %.2f + rest %.2f (aim %.2f, draws %.2f for %u, %u copies, %u left out, %u depth only) worst %.1f ms, %u slow\n", g_frame, 1000 / ms, ms,
            g_msGpu / 120, g_msPresent / 120, ms - (g_msGpu + g_msPresent) / 120, g_msAim / 120, g_msDraw / 120, g_drawn / 120, g_splits / 120, g_saved / 120, g_behind / 120, worst, slow);
        worst = slow = 0;
        g_msGpu = g_msPresent = g_msAim = g_msDraw = 0;
        g_drawn = g_splits = g_saved = g_behind = 0;
        ProfileReport();
        mark = Now();
    }
    static const int every = IniInt("capture_every", 0);
    static const bool blinks = IniInt("trace_blinks", 0) != 0;
    if (!g_trace && ((every && g_frame % every == 0) || (blinks && g_captures < 12 && RecordBlink()))) {
        snprintf(path, sizeof path, "%s\\trace_%03u.txt", g_out, g_captures);
        g_trace = fopen(path, "w");
        g_draw = 0;
    }
    if (g_frame % 5 == 0 && g_out[0]) {
        InputPollTest();
        snprintf(path, sizeof path, "%s\\capture", g_out);
        if (GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES && DeleteFileA(path)) {
            snprintf(path, sizeof path, "%s\\trace_%03u.txt", g_out, g_captures);
            g_trace = fopen(path, "w");
            g_draw = 0;
        }
    }
    return hr;
}

// A shareable (Ex) device has no managed pool; dynamic default-pool resources lock the same way.
static void Unmanage(D3DPOOL *pool, DWORD *usage)
{
    if (g_vr && *pool == D3DPOOL_MANAGED) {
        *pool = D3DPOOL_DEFAULT;
        *usage |= D3DUSAGE_DYNAMIC;
    }
}

// Managed textures have tightly packed rows and the game relies on it; dynamic ones are padded
// to 128 bytes a row. Where that differs the game gets a packed buffer, copied on unlock.
static UINT PackedRow(const D3DSURFACE_DESC &d)
{
    switch (d.Format) {
    case D3DFMT_A8R8G8B8: case D3DFMT_X8R8G8B8: case D3DFMT_A8B8G8R8: case D3DFMT_R32F: return d.Width * 4;
    case D3DFMT_A4R4G4B4: case D3DFMT_A1R5G5B5: case D3DFMT_X1R5G5B5: case D3DFMT_R5G6B5: case D3DFMT_A8L8:
        return d.Width * 2;
    case D3DFMT_A8: case D3DFMT_L8: return d.Width;
    default: return 0;
    }
}

struct Packed {
    std::vector<BYTE> data;
    BYTE *real;
    UINT pitch, row, rows;
};
static std::map<std::pair<void *, UINT>, Packed> g_packed;
static std::mutex g_packedLock;

HOOKED(HRESULT, LockRect, IDirect3DTexture9 *t, UINT level, D3DLOCKED_RECT *r, const RECT *area, DWORD flags)
{
    HRESULT hr = o_LockRect(t, level, r, area, flags);
    D3DSURFACE_DESC d;
    if (FAILED(hr) || area || FAILED(t->GetLevelDesc(level, &d)) || !(d.Usage & D3DUSAGE_DYNAMIC)) return hr;
    UINT row = PackedRow(d);
    if (!row || (UINT)r->Pitch <= row) return hr;
    std::lock_guard<std::mutex> hold(g_packedLock);
    Packed &p = g_packed[{ t, level }];
    p.real = (BYTE *)r->pBits;
    p.pitch = (UINT)r->Pitch;
    p.row = row;
    p.rows = d.Height;
    p.data.resize(row * d.Height);
    for (UINT y = 0; y < p.rows; y++) memcpy(&p.data[y * row], p.real + y * p.pitch, row);
    r->pBits = p.data.data();
    r->Pitch = (INT)row;
    return hr;
}

HOOKED(HRESULT, UnlockRect, IDirect3DTexture9 *t, UINT level)
{
    {
        std::lock_guard<std::mutex> hold(g_packedLock);
        auto it = g_packed.find({ t, level });
        if (it != g_packed.end()) {
            Packed &p = it->second;
            for (UINT y = 0; y < p.rows; y++) memcpy(p.real + y * p.pitch, &p.data[y * p.row], p.row);
            g_packed.erase(it);
        }
    }
    return o_UnlockRect(t, level);
}

static HRESULT STDMETHODCALLTYPE h_CreateTexture(Dev *dev, UINT w, UINT h, UINT l, DWORD u, D3DFORMAT f, D3DPOOL p,
                                                 IDirect3DTexture9 **t, HANDLE *sh)
{
    Unmanage(&p, &u);
    double before = Now();
    HRESULT hr = o_CreateTexture(dev, w, h, l, u, f, p, t, sh);
    if (g_vr && SUCCEEDED(hr) && !o_LockRect) {
        HookMethod(*t, 19, h_LockRect, &o_LockRect);
        HookMethod(*t, 20, h_UnlockRect, &o_UnlockRect);
    }
    ProfileCreate(Now() - before, SUCCEEDED(hr) ? *t : nullptr);
    if (FAILED(hr)) Log("CreateTexture %ux%u levels=%u usage=%lx fmt=%d pool=%d -> %08lx\n", w, h, l, u, f, p, hr);
    if (g_vr && SUCCEEDED(hr) && t && *t) {
        g_twinOf.erase(*t);
        if (u & D3DUSAGE_RENDERTARGET) AddTwin(dev, *t, w, h, f);
    }
    return hr;
}

HOOKED(HRESULT, CreateVolumeTexture, Dev *dev, UINT w, UINT h, UINT d, UINT l, DWORD u, D3DFORMAT f, D3DPOOL p,
       IDirect3DVolumeTexture9 **t, HANDLE *sh)
{
    Unmanage(&p, &u);
    HRESULT hr = o_CreateVolumeTexture(dev, w, h, d, l, u, f, p, t, sh);
    if (FAILED(hr)) Log("CreateVolumeTexture %ux%ux%u fmt=%d -> %08lx\n", w, h, d, f, hr);
    return hr;
}

HOOKED(HRESULT, CreateCubeTexture, Dev *dev, UINT e, UINT l, DWORD u, D3DFORMAT f, D3DPOOL p,
       IDirect3DCubeTexture9 **t, HANDLE *sh)
{
    Unmanage(&p, &u);
    HRESULT hr = o_CreateCubeTexture(dev, e, l, u, f, p, t, sh);
    if (FAILED(hr)) Log("CreateCubeTexture %u fmt=%d -> %08lx\n", e, f, hr);
    return hr;
}

HOOKED(HRESULT, CreateVertexBuffer, Dev *dev, UINT n, DWORD u, DWORD fvf, D3DPOOL p, IDirect3DVertexBuffer9 **b,
       HANDLE *sh)
{
    Unmanage(&p, &u);
    HRESULT hr = o_CreateVertexBuffer(dev, n, u, fvf, p, b, sh);
    if (FAILED(hr)) Log("CreateVertexBuffer %u usage=%lx -> %08lx\n", n, u, hr);
    return hr;
}

HOOKED(HRESULT, CreateIndexBuffer, Dev *dev, UINT n, DWORD u, D3DFORMAT f, D3DPOOL p, IDirect3DIndexBuffer9 **b,
       HANDLE *sh)
{
    Unmanage(&p, &u);
    HRESULT hr = o_CreateIndexBuffer(dev, n, u, f, p, b, sh);
    if (FAILED(hr)) Log("CreateIndexBuffer %u usage=%lx -> %08lx\n", n, u, hr);
    return hr;
}

static HRESULT STDMETHODCALLTYPE h_StretchRect(Dev *dev, IDirect3DSurface9 *s, const RECT *sr, IDirect3DSurface9 *d,
                                               const RECT *dr, D3DTEXTUREFILTERTYPE f)
{
    TraceSurface("stretch-from", 0, s);
    TraceSurface("stretch-to", 0, d);
    Twin *ts = g_vr ? Find(s) : nullptr, *td = g_vr ? Find(d) : nullptr;
    if (!ts && !td) return o_StretchRect(dev, s, sr, d, dr, f);
    EndCopy(dev);
    HRESULT hr = D3D_OK;
    for (int e = 0; e < (td && td->kind != CANVAS && g_immersive ? 2 : 1); e++)
    {
        if (ts) Split(dev, ts);
        RECT half = td && td->kind == SCENE ? Half(td, e) : RECT{};
        if (td && td->kind == SCENE) td->fresh = true;
        hr = o_StretchRect(dev, ts ? ts->surf[ts->kind == CANVAS ? 0 : e] : s, ts && ts->rw != ts->w ? nullptr : sr,
                           td && td->kind == SCENE ? td->wide : td ? td->surf[e] : d,
                           td && td->kind == SCENE ? &half : td && td->rw != td->w ? nullptr : dr, D3DTEXF_LINEAR);
    }
    return hr;
}

static HRESULT STDMETHODCALLTYPE h_SetRenderTarget(Dev *dev, DWORD i, IDirect3DSurface9 *s)
{
    TraceSurface("target", i, s);
    if (!g_vr || i || !s) return o_SetRenderTarget(dev, i, s);
    s->AddRef();
    if (g_game.rt) g_game.rt->Release();
    g_game.rt = s;
    g_game.twin = Find(s);
    D3DSURFACE_DESC d;
    s->GetDesc(&d);
    if (g_game.twin) {
        d.Width = g_game.twin->w;
        d.Height = g_game.twin->h;
    }
    g_game.vp = { 0, 0, d.Width, d.Height, 0, 1 };
    return D3D_OK;
}

static HRESULT STDMETHODCALLTYPE h_SetDepthStencilSurface(Dev *dev, IDirect3DSurface9 *s)
{
    TraceSurface("depth", 0, s);
    if (!g_vr) return o_SetDepthStencilSurface(dev, s);
    if (s) s->AddRef();
    if (g_game.ds) g_game.ds->Release();
    g_game.ds = s;
    return D3D_OK;
}

static HRESULT STDMETHODCALLTYPE h_Clear(Dev *dev, DWORD n, const D3DRECT *r, DWORD flags, D3DCOLOR c, float z,
                                         DWORD st)
{
    if (g_trace) fprintf(g_trace, "clear n=%lu flags=%lx color=%08lx z=%g\n", n, flags, c, z);
    if (!g_vr) return o_Clear(dev, n, r, flags, c, z, st);
    Twin *t = g_game.twin;
    if (!t) {
        BindGame(dev);
        return o_Clear(dev, n, r, flags, c, z, st);
    }
    if (t->rw != t->w) {
        n = 0;
        r = nullptr;
    }
    HRESULT hr = D3D_OK;
    for (int e = 0; e < 2; e++) {
        if (t->kind == SCENE && !g_game.vp.X && !g_game.vp.Y && g_game.vp.Width == t->w && g_game.vp.Height == t->h) {
            if (g_copy.good && t == g_copy.to && (flags & D3DCLEAR_TARGET)) {
                g_copy.held = true;
                g_copy.flags = flags;
                g_copy.colour = c;
                g_copy.z = z;
                g_copy.stencil = st;
                return D3D_OK;
            }
            if (g_copy.good && t == g_copy.from) EndCopy(dev);
            ClearAll(dev, t, flags, c, z, st);
            return D3D_OK;
        }
        BindTwin(dev, t, e);
        hr = o_Clear(dev, n, r, flags, t->kind == CANVAS && e ? 0 : c, z, st);
    }
    return hr;
}

static HRESULT STDMETHODCALLTYPE h_SetViewport(Dev *dev, const D3DVIEWPORT9 *v)
{
    if (g_trace && v)
        fprintf(g_trace, "viewport %lu,%lu %lux%lu z=%g..%g\n", v->X, v->Y, v->Width, v->Height, v->MinZ, v->MaxZ);
    if (!g_vr || !v) return o_SetViewport(dev, v);
    g_game.vp = *v;
    return D3D_OK;
}

static HRESULT STDMETHODCALLTYPE h_SetTexture(Dev *dev, DWORD stage, IDirect3DBaseTexture9 *t)
{
    if (stage < 16) {
        g_game.tex[stage] = t;
        g_game.texTwin[stage] = g_vr && t ? Find(t) : nullptr;
    }
    return o_SetTexture(dev, stage, t);
}

static HRESULT STDMETHODCALLTYPE h_SetVertexShaderConstantF(Dev *dev, UINT reg, const float *data, UINT count)
{
    if (g_trace && data) {
        fprintf(g_trace, "vsconst c%u n=%u", reg, count);
        for (UINT i = 0; i < count && i < 16; i++)
            fprintf(g_trace, " [%g %g %g %g]", data[i * 4], data[i * 4 + 1], data[i * 4 + 2], data[i * 4 + 3]);
        fputc('\n', g_trace);
    }
    static int perspective;
    if (data && !reg && count >= 4 && perspective < 100 && IsPerspective(data) && ++perspective == 100)
        Log("first 3D frame: %u, %.1f s after the first frame\n", g_frame, (Now() - g_firstFrame) / 1000);
    if (reg == 8 && count >= 30 && Recording()) SeeBones(data, count);
    if (data && reg < 4) {
        UINT own = count < 4 - reg ? count : 4 - reg;
        memcpy(g_game.wvp + reg * 4, data, own * 16);
        if (g_vr) {  // goes out with the draw, for the eyes or as it is
            g_bound.wvpStale = true;
            return count > own ? o_SetVertexShaderConstantF(dev, 4, data + own * 4, count - own) : D3D_OK;
        }
    }
    return o_SetVertexShaderConstantF(dev, reg, data, count);
}

HOOKED(HRESULT, DrawPrimitive, Dev *dev, D3DPRIMITIVETYPE t, UINT s, UINT n)
{
    g_part[0] = s, g_part[1] = 0, g_part[2] = n;
    return Draw(dev, "DP", n, [&] { return o_DrawPrimitive(dev, t, s, n); });
}

HOOKED(HRESULT, DrawIndexedPrimitive, Dev *dev, D3DPRIMITIVETYPE t, INT b, UINT m, UINT nv, UINT s, UINT n)
{
    g_part[0] = s, g_part[1] = b, g_part[2] = n;
    return Draw(dev, "DIP", n, [&] { return o_DrawIndexedPrimitive(dev, t, b, m, nv, s, n); });
}

HOOKED(HRESULT, DrawPrimitiveUP, Dev *dev, D3DPRIMITIVETYPE t, UINT n, const void *v, UINT st)
{
    if (g_trace && v) {
        Box b = BoxOf(t, n, v, st);
        auto d = (const DWORD *)v;
        fprintf(g_trace, "quad type=%d stride=%u x %.3f..%.3f y %.3f..%.3f raw %08lx %08lx %08lx %08lx %08lx %08lx\n", t, st,
                b.x0, b.x1, b.y0, b.y1, d[2], d[3], d[4], d[5], st > 24 ? d[6] : 0, st > 28 ? d[7] : 0);
    }
    if (g_vr && v && g_game.twin && g_game.twin->kind == CANVAS) g_flat = Sort(t, n, v, st);
    g_oneTriangle = n == 1;
    HRESULT hr = Draw(dev, "DPUP", n, [&] { return o_DrawPrimitiveUP(dev, t, n, v, st); });
    g_flat = STATUS;
    g_oneTriangle = false;
    return hr;
}

static void DrawPlain(Dev *dev, const float *corners) { o_DrawPrimitiveUP(dev, D3DPT_TRIANGLELIST, 1, corners, 12); }

HOOKED(HRESULT, DrawIndexedPrimitiveUP, Dev *dev, D3DPRIMITIVETYPE t, UINT m, UINT nv, UINT n, const void *id,
       D3DFORMAT f, const void *v, UINT st)
{
    return Draw(dev, "DIPUP", n, [&] { return o_DrawIndexedPrimitiveUP(dev, t, m, nv, n, id, f, v, st); });
}

HOOKED(HRESULT, CreateDevice, IDirect3D9 *d3d, UINT a, D3DDEVTYPE t, HWND w, DWORD flags, D3DPRESENT_PARAMETERS *pp,
       Dev **out)
{
    FixPresent(pp);
    HRESULT hr;
    if (g_vr) {
        IDirect3DDevice9Ex *ex = nullptr;
        hr = ((IDirect3D9Ex *)d3d)->CreateDeviceEx(a, t, w, flags, pp, nullptr, &ex);
        *out = ex;
    } else {
        hr = o_CreateDevice(d3d, a, t, w, flags, pp, out);
    }
    Log("CreateDevice window=%p flags=%lx vr=%d -> %08lx\n", (void *)w, flags, g_vr, hr);
    if (FAILED(hr) || !*out) return hr;
    Dev *dev = *out;
#define H(slot, name) HookMethod(dev, slot, h_##name, &o_##name)
    H(16, Reset);
    H(17, Present);
    H(23, CreateTexture);
    H(24, CreateVolumeTexture);
    H(25, CreateCubeTexture);
    H(26, CreateVertexBuffer);
    H(27, CreateIndexBuffer);
    H(34, StretchRect);
    H(37, SetRenderTarget);
    H(39, SetDepthStencilSurface);
    H(43, Clear);
    H(47, SetViewport);
    H(65, SetTexture);
    H(81, DrawPrimitive);
    H(82, DrawIndexedPrimitive);
    H(83, DrawPrimitiveUP);
    H(84, DrawIndexedPrimitiveUP);
    H(94, SetVertexShaderConstantF);
#undef H
    if (g_vr) ReadShadow(dev);
    // Other programs should not take the processor in the middle of a frame.
    if (g_vr) SetPriorityClass(GetCurrentProcess(), ABOVE_NORMAL_PRIORITY_CLASS);
    InputStart(w);
    if (IniInt("profile", 0)) ProfileStart();
    return hr;
}

// ---- entry points -----------------------------------------------------------------

// Runs while the DLL loads: settings, log and headless mode only.
static void ReadSettings()
{
    char path[MAX_PATH];
    GetModuleFileNameA(g_self, g_ini, sizeof g_ini);
    if (char *slash = strrchr(g_ini, '\\')) strcpy(slash + 1, "overkill_vr.ini");
    IniText("out", g_out, sizeof g_out);
    if (!g_out[0]) return;
    CreateDirectoryA(g_out, nullptr);
    snprintf(path, sizeof path, "%s\\shaders", g_out);
    CreateDirectoryA(path, nullptr);
    snprintf(path, sizeof path, "%s\\proxy.log", g_out);
    g_log = fopen(path, "w");

    // Test settings count for one run only: taking the file away means the next normal
    // start of the game cannot end up hidden.
    char active[MAX_PATH];
    snprintf(path, sizeof path, "%s\\test.ini", g_out);
    snprintf(active, sizeof active, "%s\\test_active.ini", g_out);
    if (MoveFileExA(path, active, MOVEFILE_REPLACE_EXISTING)) {
        strcpy(g_testIni, active);
        if (IniInt("headless", 0)) HeadlessStart(IniInt("max_seconds", 90));
    } else if (strstr(GetCommandLineA(), "overkill-vr-test")) {
        // A test that started so late that it was given up: do not open a window or wake the headset.
        TerminateProcess(GetCurrentProcess(), 0);
    }
}

// Windows 11 ignores a 1 ms timer request while the game's window cannot be seen, as is usual
// when playing in a headset. The game's streaming thread does one small read per Sleep(1), so
// with the default 15 ms timer a level took 40 s to load instead of 10.
static void KeepFineTimer()
{
    PROCESS_POWER_THROTTLING_STATE s = { PROCESS_POWER_THROTTLING_CURRENT_VERSION,
                                         PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION, 0 };
    BOOL ok = SetProcessInformation(GetCurrentProcess(), ProcessPowerThrottling, &s, sizeof s);
    MMRESULT r = timeBeginPeriod(1);
    Log("fine timer: %s\n", ok && r == TIMERR_NOERROR ? "on" : "refused");
}

static bool Start()
{
    static bool started;
    if (started) return g_real != nullptr;
    started = true;
    char sys[MAX_PATH], path[MAX_PATH];
    GetSystemDirectoryA(sys, sizeof sys);  // SysWOW64 for a 32-bit process
    snprintf(path, sizeof path, "%s\\d3d9.dll", sys);
    g_real = LoadLibraryA(path);
    if (!g_real) return false;
    KeepFineTimer();
    g_vr = XrStart();
    if (g_vr) XrEyeSize(&g_eyeW, &g_eyeH);
    Log("vr=%d eye=%ux%u\n", g_vr, g_eyeW, g_eyeH);
    return true;
}

extern "C" IDirect3D9 *WINAPI Proxy_Direct3DCreate9(UINT version)
{
    if (!Start()) return nullptr;
    IDirect3D9 *d3d = nullptr;
    if (g_vr) {
        auto create = (HRESULT(WINAPI *)(UINT, IDirect3D9Ex **))GetProcAddress(g_real, "Direct3DCreate9Ex");
        IDirect3D9Ex *ex = nullptr;
        if (create && SUCCEEDED(create(version, &ex))) d3d = ex;
        else g_vr = false;
    }
    if (!d3d) {
        auto create = (IDirect3D9 * (WINAPI *)(UINT)) GetProcAddress(g_real, "Direct3DCreate9");
        d3d = create ? create(version) : nullptr;
    }
    Log("Direct3DCreate9(%u) -> %p\n", version, (void *)d3d);
    if (d3d) HookMethod(d3d, 16, h_CreateDevice, &o_CreateDevice);
    return d3d;
}

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID)
{
    if (reason == DLL_PROCESS_ATTACH) {
        g_self = inst;
        DisableThreadLibraryCalls(inst);
        ReadSettings();
    }
    return TRUE;
}
