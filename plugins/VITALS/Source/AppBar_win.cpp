// VITALS: the strip as a Windows "app bar" (SHAppBarMessage), the way the taskbar reserves its edge.
#ifdef _WIN32
#include "AppBar.h"
#ifndef NOMINMAX
 #define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
 #define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shellapi.h>
#include <set>

#ifdef _MSC_VER
 #pragma comment (lib, "shell32.lib")
 #pragma comment (lib, "user32.lib")
#endif

namespace vt
{
namespace appbar
{
namespace
{
    std::set<HWND>& registered() { static std::set<HWND> s; return s; }
    UINT dpiOf (HWND h)
    {
        using Fn = UINT (WINAPI*) (HWND);
        static Fn fn = reinterpret_cast<Fn> (reinterpret_cast<void*> (GetProcAddress (GetModuleHandleW (L"user32.dll"), "GetDpiForWindow")));   // Windows 10 1607+
        const UINT d = fn != nullptr ? fn (h) : 96;
        return d > 0 ? d : 96;
    }
}

bool supported() { return true; }

bool attach (void* native, bool top, int logicalHeight)
{
    HWND h = static_cast<HWND> (native);
    if (h == nullptr || ! IsWindow (h)) return false;
    APPBARDATA abd {}; abd.cbSize = sizeof (abd); abd.hWnd = h;
    if (registered().count (h) == 0)
    {
        abd.uCallbackMessage = WM_APP + 0x56;   // notifications we don't need to act on
        if (! SHAppBarMessage (ABM_NEW, &abd)) return false;
        registered().insert (h);
    }
    // the monitor it's on, in physical pixels
    MONITORINFO mi {}; mi.cbSize = sizeof (mi);
    if (! GetMonitorInfoW (MonitorFromWindow (h, MONITOR_DEFAULTTONEAREST), &mi)) return false;
    const int px = MulDiv (logicalHeight, (int) dpiOf (h), 96);
    abd.uEdge = top ? ABE_TOP : ABE_BOTTOM;
    abd.rc = mi.rcMonitor;
    if (top) abd.rc.bottom = abd.rc.top + px; else abd.rc.top = abd.rc.bottom - px;
    SHAppBarMessage (ABM_QUERYPOS, &abd);   // Windows moves it off the taskbar and other bars
    if (top) abd.rc.bottom = abd.rc.top + px; else abd.rc.top = abd.rc.bottom - px;
    SHAppBarMessage (ABM_SETPOS, &abd);
    SetWindowPos (h, HWND_TOPMOST, abd.rc.left, abd.rc.top, abd.rc.right - abd.rc.left, abd.rc.bottom - abd.rc.top, SWP_NOACTIVATE);
    SHAppBarMessage (ABM_WINDOWPOSCHANGED, &abd);
    return true;
}

void detach (void* native)
{
    HWND h = static_cast<HWND> (native);
    if (h == nullptr || registered().count (h) == 0) return;
    APPBARDATA abd {}; abd.cbSize = sizeof (abd); abd.hWnd = h;
    SHAppBarMessage (ABM_REMOVE, &abd);
    registered().erase (h);
}
}
}
#else
#include "AppBar.h"
namespace vt { namespace appbar { bool supported() { return false; } bool attach (void*, bool, int) { return false; } void detach (void*) {} } }
#endif
