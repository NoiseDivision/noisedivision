#pragma once
// LIVE separation: a light recurrent model (four files, one per stem: drums, bass, other, vocals) run on the audio
// as it plays, with a fixed delay. Lighter and rougher than the main separator, but it needs no capture or load
// first: whatever plays through the track gets balanced.
//
// How it streams: the model reads a song both forwards and backwards. Forwards is easy (the state carries on from
// block to block). Backwards needs the future, so each block of frames is run with a stretch of look-ahead after it,
// and the delay covers that look-ahead. Everything in this file is plain C++ (no JUCE): the plug-in wraps it.
#include <array>
#include <atomic>
#include <complex>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include <condition_variable>

namespace dc::live
{
static constexpr int kStemsLive = 4;                               // drums, bass, other, vocals (DECANT's order)
// the frames worked out per run and the look-ahead after them: about 0.45 s of delay in all at 44.1 kHz
static constexpr int kBlock = 4, kAhead = 8;

// ---- the model files (PyTorch's own saved format, both the older one and the zip one; nothing in them is run)
struct Tensor { std::vector<long long> shape; std::vector<float> data; };
bool readTorchFile (const std::string& path, std::map<std::string, Tensor>& out, std::string& err);

struct Net;                                                        // one stem's network
class Model
{
public:
    Model(); ~Model();
    // the four files, in DECANT's order: drums, bass, other, vocals
    bool load (const std::array<std::string, kStemsLive>& paths, std::string& err);
    bool loaded() const { return ok; }
    std::string folder() const { return dir; }
    std::array<std::unique_ptr<Net>, kStemsLive> net;
private:
    bool ok = false; std::string dir;
};

// ---- the streaming separator: feed audio in, take stems out (same length, `latency()` later)
class Stream
{
public:
    Stream(); ~Stream();
    Stream (const Stream&) = delete; Stream& operator= (const Stream&) = delete;
    // block: frames worked out per run; ahead: frames of look-ahead (the delay grows with both, the work with ahead/block)
    void prepare (const Model& m, double sampleRate, int block = 32, int ahead = 48);
    void reset();
    // in: interleaved stereo. Returns how many new stem frames are ready (take them with take()).
    void feed (const float* in, int n);
    int ready() const { return (int) outQ.size() / (2 * kStemsLive); }
    // out: interleaved per frame as drums L R, bass L R, other L R, vocals L R. Returns frames taken.
    int take (float* out, int maxFrames);
    // the most a stem sample can come out after its input sample went in, when the work keeps up (samples)
    long latency() const;
    int fftSize() const { return nfft; }
    int hopSize() const { return hop; }
    // offline: the whole input at once with the full backward pass (the model's own best, for tests)
    static void whole (const Model& m, const float* in, long n, double sr, std::vector<float>& out);

private:
    struct Frame { std::vector<std::complex<float>> X[2]; std::vector<float> feat; };   // spectra, the model's input (2 x 1487)
    void runBlock (int count, bool toEnd);
    void synth (const Frame& f, const std::vector<float> masks[kStemsLive]);
    void synthRefined (const Frame& f, const std::vector<float> mag[kStemsLive]);
    struct Picture { double r00 = 0, r11 = 0, w = 0; std::complex<double> r01 = 0; };   // a stem's stereo picture at one frequency, kept over time
    std::vector<Picture> pic;
    void featuresOf (Frame& f) const;

    const Model* model = nullptr;
    double sr = 44100; int nfft = 4096, hop = 1024, block = 24, ahead = 32;
    std::vector<float> win, inBuf; long inFill = 0;
    std::vector<Frame> frames;                                     // waiting: [0, block) to work out, then the look-ahead
    struct Cache { std::vector<float> z, gf, gb, hf, h1, c1; } cache[kStemsLive];   // per waiting frame: what needs no look-ahead, worked out once
    struct Pool; std::unique_ptr<Pool> pool;
    struct State { std::vector<float> h[3], c[3]; bool set = false; } fwd[kStemsLive], bwd[kStemsLive];   // the forward pass carries on; the backward one starts from a recent state
public: bool recycle = true; bool refine = true; double picKeep = 0.98; private:
    std::vector<float> ola;                                        // overlap-add of the stems (8 channels per sample)
    std::vector<float> outQ; long started = 0, dropped = 0;
    std::vector<float> fftRe, fftIm; std::vector<std::complex<float>> tw; std::vector<int> rev;
    void fft (std::vector<std::complex<float>>& a, bool inverse) const;
    friend struct StreamAccess;
};

// ---- runs a Stream on its own thread for the audio thread, with a fixed delay. If the work falls behind, the
// delayed mix passes through untouched (stems = mix in OTHER) until it catches up.
class Runner
{
public:
    Runner(); ~Runner();
    void start (std::shared_ptr<const Model> m, double sampleRate, int maxBlock);   // message thread (stops first)
    void stop();
    bool running() const { return th.joinable(); }
    long latency() const { return lat; }
    // audio thread: push this block's input, then read the stems of the input `latency()` samples ago.
    // stems: 8 channels (drums L R ... vocals L R), n samples each. Returns false (and the delayed mix in OTHER) if not ready.
    // wait: rendering offline (the host isn't playing in real time): waits for the work instead of passing the song through
    bool process (const float* inL, const float* inR, int n, const std::array<float*, 2 * kStemsLive>& stems, bool wait = false);
    float load() const { return busy.load(); }                     // share of real time the work takes (0..1+)
    // called on the worker thread with each new run of stems (same layout as process gives), before the audio thread sees them
    std::function<void (const float* stems, int n)> onStems;
    long misses() const { return missed.load(); }
private:
    void loop();
    std::shared_ptr<const Model> model; Stream st;
    double sr = 44100; long lat = 0;
    std::vector<float> inRing, outRing; long ringN = 0;            // in: stereo; out: 8 channels
    std::atomic<long long> written { 0 }, produced { 0 }, validFrom { 0 };
    long long readPos = 0, consumed = 0;
    std::atomic<bool> quit { false }; std::atomic<float> busy { 0 }; std::atomic<long> missed { 0 };
    std::thread th;
};
}
