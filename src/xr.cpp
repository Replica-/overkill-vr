// Headset side, OpenXR with Direct3D 11. vr=0 off, 1 headset, 2 simulated headset (tests).
//
// The 32-bit runtime is loaded directly from the registered manifest, so no loader DLL has to
// be shipped. All poses handed to the renderer are relative to an origin that stands for the
// game camera: the head position and heading at start, or when the player recentres.

#include "vr.h"
#include "input.h"
#include "hands.h"
#include "menu.h"
#include "record.h"
#include "player.h"
#include <d3d11.h>
#include <dxgi.h>
#include <stdio.h>
#include <string.h>
#include <atomic>
#include <map>
#include <mutex>
#include <string>
#include <vector>
#define XR_USE_PLATFORM_WIN32
#define XR_USE_GRAPHICS_API_D3D11
#define XR_NO_PROTOTYPES
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>
#include <openxr/openxr_loader_negotiation.h>

static int g_mode;
static VrFrame g_frame;
static VrButtons g_buttons;
static RawButtons g_raw;
static bool g_immersive;  // the picture last handed over
static UINT g_eyeW, g_eyeH;

static ID3D11Device *g_dev;
static ID3D11DeviceContext *g_ctx;

// ---- OpenXR functions -----------------------------------------------------

#define XR_FUNCTIONS(X)                                                                                              \
    X(DestroyInstance) X(GetInstanceProperties) X(GetSystem) X(CreateSession) X(EnumerateViewConfigurationViews)     \
    X(EnumerateSwapchainFormats) X(CreateSwapchain) X(EnumerateSwapchainImages) X(AcquireSwapchainImage)             \
    X(WaitSwapchainImage) X(ReleaseSwapchainImage) X(CreateReferenceSpace) X(CreateActionSpace) X(LocateSpace)       \
    X(LocateViews) X(PollEvent) X(BeginSession) X(EndSession) X(WaitFrame) X(BeginFrame) X(EndFrame)                 \
    X(StringToPath) X(CreateActionSet) X(CreateAction) X(SuggestInteractionProfileBindings)                          \
    X(AttachSessionActionSets) X(SyncActions) X(GetActionStateFloat) X(GetActionStateBoolean)                        \
    X(GetActionStateVector2f) X(ApplyHapticFeedback) X(GetD3D11GraphicsRequirementsKHR)
#define X(name) static PFN_xr##name xr##name;
XR_FUNCTIONS(X)
#undef X

static XrInstance g_instance;
static XrSystemId g_system;
static XrSession g_session;
static XrSpace g_local, g_head;
static XrActionSet g_set;
static XrAction g_aimPose, g_gripPose, g_trigger, g_squeeze, g_a, g_b, g_stick, g_stickClick, g_pad, g_haptic;
static XrPath g_hands[2];
static XrSpace g_aimSpace[2], g_gripSpace[2];
static bool g_running, g_begun, g_lost, g_render;
static XrTime g_time;
static XrView g_views[2];
static struct {
    VrFrame frame;
    XrView views[2];
} g_shot, g_shotBefore;              // what the pictures now handed over were drawn with
static Pose g_origin = { { 0, 0, 0, 1 }, { 0, 0, 0 } };
static bool g_haveOrigin;
static LARGE_INTEGER g_clock;

struct Chain {
    XrSwapchain handle;
    UINT w, h;
    std::vector<ID3D11Texture2D *> images;
    std::vector<ID3D11RenderTargetView *> targets;
};
static Chain g_eyeChain[2], g_hudChain, g_canvasChain, g_menuChain, g_hintChain, g_loadChain;

static bool Ok(XrResult r, const char *what)
{
    if (XR_SUCCEEDED(r)) return true;
    static std::map<std::string, int> count;
    if (count[what]++ < 5) Log("xr%s failed: %d\n", what, (int)r);
    return false;
}

static Pose From(const XrPosef &p)
{
    return { { p.orientation.x, p.orientation.y, p.orientation.z, p.orientation.w },
             { p.position.x, p.position.y, p.position.z } };
}

static XrPosef To(const Pose &p) { return { { p.q.x, p.q.y, p.q.z, p.q.w }, { p.p.x, p.p.y, p.p.z } }; }

static bool g_canAskRate;
static PFN_xrEnumerateDisplayRefreshRatesFB g_listRates;
static PFN_xrRequestDisplayRefreshRateFB g_askRate;

// Not every headset lets a program choose; then its own setting decides.
static void AskRate()
{
    float want = IniFloat("rate", 90), rates[16];
    uint32_t n = 0;
    if (want <= 0) return;
    if (!g_listRates || !g_askRate || XR_FAILED(g_listRates(g_session, 16, &n, rates)) || !n) {
        Log("the headset's own setting decides its rate\n");
        return;
    }
    for (uint32_t i = 0; i < n; i++) {
        Log("headset offers %.1f Hz\n", rates[i]);
        if (fabsf(rates[i] - want) < 1 && Ok(g_askRate(g_session, rates[i]), "RequestDisplayRefreshRateFB"))
            Log("asked for %.1f Hz\n", rates[i]);
    }
}

static bool LoadRuntime()
{
    char manifest[MAX_PATH] = "", path[MAX_PATH * 2];
    DWORD size = sizeof manifest;
    char other[MAX_PATH] = "";
    IniText("runtime", other, sizeof other);  // tests: a stand-in for SteamVR
    if (!other[0] && RegGetValueA(HKEY_LOCAL_MACHINE, "SOFTWARE\\Khronos\\OpenXR\\1", "ActiveRuntime", RRF_RT_REG_SZ, nullptr,
                     manifest, &size)) {
        Log("no 32-bit OpenXR runtime is registered\n");
        return false;
    }
    std::string text;
    if (FILE *f = fopen(manifest, "rb")) {
        char buf[4096];
        text.assign(buf, fread(buf, 1, sizeof buf, f));
        fclose(f);
    }
    size_t k = text.find("\"library_path\"");
    size_t a = k == std::string::npos ? k : text.find('"', text.find(':', k));
    size_t b = a == std::string::npos ? a : text.find('"', a + 1);
    if (b == std::string::npos && !other[0]) {
        Log("cannot read %s\n", manifest);
        return false;
    }
    std::string lib = other[0] ? other : text.substr(a + 1, b - a - 1);
    for (size_t i; (i = lib.find("\\\\")) != std::string::npos;) lib.erase(i, 1);
    if (lib.size() > 1 && lib[1] == ':') {
        snprintf(path, sizeof path, "%s", lib.c_str());
    } else {
        if (char *slash = strrchr(manifest, '\\')) slash[1] = 0;
        snprintf(path, sizeof path, "%s%s", manifest, lib.c_str());
    }
    HMODULE dll = LoadLibraryExA(path, nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    auto negotiate =
        dll ? (PFN_xrNegotiateLoaderRuntimeInterface)GetProcAddress(dll, "xrNegotiateLoaderRuntimeInterface") : nullptr;
    if (!negotiate) {
        Log("cannot load %s (%lu)\n", path, GetLastError());
        return false;
    }
    XrNegotiateLoaderInfo info = { XR_LOADER_INTERFACE_STRUCT_LOADER_INFO, XR_LOADER_INFO_STRUCT_VERSION, sizeof info,
                                   1, XR_CURRENT_LOADER_RUNTIME_VERSION, XR_MAKE_VERSION(1, 0, 0),
                                   XR_MAKE_VERSION(1, 0x3ff, 0xfff) };
    XrNegotiateRuntimeRequest req = { XR_LOADER_INTERFACE_STRUCT_RUNTIME_REQUEST, XR_RUNTIME_INFO_STRUCT_VERSION,
                                      sizeof req };
    if (!Ok(negotiate(&info, &req), "NegotiateLoaderRuntimeInterface")) return false;

    PFN_xrCreateInstance create = nullptr;
    req.getInstanceProcAddr(XR_NULL_HANDLE, "xrCreateInstance", (PFN_xrVoidFunction *)&create);
    if (!create) return false;
    const char *ext[] = { XR_KHR_D3D11_ENABLE_EXTENSION_NAME, XR_FB_DISPLAY_REFRESH_RATE_EXTENSION_NAME };
    PFN_xrEnumerateInstanceExtensionProperties list = nullptr;
    req.getInstanceProcAddr(XR_NULL_HANDLE, "xrEnumerateInstanceExtensionProperties", (PFN_xrVoidFunction *)&list);
    uint32_t n = 0;
    if (list && XR_SUCCEEDED(list(nullptr, 0, &n, nullptr))) {
        std::vector<XrExtensionProperties> have(n, { XR_TYPE_EXTENSION_PROPERTIES });
        if (XR_SUCCEEDED(list(nullptr, n, &n, have.data())))
            for (auto &e : have) g_canAskRate |= !strcmp(e.extensionName, ext[1]);
    }
    XrInstanceCreateInfo ci = { XR_TYPE_INSTANCE_CREATE_INFO };
    strcpy(ci.applicationInfo.applicationName, "overkill-vr");
    ci.applicationInfo.apiVersion = XR_API_VERSION_1_0;
    ci.enabledExtensionCount = g_canAskRate ? 2 : 1;
    ci.enabledExtensionNames = ext;
    if (!Ok(create(&ci, &g_instance), "CreateInstance")) return false;
#define X(name)                                                                                              \
    if (XR_FAILED(req.getInstanceProcAddr(g_instance, "xr" #name, (PFN_xrVoidFunction *)&xr##name))) {       \
        Log("xr%s missing\n", #name);                                                                        \
        return false;                                                                                        \
    }
    XR_FUNCTIONS(X)
#undef X
    if (g_canAskRate) {
        req.getInstanceProcAddr(g_instance, "xrEnumerateDisplayRefreshRatesFB", (PFN_xrVoidFunction *)&g_listRates);
        req.getInstanceProcAddr(g_instance, "xrRequestDisplayRefreshRateFB", (PFN_xrVoidFunction *)&g_askRate);
    }
    XrInstanceProperties p = { XR_TYPE_INSTANCE_PROPERTIES };
    xrGetInstanceProperties(g_instance, &p);
    Log("OpenXR runtime: %s\n", p.runtimeName);
    return true;
}

static bool MakeDevice(const LUID *luid)
{
    IDXGIFactory1 *factory = nullptr;
    IDXGIAdapter1 *adapter = nullptr;
    if (luid && SUCCEEDED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), (void **)&factory))) {
        for (UINT i = 0; factory->EnumAdapters1(i, &adapter) == S_OK; i++) {
            DXGI_ADAPTER_DESC1 d;
            adapter->GetDesc1(&d);
            if (!memcmp(&d.AdapterLuid, luid, sizeof *luid)) break;
            adapter->Release();
            adapter = nullptr;
        }
        factory->Release();
    }
    HRESULT hr = D3D11CreateDevice(adapter, adapter ? D3D_DRIVER_TYPE_UNKNOWN : D3D_DRIVER_TYPE_HARDWARE, nullptr,
                                   D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION, &g_dev, nullptr,
                                   &g_ctx);
    if (adapter) adapter->Release();
    if (FAILED(hr)) Log("D3D11 device failed: %08lx\n", hr);
    return SUCCEEDED(hr);
}

static bool MakeChain(Chain *c, UINT w, UINT h)
{
    uint32_t n = 0;
    xrEnumerateSwapchainFormats(g_session, 0, &n, nullptr);
    std::vector<int64_t> formats(n);
    xrEnumerateSwapchainFormats(g_session, n, &n, formats.data());
    bool found = false;
    for (int64_t f : formats) found |= f == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
    if (!found) {
        Log("runtime has no BGRA8 sRGB swapchain\n");
        return false;
    }
    XrSwapchainCreateInfo ci = { XR_TYPE_SWAPCHAIN_CREATE_INFO };
    ci.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT |
                    XR_SWAPCHAIN_USAGE_MUTABLE_FORMAT_BIT;
    ci.format = DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
    ci.sampleCount = ci.faceCount = ci.arraySize = ci.mipCount = 1;
    ci.width = c->w = w;
    ci.height = c->h = h;
    if (!Ok(xrCreateSwapchain(g_session, &ci, &c->handle), "CreateSwapchain")) return false;
    n = 0;
    xrEnumerateSwapchainImages(c->handle, 0, &n, nullptr);
    std::vector<XrSwapchainImageD3D11KHR> im(n, { XR_TYPE_SWAPCHAIN_IMAGE_D3D11_KHR });
    if (!Ok(xrEnumerateSwapchainImages(c->handle, n, &n, (XrSwapchainImageBaseHeader *)im.data()),
            "EnumerateSwapchainImages"))
        return false;
    for (auto &i : im) {
        // Written as plain UNORM: the game's picture is already gamma encoded.
        D3D11_RENDER_TARGET_VIEW_DESC d = {};
        d.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        d.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
        ID3D11RenderTargetView *v = nullptr;
        if (FAILED(g_dev->CreateRenderTargetView(i.texture, &d, &v))) {
            Log("swapchain view failed\n");
            return false;
        }
        c->images.push_back(i.texture);
        c->targets.push_back(v);
    }
    return true;
}

static XrAction MakeAction(const char *name, XrActionType type)
{
    XrActionCreateInfo ci = { XR_TYPE_ACTION_CREATE_INFO };
    strcpy(ci.actionName, name);
    strcpy(ci.localizedActionName, name);
    ci.actionType = type;
    ci.countSubactionPaths = 2;
    ci.subactionPaths = g_hands;
    XrAction a = XR_NULL_HANDLE;
    Ok(xrCreateAction(g_set, &ci, &a), "CreateAction");
    return a;
}

static bool MakeActions()
{
    xrStringToPath(g_instance, "/user/hand/left", &g_hands[0]);
    xrStringToPath(g_instance, "/user/hand/right", &g_hands[1]);
    XrActionSetCreateInfo si = { XR_TYPE_ACTION_SET_CREATE_INFO };
    strcpy(si.actionSetName, "game");
    strcpy(si.localizedActionSetName, "Game");
    if (!Ok(xrCreateActionSet(g_instance, &si, &g_set), "CreateActionSet")) return false;
    g_aimPose = MakeAction("aim", XR_ACTION_TYPE_POSE_INPUT);
    g_gripPose = MakeAction("grip", XR_ACTION_TYPE_POSE_INPUT);
    g_trigger = MakeAction("trigger", XR_ACTION_TYPE_FLOAT_INPUT);
    g_squeeze = MakeAction("squeeze", XR_ACTION_TYPE_FLOAT_INPUT);
    g_a = MakeAction("a", XR_ACTION_TYPE_BOOLEAN_INPUT);
    g_b = MakeAction("b", XR_ACTION_TYPE_BOOLEAN_INPUT);
    g_stick = MakeAction("thumbstick", XR_ACTION_TYPE_VECTOR2F_INPUT);
    g_stickClick = MakeAction("thumbstick_press", XR_ACTION_TYPE_BOOLEAN_INPUT);
    g_pad = MakeAction("trackpad", XR_ACTION_TYPE_FLOAT_INPUT);
    g_haptic = MakeAction("haptic", XR_ACTION_TYPE_VIBRATION_OUTPUT);

    // Valve Index controllers; the others are close enough to share the layout.
    struct { XrAction action; const char *path; } common[] = {
        { g_aimPose, "input/aim/pose" },         { g_gripPose, "input/grip/pose" },
        { g_trigger, "input/trigger/value" },
        { g_stick, "input/thumbstick" },         { g_stickClick, "input/thumbstick/click" },
        { g_haptic, "output/haptic" },
    };
    for (int profile = 0; profile < 2; profile++) {
        std::vector<XrActionSuggestedBinding> b;
        auto add = [&](XrAction a, int hand, const char *tail) {
            char path[128];
            snprintf(path, sizeof path, "/user/hand/%s/%s", hand ? "right" : "left", tail);
            XrActionSuggestedBinding s = { a, 0 };
            xrStringToPath(g_instance, path, &s.binding);
            b.push_back(s);
        };
        for (int h = 0; h < 2; h++) {
            for (auto &c : common) add(c.action, h, c.path);
            if (profile == 0) add(g_pad, h, "input/trackpad/force");
            // An Index grip is "closed" as soon as fingers rest on it; its force says when it is squeezed.
            add(g_squeeze, h, profile == 0 ? "input/squeeze/force" : "input/squeeze/value");
            bool touchLeft = profile == 1 && h == 0;
            add(g_a, h, touchLeft ? "input/x/click" : "input/a/click");
            add(g_b, h, touchLeft ? "input/y/click" : "input/b/click");
        }
        XrInteractionProfileSuggestedBinding s = { XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING };
        xrStringToPath(g_instance,
                       profile ? "/interaction_profiles/oculus/touch_controller"
                               : "/interaction_profiles/valve/index_controller",
                       &s.interactionProfile);
        s.countSuggestedBindings = (uint32_t)b.size();
        s.suggestedBindings = b.data();
        Ok(xrSuggestInteractionProfileBindings(g_instance, &s), "SuggestInteractionProfileBindings");
    }
    XrSessionActionSetsAttachInfo at = { XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO };
    at.countActionSets = 1;
    at.actionSets = &g_set;
    if (!Ok(xrAttachSessionActionSets(g_session, &at), "AttachSessionActionSets")) return false;
    for (int h = 0; h < 2; h++) {
        XrActionSpaceCreateInfo ci = { XR_TYPE_ACTION_SPACE_CREATE_INFO };
        ci.subactionPath = g_hands[h];
        ci.poseInActionSpace.orientation.w = 1;
        ci.action = g_aimPose;
        Ok(xrCreateActionSpace(g_session, &ci, &g_aimSpace[h]), "CreateActionSpace");
        ci.action = g_gripPose;
        Ok(xrCreateActionSpace(g_session, &ci, &g_gripSpace[h]), "CreateActionSpace");
    }
    return true;
}

static bool StartHeadset()
{
    if (!LoadRuntime()) return false;
    XrSystemGetInfo si = { XR_TYPE_SYSTEM_GET_INFO };
    si.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
    if (!Ok(xrGetSystem(g_instance, &si, &g_system), "GetSystem")) return false;
    XrViewConfigurationView v[2] = { { XR_TYPE_VIEW_CONFIGURATION_VIEW }, { XR_TYPE_VIEW_CONFIGURATION_VIEW } };
    uint32_t n = 2;
    if (!Ok(xrEnumerateViewConfigurationViews(g_instance, g_system, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, 2, &n, v),
            "EnumerateViewConfigurationViews"))
        return false;
    // The recommended size grows with the SteamVR resolution slider; cap it for a 32-bit game.
    float scale = IniFloat("eye_scale", 1), cap = (float)IniInt("eye_max", 2448);
    float w = v[0].recommendedImageRectWidth * scale, h = v[0].recommendedImageRectHeight * scale;
    float fit = fminf(1, cap / fmaxf(w, h));
    g_eyeW = (UINT)(w * fit) & ~1u;
    g_eyeH = (UINT)(h * fit) & ~1u;
    Log("eye size recommended %ux%u, used %ux%u\n", v[0].recommendedImageRectWidth, v[0].recommendedImageRectHeight,
        g_eyeW, g_eyeH);

    XrGraphicsRequirementsD3D11KHR req = { XR_TYPE_GRAPHICS_REQUIREMENTS_D3D11_KHR };
    if (!Ok(xrGetD3D11GraphicsRequirementsKHR(g_instance, g_system, &req), "GetD3D11GraphicsRequirementsKHR") ||
        !MakeDevice(&req.adapterLuid))
        return false;
    XrGraphicsBindingD3D11KHR bind = { XR_TYPE_GRAPHICS_BINDING_D3D11_KHR };
    bind.device = g_dev;
    XrSessionCreateInfo ci = { XR_TYPE_SESSION_CREATE_INFO };
    ci.next = &bind;
    ci.systemId = g_system;
    if (!Ok(xrCreateSession(g_instance, &ci, &g_session), "CreateSession")) return false;
    XrReferenceSpaceCreateInfo rs = { XR_TYPE_REFERENCE_SPACE_CREATE_INFO };
    rs.poseInReferenceSpace.orientation.w = 1;
    rs.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL;
    if (!Ok(xrCreateReferenceSpace(g_session, &rs, &g_local), "CreateReferenceSpace")) return false;
    rs.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_VIEW;
    if (!Ok(xrCreateReferenceSpace(g_session, &rs, &g_head), "CreateReferenceSpace")) return false;
    UINT sw, sh;
    ScreenSize(&sw, &sh);
    AskRate();
    return MakeChain(&g_eyeChain[0], g_eyeW, g_eyeH) && MakeChain(&g_eyeChain[1], g_eyeW, g_eyeH) &&
           MakeChain(&g_hudChain, sw, sh) && MakeChain(&g_canvasChain, sw, sh) &&
           MakeChain(&g_menuChain, kMenuW, kMenuH) && MakeChain(&g_hintChain, kHintW, kHintH) &&
           MakeChain(&g_loadChain, kLoadW, kLoadH) && MakeActions();
}

// ---- one frame ------------------------------------------------------------

static bool g_worn, g_wasOff = true;
static int g_settle;  // frames until the view is centred on a headset that was just put on

bool XrWorn() { return g_mode == 2 || (g_worn && !g_settle); }

static void PollEvents()
{
    XrEventDataBuffer e = { XR_TYPE_EVENT_DATA_BUFFER };
    while (xrPollEvent(g_instance, &e) == XR_SUCCESS) {
        if (e.type == XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED) {
            auto s = ((XrEventDataSessionStateChanged *)&e)->state;
            Log("headset session state %d\n", (int)s);
            // Put on (again): the player may be standing somewhere else now.
            g_worn = s == XR_SESSION_STATE_FOCUSED;
            if (s != XR_SESSION_STATE_FOCUSED && s != XR_SESSION_STATE_VISIBLE) g_wasOff = true;
            if (g_worn && g_wasOff) {
                g_wasOff = false;
                g_settle = 90;
            }
            if (s == XR_SESSION_STATE_READY) {
                XrSessionBeginInfo b = { XR_TYPE_SESSION_BEGIN_INFO };
                b.primaryViewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
                g_running = Ok(xrBeginSession(g_session, &b), "BeginSession");
            } else if (s == XR_SESSION_STATE_STOPPING) {
                g_running = false;
                Ok(xrEndSession(g_session), "EndSession");
            } else if (s == XR_SESSION_STATE_EXITING || s == XR_SESSION_STATE_LOSS_PENDING) {
                g_running = false;
                g_lost = true;
            }
        } else if (e.type == XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING) {
            g_running = false;
            g_lost = true;
        }
        e = { XR_TYPE_EVENT_DATA_BUFFER };
    }
}

static bool Locate(XrSpace space, Pose *out)
{
    XrSpaceLocation l = { XR_TYPE_SPACE_LOCATION };
    if (XR_FAILED(xrLocateSpace(space, g_local, g_time, &l))) return false;
    const XrSpaceLocationFlags need = XR_SPACE_LOCATION_ORIENTATION_VALID_BIT | XR_SPACE_LOCATION_POSITION_VALID_BIT;
    if ((l.locationFlags & need) != need) return false;
    *out = From(l.pose);
    return true;
}

static void Recentre()
{
    Pose head;
    if (!Locate(g_head, &head)) return;
    Vec3 f = Rotate(head.q, { 0, 0, -1 });
    float half = atan2f(-f.x, -f.z) / 2;  // heading only: up stays up
    g_origin = { { 0, sinf(half), 0, cosf(half) }, head.p };
    g_haveOrigin = true;
    Log("recentred\n");
}

static float Float(XrAction a, int h)
{
    XrActionStateGetInfo g = { XR_TYPE_ACTION_STATE_GET_INFO, nullptr, a, g_hands[h] };
    XrActionStateFloat s = { XR_TYPE_ACTION_STATE_FLOAT };
    return XR_SUCCEEDED(xrGetActionStateFloat(g_session, &g, &s)) && s.isActive ? s.currentState : 0;
}

static bool Bool(XrAction a, int h)
{
    XrActionStateGetInfo g = { XR_TYPE_ACTION_STATE_GET_INFO, nullptr, a, g_hands[h] };
    XrActionStateBoolean s = { XR_TYPE_ACTION_STATE_BOOLEAN };
    return XR_SUCCEEDED(xrGetActionStateBoolean(g_session, &g, &s)) && s.isActive && s.currentState;
}

static XrVector2f Stick(int h)
{
    XrActionStateGetInfo g = { XR_TYPE_ACTION_STATE_GET_INFO, nullptr, g_stick, g_hands[h] };
    XrActionStateVector2f s = { XR_TYPE_ACTION_STATE_VECTOR2F };
    return XR_SUCCEEDED(xrGetActionStateVector2f(g_session, &g, &s)) && s.isActive ? s.currentState : XrVector2f{};
}

static void ReadControllers()
{
    XrActiveActionSet active = { g_set, XR_NULL_PATH };
    XrActionsSyncInfo si = { XR_TYPE_ACTIONS_SYNC_INFO };
    si.countActiveActionSets = 1;
    si.activeActionSets = &active;
    XrResult r = xrSyncActions(g_session, &si);
    bool have = r == XR_SUCCESS;
    Pose back = Inverse(g_origin);
    // A little slack, so that a half-pulled trigger does not chatter.
    auto past = [](bool before, float v, float on, float off) { return v > (before ? off : on); };
    for (int h = 0; h < 2; h++) {
        Pose aim = {}, grip = {};
        g_frame.hand[h] = have && Locate(g_aimSpace[h], &aim) && Locate(g_gripSpace[h], &grip);
        bool *d = g_raw.down[h];
        if (!g_frame.hand[h]) {
            memset(d, 0, sizeof g_raw.down[h]);
            continue;
        }
        g_frame.aim[h] = Compose(back, aim);
        g_frame.grip[h] = Compose(back, grip);
        XrVector2f s = Stick(h);
        d[B_TRIGGER] = past(d[B_TRIGGER], Float(g_trigger, h), 0.55f, 0.35f);
        d[B_GRIP] = past(d[B_GRIP], Float(g_squeeze, h), 0.10f, 0.04f);
        d[B_A] = Bool(g_a, h);
        d[B_B] = Bool(g_b, h);
        d[B_STICK_UP] = past(d[B_STICK_UP], s.y, 0.7f, 0.4f);
        d[B_STICK_DOWN] = past(d[B_STICK_DOWN], -s.y, 0.7f, 0.4f);
        d[B_STICK_LEFT] = past(d[B_STICK_LEFT], -s.x, 0.7f, 0.4f);
        d[B_STICK_RIGHT] = past(d[B_STICK_RIGHT], s.x, 0.7f, 0.4f);
        d[B_STICK] = Bool(g_stickClick, h);
        d[B_PAD] = past(d[B_PAD], Float(g_pad, h), 0.4f, 0.2f);
        static bool seen[2][B_COUNT];  // each button's first press, to see in the log that it arrives
        for (int b = 0; b < B_COUNT; b++)
            if (d[b] && !seen[h][b]) {
                seen[h][b] = true;
                Log("first press: %s hand, button %d\n", h ? "right" : "left", b);
            }
    }
}

// The game stops for seconds while it loads. The headset wants pictures all the time, so a thread of its own
// takes over then: OpenXR's frames and the Direct3D 11 context belong to whoever holds this lock.
static std::recursive_mutex g_lock;
static std::atomic<DWORD> g_submitted;  // GetTickCount of the game's last frame; 0: none yet

static bool Begin()
{
    PollEvents();
    g_begun = false;
    if (!g_running || g_lost) return false;
    XrFrameState st = { XR_TYPE_FRAME_STATE };
    if (!Ok(xrWaitFrame(g_session, nullptr, &st), "WaitFrame")) return false;
    if (!Ok(xrBeginFrame(g_session, nullptr), "BeginFrame")) return false;
    g_begun = true;
    g_render = st.shouldRender;
    g_time = st.predictedDisplayTime;
    static XrDuration period, sum;  // SteamVR's figure wobbles: the mean of 100 frames
    static int frames;
    sum += st.predictedDisplayPeriod;
    if (++frames == 100) {
        if (sum > 0 && llabs(sum / 100 - period) > 800000) {
            period = sum / 100;
            Log("headset runs at about %.0f Hz\n", 1e9 / period);
        }
        sum = frames = 0;
    }
    if (!g_haveOrigin || (g_settle > 0 && --g_settle == 0)) Recentre();
    return true;
}

static void NextFrame()
{
    g_frame.active = false;
    if (!Begin()) return;

    XrViewLocateInfo li = { XR_TYPE_VIEW_LOCATE_INFO };
    li.viewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
    li.displayTime = g_time;
    li.space = g_local;
    XrViewState vs = { XR_TYPE_VIEW_STATE };
    XrView v[2] = { { XR_TYPE_VIEW }, { XR_TYPE_VIEW } };
    uint32_t n = 2;
    if (Ok(xrLocateViews(g_session, &li, &vs, 2, &n, v), "LocateViews") &&
        (vs.viewStateFlags & XR_VIEW_STATE_ORIENTATION_VALID_BIT)) {
        Pose back = Inverse(g_origin);
        for (int e = 0; e < 2; e++) {
            g_views[e] = v[e];
            g_frame.eye[e] = Compose(back, From(v[e].pose));
            g_frame.fov[e] = { tanf(v[e].fov.angleLeft), tanf(v[e].fov.angleRight), tanf(v[e].fov.angleUp),
                               tanf(v[e].fov.angleDown) };
        }
        g_frame.active = true;
    }
    ReadControllers();
    HandsUpdate(g_frame, g_raw, g_immersive, &g_buttons);
    if (HandsWantRecentre()) Recentre();
}

static ID3D11Texture2D *Shared(HANDLE h)
{
    static std::map<HANDLE, ID3D11Texture2D *> open;
    auto it = open.find(h);
    if (it != open.end()) return it->second;
    ID3D11Texture2D *t = nullptr;
    HRESULT hr = g_dev->OpenSharedResource(h, __uuidof(ID3D11Texture2D), (void **)&t);
    if (FAILED(hr)) Log("cannot open the game's picture: %08lx\n", hr);
    return open[h] = t;
}

bool XrReadPixel(HANDLE shared, float *value)
{
    std::lock_guard<std::recursive_mutex> hold(g_lock);
    static ID3D11Texture2D *copy[3];
    static unsigned n;
    ID3D11Texture2D *src = Shared(shared);
    if (!src) return false;
    if (!copy[0]) {
        D3D11_TEXTURE2D_DESC d = { 1, 1, 1, 1, DXGI_FORMAT_R32_FLOAT, { 1, 0 }, D3D11_USAGE_STAGING, 0, D3D11_CPU_ACCESS_READ };
        for (auto &c : copy)
            if (FAILED(g_dev->CreateTexture2D(&d, nullptr, &c))) return false;
    }
    D3D11_MAPPED_SUBRESOURCE m = {};
    bool ok = n >= 3 && SUCCEEDED(g_ctx->Map(copy[n % 3], 0, D3D11_MAP_READ, D3D11_MAP_FLAG_DO_NOT_WAIT, &m));
    if (ok) {
        *value = *(float *)m.pData;
        g_ctx->Unmap(copy[n % 3], 0);
    }
    g_ctx->CopyResource(copy[n++ % 3], src);
    g_ctx->Flush();
    return ok;
}

static void DrawHands(ID3D11Texture2D *scene, ID3D11RenderTargetView *target, int eye)
{
    WeaponItem items[kMaxItems];
    WeaponsDraw(scene, target, g_shot.frame.eye[eye], g_shot.frame.fov[eye], items, HandsItems(items));
}

// Copies src into the next image of the chain; draws what the hands hold on top for an eye.
static bool Fill(Chain *c, ID3D11Texture2D *src, int eye)
{
    uint32_t i = 0;
    if (!src || !Ok(xrAcquireSwapchainImage(c->handle, nullptr, &i), "AcquireSwapchainImage")) return false;
    XrSwapchainImageWaitInfo w = { XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO };
    w.timeout = 100000000;
    bool ok = Ok(xrWaitSwapchainImage(c->handle, &w), "WaitSwapchainImage");
    if (ok) {
        g_ctx->CopySubresourceRegion(c->images[i], 0, 0, 0, 0, src, 0, nullptr);
        if (eye >= 0) DrawHands(src, c->targets[i], eye);
    }
    return Ok(xrReleaseSwapchainImage(c->handle, nullptr), "ReleaseSwapchainImage") && ok;
}

static ID3D11Texture2D *MenuTexture()
{
    static ID3D11Texture2D *t;
    if (!t) {
        D3D11_TEXTURE2D_DESC d = { kMenuW, kMenuH, 1, 1, DXGI_FORMAT_B8G8R8A8_UNORM, { 1, 0 } };
        if (FAILED(g_dev->CreateTexture2D(&d, nullptr, &t))) return nullptr;
    }
    g_ctx->UpdateSubresource(t, 0, nullptr, MenuPixels(), kMenuW * 4, 0);
    return t;
}

static ID3D11Texture2D *HintTexture()
{
    static ID3D11Texture2D *t;
    if (!t) {
        D3D11_TEXTURE2D_DESC d = { kHintW, kHintH, 1, 1, DXGI_FORMAT_B8G8R8A8_UNORM, { 1, 0 } };
        if (FAILED(g_dev->CreateTexture2D(&d, nullptr, &t))) return nullptr;
    }
    g_ctx->UpdateSubresource(t, 0, nullptr, HintPixels(), kHintW * 4, 0);
    return t;
}

static XrCompositionLayerQuad Quad(const Chain &c, float distance, float halfW, float halfH)
{
    XrCompositionLayerQuad q = { XR_TYPE_COMPOSITION_LAYER_QUAD };
    q.space = g_local;
    q.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
    q.subImage.swapchain = c.handle;
    q.subImage.imageRect.extent = { (int32_t)c.w, (int32_t)c.h };
    q.pose = To(Compose(g_origin, { { 0, 0, 0, 1 }, { 0, 0, -distance } }));
    q.size = { 2 * halfW, 2 * halfH };
    return q;
}

// What was shown last; it can be shown again without drawing.
static XrCompositionLayerProjectionView g_pv[2];
static XrCompositionLayerProjection g_projLayer;
static XrCompositionLayerQuad g_quadLayer, g_menuLayer, g_hintLayer, g_loadLayer;
static std::vector<XrCompositionLayerBaseHeader *> g_layers;

static void ShowLayers()
{
    XrFrameEndInfo ei = { XR_TYPE_FRAME_END_INFO };
    ei.displayTime = g_time;
    ei.environmentBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
    ei.layerCount = g_render ? (uint32_t)g_layers.size() : 0;
    ei.layers = g_layers.data();
    Ok(xrEndFrame(g_session, &ei), "EndFrame");
    g_begun = false;
}

static void LayLoading()
{
    static ID3D11Texture2D *t;
    static bool filled;
    g_layers.clear();
    if (!t) {
        D3D11_TEXTURE2D_DESC d = { kLoadW, kLoadH, 1, 1, DXGI_FORMAT_B8G8R8A8_UNORM, { 1, 0 } };
        if (FAILED(g_dev->CreateTexture2D(&d, nullptr, &t))) return;
        g_ctx->UpdateSubresource(t, 0, nullptr, LoadingPixels(), kLoadW * 4, 0);
        Log("loading screen shown\n");
    }
    if (!filled) filled = Fill(&g_loadChain, t, -1);
    if (!filled) return;
    g_loadLayer = Quad(g_loadChain, 2, 0.8f, 0.8f * kLoadH / kLoadW);
    g_layers.push_back((XrCompositionLayerBaseHeader *)&g_loadLayer);
}

static void EndFrame(const VrImages &im)
{
    if (!g_begun) return;
    auto &pv = g_pv;
    auto &proj = g_projLayer;
    auto &quad = g_quadLayer, &menu = g_menuLayer, &hint = g_hintLayer;
    auto &layers = g_layers;
    proj = { XR_TYPE_COMPOSITION_LAYER_PROJECTION };
    layers.clear();
    if (g_render && im.loading) {
        LayLoading();
    } else if (g_render && im.immersive && g_shot.frame.active) {
        bool ok = true;
        for (int e = 0; e < 2; e++) {
            ok &= Fill(&g_eyeChain[e], Shared(im.eye[e]), e);
            pv[e] = { XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW };
            pv[e].pose = g_shot.views[e].pose;  // the pose this picture was drawn from
            pv[e].fov = g_shot.views[e].fov;
            pv[e].subImage.swapchain = g_eyeChain[e].handle;
            pv[e].subImage.imageRect.extent = { (int32_t)g_eyeW, (int32_t)g_eyeH };
        }
        proj.space = g_local;
        proj.viewCount = 2;
        proj.views = pv;
        if (ok) layers.push_back((XrCompositionLayerBaseHeader *)&proj);
        if (Fill(&g_hudChain, Shared(im.hud), -1)) {
            // Exactly as wide as the game camera sees, so the game's crosshair lines up with the world.
            const float d = (float)g_settings.distance;
            quad = Quad(g_hudChain, d, d * im.tanX, d * im.tanY);
            quad.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
            layers.push_back((XrCompositionLayerBaseHeader *)&quad);
        }
    } else if (g_render && im.canvas && Fill(&g_canvasChain, Shared(im.canvas), -1)) {
        quad = Quad(g_canvasChain, kCinemaDistance, kCinemaHalfWidth, kCinemaHalfWidth * 9 / 16);
        layers.push_back((XrCompositionLayerBaseHeader *)&quad);
    }
    if (g_render && !im.immersive && !im.loading && !MenuIsOpen() && Fill(&g_hintChain, HintTexture(), -1)) {
        const float half = kCinemaHalfWidth * 0.45f;
        hint = Quad(g_hintChain, kCinemaDistance, half, half * kHintH / kHintW);
        hint.pose = To(Compose(g_origin, { { 0, 0, 0, 1 }, { 0, -kCinemaHalfWidth * 0.5625f - half * 0.12f, -kCinemaDistance } }));
        layers.push_back((XrCompositionLayerBaseHeader *)&hint);
    }
    if (g_render && MenuIsOpen() && MenuPixels() && Fill(&g_menuChain, MenuTexture(), -1)) {
        menu = Quad(g_menuChain, 1, kMenuHalfWidth, kMenuHalfHeight);
        menu.pose = To(Compose(g_origin, MenuPose()));
        layers.push_back((XrCompositionLayerBaseHeader *)&menu);
    }
    ShowLayers();
}

static DWORD WINAPI KeepShowing(void *)
{
    while (!g_lost) {
        Sleep(4);
        DWORD last = g_submitted;
        if (last && (int)(GetTickCount() - last) < 150) continue;  // the game keeps up
        if (!g_lock.try_lock()) continue;
        std::lock_guard<std::recursive_mutex> hold(g_lock, std::adopt_lock);
        if (g_submitted != last) continue;
        if (!g_begun) {
            Begin();
            continue;
        }
        if (!last && g_render) LayLoading();  // no picture from the game yet
        ShowLayers();
        Begin();
    }
    return 0;
}

// ---- simulator ------------------------------------------------------------

static void Simulate()
{
    // Head slightly turned and moved, so that a wrong matrix is plain to see.
    float yaw = IniFloat("sim_yaw", 0) * 3.14159265f / 360;
    float pitch = IniFloat("sim_pitch", 0) * 3.14159265f / 360;
    Pose head = { Mul({ 0, sinf(yaw), 0, cosf(yaw) }, { sinf(pitch), 0, 0, cosf(pitch) }),
                  { IniFloat("sim_x", 0), IniFloat("sim_y", 0), IniFloat("sim_z", 0) } };
    g_frame.active = true;
    for (int e = 0; e < 2; e++) {
        g_frame.eye[e] = Compose(head, { { 0, 0, 0, 1 }, { e ? 0.032f : -0.032f, 0, 0 } });
        g_frame.fov[e] = { e ? -0.9f : -1.2f, e ? 1.2f : 0.9f, 1.1f, -1.1f };
        if (Recording()) g_frame.fov[e] = { -1.1918f, 1.1918f, 1.1918f, -1.1918f };  // the game's own 16:9 in the middle
    }
    g_buttons.hand = 1;
    g_frame.hand[1] = true;
    float p = IniFloat("sim_aim_pitch", 0) * 3.14159265f / 360, y = IniFloat("sim_aim_yaw", 0) * 3.14159265f / 360;
    g_frame.aim[1] = { Mul({ 0, sinf(y), 0, cosf(y) }, { sinf(p), 0, 0, cosf(p) }), { 0.16f, -0.18f, -0.42f } };
    g_frame.grip[1] = g_frame.aim[1];
}

// Tests move the hands through out\hands_L.txt and hands_R.txt: "x y z pitch yaw button ..."
// (metres, degrees, numbers of enum Button). A hand without a file is not tracked, except the right.
static void SimulateHands()
{
    for (int h = 0; h < 2; h++) {
        char path[MAX_PATH];
        snprintf(path, sizeof path, "%s\\hands_%c.txt", OutDir(), h ? 'R' : 'L');
        FILE *f = fopen(path, "r");
        if (!f) continue;
        float x, y, z, pitch, yaw;
        if (fscanf(f, "%f %f %f %f %f", &x, &y, &z, &pitch, &yaw) == 5) {
            float p = pitch * 3.14159265f / 360, w = yaw * 3.14159265f / 360;
            g_frame.hand[h] = true;
            g_frame.aim[h] = { Mul({ 0, sinf(w), 0, cosf(w) }, { sinf(p), 0, 0, cosf(p) }), { x, y, z } };
            if (Recording()) {  // the script moves in steps, an arm does not
                static Pose arm[2];
                static bool have[2];
                const float k = 1 - expf(-1 / (60 * 0.07f));
                Quat a = arm[h].q, b = g_frame.aim[h].q;
                float s = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w < 0 ? -k : k;
                Quat q = { a.x * (1 - k) + b.x * s, a.y * (1 - k) + b.y * s, a.z * (1 - k) + b.z * s, a.w * (1 - k) + b.w * s };
                float n = 1 / sqrtf(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w + 1e-9f);
                if (have[h]) g_frame.aim[h] = { { q.x * n, q.y * n, q.z * n, q.w * n }, arm[h].p * (1 - k) + g_frame.aim[h].p * k };
                arm[h] = g_frame.aim[h];
                have[h] = true;
            }
            g_frame.grip[h] = g_frame.aim[h];
            memset(g_raw.down[h], 0, sizeof g_raw.down[h]);
            for (int b; fscanf(f, "%d", &b) == 1;)
                if (b >= 0 && b < B_COUNT) g_raw.down[h][b] = true;
            static const bool rest = IniInt("sim_rest", 0) != 0;  // fingers that never leave the trackpads
            if (rest) g_raw.down[h][B_PAD] = true;
        }
        fclose(f);
    }
}

static void SaveTexture(ID3D11Texture2D *src, const char *base, const char *tail)
{
    D3D11_TEXTURE2D_DESC d;
    src->GetDesc(&d);
    UINT w = d.Width, h = d.Height;
    d.Usage = D3D11_USAGE_STAGING;
    d.BindFlags = d.MiscFlags = 0;
    d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ID3D11Texture2D *s = nullptr;
    if (FAILED(g_dev->CreateTexture2D(&d, nullptr, &s))) return;
    g_ctx->CopyResource(s, src);
    D3D11_MAPPED_SUBRESOURCE m = {};
    if (SUCCEEDED(g_ctx->Map(s, 0, D3D11_MAP_READ, 0, &m))) {
        char path[MAX_PATH];
        snprintf(path, sizeof path, "%s_%s.bmp", base, tail);
        if (FILE *f = fopen(path, "wb")) {
            BITMAPINFOHEADER ih = { sizeof ih, (LONG)w, -(LONG)h, 1, 32 };
            BITMAPFILEHEADER fh = { 0x4D42, (DWORD)(sizeof fh + sizeof ih + w * h * 4), 0, 0, sizeof fh + sizeof ih };
            fwrite(&fh, sizeof fh, 1, f);
            fwrite(&ih, sizeof ih, 1, f);
            for (UINT y = 0; y < h; y++) fwrite((BYTE *)m.pData + y * m.RowPitch, 4, w, f);
            fclose(f);
        }
        g_ctx->Unmap(s, 0);
    }
    s->Release();
}

static void SimulateSubmit(const VrImages &im)
{
    // Waits like xrWaitFrame would for a headset of sim_hz.
    static const float hz = IniFloat("sim_hz", 90);
    static LARGE_INTEGER freq, next;
    if (!freq.QuadPart) QueryPerformanceFrequency(&freq);
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    LONGLONG step = (LONGLONG)(freq.QuadPart / hz);
    if (next.QuadPart < now.QuadPart) next.QuadPart += ((now.QuadPart - next.QuadPart) / step + 1) * step;
    while (now.QuadPart < next.QuadPart) {
        Sleep(0);
        QueryPerformanceCounter(&now);
    }
    if (im.save && MenuIsOpen() && MenuPixels()) SaveTexture(MenuTexture(), im.save, "menu");
    if (im.save && !im.immersive && HintTexture()) SaveTexture(HintTexture(), im.save, "hint");
    // Cutscenes stay out of the film, the options panel does not; closing it takes the game a moment.
    static DWORD panel;
    if (MenuIsOpen()) panel = GetTickCount() | 1;
    if (Recording() && (im.immersive || (panel && GetTickCount() - panel < 700))) {
        static ID3D11Texture2D *film;
        static ID3D11RenderTargetView *view;
        ID3D11Texture2D *src = Shared(im.eye[1]), *canvas = Shared(im.canvas);
        if (src && !film) {
            D3D11_TEXTURE2D_DESC d;
            src->GetDesc(&d);
            d.MiscFlags = 0;
            d.BindFlags = D3D11_BIND_RENDER_TARGET;
            if (SUCCEEDED(g_dev->CreateTexture2D(&d, nullptr, &film))) g_dev->CreateRenderTargetView(film, nullptr, &view);
        }
        if (src && view) {
            const Pose &eye = g_shot.frame.eye[1];
            const Fov &fov = g_shot.frame.fov[1];
            const Quat straight = { 0, 0, 0, 1 };
            if (im.immersive) {
                const float d = (float)g_settings.distance;
                g_ctx->CopyResource(film, src);
                DrawHands(src, view, 1);
                RecordPanel(g_dev, g_ctx, film, Shared(im.hud), eye, fov, { straight, { 0, 0, -d } }, d * im.tanX, d * im.tanY);
            } else {
                const float black[4] = { 0, 0, 0, 1 };
                g_ctx->ClearRenderTargetView(view, black);
                RecordPanel(g_dev, g_ctx, film, canvas, eye, fov, { straight, { 0, 0, -kCinemaDistance } }, kCinemaHalfWidth,
                            kCinemaHalfWidth * 9 / 16);
            }
            if (MenuIsOpen() && MenuPixels())
                RecordPanel(g_dev, g_ctx, film, MenuTexture(), eye, fov, MenuPose(), kMenuHalfWidth, kMenuHalfHeight);
            RecordFrame(g_dev, g_ctx, film, nullptr);
        }
    }
    if (!im.immersive || !im.save) return;
    for (int e = 0; e < 2; e++) {
        ID3D11Texture2D *src = Shared(im.eye[e]), *dst = nullptr;
        if (!src) return;
        D3D11_TEXTURE2D_DESC d;
        src->GetDesc(&d);
        d.MiscFlags = 0;
        d.BindFlags = D3D11_BIND_RENDER_TARGET;
        ID3D11RenderTargetView *v = nullptr;
        if (FAILED(g_dev->CreateTexture2D(&d, nullptr, &dst)) || FAILED(g_dev->CreateRenderTargetView(dst, nullptr, &v)))
            return;
        g_ctx->CopyResource(dst, src);
        DrawHands(src, v, e);
        SaveTexture(dst, im.save, e ? "right" : "left");
        v->Release();
        dst->Release();
    }
}

// ---- interface ------------------------------------------------------------

bool XrStart()
{
    g_mode = IniInt("vr", 1);
    SettingsLoad();
    if (g_mode == 2) {
        g_eyeW = g_eyeH = (UINT)IniInt("eye_size", 1440);
        Simulate();
        if (!MakeDevice(nullptr)) return false;
    } else if (g_mode != 1 || !StartHeadset()) {
        g_mode = 0;
        return false;
    }
    WeaponsStart(g_dev, g_ctx, g_eyeW, g_eyeH);
    HandsStart();
    if (g_mode == 1 && IniInt("loading_screen", 1)) CreateThread(nullptr, 0, KeepShowing, nullptr, 0, nullptr);
    return true;
}

void XrEyeSize(UINT *w, UINT *h)
{
    *w = g_eyeW;
    *h = g_eyeH;
}

const VrFrame &XrFrame() { return g_frame; }
const VrButtons &XrButtons() { return g_buttons; }

void XrSubmit(const VrImages &images)
{
    std::lock_guard<std::recursive_mutex> hold(g_lock);
    g_immersive = images.immersive;
    auto current = g_shot;
    current.frame = g_frame;
    memcpy(current.views, g_views, sizeof g_views);
    g_shot = images.late ? g_shotBefore : current;
    g_shotBefore = current;
    if (g_mode == 2) {
        SimulateSubmit(images);
        SimulateHands();
        static const bool player = IniInt("player", 0) != 0;
        static double before;
        if (player && RecordSeconds() >= 0 && (g_immersive || MenuIsOpen())) PlayerMove(&g_frame, &g_raw, fminf(fmaxf((float)(RecordSeconds() - before), 0), 0.05f));  // the film clock steps back at a cut
        before = RecordSeconds();
        HandsUpdate(g_frame, g_raw, g_immersive, &g_buttons);
        return;
    }
    if (g_lost) return;
    if (!g_submitted) Log("the game's first picture\n");
    DWORD last = g_submitted;
    int gap = (int)(GetTickCount() - last);
    if (last && gap > 500) Log("the game stopped for %.1f s\n", gap / 1000.0);
    EndFrame(images);
    NextFrame();
    g_submitted = GetTickCount() | 1;
}

void XrHaptic(int hand, float strength, float seconds)
{
    if (g_mode != 1 || !g_running) return;
    XrHapticVibration v = { XR_TYPE_HAPTIC_VIBRATION };
    v.amplitude = strength;
    v.duration = (XrDuration)(seconds * 1e9);
    v.frequency = XR_FREQUENCY_UNSPECIFIED;
    XrHapticActionInfo i = { XR_TYPE_HAPTIC_ACTION_INFO };
    i.action = g_haptic;
    i.subactionPath = g_hands[hand];
    xrApplyHapticFeedback(g_session, &i, (XrHapticBaseHeader *)&v);
}
