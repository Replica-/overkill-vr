#include "game.h"
#include "vr.h"
#include <string.h>

// Addresses as in the file (image base 0x400000); the exe is loaded elsewhere at run time.
static BYTE *At(DWORD address) { return (BYTE *)GetModuleHandleA(nullptr) + (address - 0x400000); }

bool GameKnown()
{
    static int known = -1;
    if (known < 0) {
        // The limiter's wait loop: push 0, call Sleep, call Clock.
        static const BYTE code[] = { 0x6A, 0x00, 0xE8, 0x56, 0xE0, 0xF8, 0xFF, 0xE8, 0x61, 0xE1, 0xF8, 0xFF };
        known = !memcmp(At(0x6FE0E3), code, sizeof code);
        Log("game version %s\n", known ? "recognised" : "unknown: keeping its frame limiter");
    }
    return known != 0;
}

SIZE GameSize()
{
    if (!GameKnown()) return {};
    return { *(WORD *)At(0x9C366C), *(WORD *)At(0x9C366E) };
}

void GameStayAwake()
{
    if (!GameKnown()) return;
    *(int *)At(0x9958D8) = 0;  // suspend on losing the focus
    *(int *)At(0x9958D0) = 1;  // running
}

static BYTE *Held()
{
    if (!GameKnown()) return nullptr;
    BYTE *players = *(BYTE **)At(0x99B708);
    BYTE *player = players ? *(BYTE **)(players + 0x24) : nullptr;
    if (!player || *(BYTE **)player != At(0x803794)) return nullptr;
    BYTE *weapon = *(BYTE **)(player + 0x224);
    return weapon && *(BYTE **)weapon == At(0x805698) ? weapon : nullptr;
}

GameGun GameHeld()
{
    // The id is the hash the game keeps in every weapon object.
    static const struct {
        DWORD id;
        int model;
    } known[] = {
        { 0x398EA8C0, 0 },  // magnum
        { 0xE405325E, 2 },  // hand cannon
        { 0x5C911068, 3 },  // pump shotgun
        { 0x6A42F629, 4 },  // automatic shotgun
        { 0x306965C6, 5 },  // machine pistol
        { 0xB4D85AEB, 6 },  // assault rifle
        { 0xB3A624F2, 7 },  // minigun
        { 0x65BAED1D, 8 },  // "thumper": shoots bolts, so the crossbow
    };
    GameGun g = { -1 };
    BYTE *w = Held();
    if (!w) return g;
    DWORD id = *(DWORD *)(w + 8);
    for (auto &k : known)
        if (k.id == id) g.model = k.model;
    g.id = w;
    g.ammo = *(int *)(w + 0x760);
    g.reloading = w[0x764] != 0;
    // As the game's own reload works it out: a bought upgrade replaces the plain size.
    BYTE *data = *(BYTE **)(w + 4), *upgrade = *(BYTE **)(w + 0x808);
    g.capacity = w[0x80C] && upgrade ? upgrade[0x1C] : data ? *(int *)(data + 0x1C4) : 0;
    static DWORD last;
    if (id != last) Log("weapon %08lx, model %d, %d of %d rounds\n", id, g.model, g.ammo, g.capacity);
    last = id;
    return g;
}

void GameSetAmmo(int rounds)
{
    BYTE *w = Held();
    if (!w) return;
    *(int *)(w + 0x760) = rounds;
    w[0x78F] = 0;  // no wish to reload left over
    Log("magazine set to %d\n", rounds);
}

// The routine that starts a reload; every way to reload goes through it.
static bool g_hold;
static void(__fastcall *o_StartReload)(BYTE *weapon, int);

static void __fastcall h_StartReload(BYTE *weapon, int edx)
{
    if (g_hold && weapon == Held()) return;
    o_StartReload(weapon, edx);
}

void GameHoldReload(bool hold)
{
    g_hold = hold;
    static bool tried;
    if (!hold || tried || !GameKnown()) return;
    tried = true;
    // push ebp; mov ebp, esp; push ecx; push esi: five bytes that can run anywhere.
    static const BYTE start[] = { 0x55, 0x8B, 0xEC, 0x51, 0x56 };
    BYTE *f = At(0x5861F0), *copy = (BYTE *)VirtualAlloc(nullptr, 16, MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    DWORD old;
    if (!copy || memcmp(f, start, 5) || !VirtualProtect(f, 5, PAGE_EXECUTE_READWRITE, &old)) {
        Log("cannot hold the game's reload\n");
        return;
    }
    memcpy(copy, f, 5);
    copy[5] = 0xE9;
    *(int *)(copy + 6) = (int)(f + 5 - (copy + 10));
    *(void **)&o_StartReload = copy;
    f[0] = 0xE9;
    *(int *)(f + 1) = (int)((BYTE *)h_StartReload - (f + 5));
    VirtualProtect(f, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), f, 5);
}

bool GamePaused()
{
    if (!GameKnown()) return false;
    BYTE *modes = *(BYTE **)At(0x99B71C);
    return modes && *(BYTE **)modes == At(0x7FF18C) && modes[0x310] != 0;
}

void GameLoadout(int first, int second)
{
    if (!GameKnown()) return;
    BYTE *setup = *(BYTE **)At(0x99B700);
    if (!setup) return;
    *(int *)(setup + 0x0C) = first;
    *(int *)(setup + 0x10) = second;
}

void GameJoin()
{
    if (!GameKnown()) return;
    BYTE *pads = *(BYTE **)At(0x99B700), *users = *(BYTE **)At(0x99B748);
    if (!pads || !users || pads[0x5C] != 0xFF) return;
    pads[0x5C] = 0;  // pad of player 1
    pads[0x60] = 0;  // player of pad 0 (keyboard and mouse)
    if (users[0x217] == 0xFF) users[0x217] = 0;
    if (users[0x219] == 0xFF) users[0x219] = 0;
    Log("player 1 joined\n");
}

void GameFreeRunning()
{
    if (!GameKnown()) return;
    BYTE *engine = *(BYTE **)At(0x9F09E0);
    if (!engine) return;
    static bool said;
    if (!said) {
        said = true;
        const float *rate = (float *)(engine + 0x24);
        Log("frame limiter was %d, rates %g %g %g\n", *(int *)(engine + 0x48), rate[0], rate[1], rate[2]);
    }
    *(int *)(engine + 0x48) = 0;
}
