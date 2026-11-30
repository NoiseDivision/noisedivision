#pragma once
// VITALS: the strip as a toolbar - on Windows it reserves its screen edge (as the taskbar does), so maximised
// windows end where it starts. Elsewhere there's no such thing for apps: the strip stays an overlay.
namespace vt
{
namespace appbar
{
    bool supported();
    // reserve the edge of the monitor the window is on, logicalHeight tall (the window is moved there); again to update
    bool attach (void* nativeWindow, bool top, int logicalHeight);
    void detach (void* nativeWindow);   // give the edge back
}
}
