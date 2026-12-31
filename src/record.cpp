#include "record.h"
#include "vr.h"
#include "input.h"
#include <d3d11.h>
#include <d3dcompiler.h>
#include <map>
#include <emmintrin.h>
#include <stdio.h>
#include <string.h>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <vector>

static const UINT kW = 1920, kH = 1080;
static LARGE_INTEGER g_start;
static HANDLE g_pipe;
static std::mutex g_lock;
static std::condition_variable g_wake;
struct Picture {
    std::vector<DWORD> pixels;
    int times;
};
static std::deque<Picture *> g_full, g_empty;
static int g_dropped;

static const char *Tool()
{
    static char path[MAX_PATH];
    static bool read;
    if (!read) IniText("record", path, sizeof path);
    read = true;
    return path;
}

bool Recording() { return Tool()[0] != 0; }

static bool g_blink;

bool RecordBlink()
{
    bool b = g_blink;
    g_blink = false;
    return b;
}

static LARGE_INTEGER g_freq;

double RecordSeconds()
{
    if (!g_start.QuadPart) return -1;
    LARGE_INTEGER now, freq;
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&freq);
    return (double)(now.QuadPart - g_start.QuadPart) / freq.QuadPart;
}

static DWORD WINAPI Writer(void *)
{
    for (;;) {
        std::unique_lock<std::mutex> hold(g_lock);
        g_wake.wait(hold, [] { return !g_full.empty(); });
        Picture *p = g_full.front();
        g_full.pop_front();
        hold.unlock();
        for (int i = 0; i < p->times; i++) {
            DWORD done;
            if (!WriteFile(g_pipe, p->pixels.data(), kW * kH * 4, &done, nullptr)) {
                Log("the film stopped (%lu)\n", GetLastError());
                return 0;
            }
        }
        hold.lock();
        g_empty.push_back(p);
    }
}

static bool Open()
{
    SECURITY_ATTRIBUTES sa = { sizeof sa, nullptr, TRUE };
    HANDLE in;
    if (!CreatePipe(&in, &g_pipe, &sa, 32 << 20)) return false;
    SetHandleInformation(g_pipe, HANDLE_FLAG_INHERIT, 0);
    char line[1024];
    snprintf(line, sizeof line,
             "\"%s\" -y -loglevel error -f rawvideo -pix_fmt bgr0 -s 1920x1080 -r 60 -i - -c:v h264_nvenc -preset p4 "
             "-rc vbr -cq 17 -b:v 0 -pix_fmt yuv420p \"%s\\film.mp4\"", Tool(), OutDir());
    STARTUPINFOA si = { sizeof si };
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = in;
    PROCESS_INFORMATION pi;
    bool ok = CreateProcessA(nullptr, line, nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi) != 0;
    CloseHandle(in);
    if (!ok) return false;
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    for (int i = 0; i < 8; i++) g_empty.push_back(new Picture{ std::vector<DWORD>(kW * kH), 1 });
    CreateThread(nullptr, 0, Writer, nullptr, 0, nullptr);
    QueryPerformanceCounter(&g_start);
    return true;
}

// Display over scene, premultiplied: out = display + scene * (1 - alpha).
static void Blend(DWORD *out, const DWORD *scene, const DWORD *hud)
{
    const __m128i zero = _mm_setzero_si128(), full = _mm_set1_epi16(256);
    for (UINT x = 0; x < kW; x += 4) {
        __m128i s = _mm_loadu_si128((const __m128i *)(scene + x)), h = _mm_loadu_si128((const __m128i *)(hud + x));
        if (_mm_movemask_epi8(_mm_cmpeq_epi8(h, zero)) != 0xFFFF) {
            auto half = [&](__m128i sc, __m128i hu) {
                __m128i a = _mm_shufflehi_epi16(_mm_shufflelo_epi16(hu, 0xFF), 0xFF);
                return _mm_srli_epi16(_mm_mullo_epi16(sc, _mm_sub_epi16(full, _mm_add_epi16(a, _mm_srli_epi16(a, 7)))), 8);
            };
            __m128i lo = half(_mm_unpacklo_epi8(s, zero), _mm_unpacklo_epi8(h, zero));
            __m128i hi = half(_mm_unpackhi_epi8(s, zero), _mm_unpackhi_epi8(h, zero));
            s = _mm_adds_epu8(_mm_packus_epi16(lo, hi), h);
        }
        _mm_storeu_si128((__m128i *)(out + x), s);
    }
}

static const char kPanelShader[] = R"(
Texture2D panel : register(t0);
SamplerState smooth : register(s0);
cbuffer c : register(b0) { float4 from, x, y, z, size; }  // the eye and its picture in the panel's own space
void vs(uint i : SV_VertexID, out float4 o : SV_Position, out float2 uv : TEXCOORD) {
    uv = float2(i == 1 ? 2 : 0, i == 2 ? 2 : 0);
    o = float4(uv.x * 2 - 1, 1 - uv.y * 2, 0, 1);
}
float4 ps(float4 p : SV_Position, float2 uv : TEXCOORD) : SV_Target {
    float3 d = z.xyz + x.xyz * uv.x + y.xyz * uv.y;
    float2 hit = from.xy - d.xy * (from.z / d.z);
    float2 at = float2(0.5 + hit.x / size.x * 0.5, 0.5 - hit.y / size.y * 0.5);
    float2 px = fwidth(at) + 1e-6, edge = saturate(min(at, 1 - at) / px + 0.5);
    float4 c = panel.Sample(smooth, at);
    return d.z < 0 && from.z > 0 ? c * edge.x * edge.y : 0;
}
)";

void RecordPanel(ID3D11Device *dev, ID3D11DeviceContext *ctx, ID3D11Texture2D *target, ID3D11Texture2D *panel,
                 const Pose &eye, const Fov &f, const Pose &at, float halfW, float halfH)
{
    static ID3D11VertexShader *vs;
    static ID3D11PixelShader *ps;
    static ID3D11Buffer *buffer;
    static ID3D11SamplerState *sampler;
    static ID3D11BlendState *over;
    static bool failed;
    struct Copy { ID3D11Texture2D *t; ID3D11ShaderResourceView *v; };
    static std::map<std::pair<UINT, UINT>, Copy> copies;
    static std::map<ID3D11Texture2D *, ID3D11RenderTargetView *> targets;
    if (failed || !panel || !target) return;
    if (!vs) {
        ID3DBlob *a = nullptr, *b = nullptr, *err = nullptr;
        failed = FAILED(D3DCompile(kPanelShader, sizeof kPanelShader - 1, "panel", nullptr, nullptr, "vs", "vs_4_0", 0, 0, &a, &err)) ||
                 FAILED(D3DCompile(kPanelShader, sizeof kPanelShader - 1, "panel", nullptr, nullptr, "ps", "ps_4_0", 0, 0, &b, &err));
        if (failed) {
            Log("panel shader: %s\n", err ? (char *)err->GetBufferPointer() : "?");
            return;
        }
        D3D11_BUFFER_DESC bd = { 80, D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER };
        D3D11_SAMPLER_DESC sd = {};
        sd.Filter = D3D11_FILTER_ANISOTROPIC;
        sd.MaxAnisotropy = 8;
        sd.MaxLOD = D3D11_FLOAT32_MAX;
        sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        D3D11_BLEND_DESC ld = {};
        ld.RenderTarget[0] = { TRUE, D3D11_BLEND_ONE, D3D11_BLEND_INV_SRC_ALPHA, D3D11_BLEND_OP_ADD, D3D11_BLEND_ONE,
                               D3D11_BLEND_INV_SRC_ALPHA, D3D11_BLEND_OP_ADD, D3D11_COLOR_WRITE_ENABLE_ALL };
        failed = FAILED(dev->CreateVertexShader(a->GetBufferPointer(), a->GetBufferSize(), nullptr, &vs)) ||
                 FAILED(dev->CreatePixelShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &ps)) ||
                 FAILED(dev->CreateBuffer(&bd, nullptr, &buffer)) || FAILED(dev->CreateSamplerState(&sd, &sampler)) ||
                 FAILED(dev->CreateBlendState(&ld, &over));
        if (failed) return;
    }
    D3D11_TEXTURE2D_DESC d, td;
    panel->GetDesc(&d);
    target->GetDesc(&td);
    Copy &c = copies[{ d.Width, d.Height }];
    if (!c.t) {
        d.MipLevels = 0;
        d.Usage = D3D11_USAGE_DEFAULT;
        d.CPUAccessFlags = 0;
        d.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
        d.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;
        failed = FAILED(dev->CreateTexture2D(&d, nullptr, &c.t)) || FAILED(dev->CreateShaderResourceView(c.t, nullptr, &c.v));
        if (failed) return;
    }
    ID3D11RenderTargetView *&view = targets[target];
    if (!view && FAILED(dev->CreateRenderTargetView(target, nullptr, &view))) return;
    ctx->CopySubresourceRegion(c.t, 0, 0, 0, 0, panel, 0, nullptr);
    ctx->GenerateMips(c.v);
    Pose e = Compose(Inverse(at), eye);
    Vec3 z = Rotate(e.q, { f.l, f.u, -1 }), x = Rotate(e.q, { f.r - f.l, 0, 0 }), y = Rotate(e.q, { 0, f.d - f.u, 0 });
    const float k[20] = { e.p.x, e.p.y, e.p.z, 0, x.x, x.y, x.z, 0, y.x, y.y, y.z, 0, z.x, z.y, z.z, 0, halfW, halfH };
    ctx->UpdateSubresource(buffer, 0, nullptr, k, 0, 0);
    D3D11_VIEWPORT vp = { 0, 0, (float)td.Width, (float)td.Height, 0, 1 };
    ctx->OMSetRenderTargets(1, &view, nullptr);
    ctx->OMSetBlendState(over, nullptr, 0xffffffff);
    ctx->OMSetDepthStencilState(nullptr, 0);
    ctx->RSSetState(nullptr);
    ctx->RSSetViewports(1, &vp);
    ctx->IASetInputLayout(nullptr);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ctx->VSSetShader(vs, nullptr, 0);
    ctx->PSSetShader(ps, nullptr, 0);
    ctx->PSSetConstantBuffers(0, 1, &buffer);
    ctx->PSSetShaderResources(0, 1, &c.v);
    ctx->PSSetSamplers(0, 1, &sampler);
    ctx->Draw(3, 0);
    ID3D11ShaderResourceView *none = nullptr;
    ID3D11RenderTargetView *noTarget = nullptr;
    ctx->PSSetShaderResources(0, 1, &none);
    ctx->OMSetRenderTargets(1, &noTarget, nullptr);
}

void RecordFrame(ID3D11Device *dev, ID3D11DeviceContext *ctx, ID3D11Texture2D *eye, ID3D11Texture2D *hud)
{
    static const int kRing = 4;
    static ID3D11Texture2D *copy[kRing][2];
    static double when[kRing];
    static unsigned n;
    static bool failed;
    if (failed || !eye) return;
    // Cutscenes are left out: the film's clock stands still meanwhile.
    static double last;
    double now = RecordSeconds();
    if (now - last > 0.25) {
        QueryPerformanceFrequency(&g_freq);
        g_start.QuadPart += (long long)((now - last) * g_freq.QuadPart);
        now = last;
        Log("film: cut at %.2f s\n", now);
    }
    last = now;
    if (!copy[0][0]) {
        for (auto &c : copy)
            for (int i = 0; i < 2; i++) {
                if (i && !hud) continue;
                D3D11_TEXTURE2D_DESC d;
                (i ? hud : eye)->GetDesc(&d);
                failed |= d.Width != kW || d.Height < kH;
                d.Usage = D3D11_USAGE_STAGING;
                d.BindFlags = d.MiscFlags = 0;
                d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
                failed |= FAILED(dev->CreateTexture2D(&d, nullptr, &c[i]));
            }
        failed |= !Open();
        Log(failed ? "cannot film\n" : "filming\n");
        if (failed) return;
    }
    static long long written;
    if (n >= kRing) {
        ID3D11Texture2D **c = copy[n % kRing];
        long long due = (long long)(when[n % kRing] * 60) + 1;
        Picture *p = nullptr;
        if (due > written) {
            std::lock_guard<std::mutex> hold(g_lock);
            if (!g_empty.empty()) {
                p = g_empty.front();
                g_empty.pop_front();
            } else if (g_dropped++ % 60 == 0) {
                Log("the film cannot keep up, %d pictures late\n", g_dropped);
            }
        }
        D3D11_MAPPED_SUBRESOURCE e = {}, h = {};
        if (p && SUCCEEDED(ctx->Map(c[0], 0, D3D11_MAP_READ, 0, &e))) {
            bool display = c[1] && SUCCEEDED(ctx->Map(c[1], 0, D3D11_MAP_READ, 0, &h));
            D3D11_TEXTURE2D_DESC d;
            c[0]->GetDesc(&d);
            static const std::vector<DWORD> none(kW);
            for (UINT y = 0; y < kH; y++)
                Blend(&p->pixels[y * kW], (DWORD *)((BYTE *)e.pData + (y + (d.Height - kH) / 2) * e.RowPitch),
                      display ? (DWORD *)((BYTE *)h.pData + y * h.RowPitch) : none.data());
            static int light = -1;
            int sum = 0;
            for (UINT i = 0; i < kW * kH; i += 997) sum += p->pixels[i] >> 8 & 0xFF;
            sum = sum * 10 / (kW * kH / 997);
            if (light >= 0 && (sum * 10 < light * 8 || light * 10 < sum * 8)) {
                Log("film picture %lld: light %d after %d\n", due, sum, light);
                g_blink = true;
            }
            light = sum;
            ctx->Unmap(c[0], 0);
            if (display) ctx->Unmap(c[1], 0);
            p->times = (int)(due - written);
            written = due;
            std::lock_guard<std::mutex> hold(g_lock);
            g_full.push_back(p);
            g_wake.notify_one();
        }
    }
    ctx->CopyResource(copy[n % kRing][0], eye);
    if (hud) ctx->CopyResource(copy[n % kRing][1], hud);
    ctx->Flush();
    when[n++ % kRing] = RecordSeconds();
}
