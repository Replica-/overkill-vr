// d3d9.dll proxy for The House of the Dead: Overkill / The Typing of the Dead (32-bit).
//
// The game draws one flat picture:
//   shadow map -> scene (1280x720) -> bloom chain -> canvas (1920x1080, scene + HUD) -> window
// For VR every render target from the scene to the canvas gets a left and a right copy and
// each draw is repeated per eye with a corrected matrix (stereo.h). HUD draws go to a
// transparent layer of their own. Cutscenes and menus stay flat, on a cinema screen.

#include "stereo.h"
#include <d3d9.h>
#include <mmsystem.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <map>
#include <mutex>
#include <set>
#include <vector>
#include "hooks.h"
#include "game.h"
#include "input.h"
#include "profile.h"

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
static void IniText(const char *key, char *text, DWORD size)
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
    static const int height = IniInt("screen_height", 1440);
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
};

static std::map<void *, Twin *> g_twinOf;  // by game texture, game surface and copy surface
static std::map<unsigned, IDirect3DSurface9 *> g_depth;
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
static double g_msGpu, g_msPresent;  // time spent waiting, since the last fps line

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

static IDirect3DSurface9 *DepthFor(Dev *dev, UINT w, UINT h, int side)
{
    IDirect3DSurface9 *&s = g_depth[(w << 17) | (h << 1) | side];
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
    IDirect3DSurface9 *s = nullptr;
    game->GetSurfaceLevel(0, &s);
    g_twinOf[game] = g_twinOf[s] = g_twinOf[t->surf[0]] = g_twinOf[t->surf[1]] = t;
    s->Release();
    if (t->kind == CANVAS) {
        g_canvas = t;
        for (int i = 0; i < 2; i++)
            MakeTarget(dev, g_eyeW, g_eyeH, D3DFMT_A8R8G8B8, true, &g_finalTex[i], &g_finalSurf[i], &g_finalShare[i]);
    }
    Log("twin %s %ux%u -> %ux%u\n", t->kind == SCENE ? "scene" : t->kind == CANVAS ? "canvas" : "post", w, h,
        t->rw, t->rh);
}

// ---- drawing ----------------------------------------------------------------

static void Bind(Dev *dev, IDirect3DSurface9 *rt, IDirect3DSurface9 *ds, UINT w, UINT h, UINT rw, UINT rh)
{
    o_SetRenderTarget(dev, 0, rt);
    o_SetDepthStencilSurface(dev, ds);
    D3DVIEWPORT9 v = g_game.vp;
    if (w != rw || h != rh) {
        v.X = v.X * rw / w;
        v.Y = v.Y * rh / h;
        v.Width = v.Width * rw / w;
        v.Height = v.Height * rh / h;
    }
    o_SetViewport(dev, &v);
}

static void BindTwin(Dev *dev, Twin *t, int side)
{
    Bind(dev, t->surf[side], DepthFor(dev, t->rw, t->rh, side), t->w, t->h, t->rw, t->rh);
}

static void BindGame(Dev *dev)
{
    o_SetRenderTarget(dev, 0, g_game.rt);
    o_SetDepthStencilSurface(dev, g_game.ds);
    o_SetViewport(dev, &g_game.vp);
}

static bool UseTextures(Dev *dev, int side)
{
    bool any = false;
    for (DWORD i = 0; i < 16; i++)
        if (Twin *t = g_game.texTwin[i]) {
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

static void UpdateEyes()
{
    static const float units = IniFloat("units_per_metre", 100);
    const VrFrame &f = XrFrame();
    for (int e = 0; e < 2; e++) EyeMatrix(g_proj, f.eye[e], f.fov[e], units, g_eyeMatrix[e]);
}

static bool g_reloading;  // the game plays its own reload

template <class F> static HRESULT DrawScene(Dev *dev, F draw)
{
    Twin *t = g_game.twin;
    bool move = false;
    if (t->kind == SCENE && IsPerspective(g_game.wvp)) {
        g_perspectiveDraws++;
        GameProj p = {};
        if (ReadProjection(g_game.wvp, &p) &&
            (!g_proj.valid || fabsf(p.a - g_proj.a) > 1e-4f || fabsf(p.B - g_proj.B) > 1e-3f)) {
            g_proj = p;
            UpdateEyes();
        }
        move = g_immersive && g_proj.valid;
        // While reloading the game shows arms and a gun hung just before the camera; the player has their own.
        const float *m = g_game.wvp;
        if (move && g_reloading && m[15] > 0 && m[15] < 100 && fabsf(m[3]) < 80 && fabsf(m[7]) < 80) return D3D_OK;
    }
    HRESULT hr = D3D_OK;
    for (int e = 0; e < (g_immersive ? 2 : 1); e++) {
        BindTwin(dev, t, e);
        UseTextures(dev, e);
        if (move) {
            float m[16];
            Transform(g_eyeMatrix[e], g_game.wvp, m);
            o_SetVertexShaderConstantF(dev, 0, m, 4);
        }
        hr = draw();
    }
    if (move) o_SetVertexShaderConstantF(dev, 0, g_game.wvp, 4);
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
enum Flat { STATUS, FILM, BAR, FADE };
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
        return b.y1 - b.y0 < 1 && (b.x1 - b.x0 > 0.12f || pointed) ? STATUS : FILM;
    }
    if (b.x0 > -0.999f || b.x1 < 0.999f) return STATUS;
    if (b.y0 < -0.999f && b.y1 > 0.999f) return FADE;
    if (b.x0 > -1.02f) return STATUS;
    if (b.y0 < 0.97f && b.y1 > -0.97f) g_letterbox = true;
    return BAR;
}

template <class F> static HRESULT DrawCanvas(Dev *dev, F draw)
{
    if (g_hudOld) {
        // The game paints its scene over the old picture and never clears it; this layer has no scene.
        g_hudOld = false;
        o_SetRenderTarget(dev, 0, g_canvas->surf[1]);  // also sets the viewport to all of it
        o_Clear(dev, 0, nullptr, D3DCLEAR_TARGET, 0, 1, 0);
    }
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

template <class F> static HRESULT Draw(Dev *dev, const char *kind, UINT prims, F draw)
{
    if (g_trace) TraceDraw(dev, kind, prims);
    if (!g_vr) return draw();
    if (g_game.twin) return g_game.twin->kind == CANVAS ? DrawCanvas(dev, draw) : DrawScene(dev, draw);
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

// The game always opens its Typing menu; House of the Dead has its own, one press away. Looks at a
// small copy of the picture for the two logos of the Typing menu (82 and 25 or more points match
// there, none on other screens) and presses the entry, once, when started with typing:0.
static void OpenShootingMenu(Dev *dev)
{
    static bool done = !strstr(GetCommandLineA(), "typing:0") || strstr(GetCommandLineA(), "worldname:");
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
    im.tanX = g_proj.valid ? 1 / g_proj.a : 1;
    im.tanY = g_proj.valid ? 1 / g_proj.b : 0.5625f;
    im.save = g_saveBase[0] ? g_saveBase : nullptr;
    static const bool free = IniInt("free_running", 1) != 0;
    if (free) GameFreeRunning();
    GameStayAwake();
    if (g_immersive) GameJoin();
    g_reloading = GameHeld().reloading;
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
    InputFrame(XrFrame(), XrButtons(), g_proj.a, g_proj.b, g_immersive);
}

HOOKED(HRESULT, Present, Dev *dev, const RECT *s, const RECT *d, HWND w, const RGNDATA *r)
{
    char path[MAX_PATH];
    if (g_trace) {
        fclose(g_trace);
        g_trace = nullptr;
        IDirect3DSurface9 *bb = nullptr;
        if (SUCCEEDED(dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &bb))) {
            SaveSurface(dev, bb, "frame");
            bb->Release();
        }
        if (g_vr && g_immersive) {
            snprintf(g_saveBase, sizeof g_saveBase, "%s\\eye_%03u", g_out, g_captures);
            SaveSurface(dev, g_canvas->surf[1], "hud");
        }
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
    HRESULT hr = o_Present(dev, s, d, w, r);
    g_msPresent += Now() - before;
    if (g_vr) FinishVrFrame(dev);
    g_frame++;
    static double mark = Now();
    if (g_frame % 120 == 0) {
        double ms = (Now() - mark) / 120;
        Log("frame %u: %.1f fps, %.2f ms = gpu wait %.2f + present %.2f + rest %.2f\n", g_frame, 1000 / ms, ms,
            g_msGpu / 120, g_msPresent / 120, ms - (g_msGpu + g_msPresent) / 120);
        g_msGpu = g_msPresent = 0;
        ProfileReport();
        mark = Now();
    }
    static const int every = IniInt("capture_every", 0);
    if (every && g_frame % every == 0 && !g_trace) {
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
    HRESULT hr = D3D_OK;
    for (int e = 0; e < (td && td->kind != CANVAS && g_immersive ? 2 : 1); e++)
        hr = o_StretchRect(dev, ts ? ts->surf[ts->kind == CANVAS ? 0 : e] : s, ts && ts->rw != ts->w ? nullptr : sr,
                           td ? td->surf[e] : d, td && td->rw != td->w ? nullptr : dr, D3DTEXF_LINEAR);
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
    if (data && reg < 4) memcpy(g_game.wvp + reg * 4, data, (count < 4 - reg ? count : 4 - reg) * 16);
    return o_SetVertexShaderConstantF(dev, reg, data, count);
}

HOOKED(HRESULT, DrawPrimitive, Dev *dev, D3DPRIMITIVETYPE t, UINT s, UINT n)
{
    return Draw(dev, "DP", n, [&] { return o_DrawPrimitive(dev, t, s, n); });
}

HOOKED(HRESULT, DrawIndexedPrimitive, Dev *dev, D3DPRIMITIVETYPE t, INT b, UINT m, UINT nv, UINT s, UINT n)
{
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
    HRESULT hr = Draw(dev, "DPUP", n, [&] { return o_DrawPrimitiveUP(dev, t, n, v, st); });
    g_flat = STATUS;
    return hr;
}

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
