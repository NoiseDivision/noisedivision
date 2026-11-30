// VITALS: computer audio on Windows - WASAPI loopback of the default playback device.
#ifdef _WIN32
#include "Capture.h"
#ifndef NOMINMAX
 #define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
 #define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <objbase.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <propidl.h>
#include <propsys.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <thread>
#include <vector>

#ifdef _MSC_VER
 #pragma comment (lib, "ole32.lib")
#endif

namespace vt
{
namespace
{
    // the ids, spelled out (the same as in mmdeviceapi.h / audioclient.h, without needing uuid.lib)
    const CLSID kClsidEnumerator = { 0xBCDE0395, 0xE52F, 0x467C, { 0x8E, 0x3D, 0xC4, 0x57, 0x92, 0x91, 0x69, 0x2E } };
    const IID kIidEnumerator     = { 0xA95664D2, 0x9614, 0x4F35, { 0xA7, 0x46, 0xDE, 0x8D, 0xB6, 0x36, 0x17, 0xE6 } };
    const IID kIidAudioClient    = { 0x1CB9AD4C, 0xDBFA, 0x4C32, { 0xB1, 0x78, 0xC2, 0xF5, 0x68, 0xA7, 0x03, 0xB2 } };
    const IID kIidCaptureClient  = { 0xC8ADBD64, 0xE71E, 0x48A0, { 0xA4, 0xDE, 0x18, 0x5C, 0x39, 0x5C, 0xD3, 0x17 } };
    const GUID kSubtypeFloat     = { 0x00000003, 0x0000, 0x0010, { 0x80, 0x00, 0x00, 0xAA, 0x00, 0x38, 0x9B, 0x71 } };
    const PROPERTYKEY kFriendlyName = { { 0xA45C254E, 0xDF1C, 0x4EFD, { 0x80, 0x20, 0x67, 0xD1, 0x46, 0xA8, 0x50, 0xE0 } }, 14 };

    template <typename T> void release (T*& p) { if (p != nullptr) { p->Release(); p = nullptr; } }

    std::string utf8 (const wchar_t* w)
    {
        if (w == nullptr) return {};
        const int n = WideCharToMultiByte (CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
        if (n <= 1) return {};
        std::string s ((size_t) n - 1, '\0');
        WideCharToMultiByte (CP_UTF8, 0, w, -1, &s[0], n, nullptr, nullptr);
        return s;
    }

    class WasapiLoopback final : public SystemCapture
    {
    public:
        ~WasapiLoopback() override { stop(); }
        bool start (Callback c) override
        {
            stop();
            cb = std::move (c); quit = false;
            worker = std::thread ([this] { run(); });
            return true;
        }
        void stop() override { quit = true; if (worker.joinable()) worker.join(); isRunning = false; }
        bool running() const override { return isRunning.load(); }
        std::string deviceName() const override { std::lock_guard<std::mutex> l (lock); return name; }
        std::string error() const override { std::lock_guard<std::mutex> l (lock); return err; }

    private:
        void setError (const std::string& e) { std::lock_guard<std::mutex> l (lock); err = e; }
        void setName (const std::string& n) { std::lock_guard<std::mutex> l (lock); name = n; }

        void run()
        {
            const HRESULT init = CoInitializeEx (nullptr, COINIT_MULTITHREADED);
            while (! quit.load())
            {
                session();
                for (int i = 0; i < 50 && ! quit.load(); ++i) Sleep (10);   // the device went away: try again shortly
            }
            if (SUCCEEDED (init)) CoUninitialize();
        }

        // one capture of the current default playback device, until it fails or the default changes
        void session()
        {
            IMMDeviceEnumerator* en = nullptr; IMMDevice* dev = nullptr; IAudioClient* ac = nullptr; IAudioCaptureClient* cc = nullptr;
            WAVEFORMATEX* wf = nullptr; LPWSTR id = nullptr; bool started = false;
            auto cleanup = [&]
            {
                if (started && ac != nullptr) ac->Stop();
                release (cc); release (ac); release (dev); release (en);
                if (wf != nullptr) CoTaskMemFree (wf);
                if (id != nullptr) CoTaskMemFree (id);
                isRunning = false;
            };
            if (FAILED (CoCreateInstance (kClsidEnumerator, nullptr, CLSCTX_ALL, kIidEnumerator, (void**) &en))) { setError ("Windows audio isn't available"); cleanup(); return; }
            if (FAILED (en->GetDefaultAudioEndpoint (eRender, eConsole, &dev))) { setError ("No playback device is set"); cleanup(); return; }
            dev->GetId (&id);
            const std::wstring devId = id != nullptr ? std::wstring (id) : std::wstring();
            {
                IPropertyStore* ps = nullptr;
                if (SUCCEEDED (dev->OpenPropertyStore (STGM_READ, &ps)))
                {
                    PROPVARIANT v; PropVariantInit (&v);
                    if (SUCCEEDED (ps->GetValue (kFriendlyName, &v)) && v.vt == VT_LPWSTR) setName (utf8 (v.pwszVal));
                    PropVariantClear (&v);
                    release (ps);
                }
            }
            if (FAILED (dev->Activate (kIidAudioClient, CLSCTX_ALL, nullptr, (void**) &ac))) { setError ("Couldn't open the playback device"); cleanup(); return; }
            if (FAILED (ac->GetMixFormat (&wf)) || wf == nullptr) { setError ("Couldn't read the playback format"); cleanup(); return; }

            // the format: float, or 16 / 24 / 32-bit integers, any number of channels (the first two are used)
            const int chans = std::max<int> (1, wf->nChannels), stride = (int) wf->nBlockAlign, bytes = stride / chans;
            const double sr = (double) wf->nSamplesPerSec;
            bool isFloat = wf->wFormatTag == 3;   // WAVE_FORMAT_IEEE_FLOAT
            if (wf->wFormatTag == 0xFFFE && wf->cbSize >= 22)   // WAVE_FORMAT_EXTENSIBLE: the subformat is at byte 24
            {
                GUID sub; std::memcpy (&sub, reinterpret_cast<const BYTE*> (wf) + 24, sizeof (GUID));
                isFloat = IsEqualGUID (sub, kSubtypeFloat) != 0;
            }
            if (isFloat && bytes != 4) { setError ("Unsupported playback format"); cleanup(); return; }

            if (FAILED (ac->Initialize (AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_LOOPBACK, 2000000 /* 200 ms */, 0, wf, nullptr))) { setError ("Windows refused the loopback capture"); cleanup(); return; }
            if (FAILED (ac->GetService (kIidCaptureClient, (void**) &cc))) { setError ("Couldn't start the capture"); cleanup(); return; }
            if (FAILED (ac->Start())) { setError ("Couldn't start the capture"); cleanup(); return; }
            started = true; isRunning = true; setError ({});

            std::vector<float> L (4096), R (4096);
            auto sample = [&] (const BYTE* p) -> float
            {
                if (isFloat) { float f; std::memcpy (&f, p, 4); return f; }
                if (bytes == 2) { int16_t v; std::memcpy (&v, p, 2); return v / 32768.0f; }
                if (bytes == 3) { const int32_t v = (int32_t) (((uint32_t) p[0] << 8) | ((uint32_t) p[1] << 16) | ((uint32_t) p[2] << 24)) >> 8; return v / 8388608.0f; }
                if (bytes == 4) { int32_t v; std::memcpy (&v, p, 4); return (float) (v / 2147483648.0); }
                return 0.0f;
            };
            auto zeros = [&] (long long n)
            {
                std::fill (L.begin(), L.end(), 0.0f); std::fill (R.begin(), R.end(), 0.0f);
                while (n > 0) { const int k = (int) std::min<long long> (n, 4096); if (cb) cb (L.data(), R.data(), k, sr); n -= k; }
            };
            using clock = std::chrono::steady_clock;
            auto lastData = clock::now(); int sinceCheck = 0;
            while (! quit.load())
            {
                Sleep (5);
                UINT32 packet = 0; bool failed = FAILED (cc->GetNextPacketSize (&packet)), got = false;
                while (! failed && packet > 0)
                {
                    BYTE* data = nullptr; UINT32 frames = 0; DWORD flags = 0;
                    if (FAILED (cc->GetBuffer (&data, &frames, &flags, nullptr, nullptr))) { failed = true; break; }
                    UINT32 done = 0;
                    while (done < frames)
                    {
                        const int k = (int) std::min<UINT32> (4096, frames - done);
                        if ((flags & AUDCLNT_BUFFERFLAGS_SILENT) != 0 || data == nullptr) { std::fill (L.begin(), L.begin() + k, 0.0f); std::fill (R.begin(), R.begin() + k, 0.0f); }
                        else
                            for (int i = 0; i < k; ++i)
                            {
                                const BYTE* f = data + (size_t) (done + (UINT32) i) * (size_t) stride;
                                L[(size_t) i] = sample (f); R[(size_t) i] = chans > 1 ? sample (f + bytes) : L[(size_t) i];
                            }
                        if (cb) cb (L.data(), R.data(), k, sr);
                        done += (UINT32) k;
                    }
                    cc->ReleaseBuffer (frames); got = true;
                    if (FAILED (cc->GetNextPacketSize (&packet))) failed = true;
                }
                if (failed) { setError ("The playback device changed or went away"); break; }
                // nothing playing: Windows sends nothing, so the meters are fed silence in real time
                const auto now = clock::now();
                if (got) lastData = now;
                else
                {
                    const double gap = std::chrono::duration<double> (now - lastData).count();
                    if (gap > 0.04) { zeros ((long long) (std::min (gap, 1.0) * sr)); lastData = now; }
                }
                // follow the default playback device
                if (++sinceCheck >= 200)
                {
                    sinceCheck = 0; IMMDevice* d2 = nullptr;
                    if (SUCCEEDED (en->GetDefaultAudioEndpoint (eRender, eConsole, &d2)))
                    {
                        LPWSTR id2 = nullptr; d2->GetId (&id2);
                        const bool changed = id2 != nullptr && devId != std::wstring (id2);
                        if (id2 != nullptr) CoTaskMemFree (id2);
                        release (d2);
                        if (changed) break;
                    }
                }
            }
            cleanup();
        }

        Callback cb; std::thread worker; std::atomic<bool> quit { false }, isRunning { false };
        mutable std::mutex lock; std::string name, err;
    };
}

std::unique_ptr<SystemCapture> SystemCapture::create() { return std::make_unique<WasapiLoopback>(); }
std::string SystemCapture::unsupportedReason() { return {}; }
}
#endif
