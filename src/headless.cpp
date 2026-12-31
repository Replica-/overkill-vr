// Headless test runs: the game runs normally but is neither seen nor heard.

#include "hooks.h"
#include "record.h"
#include "input.h"
#include <stdio.h>
#include <mmsystem.h>
#include <dsound.h>
#include <string.h>

void *PatchImport(const char *dll, const char *name, int ordinal, void *replacement)
{
    BYTE *base = (BYTE *)GetModuleHandleA(nullptr);
    auto nt = (IMAGE_NT_HEADERS *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
    DWORD rva = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
    for (auto d = (IMAGE_IMPORT_DESCRIPTOR *)(base + rva); d->Name; d++) {
        if (_stricmp((char *)base + d->Name, dll) || !d->OriginalFirstThunk) continue;
        auto names = (IMAGE_THUNK_DATA *)(base + d->OriginalFirstThunk);
        auto slots = (IMAGE_THUNK_DATA *)(base + d->FirstThunk);
        for (; names->u1.AddressOfData; names++, slots++) {
            bool byOrdinal = (names->u1.Ordinal & IMAGE_ORDINAL_FLAG) != 0;
            if (byOrdinal != (name == nullptr)) continue;
            if (byOrdinal ? (int)IMAGE_ORDINAL(names->u1.Ordinal) != ordinal
                          : strcmp(((IMAGE_IMPORT_BY_NAME *)(base + names->u1.AddressOfData))->Name, name) != 0)
                continue;
            void *old = (void *)slots->u1.Function;
            DWORD protect;
            if (!VirtualProtect(slots, sizeof *slots, PAGE_READWRITE, &protect)) return nullptr;
            slots->u1.Function = (DWORD_PTR)replacement;
            VirtualProtect(slots, sizeof *slots, protect, &protect);
            return old;
        }
    }
    Log("import %s!%s #%d not found\n", dll, name ? name : "", ordinal);
    return nullptr;
}

// ---- window ---------------------------------------------------------------

static decltype(&CreateWindowExA) o_CreateWindowExA;
static decltype(&SetWindowPos) o_SetWindowPos;

static HWND WINAPI h_CreateWindowExA(DWORD ex, LPCSTR cls, LPCSTR name, DWORD style, int x, int y, int w, int h,
                                     HWND parent, HMENU menu, HINSTANCE inst, LPVOID param)
{
    return o_CreateWindowExA(ex | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, cls, name, style & ~WS_VISIBLE, x, y, w, h,
                             parent, menu, inst, param);
}
static BOOL WINAPI h_ShowWindow(HWND, int) { return FALSE; }
static BOOL WINAPI h_SetForegroundWindow(HWND) { return TRUE; }
static BOOL WINAPI h_BringWindowToTop(HWND) { return TRUE; }
static BOOL WINAPI h_SetWindowPos(HWND w, HWND after, int x, int y, int cx, int cy, UINT flags)
{
    return o_SetWindowPos(w, after, x, y, cx, cy, (flags & ~SWP_SHOWWINDOW) | SWP_NOACTIVATE | SWP_NOZORDER);
}
static int WINAPI h_MessageBoxA(HWND, LPCSTR text, LPCSTR title, UINT)
{
    Log("message box suppressed: [%s] %s\n", title ? title : "", text ? text : "");
    return IDOK;
}

// ---- sound ----------------------------------------------------------------

typedef HRESULT(STDMETHODCALLTYPE *SetVolume_t)(IDirectSoundBuffer *, LONG);
typedef HRESULT(STDMETHODCALLTYPE *CreateSoundBuffer_t)(IDirectSound8 *, LPCDSBUFFERDESC, LPDIRECTSOUNDBUFFER *,
                                                       LPUNKNOWN);
static SetVolume_t o_SetVolume;
static CreateSoundBuffer_t o_CreateSoundBuffer;
static HRESULT(WINAPI *o_DirectSoundCreate8)(LPCGUID, LPDIRECTSOUND8 *, LPUNKNOWN);

static HRESULT STDMETHODCALLTYPE h_SetVolume(IDirectSoundBuffer *b, LONG)
{
    return o_SetVolume(b, DSBVOLUME_MIN);
}

// What the game writes into its sound buffers, for the film: <out>\\sound_<n>.raw, and when in sound.txt.
static HRESULT(STDMETHODCALLTYPE *o_Unlock)(IDirectSoundBuffer *, LPVOID, DWORD, LPVOID, DWORD);

static HRESULT STDMETHODCALLTYPE h_Unlock(IDirectSoundBuffer *b, LPVOID p1, DWORD n1, LPVOID p2, DWORD n2)
{
    static struct { IDirectSoundBuffer *b; FILE *f; } files[8];
    static int count;
    static FILE *list;
    int i = 0;
    while (i < count && files[i].b != b) i++;
    if (i == count && count < 8) {
        char path[MAX_PATH];
        snprintf(path, sizeof path, "%s\\sound_%d.raw", OutDir(), i);
        files[count++] = { b, fopen(path, "wb") };
        if (!list) {
            snprintf(path, sizeof path, "%s\\sound.txt", OutDir());
            list = fopen(path, "w");
        }
    }
    if (i < count && files[i].f) {
        if (list) fprintf(list, "%d %.4f %ld\n", i, RecordSeconds(), ftell(files[i].f));
        fwrite(p1, 1, n1, files[i].f);
        if (p2 && n2) fwrite(p2, 1, n2, files[i].f);
    }
    return o_Unlock(b, p1, n1, p2, n2);
}

static HRESULT STDMETHODCALLTYPE h_CreateSoundBuffer(IDirectSound8 *ds, LPCDSBUFFERDESC desc,
                                                     LPDIRECTSOUNDBUFFER *out, LPUNKNOWN outer)
{
    if (!desc || (desc->dwFlags & DSBCAPS_PRIMARYBUFFER)) return o_CreateSoundBuffer(ds, desc, out, outer);
    DSBUFFERDESC d = {};
    memcpy(&d, desc, desc->dwSize < sizeof d ? desc->dwSize : sizeof d);
    d.dwFlags |= DSBCAPS_CTRLVOLUME;
    HRESULT hr = o_CreateSoundBuffer(ds, &d, out, outer);
    if (SUCCEEDED(hr) && out && *out) {
        HookMethod(*out, 15, h_SetVolume, &o_SetVolume);
        o_SetVolume(*out, DSBVOLUME_MIN);
        const WAVEFORMATEX *w = d.lpwfxFormat;
        if (w && (d.dwFlags & 0x10000))
            Log("sound buffer of %lu bytes, %lu Hz, %d channels, %d bits, flags %lx\n", d.dwBufferBytes, w->nSamplesPerSec,
                w->nChannels, w->wBitsPerSample, d.dwFlags);
        if (Recording()) HookMethod(*out, 19, h_Unlock, &o_Unlock);
    }
    return hr;
}

static HRESULT WINAPI h_DirectSoundCreate8(LPCGUID guid, LPDIRECTSOUND8 *out, LPUNKNOWN outer)
{
    HRESULT hr = o_DirectSoundCreate8(guid, out, outer);
    if (SUCCEEDED(hr) && out && *out) HookMethod(*out, 3, h_CreateSoundBuffer, &o_CreateSoundBuffer);
    return hr;
}

// ---- time limit -----------------------------------------------------------

static DWORD WINAPI Watchdog(LPVOID seconds)
{
    Sleep((DWORD)(DWORD_PTR)seconds * 1000);
    Log("headless time limit reached, closing\n");
    TerminateProcess(GetCurrentProcess(), 0);
    return 0;
}

void HeadlessStart(int seconds)
{
    o_CreateWindowExA = (decltype(o_CreateWindowExA))PatchImport("USER32.dll", "CreateWindowExA", 0,
                                                                 (void *)h_CreateWindowExA);
    o_SetWindowPos = (decltype(o_SetWindowPos))PatchImport("USER32.dll", "SetWindowPos", 0, (void *)h_SetWindowPos);
    PatchImport("USER32.dll", "ShowWindow", 0, (void *)h_ShowWindow);
    PatchImport("USER32.dll", "SetForegroundWindow", 0, (void *)h_SetForegroundWindow);
    PatchImport("USER32.dll", "BringWindowToTop", 0, (void *)h_BringWindowToTop);
    PatchImport("USER32.dll", "MessageBoxA", 0, (void *)h_MessageBoxA);
    o_DirectSoundCreate8 = (decltype(o_DirectSoundCreate8))PatchImport("DSOUND.dll", nullptr, 11,
                                                                      (void *)h_DirectSoundCreate8);
    if (HANDLE t = CreateThread(nullptr, 0, Watchdog, (LPVOID)(DWORD_PTR)seconds, 0, nullptr)) CloseHandle(t);
    Log("headless run, limit %d s\n", seconds);
}
