#ifndef EZTSF_DLLMAIN_H
#define EZTSF_DLLMAIN_H

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

extern HINSTANCE g_hInst;

LONG DllAddRef();
LONG DllRelease();
LONG DllGetRefCount();

#endif
