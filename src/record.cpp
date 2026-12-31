#include "record.h"
#include "vr.h"
#include "input.h"
#include <d3d11.h>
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
