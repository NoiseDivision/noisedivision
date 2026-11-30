#pragma once
// VITALS: what your computer plays, captured directly - no virtual cable, no DAW.
//   Windows: WASAPI loopback of the default playback device (follows it when it changes).
//   macOS 14.2+: a Core Audio process tap of everything the Mac plays.
// Plain C++ (no JUCE), so the platform parts can be checked on their own.
#include <functional>
#include <memory>
#include <string>

namespace vt
{
class SystemCapture
{
public:
    // called on the capture thread: stereo, float, any block size
    using Callback = std::function<void (const float* l, const float* r, int n, double sampleRate)>;
    virtual ~SystemCapture() = default;
    virtual bool start (Callback cb) = 0;          // false: see error()
    virtual void stop() = 0;
    virtual bool running() const = 0;
    virtual std::string deviceName() const = 0;    // what is being captured, for the status line
    virtual std::string error() const = 0;         // empty when fine
    static std::unique_ptr<SystemCapture> create();   // nullptr where this system can't do it
    static std::string unsupportedReason();            // why not (for the menu)
};
}
