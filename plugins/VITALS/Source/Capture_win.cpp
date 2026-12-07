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
#include <endpointvolume.h>
#include <audiopolicy.h>
#include <propidl.h>
#include <propsys.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <cmath>
#include <cctype>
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
    const IID kIidEndpointVolume = { 0x5CDF2C82, 0x841E, 0x4546, { 0x97, 0x22, 0x0C, 0xF7, 0x40, 0x78, 0x22, 0x9A } };
    const IID kIidSessionManager2 = { 0x77AA99A0, 0x1BD6, 0x484F, { 0x8B, 0xC7, 0x2C, 0x65, 0x4C, 0x9A, 0x9B, 0x6F } };
    const IID kIidSessionControl2 = { 0xBFB7FF88, 0x7239, 0x4FC9, { 0x8F, 0xA2, 0x07, 0xC9, 0x50, 0xBE, 0x9C, 0x6D } };
    const IID kIidSimpleVolume    = { 0x87CE5498, 0x68D6, 0x44E5, { 0x92, 0x15, 0x6D, 0xA4, 0x7E, 0xF8, 0x83, 0xD8 } };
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

    // "FL64", "winamp": the file name of a process, without the folder and .exe
    std::string processName (DWORD pid)
    {
        std::string out;
        if (HANDLE h = OpenProcess (PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid))
        {
            wchar_t path[MAX_PATH]; DWORD len = MAX_PATH;
            if (QueryFullProcessImageNameW (h, 0, path, &len)) out = utf8 (path);
            CloseHandle (h);
        }
        const size_t slash = out.find_last_of ("\\/");
        if (slash != std::string::npos) out = out.substr (slash + 1);
        if (out.size() > 4 && (out.compare (out.size() - 4, 4, ".exe") == 0 || out.compare (out.size() - 4, 4, ".EXE") == 0)) out.resize (out.size() - 4);
        for (auto& ch : out) ch = (char) std::toupper ((unsigned char) ch);
        return out.empty() ? std::string ("AN APP") : out;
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
        void setUndoSystemVolume (bool on) override { undoVolume = on; }
        std::string volumeNote() const override { std::lock_guard<std::mutex> l (lock); return note; }

    private:
        void setError (const std::string& e) { std::lock_guard<std::mutex> l (lock); err = e; }
        void setName (const std::string& n) { std::lock_guard<std::mutex> l (lock); name = n; }
        void setNote (const std::string& n) { std::lock_guard<std::mutex> l (lock); note = n; }

        void run()
        {
            const HRESULT init = CoInitializeEx (nullptr, COINIT_MULTITHREADED);
            SetThreadPriority (GetCurrentThread(), THREAD_PRIORITY_HIGHEST);   // a late wake-up must never look like silence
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
            IAudioEndpointVolume* vol = nullptr;
            IAudioSessionManager2* sm = nullptr;   // the apps playing, to report any turned down in the volume mixer
            WAVEFORMATEX* wf = nullptr; LPWSTR id = nullptr; bool started = false;
            auto cleanup = [&]
            {
                if (started && ac != nullptr) ac->Stop();
                release (sm); release (vol); release (cc); release (ac); release (dev); release (en);
                setNote ({});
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
            // the device's volume: in hardware (the capture comes before it) or in software (the capture comes after it)
            bool softVolume = false;
            if (SUCCEEDED (dev->Activate (kIidEndpointVolume, CLSCTX_ALL, nullptr, (void**) &vol)) && vol != nullptr)
            {
                DWORD hw = 0;
                softVolume = SUCCEEDED (vol->QueryHardwareSupport (&hw)) && (hw & ENDPOINT_HARDWARE_SUPPORT_VOLUME) == 0;
            }
            dev->Activate (kIidSessionManager2, CLSCTX_ALL, nullptr, (void**) &sm);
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
            char fmtBuf[64];
            std::snprintf (fmtBuf, sizeof (fmtBuf), "%d CH %s", chans, isFloat ? "FLOAT" : (bytes == 2 ? "16-BIT" : bytes == 3 ? "24-BIT" : "32-BIT"));
            const std::string fmt (fmtBuf);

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
            // what undoes the Windows volume, per channel (1 = nothing to undo)
            float undo[2] = { 1.0f, 1.0f }; int sinceVol = 1000; std::string volPart; int glitches = 0; bool anyData = false;
            auto readVolume = [&]
            {
                undo[0] = undo[1] = 1.0f;
                volPart.clear();
                if (vol == nullptr || ! softVolume) return;
                float master = 0, scalar = 1; BOOL muted = FALSE; UINT n = 0;
                vol->GetMasterVolumeLevel (&master); vol->GetMasterVolumeLevelScalar (&scalar); vol->GetMute (&muted);
                vol->GetChannelCount (&n);
                float chDb[2] = { master, master };
                for (UINT c = 0; c < std::min<UINT> (n, 2u); ++c) { float d = master; if (SUCCEEDED (vol->GetChannelVolumeLevel (c, &d))) chDb[c] = d; }
                if (n == 1) chDb[1] = chDb[0];
                char buf[160];
                if (muted) { std::snprintf (buf, sizeof (buf), "WINDOWS IS MUTED: NOTHING TO MEASURE"); volPart = buf; return; }
                if (undoVolume.load())
                    for (int c = 0; c < 2; ++c) undo[c] = chDb[c] < -0.05f ? std::pow (10.0f, std::min (-chDb[c], 40.0f) / 20.0f) : 1.0f;
                const int pct = (int) std::lround (scalar * 100.0f);
                if (std::abs (master) < 0.05f) buf[0] = 0;
                else std::snprintf (buf, sizeof (buf), "WINDOWS VOLUME %d %% (%.1f dB), %s", pct, master, undoVolume.load() ? "UNDONE" : "IN THE READING");
                volPart = buf;
            };
            // apps playing right now that are turned down (or muted) in the Windows volume mixer: their sound reaches the
            // capture already turned down, and that can't be undone here (it's mixed with the others), so it is shown
            std::string appsPart;
            auto readApps = [&]
            {
                appsPart.clear();
                if (sm == nullptr) return;
                IAudioSessionEnumerator* se = nullptr;
                if (FAILED (sm->GetSessionEnumerator (&se)) || se == nullptr) return;
                int count = 0; se->GetCount (&count);
                const DWORD self = GetCurrentProcessId();
                for (int i = 0; i < count; ++i)
                {
                    IAudioSessionControl* c = nullptr;
                    if (FAILED (se->GetSession (i, &c)) || c == nullptr) continue;
                    AudioSessionState st = AudioSessionStateInactive; c->GetState (&st);
                    IAudioSessionControl2* c2 = nullptr; ISimpleAudioVolume* sv = nullptr;
                    if (st == AudioSessionStateActive && SUCCEEDED (c->QueryInterface (kIidSessionControl2, (void**) &c2)) && c2 != nullptr
                         && c2->IsSystemSoundsSession() != S_OK && SUCCEEDED (c->QueryInterface (kIidSimpleVolume, (void**) &sv)) && sv != nullptr)
                    {
                        DWORD pid = 0; c2->GetProcessId (&pid);
                        float v = 1.0f; BOOL m = FALSE; sv->GetMasterVolume (&v); sv->GetMute (&m);
                        if (pid != self && (m || v < 0.995f))
                        {
                            char b[96];
                            if (m) std::snprintf (b, sizeof (b), "%s MUTED IN THE VOLUME MIXER", processName (pid).c_str());
                            else std::snprintf (b, sizeof (b), "%s AT %d %% IN THE VOLUME MIXER (%.1f dB)", processName (pid).c_str(), (int) std::lround (v * 100.0f), 20.0 * std::log10 (std::max (v, 1.0e-5f)));
                            if (! appsPart.empty()) appsPart += ", ";
                            appsPart += b;
                        }
                    }
                    release (sv); release (c2); release (c);
                }
                release (se);
            };
            // the status note: apps turned down, the Windows volume (when it applies), the format captured, and any dropouts
            auto updateNote = [&]
            {
                std::string n = appsPart;   // first: it's what changes the reading
                if (! volPart.empty()) n += (n.empty() ? "" : "   ") + volPart;
                if (! n.empty()) n += "   ";
                n += fmt;
                if (glitches > 0) { char b[64]; std::snprintf (b, sizeof (b), "   DROPOUTS %d", glitches); n += b; }
                setNote (n);
            };
            using clock = std::chrono::steady_clock;
            auto lastData = clock::now(); int sinceCheck = 0;
            while (! quit.load())
            {
                Sleep (5);
                if (++sinceVol >= 20) { sinceVol = 0; readVolume(); readApps(); updateNote(); }
                UINT32 packet = 0; bool failed = FAILED (cc->GetNextPacketSize (&packet)), got = false;
                while (! failed && packet > 0)
                {
                    BYTE* data = nullptr; UINT32 frames = 0; DWORD flags = 0;
                    if (FAILED (cc->GetBuffer (&data, &frames, &flags, nullptr, nullptr))) { failed = true; break; }
                    if ((flags & AUDCLNT_BUFFERFLAGS_DATA_DISCONTINUITY) != 0 && anyData) ++glitches;
                    anyData = true;   // audio was lost (the capture fell behind)
                    UINT32 done = 0;
                    while (done < frames)
                    {
                        const int k = (int) std::min<UINT32> (4096, frames - done);
                        if ((flags & AUDCLNT_BUFFERFLAGS_SILENT) != 0 || data == nullptr) { std::fill (L.begin(), L.begin() + k, 0.0f); std::fill (R.begin(), R.begin() + k, 0.0f); }
                        else
                            for (int i = 0; i < k; ++i)
                            {
                                const BYTE* f = data + (size_t) (done + (UINT32) i) * (size_t) stride;
                                L[(size_t) i] = sample (f) * undo[0]; R[(size_t) i] = (chans > 1 ? sample (f + bytes) : sample (f)) * undo[1];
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
                    // Windows sends nothing at all while nothing plays, so the meters are fed silence then. Only after a real
                    // pause: a late packet during playback (a busy computer) must not add silence to the music, which would
                    // pull the loudness down (the late audio still arrives; the capture buffer holds 200 ms).
                    const double gap = std::chrono::duration<double> (now - lastData).count();
                    if (gap > 0.3)
                    {
                        zeros ((long long) (std::min (gap, 1.0) * sr)); lastData = now;
                    }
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

        Callback cb; std::thread worker; std::atomic<bool> quit { false }, isRunning { false }, undoVolume { true };
        mutable std::mutex lock; std::string name, err, note;
    };
}

std::unique_ptr<SystemCapture> SystemCapture::create() { return std::make_unique<WasapiLoopback>(); }
std::string SystemCapture::unsupportedReason() { return {}; }
}
#endif
