// Ways to stand between the game and Windows, in memory only.
#pragma once
#include "vr.h"

// Replaces an entry of the game's import table; returns the old function or null.
// Pass name = nullptr to look up by ordinal.
void *PatchImport(const char *dll, const char *name, int ordinal, void *replacement);

template <class T> void HookMethod(void *object, int slot, T replacement, T *original)
{
    void **vt = *(void ***)object;
    if (vt[slot] == (void *)replacement) return;
    DWORD old;
    if (!VirtualProtect(&vt[slot], sizeof(void *), PAGE_EXECUTE_READWRITE, &old)) return;
    *original = (T)vt[slot];
    vt[slot] = (void *)replacement;
    VirtualProtect(&vt[slot], sizeof(void *), old, &old);
}

// Hidden window, no focus, no sound, no message boxes, and an end after `seconds`.
// Must be called while the DLL loads, before the game creates its window.
void HeadlessStart(int seconds);
