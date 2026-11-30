// VITALS: computer audio on macOS 14.2 and newer - a Core Audio process tap of everything the Mac plays,
// read through a private aggregate device. macOS asks once for "System Audio Recording" permission.
#if defined(__APPLE__)
#include "Capture.h"
#import <Foundation/Foundation.h>
#import <CoreAudio/CoreAudio.h>
#include <Availability.h>
#include <atomic>
#include <mutex>
#include <vector>

#if defined(__MAC_14_2) && __has_include(<CoreAudio/AudioHardwareTapping.h>) && __has_include(<CoreAudio/CATapDescription.h>)
 #define VT_HAS_TAPS 1
 #import <CoreAudio/AudioHardwareTapping.h>
 #import <CoreAudio/CATapDescription.h>
#else
 #define VT_HAS_TAPS 0
#endif

namespace vt
{
namespace
{
    std::string toStd (CFStringRef s)
    {
        if (s == nullptr) return {};
        char buf[512] = {};
        CFStringGetCString (s, buf, sizeof (buf), kCFStringEncodingUTF8);
        return buf;
    }
    AudioObjectPropertyAddress addr (AudioObjectPropertySelector sel) { return { sel, kAudioObjectPropertyScopeGlobal, 0 /* main element */ }; }

#if VT_HAS_TAPS
    class ProcessTap final : public SystemCapture
    {
    public:
        ~ProcessTap() override { stop(); }
        bool start (Callback c) override
        {
            stop();
            cb = std::move (c);
            if (open()) return true;
            if (error().empty()) setError ("Computer audio needs macOS 14.2 or newer");
            return false;
        }
        void stop() override { close(); }
        bool running() const override { return isRunning.load(); }
        std::string deviceName() const override { std::lock_guard<std::mutex> l (lock); return name; }
        std::string error() const override { std::lock_guard<std::mutex> l (lock); return err; }

    private:
        void setError (const std::string& e) { std::lock_guard<std::mutex> l (lock); err = e; }

        bool open()
        {
            if (@available (macOS 14.2, *))
            @autoreleasepool
            {
                // the tap: everything every process plays, in stereo, left audible
                CATapDescription* desc = [[CATapDescription alloc] initStereoGlobalTapButExcludeProcesses: @[]];
                tapDesc = desc;
                OSStatus st = AudioHardwareCreateProcessTap (desc, &tap);
                if (st != noErr || tap == kAudioObjectUnknown) { setError ("macOS refused the audio tap (" + std::to_string ((int) st) + ")"); close(); return false; }

                // its format
                AudioStreamBasicDescription fmt {}; UInt32 size = sizeof (fmt);
                auto fa = addr ('tfmt');   // kAudioTapPropertyFormat
                if (AudioObjectGetPropertyData (tap, &fa, 0, nullptr, &size, &fmt) != noErr || fmt.mSampleRate <= 0) { fmt.mSampleRate = 48000; fmt.mChannelsPerFrame = 2; fmt.mFormatFlags = kAudioFormatFlagIsFloat; }
                rate = fmt.mSampleRate; nonInterleaved = (fmt.mFormatFlags & kAudioFormatFlagIsNonInterleaved) != 0; tapChannels = (int) std::max<UInt32> (1, fmt.mChannelsPerFrame);

                // the default output device clocks the aggregate (and names the status line)
                AudioDeviceID out = kAudioObjectUnknown; size = sizeof (out);
                auto da = addr (kAudioHardwarePropertyDefaultSystemOutputDevice);
                AudioObjectGetPropertyData (kAudioObjectSystemObject, &da, 0, nullptr, &size, &out);
                CFStringRef outUID = nullptr, outName = nullptr;
                if (out != kAudioObjectUnknown)
                {
                    size = sizeof (CFStringRef); auto ua = addr (kAudioDevicePropertyDeviceUID); AudioObjectGetPropertyData (out, &ua, 0, nullptr, &size, &outUID);
                    size = sizeof (CFStringRef); auto na = addr (kAudioObjectPropertyName); AudioObjectGetPropertyData (out, &na, 0, nullptr, &size, &outName);
                }
                { std::lock_guard<std::mutex> l (lock); name = outName != nullptr ? toStd (outName) : std::string ("this Mac"); }
                if (outName != nullptr) CFRelease (outName);

                // a private aggregate device that reads the tap
                NSMutableDictionary* d = [NSMutableDictionary dictionary];
                d[@"name"] = @"VITALS computer audio";
                d[@"uid"] = [[NSUUID UUID] UUIDString];
                d[@"private"] = @YES;
                d[@"stacked"] = @NO;
                d[@"tapautostart"] = @YES;
                if (outUID != nullptr)
                {
                    d[@"master"] = (__bridge NSString*) outUID;
                    d[@"subdevices"] = @[ @{ @"uid": (__bridge NSString*) outUID } ];
                }
                d[@"taps"] = @[ @{ @"uid": [[desc UUID] UUIDString], @"drift": @YES } ];
                st = AudioHardwareCreateAggregateDevice ((__bridge CFDictionaryRef) d, &agg);
                if (outUID != nullptr) CFRelease (outUID);
                if (st != noErr || agg == kAudioObjectUnknown) { setError ("Couldn't create the capture device (" + std::to_string ((int) st) + ")"); close(); return false; }

                // read it: the tap's stream comes last in the input
                L.assign (8192, 0.0f); R.assign (8192, 0.0f);
                st = AudioDeviceCreateIOProcIDWithBlock (&proc, agg, nullptr, ^(const AudioTimeStamp*, const AudioBufferList* in, const AudioTimeStamp*, AudioBufferList*, const AudioTimeStamp*)
                {
                    if (in == nullptr || in->mNumberBuffers == 0 || ! cb) return;
                    const UInt32 nb = in->mNumberBuffers;
                    if (nonInterleaved && nb >= 2)
                    {
                        const auto& bl = in->mBuffers[nb - 2]; const auto& br = in->mBuffers[nb - 1];
                        const int n = (int) std::min (bl.mDataByteSize, br.mDataByteSize) / (int) sizeof (float);
                        if (bl.mData != nullptr && br.mData != nullptr && n > 0) cb ((const float*) bl.mData, (const float*) br.mData, n, rate);
                    }
                    else
                    {
                        const auto& b = in->mBuffers[nb - 1]; const int ch = std::max<int> (1, (int) b.mNumberChannels);
                        const int n = std::min ((int) (b.mDataByteSize / sizeof (float)) / ch, (int) L.size());
                        const float* x = (const float*) b.mData; if (x == nullptr || n <= 0) return;
                        for (int i = 0; i < n; ++i) { L[(size_t) i] = x[i * ch]; R[(size_t) i] = ch > 1 ? x[i * ch + 1] : x[i * ch]; }
                        cb (L.data(), R.data(), n, rate);
                    }
                });
                if (st != noErr || proc == nullptr) { setError ("Couldn't read the capture device (" + std::to_string ((int) st) + ")"); close(); return false; }
                st = AudioDeviceStart (agg, proc);
                if (st != noErr) { setError ("Couldn't start the capture (" + std::to_string ((int) st) + ")"); close(); return false; }
                isRunning = true; setError ({});
                return true;
            }
            return false;
        }

        void close()
        {
            if (@available (macOS 14.2, *)) closeTap();
            isRunning = false;
        }
        void closeTap() API_AVAILABLE (macos (14.2))
        {
            if (agg != kAudioObjectUnknown && proc != nullptr) { AudioDeviceStop (agg, proc); AudioDeviceDestroyIOProcID (agg, proc); }
            proc = nullptr;
            if (agg != kAudioObjectUnknown) AudioHardwareDestroyAggregateDevice (agg);
            agg = kAudioObjectUnknown;
            if (tap != kAudioObjectUnknown) AudioHardwareDestroyProcessTap (tap);
            tap = kAudioObjectUnknown;
           #if ! __has_feature(objc_arc)
            if (tapDesc != nil) [(CATapDescription*) tapDesc release];
           #endif
            tapDesc = nil;
        }

        Callback cb; id tapDesc = nil;
        AudioObjectID tap = kAudioObjectUnknown, agg = kAudioObjectUnknown; AudioDeviceIOProcID proc = nullptr;
        double rate = 48000; bool nonInterleaved = false; int tapChannels = 2;
        std::vector<float> L, R; std::atomic<bool> isRunning { false };
        mutable std::mutex lock; std::string name, err;
    };
#endif
}

std::unique_ptr<SystemCapture> SystemCapture::create()
{
#if VT_HAS_TAPS
    if (@available (macOS 14.2, *)) return std::make_unique<ProcessTap>();
#endif
    return nullptr;
}

std::string SystemCapture::unsupportedReason()
{
#if VT_HAS_TAPS
    if (@available (macOS 14.2, *)) return {};
    return "needs macOS 14.2 or newer";
#else
    return "this build was made without the macOS 14.2 SDK";
#endif
}
}
#endif
