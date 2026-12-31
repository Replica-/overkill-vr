#include "profile.h"
#include "hooks.h"
#include "vr.h"
#include <intrin.h>
#include <mmsystem.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <map>
#include <mutex>

struct Sum {
    unsigned n;
    double ms;
};

static bool g_on;
static std::mutex g_lock;
static std::map<std::pair<DWORD, DWORD>, Sum> g_sleep;  // (return address, thread)
static Sum g_create, g_texLock, g_texUnlock;

static double Ms()
{
    LARGE_INTEGER t, f;
    QueryPerformanceCounter(&t);
    QueryPerformanceFrequency(&f);
    return 1000.0 * t.QuadPart / f.QuadPart;
}

static void Add(Sum &s, double ms)
{
    std::lock_guard<std::mutex> hold(g_lock);
    s.n++;
    s.ms += ms;
}

static void(WINAPI *o_Sleep)(DWORD);
static void WINAPI h_Sleep(DWORD ms)
{
    // The engine sleeps through a small wrapper with a frame pointer: name the wrapper's caller.
    DWORD base = (DWORD)GetModuleHandleA(nullptr), ret = (DWORD)_ReturnAddress() - base + 0x400000;
    if (ret == 0x68c14d) ret = ((DWORD *)_AddressOfReturnAddress())[3] - base + 0x400000;
    double before = Ms();
    o_Sleep(ms);
    std::lock_guard<std::mutex> hold(g_lock);
    Sum &s = g_sleep[{ ret, GetCurrentThreadId() }];
    s.n++;
    s.ms += Ms() - before;
}

static HRESULT(STDMETHODCALLTYPE *o_LockRect)(IDirect3DTexture9 *, UINT, D3DLOCKED_RECT *, const RECT *, DWORD);
static HRESULT STDMETHODCALLTYPE h_LockRect(IDirect3DTexture9 *t, UINT l, D3DLOCKED_RECT *r, const RECT *a, DWORD f)
{
    double before = Ms();
    HRESULT hr = o_LockRect(t, l, r, a, f);
    Add(g_texLock, Ms() - before);
    static int shown;
    D3DSURFACE_DESC d;
    if (shown < 60 && SUCCEEDED(hr) && SUCCEEDED(t->GetLevelDesc(l, &d))) {
        shown++;
        Log("  lock %p level %u %ux%u fmt=%d usage=%lx pool=%d flags=%lx pitch=%d\n", (void *)t, l, d.Width, d.Height,
            d.Format, d.Usage, d.Pool, f, r->Pitch);
    }
    return hr;
}

static HRESULT(STDMETHODCALLTYPE *o_UnlockRect)(IDirect3DTexture9 *, UINT);
static HRESULT STDMETHODCALLTYPE h_UnlockRect(IDirect3DTexture9 *t, UINT l)
{
    double before = Ms();
    HRESULT hr = o_UnlockRect(t, l);
    Add(g_texUnlock, Ms() - before);
    return hr;
}

void ProfileStart()
{
    if (g_on) return;
    g_on = true;
    o_Sleep = (void(WINAPI *)(DWORD))PatchImport("KERNEL32.dll", "Sleep", 0, (void *)h_Sleep);
    if (!o_Sleep) o_Sleep = Sleep;
    Log("profiling, main thread %lu\n", GetCurrentThreadId());
}

// Stops the drawing thread a thousand times a second and notes where it is.
static HANDLE g_thread;
static DWORD WINAPI Sampler(void *)
{
    std::map<std::string, unsigned> where;
    unsigned n = 0;
    timeBeginPeriod(1);
    while (true) {
        Sleep(1);
        CONTEXT c = {};
        c.ContextFlags = CONTEXT_CONTROL;
        if (SuspendThread(g_thread) == (DWORD)-1) return 0;
        BOOL ok = GetThreadContext(g_thread, &c);
        ResumeThread(g_thread);
        if (!ok) continue;
        MEMORY_BASIC_INFORMATION m = {};
        VirtualQuery((void *)c.Eip, &m, sizeof m);
        char path[MAX_PATH] = "?", key[64];
        GetModuleFileNameA((HMODULE)m.AllocationBase, path, sizeof path);
        const char *name = strrchr(path, '\\') ? strrchr(path, '\\') + 1 : path;
        where[name]++;
        DWORD at = c.Eip - (DWORD)m.AllocationBase;
        snprintf(key, sizeof key, "%.30s+%lx", name, at & ~0xFFu);
        where[key]++;
        if (++n < 5000) continue;
        std::multimap<unsigned, std::string> order;
        for (auto &w : where) order.insert({ w.second, w.first });
        Log("  where the time goes:");
        int shown = 0;
        for (auto i = order.rbegin(); i != order.rend() && shown < 34; ++i, shown++) Log(" %s %.1f%%,", i->second.c_str(), i->first * 100.0 / n);
        Log("\n");
        where.clear();
        n = 0;
    }
}

void ProfileSamples()
{
    if (g_thread) return;
    DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &g_thread, 0, FALSE, DUPLICATE_SAME_ACCESS);
    CreateThread(nullptr, 0, Sampler, nullptr, 0, nullptr);
}

void ProfileCreate(double ms, IDirect3DTexture9 *texture)
{
    if (!g_on) return;
    Add(g_create, ms);
    if (texture && !o_LockRect) {
        HookMethod(texture, 19, h_LockRect, &o_LockRect);
        HookMethod(texture, 20, h_UnlockRect, &o_UnlockRect);
    }
}

void ProfileReport()
{
    if (!g_on) return;
    std::lock_guard<std::mutex> hold(g_lock);
    Log("  textures: create %u in %.0f ms, lock %u in %.0f ms, unlock %u in %.0f ms\n", g_create.n, g_create.ms,
        g_texLock.n, g_texLock.ms, g_texUnlock.n, g_texUnlock.ms);
    static IO_COUNTERS was;
    static FILETIME cpuWas;
    IO_COUNTERS io = {};
    FILETIME made, gone, kernel, user;
    GetProcessIoCounters(GetCurrentProcess(), &io);
    GetThreadTimes(GetCurrentThread(), &made, &gone, &kernel, &user);
    Log("  read %.1f MB in %llu calls, main thread cpu %lu ms\n", (io.ReadTransferCount - was.ReadTransferCount) / 1e6,
        io.ReadOperationCount - was.ReadOperationCount, (user.dwLowDateTime - cpuWas.dwLowDateTime) / 10000);
    was = io;
    cpuWas = user;
    for (auto &s : g_sleep)
        if (s.second.ms > 50)
            Log("  sleep at %08lx thread %lu: %u times, %.0f ms\n", s.first.first, s.first.second, s.second.n, s.second.ms);
    g_sleep.clear();
    g_create = g_texLock = g_texUnlock = {};
}

// One block per object: name, address, then its first dwords in hex.
void ProfileObjects(const char *file)
{
    static const struct {
        const char *name;
        DWORD vtable, dwords;
    } kinds[] = { { "cPlayer", 0x803794, 0x500 }, { "cWeapon", 0x805698, 0x200 }, { "cPlayerController", 0x7FE34C, 0x100 } };
    FILE *f = fopen(file, "w");
    if (!f) return;
    DWORD base = (DWORD)GetModuleHandleA(nullptr) - 0x400000;
    MEMORY_BASIC_INFORMATION m;
    for (BYTE *p = (BYTE *)0x10000; VirtualQuery(p, &m, sizeof m); p = (BYTE *)m.BaseAddress + m.RegionSize) {
        if (m.State != MEM_COMMIT || m.Type != MEM_PRIVATE || m.Protect != PAGE_READWRITE) continue;
        DWORD *d = (DWORD *)m.BaseAddress, n = (DWORD)(m.RegionSize / 4);
        for (DWORD i = 0; i < n; i++)
            for (auto &k : kinds)
                if (d[i] == k.vtable + base) {
                    fprintf(f, "%s %08lx", k.name, (DWORD)(d + i));
                    for (DWORD j = 0; j < k.dwords && i + j < n; j++) fprintf(f, " %lx", d[i + j]);
                    fputc('\n', f);
                }
    }
    fclose(f);
}

void ProfileData(const char *file)
{
    if (FILE *f = fopen(file, "wb")) {
        fwrite((BYTE *)GetModuleHandleA(nullptr) + 0x566000, 1, 0x8C000, f);
        fclose(f);
    }
}
