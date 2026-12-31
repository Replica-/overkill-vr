// A stand-in for SteamVR: an OpenXR runtime without a headset, for vr=1 runtime=build\fake_runtime.dll.
// It holds the program to the rules for frames and pictures and writes what it saw to fake_runtime.log
// beside itself: every broken rule, and how long the headset would have stood still.
#include <d3d11.h>
#include <dxgi.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <atomic>
#include <mutex>
#include <vector>
#define XR_USE_PLATFORM_WIN32
#define XR_USE_GRAPHICS_API_D3D11
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>
#include <openxr/openxr_loader_negotiation.h>

static HMODULE g_self;
static std::mutex g_logLock;
static double Now()
{
    static LARGE_INTEGER f, t0;
    LARGE_INTEGER t;
    if (!f.QuadPart) { QueryPerformanceFrequency(&f); QueryPerformanceCounter(&t0); }
    QueryPerformanceCounter(&t);
    return double(t.QuadPart - t0.QuadPart) / f.QuadPart;
}
static void Say(const char *fmt, ...)
{
    std::lock_guard<std::mutex> hold(g_logLock);
    static FILE *f;
    if (!f) {
        char path[MAX_PATH];
        GetModuleFileNameA(g_self, path, sizeof path);
        strcpy(strrchr(path, '.'), ".log");
        f = fopen(path, "w");
        if (!f) return;
    }
    fprintf(f, "%7.2f ", Now());
    va_list a;
    va_start(a, fmt);
    vfprintf(f, fmt, a);
    va_end(a);
    fflush(f);
}
static XrResult Broken(const char *what) { Say("BROKEN: %s\n", what); return XR_ERROR_CALL_ORDER_INVALID; }

struct Chain { UINT w, h; ID3D11Texture2D *image[3]; int next, held; bool waited; int last; };
static ID3D11Device *g_dev;
static ID3D11DeviceContext *g_ctx;
static std::atomic<int> g_inside;  // threads in a frame, picture or input call
static std::vector<XrSessionState> g_states;
static bool g_running, g_waited, g_begun;
static double g_lastEnd, g_nextTick;
static int g_frames, g_spaces;
struct Inside {
    Inside() { if (g_inside++) Say("BROKEN: two threads at once\n"); }
    ~Inside() { g_inside--; }
};

static void Save(Chain *c, const char *name)
{
    D3D11_TEXTURE2D_DESC d;
    c->image[c->last]->GetDesc(&d);
    d.Usage = D3D11_USAGE_STAGING; d.BindFlags = 0; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ; d.MiscFlags = 0;
    ID3D11Texture2D *t;
    if (FAILED(g_dev->CreateTexture2D(&d, nullptr, &t))) return;
    g_ctx->CopyResource(t, c->image[c->last]);
    D3D11_MAPPED_SUBRESOURCE m;
    char path[MAX_PATH];
    GetModuleFileNameA(g_self, path, sizeof path);
    strcpy(strrchr(path, '\\') + 1, name);
    FILE *f = SUCCEEDED(g_ctx->Map(t, 0, D3D11_MAP_READ, 0, &m)) ? fopen(path, "wb") : nullptr;
    if (f) {
        BITMAPFILEHEADER fh = { 0x4D42, 54 + c->w * c->h * 4, 0, 0, 54 };
        BITMAPINFOHEADER ih = { 40, (LONG)c->w, -(LONG)c->h, 1, 32 };
        fwrite(&fh, 14, 1, f); fwrite(&ih, 40, 1, f);
        for (UINT y = 0; y < c->h; y++) fwrite((char *)m.pData + y * m.RowPitch, c->w * 4, 1, f);
        fclose(f);
    }
    t->Release();
}

#define F(name) static XRAPI_ATTR XrResult XRAPI_CALL name
F(DestroyInstance)(XrInstance) { return XR_SUCCESS; }
F(GetInstanceProperties)(XrInstance, XrInstanceProperties *p) { strcpy(p->runtimeName, "stand-in"); return XR_SUCCESS; }
F(GetSystem)(XrInstance, const XrSystemGetInfo *, XrSystemId *id) { *id = 1; return XR_SUCCESS; }
F(CreateSession)(XrInstance, const XrSessionCreateInfo *i, XrSession *s)
{
    g_dev = ((const XrGraphicsBindingD3D11KHR *)i->next)->device;
    g_dev->GetImmediateContext(&g_ctx);
    *s = (XrSession)1;
    g_states = { XR_SESSION_STATE_IDLE, XR_SESSION_STATE_READY };
    Say("session made\n");
    return XR_SUCCESS;
}
F(EnumerateViewConfigurationViews)(XrInstance, XrSystemId, XrViewConfigurationType, uint32_t, uint32_t *n, XrViewConfigurationView *v)
{
    *n = 2;
    for (int i = 0; v && i < 2; i++) v[i].recommendedImageRectWidth = v[i].recommendedImageRectHeight = 1200;
    return XR_SUCCESS;
}
F(EnumerateSwapchainFormats)(XrSession, uint32_t cap, uint32_t *n, int64_t *f)
{
    *n = 1;
    if (cap) f[0] = DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
    return XR_SUCCESS;
}
F(CreateSwapchain)(XrSession, const XrSwapchainCreateInfo *i, XrSwapchain *out)
{
    Chain *c = new Chain{ i->width, i->height, {}, 0, -1, false, -1 };
    D3D11_TEXTURE2D_DESC d = { c->w, c->h, 1, 1, DXGI_FORMAT_B8G8R8A8_TYPELESS, { 1, 0 }, D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET };
    for (auto &t : c->image) if (FAILED(g_dev->CreateTexture2D(&d, nullptr, &t))) return XR_ERROR_RUNTIME_FAILURE;
    *out = (XrSwapchain)(uintptr_t)c;
    return XR_SUCCESS;
}
F(EnumerateSwapchainImages)(XrSwapchain s, uint32_t cap, uint32_t *n, XrSwapchainImageBaseHeader *im)
{
    *n = 3;
    for (uint32_t i = 0; i < cap && i < 3; i++) ((XrSwapchainImageD3D11KHR *)im)[i].texture = ((Chain *)(uintptr_t)s)->image[i];
    return XR_SUCCESS;
}
F(AcquireSwapchainImage)(XrSwapchain s, const XrSwapchainImageAcquireInfo *, uint32_t *i)
{
    Inside in;
    Chain *c = (Chain *)(uintptr_t)s;
    if (c->held >= 0) return Broken("picture taken twice");
    *i = c->held = c->next;
    c->next = (c->next + 1) % 3;
    c->waited = false;
    return XR_SUCCESS;
}
F(WaitSwapchainImage)(XrSwapchain s, const XrSwapchainImageWaitInfo *)
{
    Inside in;
    Chain *c = (Chain *)(uintptr_t)s;
    if (c->held < 0) return Broken("waited for no picture");
    c->waited = true;
    return XR_SUCCESS;
}
F(ReleaseSwapchainImage)(XrSwapchain s, const XrSwapchainImageReleaseInfo *)
{
    Inside in;
    Chain *c = (Chain *)(uintptr_t)s;
    if (c->held < 0 || !c->waited) return Broken("picture given back without waiting");
    c->last = c->held;
    c->held = -1;
    return XR_SUCCESS;
}
F(CreateReferenceSpace)(XrSession, const XrReferenceSpaceCreateInfo *, XrSpace *s) { *s = (XrSpace)(uintptr_t)++g_spaces; return XR_SUCCESS; }
F(CreateActionSpace)(XrSession, const XrActionSpaceCreateInfo *, XrSpace *s) { *s = (XrSpace)(uintptr_t)++g_spaces; return XR_SUCCESS; }
F(LocateSpace)(XrSpace s, XrSpace, XrTime, XrSpaceLocation *l)
{
    l->pose = { { 0, 0, 0, 1 }, { 0, 0, 0 } };
    l->locationFlags = (uintptr_t)s <= 2 ? 0xF : 0;  // the head is seen, the controllers are not
    return XR_SUCCESS;
}
F(LocateViews)(XrSession, const XrViewLocateInfo *, XrViewState *s, uint32_t, uint32_t *n, XrView *v)
{
    *n = 2;
    s->viewStateFlags = 0xF;
    for (int e = 0; e < 2; e++) {
        v[e].pose = { { 0, 0, 0, 1 }, { e ? 0.032f : -0.032f, 0, 0 } };
        v[e].fov = { e ? -0.75f : -0.85f, e ? 0.85f : 0.75f, 0.83f, -0.83f };
    }
    return XR_SUCCESS;
}
F(PollEvent)(XrInstance, XrEventDataBuffer *e)
{
    if (g_states.empty()) return XR_EVENT_UNAVAILABLE;
    XrEventDataSessionStateChanged c = { XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED };
    c.state = g_states.front();
    g_states.erase(g_states.begin());
    memcpy(e, &c, sizeof c);
    return XR_SUCCESS;
}
F(BeginSession)(XrSession, const XrSessionBeginInfo *)
{
    if (g_running) return Broken("session begun twice");
    g_running = true;
    g_lastEnd = Now();
    g_states = { XR_SESSION_STATE_SYNCHRONIZED, XR_SESSION_STATE_VISIBLE, XR_SESSION_STATE_FOCUSED };
    Say("session begun\n");
    return XR_SUCCESS;
}
F(EndSession)(XrSession) { g_running = false; return XR_SUCCESS; }
F(WaitFrame)(XrSession, const XrFrameWaitInfo *, XrFrameState *s)
{
    Inside in;
    if (!g_running) return Broken("frame without a session");
    if (g_waited) return Broken("waited for two frames");
    const double tick = 1 / 90.0;
    for (g_nextTick = fmax(g_nextTick + tick, Now()); Now() < g_nextTick;) Sleep(1);
    g_waited = true;
    s->predictedDisplayTime = (XrTime)(Now() * 1e9) + 1;
    s->predictedDisplayPeriod = (XrDuration)(tick * 1e9);
    s->shouldRender = XR_TRUE;
    return XR_SUCCESS;
}
F(BeginFrame)(XrSession, const XrFrameBeginInfo *)
{
    Inside in;
    if (!g_waited) return Broken("frame begun without waiting");
    if (g_begun) Say("BROKEN: a frame was begun and never ended\n");
    g_waited = false;
    g_begun = true;
    return XR_SUCCESS;
}
F(EndFrame)(XrSession, const XrFrameEndInfo *e)
{
    Inside in;
    if (!g_begun) return Broken("frame ended that was not begun");
    g_begun = false;
    char kind[64] = "nothing";
    Chain *first = nullptr;
    auto check = [&](XrSwapchain s) {
        Chain *c = (Chain *)(uintptr_t)s;
        if (c->held >= 0 || c->last < 0) Say("BROKEN: a picture shown that is not ready\n");
        if (!first) first = c;
    };
    for (uint32_t i = 0; i < e->layerCount; i++) {
        if (e->layers[i]->type == XR_TYPE_COMPOSITION_LAYER_PROJECTION) {
            auto p = (const XrCompositionLayerProjection *)e->layers[i];
            for (uint32_t v = 0; v < p->viewCount; v++) check(p->views[v].subImage.swapchain);
        } else {
            check(((const XrCompositionLayerQuad *)e->layers[i])->subImage.swapchain);
        }
    }
    if (first) snprintf(kind, sizeof kind, "%s %ux%u", e->layers[0]->type == XR_TYPE_COMPOSITION_LAYER_PROJECTION ? "world" : "flat", first->w, first->h);
    static char before[64];
    if (strcmp(kind, before)) {
        Say("shows %s\n", kind);
        strcpy(before, kind);
        if (first && first->h == 256) Save(first, "fake_loading.bmp");
    }
    double now = Now();
    if (now - g_lastEnd > 0.1) Say("stood still for %.2f s\n", now - g_lastEnd);
    g_lastEnd = now;
    if (++g_frames % 900 == 0) Say("%d frames\n", g_frames);
    return XR_SUCCESS;
}
F(StringToPath)(XrInstance, const char *, XrPath *p) { static int n; *p = ++n; return XR_SUCCESS; }
F(CreateActionSet)(XrInstance, const XrActionSetCreateInfo *, XrActionSet *s) { *s = (XrActionSet)1; return XR_SUCCESS; }
F(CreateAction)(XrActionSet, const XrActionCreateInfo *, XrAction *a) { static int n; *a = (XrAction)(uintptr_t)++n; return XR_SUCCESS; }
F(SuggestInteractionProfileBindings)(XrInstance, const XrInteractionProfileSuggestedBinding *) { return XR_SUCCESS; }
F(AttachSessionActionSets)(XrSession, const XrSessionActionSetsAttachInfo *) { return XR_SUCCESS; }
F(SyncActions)(XrSession, const XrActionsSyncInfo *) { return XR_SUCCESS; }
F(GetActionStateFloat)(XrSession, const XrActionStateGetInfo *, XrActionStateFloat *s) { s->currentState = 0; s->isActive = XR_FALSE; return XR_SUCCESS; }
F(GetActionStateBoolean)(XrSession, const XrActionStateGetInfo *, XrActionStateBoolean *s) { s->currentState = XR_FALSE; s->isActive = XR_FALSE; return XR_SUCCESS; }
F(GetActionStateVector2f)(XrSession, const XrActionStateGetInfo *, XrActionStateVector2f *s) { s->currentState = { 0, 0 }; s->isActive = XR_FALSE; return XR_SUCCESS; }
F(ApplyHapticFeedback)(XrSession, const XrHapticActionInfo *, const XrHapticBaseHeader *) { return XR_SUCCESS; }
F(GetD3D11GraphicsRequirementsKHR)(XrInstance, XrSystemId, XrGraphicsRequirementsD3D11KHR *r)
{
    IDXGIFactory1 *f;
    IDXGIAdapter *a;
    DXGI_ADAPTER_DESC d;
    if (FAILED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), (void **)&f)) || FAILED(f->EnumAdapters(0, &a)) || FAILED(a->GetDesc(&d)))
        return XR_ERROR_RUNTIME_FAILURE;
    r->adapterLuid = d.AdapterLuid;
    r->minFeatureLevel = D3D_FEATURE_LEVEL_11_0;
    return XR_SUCCESS;
}
F(CreateInstance)(const XrInstanceCreateInfo *, XrInstance *i) { *i = (XrInstance)1; return XR_SUCCESS; }
F(EnumerateInstanceExtensionProperties)(const char *, uint32_t, uint32_t *n, XrExtensionProperties *) { *n = 0; return XR_SUCCESS; }

F(GetInstanceProcAddr)(XrInstance, const char *name, PFN_xrVoidFunction *out)
{
#define X(n) if (!strcmp(name, "xr" #n)) { *out = (PFN_xrVoidFunction)n; return XR_SUCCESS; }
    X(CreateInstance) X(EnumerateInstanceExtensionProperties)
    X(DestroyInstance) X(GetInstanceProperties) X(GetSystem) X(CreateSession) X(EnumerateViewConfigurationViews)
    X(EnumerateSwapchainFormats) X(CreateSwapchain) X(EnumerateSwapchainImages) X(AcquireSwapchainImage)
    X(WaitSwapchainImage) X(ReleaseSwapchainImage) X(CreateReferenceSpace) X(CreateActionSpace) X(LocateSpace)
    X(LocateViews) X(PollEvent) X(BeginSession) X(EndSession) X(WaitFrame) X(BeginFrame) X(EndFrame)
    X(StringToPath) X(CreateActionSet) X(CreateAction) X(SuggestInteractionProfileBindings)
    X(AttachSessionActionSets) X(SyncActions) X(GetActionStateFloat) X(GetActionStateBoolean)
    X(GetActionStateVector2f) X(ApplyHapticFeedback) X(GetD3D11GraphicsRequirementsKHR)
#undef X
    *out = nullptr;
    return XR_ERROR_FUNCTION_UNSUPPORTED;
}

extern "C" __declspec(dllexport) XRAPI_ATTR XrResult XRAPI_CALL
xrNegotiateLoaderRuntimeInterface(const XrNegotiateLoaderInfo *, XrNegotiateRuntimeRequest *r)
{
    r->runtimeInterfaceVersion = 1;
    r->runtimeApiVersion = XR_MAKE_VERSION(1, 0, 0);
    r->getInstanceProcAddr = GetInstanceProcAddr;
    return XR_SUCCESS;
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD why, void *)
{
    if (why == DLL_PROCESS_ATTACH) g_self = h;
    return TRUE;
}
