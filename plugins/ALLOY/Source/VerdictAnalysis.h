// VERDICT's analysis: listens to a track or a whole song, finds the frequencies that ring, and says why it thinks so.
// Plain C++ (no JUCE), single-threaded: the plugin feeds it from a background thread.
//
// How it works
//   1. Two spectra per frame (about 47 frames a second): a long one for everything below 1 kHz (so two things 6 Hz
//      apart at 100 Hz are still two things) and a short one above. Both are stored on one grid of 96 steps per octave,
//      30 Hz to 15 kHz, half a dB per step, at the song position they were heard at.
//   2. When asked for a verdict: the long-term spectrum of the song and of every stretch of it is compared with its own
//      smooth shape. What sticks out narrowly is a candidate.
//   3. Each candidate is examined: how far it sticks out, how wide it is, whether its frequency stays put or wobbles,
//      under how many different notes it appears, whether it outlasts its neighbours after a hit, whether it sits on a
//      note of the scale, and where in the song it is present.
//   4. The evidence becomes one confidence figure, and one sentence.
#pragma once
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

namespace verdict
{
static constexpr double kPi = 3.14159265358979323846;
static constexpr int kPerOct = 96, kBins = kPerOct * 9 + 1;             // 30 Hz .. 15.36 kHz
static constexpr double kFmin = 30.0, kSeamHz = 1000.0, kHighHz = 4000.0;
// The line a find must reach to be cut, from the one the user set: looser above 4 kHz (no notes live there, a wrong cut
// costs a little air), as set from 1 to 4 kHz, stricter below 1 kHz and strictest below 200 Hz (a wrong cut costs the bass).
inline double lineFor (double hz, double userLine) { const double d = hz >= kHighHz ? -0.15 : hz >= 1000.0 ? 0.0 : hz >= 200.0 ? 0.07 : 0.12; return std::clamp (userLine + d, 0.30, 0.97); }
inline double binToHz (double b) { return kFmin * std::pow (2.0, b / kPerOct); }
inline double hzToBin (double f) { return kPerOct * std::log2 (std::max (1.0, f) / kFmin); }
inline uint8_t toQ (double db) { return (uint8_t) std::clamp ((int) std::lround ((db + 120.0) * 2.0), 0, 255); }
inline float fromQ (uint8_t q) { return q * 0.5f - 120.0f; }

struct FFT
{
    int n = 0; std::vector<std::complex<float>> w; std::vector<int> rev;
    void init (int size)
    {
        n = size; w.resize ((size_t) n / 2); rev.resize ((size_t) n); int bits = 0; while ((1 << bits) < n) ++bits;
        for (int i = 0; i < n / 2; ++i) w[(size_t) i] = std::polar (1.0f, (float) (-2.0 * kPi * i / n));
        for (int i = 0; i < n; ++i) { int r = 0; for (int b = 0; b < bits; ++b) if (i & (1 << b)) r |= 1 << (bits - 1 - b); rev[(size_t) i] = r; }
    }
    void run (std::vector<std::complex<float>>& a) const
    {
        for (int i = 0; i < n; ++i) if (i < rev[(size_t) i]) std::swap (a[(size_t) i], a[(size_t) rev[(size_t) i]]);
        for (int len = 2; len <= n; len <<= 1)
            for (int i = 0, step = n / len; i < n; i += len)
                for (int j = 0; j < len / 2; ++j)
                { const auto u = a[(size_t) (i + j)], v = a[(size_t) (i + j + len / 2)] * w[(size_t) (j * step)]; a[(size_t) (i + j)] = u + v; a[(size_t) (i + j + len / 2)] = u - v; }
    }
};

// One of the two spectra: keeps the last N samples, and every `hop` samples writes its part of a frame's row.
struct Branch
{
    int n = 0, hop = 0, fill = 0, since = 0; double rate = 0; int lo = 0, hi = 0;      // grid bins [lo, hi)
    FFT fft; std::vector<float> ring, win; std::vector<std::complex<float>> buf; std::vector<float> mag; int wp = 0; double norm = 1;
    void init (int size, int hopSize, double sampleRate, int binLo, int binHi)
    {
        n = size; hop = hopSize; rate = sampleRate; lo = binLo; hi = binHi; fft.init (n); ring.assign ((size_t) n, 0.0f); win.resize ((size_t) n); buf.resize ((size_t) n); mag.resize ((size_t) n / 2 + 1);
        double s = 0; for (int i = 0; i < n; ++i) { win[(size_t) i] = (float) (0.5 - 0.5 * std::cos (2.0 * kPi * i / n)); s += win[(size_t) i]; }
        norm = 2.0 / s; clear();
    }
    void clear() { std::fill (ring.begin(), ring.end(), 0.0f); wp = 0; fill = 0; since = 0; }
    // returns true when a frame is due (then call frame())
    bool push (float x) { ring[(size_t) wp] = x; wp = (wp + 1) % n; fill = std::min (n, fill + 1); return ++since >= hop && fill >= n ? (since = 0, true) : false; }
    void frame (uint8_t* row)
    {
        for (int i = 0; i < n; ++i) buf[(size_t) i] = { ring[(size_t) ((wp + i) % n)] * win[(size_t) i], 0.0f };
        fft.run (buf);
        for (int k = 0; k <= n / 2; ++k) mag[(size_t) k] = (float) (10.0 * std::log10 (std::norm (buf[(size_t) k]) * norm * norm + 1e-13));
        const double binHz = rate / n;
        for (int b = lo; b < hi; ++b)
        {
            const double k0 = binToHz (b - 0.5) / binHz, k1 = binToHz (b + 0.5) / binHz, kc = binToHz (b) / binHz; float v;
            if (k1 - k0 >= 1.0) { v = -200.0f; for (int k = (int) std::ceil (k0); k <= (int) std::floor (k1) && k <= n / 2; ++k) v = std::max (v, mag[(size_t) k]); }
            else
            {   // finer than the spectrum's own steps: a smooth curve through the four nearest points
                const int k = std::clamp ((int) std::floor (kc), 1, n / 2 - 2); const float t = (float) (kc - k);
                const float a = mag[(size_t) (k - 1)], bb = mag[(size_t) k], c = mag[(size_t) (k + 1)], d = mag[(size_t) (k + 2)];
                v = bb + 0.5f * t * (c - a + t * (2 * a - 5 * bb + 4 * c - d + t * (3 * (bb - c) + d - a)));
            }
            row[b] = toQ (v);
        }
    }
};

struct Section { float from = 0, to = 0; };
struct Exhibit
{
    double freq = 0; float q = 0, widthCents = 0;            // where, and how narrow
    float prominenceDb = 0;                                    // how far it sticks out of the long-term spectrum
    float jitterCents = 0;                                     // how much its frequency wobbles while it is there
    int contexts = 0, family = 0;                              // how many different exact pitches made it speak; how many of its multiples stick out too
    float presence = 0;                                        // share of the time it is there, inside its sections
    float gridCents = 0;                                       // distance to the nearest note of the scale
    float tailDb = 0, ringSeconds = 0;                         // how it behaves after a hit, against its neighbours
    float seconds = 0;                                         // for how long it was seen in all
    float pulse = 0;                                           // how much its level moves from frame to frame against its surroundings (dB): a ring pulses with the hits
    int comb = 0;                                              // how many pairs of similar peaks stand at equal steps above and below it
    int crowd = 0;                                             // how many similar narrow peaks stand within a third of an octave of it
    bool high = false;                                         // found by the search for narrow tones above 4 kHz
    bool loose = false; int overtones = 0; float hitShare = 0, amongNotes = 0, looseShare = 0, levelSpread = 0, baseShare = 0;
    float agreement = 0, devSpread = 0; int notesHeard = 0;   // of the notes that passed through it, the share that were louder there; how much the excess varies (dB); how many notes passed through   // ...; share of its peaks found in frames with notes; share of all peaks here that belong to no note; how much its level moves (dB)  // found among peaks that belong to no note; how many different overtone numbers; share of its peaks that stand out
    float confidence = 0; int kind = 0;                        // 0 resonance, 1 ring after hits, 2 more likely a note
    float cutDb = 0;                                           // the suggested depth
    std::vector<Section> sections; std::string reason;
};

// The confidence formulas, fitted on material with planted resonances (tests/Fit.py; on the training seeds only, so the
// figures in TESTING.md come from material the fit never saw). One for finds that come from notes' overtones, one for
// peaks that belong to no note. Each: a constant, then one weight per piece of evidence, in the order of the comments.
struct Weights
{
    double notes[18] = { -1.435, 0.302, -0.238, 0.395, 0.275, -0.159, 0.986, -0.237, -0.190, 0.330, -0.038, -0.269, -0.484, 0.339, -0.607, -2.176, 0.180, -0.409 };
                       // gain, width, wobble, notes, overtones, hit share, presence, off the scale, tail, seconds, family, lowest two, level spread, agreement, spread of the excess, notes heard, agreement x notes heard
    double high[9] = { 3.830, 0.206, 1.601, -0.006, -0.450, -0.327, -0.705, 0.304, -1.365 };
                       // gain, width, share of the song, seconds, spread across the song, crowd, comb, pulse
    double loose[12] = { -10.478, 1.276, 1.008, 1.426, 1.795, 0.560, -0.197, 1.578, 0.623, 1.736, -0.096, 0.830 };
                       // gain, among notes, loose share, level spread, tail, wobble, off the scale, seconds, presence, family, hit share
};

struct Settings
{
    double minHz = 40, maxHz = 12000; float minProminence = 4.5f, minQ = 5.0f; bool expectHits = false; int maxExhibits = 12;   // set per track type
    Weights w;
};

class Analyzer
{
public:
    void prepare (double sampleRate, double maxSeconds = 720.0)
    {
        sr = sampleRate; dec = std::max (1, (int) std::lround (sr / 6000.0)); hop = 128 * dec; fps = sr / hop;
        int nHigh = 1024; while (nHigh < sr * 0.085) nHigh <<= 1;
        seam = (int) std::lround (hzToBin (kSeamHz));
        low.init (2048, 128, sr / dec, 0, seam); high.init (nHigh, hop, sr, seam, kBins);
        const int taps = 16 * dec + 1; fir.resize ((size_t) taps); double s = 0;
        for (int i = 0; i < taps; ++i) { const double x = i - (taps - 1) / 2.0, c = 0.42 / dec, h = (x == 0 ? 2 * c : std::sin (2 * kPi * c * x) / (kPi * x)) * (0.5 - 0.5 * std::cos (2 * kPi * i / (taps - 1))); fir[(size_t) i] = (float) h; s += h; }
        for (auto& h : fir) h = (float) (h / s);
        firBuf.assign ((size_t) taps, 0.0f); maxFrames = (int) (maxSeconds * fps) + 8;
        fineN = 4096; while (fineN < sr * 0.34) fineN <<= 1; fineFft.init (fineN); fineRing.assign ((size_t) fineN, 0.0f); fineBuf.resize ((size_t) fineN); fineWin.resize ((size_t) fineN); { double sw = 0; for (int i = 0; i < fineN; ++i) { fineWin[(size_t) i] = (float) (0.5 - 0.5 * std::cos (2.0 * kPi * i / fineN)); sw += fineWin[(size_t) i]; } fineNorm = 2.0 / sw; }
        fk0 = (int) (3400.0 * fineN / sr); fkn = std::min (fineN / 2 - 1, (int) (14500.0 * fineN / sr)) - fk0; maxSegs = (int) (maxSeconds / kSegSeconds) + 2;
        clearAll();
    }
    void clearAll() { grid.clear(); have.clear(); level.clear(); frames = 0; fineSeg.clear(); fineCnt.clear(); restart(); }
    double framesPerSecond() const { return fps; }
    int numFrames() const { return frames; }
    double secondsHeard() const { int c = 0; for (int i = 0; i < frames; ++i) c += have[(size_t) i] == 3; return c / fps; }
    double songSeconds() const { return frames / fps; }
    const uint8_t* row (int f) const { return f >= 0 && f < frames && have[(size_t) f] == 3 ? &grid[(size_t) f * kBins] : nullptr; }

    // The song position (in samples) of the next sample pushed. Call when the song starts or jumps.
    void setPosition (double samples) { pos = samples; restart(); }
    void push (const float* x, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            const float v = std::isfinite (x[i]) ? x[i] : 0.0f;
            firBuf[(size_t) fp] = v; fp = (fp + 1) % (int) firBuf.size();
            if (high.push (v)) write (high, pos + i + 1 - high.n * 0.5, 2);
            if (fkn > 8) { fineRing[(size_t) fineWp] = v; fineWp = (fineWp + 1) % fineN; fineFill = std::min (fineN, fineFill + 1); if (++fineSince >= fineN / 2 && fineFill >= fineN) { fineSince = 0; fineFrame (pos + i + 1 - fineN * 0.5); } }
            if (++decCount >= dec)
            {
                decCount = 0; float y = 0; const int taps = (int) fir.size(); for (int k = 0; k < taps; ++k) y += fir[(size_t) k] * firBuf[(size_t) ((fp + k) % taps)];
                if (low.push (y)) write (low, pos + i + 1 - (taps - 1) * 0.5 - low.n * dec * 0.5, 1);
            }
        }
        pos += n;
    }

    std::vector<Exhibit> verdict (const Settings& st) const;
    static std::string describe (const Exhibit& e);
    static double confidenceOf (const Exhibit& e, const Weights& w, bool expectHits);

private:
    double sr = 48000, fps = 46.875, pos = 0; int dec = 8, hop = 1024, seam = 486, frames = 0, maxFrames = 0, decCount = 0, fp = 0;
    Branch low, high; std::vector<float> fir, firBuf; std::vector<uint8_t> grid, have; std::vector<float> level;
    // The top end (3.4 to 14.5 kHz) once more, with a window a third of a second long: a thin whistle 10 Hz wide is lost in
    // the short spectrum, here it stands clear. Kept as an average for every 4 s of the song.
    static constexpr double kSegSeconds = 4.0;
    FFT fineFft; std::vector<float> fineRing, fineWin; std::vector<std::complex<float>> fineBuf; std::vector<std::vector<float>> fineSeg; std::vector<int> fineCnt;
    int fineN = 16384, fineFill = 0, fineSince = 0, fineWp = 0, fk0 = 0, fkn = 0, maxSegs = 0; double fineNorm = 1;
    void fineFrame (double centreSample)
    {
        const int g = (int) std::floor (centreSample / sr / kSegSeconds); if (g < 0 || g >= maxSegs) return;
        if (g >= (int) fineSeg.size()) { fineSeg.resize ((size_t) g + 1); fineCnt.resize ((size_t) g + 1, 0); }
        if (fineSeg[(size_t) g].empty()) fineSeg[(size_t) g].assign ((size_t) fkn, 0.0f);
        for (int i = 0; i < fineN; ++i) fineBuf[(size_t) i] = { fineRing[(size_t) ((fineWp + i) % fineN)] * fineWin[(size_t) i], 0.0f };
        fineFft.run (fineBuf); float* a = fineSeg[(size_t) g].data(); for (int k = 0; k < fkn; ++k) a[k] += (float) (std::norm (fineBuf[(size_t) (fk0 + k)]) * fineNorm * fineNorm); ++fineCnt[(size_t) g];
    }
    void highSearch (const Settings& st, std::vector<Exhibit>& out) const;
    void restart() { low.clear(); high.clear(); std::fill (firBuf.begin(), firBuf.end(), 0.0f); decCount = 0; fp = 0; fineFill = 0; fineSince = 0; fineWp = 0; }
    void write (Branch& b, double centreSample, int bit)
    {
        const int f = (int) std::lround (centreSample / hop); if (f < 0 || f >= maxFrames) return;
        if (f >= frames) { frames = f + 1; grid.resize ((size_t) frames * kBins, 0); have.resize ((size_t) frames, 0); level.resize ((size_t) frames, -120.0f); }
        b.frame (&grid[(size_t) f * kBins]);
        if (bit == 2) { float mx = -200; for (int k = 1; k <= b.n / 2; ++k) mx = std::max (mx, b.mag[(size_t) k]); level[(size_t) f] = std::max (have[(size_t) f] & 1 ? level[(size_t) f] : -200.0f, mx); }
        else          { float mx = -200; for (int k = 1; k <= b.n / 2; ++k) mx = std::max (mx, b.mag[(size_t) k]); level[(size_t) f] = std::max (have[(size_t) f] & 2 ? level[(size_t) f] : -200.0f, mx); }
        have[(size_t) f] |= (uint8_t) bit;
    }
};

// ---------------------------------------------------------------------------------------------------------------------
namespace detail
{
inline float medianOf (std::vector<float>& v) { if (v.empty()) return 0; const auto m = v.begin() + (long) (v.size() / 2); std::nth_element (v.begin(), m, v.end()); return *m; }
// the smooth shape of a spectrum: the median over a third of an octave either side, never looking across the seam
inline void smoothShape (const std::vector<float>& s, std::vector<float>& out, int seam, int half = 32)
{
    out.resize (s.size()); std::vector<float> tmp;
    for (int b = 0; b < (int) s.size(); ++b)
    {
        const int lo = b < seam ? 0 : seam, hi = b < seam ? seam : (int) s.size();
        int a = std::max (lo, b - half), z = std::min (hi, b + half + 1);
        if (z - a < 2 * half + 1) { if (a == lo) z = std::min (hi, a + 2 * half + 1); else a = std::max (lo, z - 2 * half - 1); }      // keep the window full at an edge
        tmp.assign (s.begin() + a, s.begin() + z); out[(size_t) b] = medianOf (tmp);
    }
}
}

inline double Analyzer::confidenceOf (const Exhibit& e, const Weights& w, bool)
{
    const double jit = std::log ((e.jitterCents + 2.0) / 8.0), grid = std::min (50.0f, e.gridCents) / 50.0, tail = std::clamp (e.tailDb, -6.0f, 18.0f) / 10.0, secs = std::log (std::max (1.0f, e.seconds) / 10.0), fam = std::min (3, e.family), spread = std::min (12.0f, e.levelSpread) / 5.0;
    double z;
    if (e.high) { const double x[8] = { std::min (20.0f, e.prominenceDb), std::log (std::max (1.0f, e.widthCents) / 25.0), e.hitShare, secs, spread, (double) std::min (6, e.crowd), (double) std::min (3, e.comb), std::min (10.0f, e.pulse) / 5.0 }; z = w.high[0]; for (int i = 0; i < 8; ++i) z += w.high[i + 1] * x[i]; }
    else if (! e.loose) { const double heard = std::min (10, e.notesHeard) / 5.0; const double x[17] = { std::min (20.0f, e.prominenceDb), std::log (std::max (12.5f, e.widthCents) / 25.0), jit, (double) std::min (8, e.contexts), (double) std::min (6, e.overtones), e.hitShare, e.presence, grid, tail, secs, fam, e.baseShare, spread, e.agreement, std::min (15.0f, e.devSpread) / 5.0, heard, e.agreement * heard }; z = w.notes[0]; for (int i = 0; i < 17; ++i) z += w.notes[i + 1] * x[i]; }
    else           { const double x[11] = { std::min (30.0f, e.prominenceDb) / 10.0, e.amongNotes, e.looseShare, spread, tail, jit, grid, secs, e.presence, fam, e.hitShare }; z = w.loose[0]; for (int i = 0; i < 11; ++i) z += w.loose[i + 1] * x[i]; }
    return 1.0 / (1.0 + std::exp (-z));
}

inline std::string Analyzer::describe (const Exhibit& e)
{
    char t[220]; char hz[32]; if (e.freq >= 1000) std::snprintf (hz, sizeof hz, "%.2f kHz", e.freq / 1000); else std::snprintf (hz, sizeof hz, "%.0f Hz", e.freq);
    if (e.high)
    {
        if (e.kind == 2) return "A narrow peak up high, but it comes and goes. Not steady enough to call it a ring.";
        std::snprintf (t, sizeof t, "A narrow tone that stays at %s for %.0f s, %.0f dB above everything around it.", hz, (double) e.seconds, (double) e.prominenceDb); return t;
    }
    if (e.kind == 2)
    {
        if (e.loose) return e.levelSpread < 2.0f ? "A steady tone that never dies away. More likely a held note than a ring." : "It turns up here, but not often or clearly enough to call it a ring.";
        if (e.contexts <= 1) return "Louder than its neighbours under one note only. Could be how that note is played.";
        if (e.family > 0) return "Its multiples stick out too. More likely a note that keeps coming back.";
        return e.baseShare > 0.6f ? "Only the lowest overtones show it. Not enough to touch the low end for." : "It sticks out a little, but not steadily enough to be sure.";
    }
    if (e.kind == 1) { std::snprintf (t, sizeof t, "Rings on at %s after the hits, %.1f s longer than the frequencies around it.", hz, (double) std::max (0.1f, e.ringSeconds)); return t; }
    if (e.loose) { std::snprintf (t, sizeof t, "Keeps sounding at %s between the notes, whatever is played.", hz); return t; }
    std::snprintf (t, sizeof t, "Stays at %s under %d different notes: whichever overtone lands there is %.0f dB louder than its neighbours.", hz, e.contexts, (double) e.prominenceDb); return t;
}

inline std::vector<Exhibit> Analyzer::verdict (const Settings& st) const
{
    std::vector<Exhibit> out; if (frames < 8) return out;
    // --- which frames count: heard in full, and not silence
    float top = -200; for (int f = 0; f < frames; ++f) if (have[(size_t) f] == 3) top = std::max (top, level[(size_t) f]);
    std::vector<int> act; for (int f = 0; f < frames; ++f) if (have[(size_t) f] == 3 && level[(size_t) f] > top - 50.0f) act.push_back (f);
    if ((int) act.size() < (int) (fps * 1.5)) return out;
    const int nb = kBins, bLo = std::max (8, (int) std::floor (hzToBin (st.minHz))), bHi = std::min (nb - 8, (int) std::ceil (hzToBin (st.maxHz)));

    // --- pass 1: every clear peak of every frame, sorted into notes.
    // The question is never "how much sound is there at this frequency over the song" (a note that is played often
    // would win). For a peak that belongs to a note it is: "is this overtone louder than the same note's overtones
    // next to it?" (dev). For a peak that belongs to no note it is: "does it keep turning up here, well above the
    // other loose peaks around it?" (orphan).
    struct Pk { int frame; float pos, v, lv; int note, h; };      // v: dev in dB for a note's overtone (h >= 1), height above its surroundings for a loose peak (h = 0)
    std::vector<Pk> devs, orphans; devs.reserve (act.size() * 12); orphans.reserve (act.size() * 12);
    std::vector<int> pre ((size_t) nb + 1, 0), at ((size_t) nb, -1); const int qFloor = (int) toQ (top - 75.0f);
    struct P { float pos, lv, pr; int used; }; std::vector<P> pk; std::vector<float> l12 (26, 0.0f); float lg[49]; for (int k = 1; k < 49; ++k) lg[k] = (float) (kPerOct * std::log2 ((double) k));
    std::vector<float> h1diff[10][2];                          // (first minus third, second minus fourth overtone) of every note heard, by octave: the yardstick for the two lowest
    struct H1 { int frame; float pos, diff, lv; int note, oct, k; }; std::vector<H1> h1s; std::vector<int> usedCnt ((size_t) nb, 0);
    for (int f : act)
    {
        const uint8_t* row = &grid[(size_t) f * nb]; for (int b = 0; b < nb; ++b) pre[(size_t) b + 1] = pre[(size_t) b] + row[b];
        pk.clear();
        for (int b = 8; b < nb - 8; ++b)
        {
            const int v = row[b]; if (v <= qFloor || v <= row[b - 1] || v < row[b + 1] || v <= row[b - 2] || v < row[b + 2] || v <= row[b - 3] || v < row[b + 3]) continue;
            const int lo = b < seam ? 0 : seam, hi = b < seam ? seam : nb, a0 = std::max (lo, b - 32), a1 = std::min (hi, b + 33), x0 = std::max (lo, b - 3), x1 = std::min (hi, b + 4);
            const int cnt = (a1 - a0) - (x1 - x0); if (cnt < 16) continue;
            const float pr = 0.5f * (v - (float) ((pre[(size_t) a1] - pre[(size_t) a0]) - (pre[(size_t) x1] - pre[(size_t) x0])) / cnt); if (pr < 6.0f) continue;
            const float u = row[b - 1], w2 = row[b + 1]; const float den = u - 2.0f * v + w2, d = den < -0.5f ? std::clamp (0.5f * (u - w2) / den, -0.5f, 0.5f) : 0.0f;
            pk.push_back ({ b + d, fromQ ((uint8_t) v), pr, 0 }); if (pk.size() >= 96) break;
        }
        if (pk.empty()) continue;
        std::fill (at.begin(), at.end(), -1); for (int i = 0; i < (int) pk.size(); ++i) at[(size_t) std::lround (pk[(size_t) i].pos)] = i;
        auto find = [&] (float pos) { const int c = (int) std::lround (pos); if (c < 2 || c >= nb - 2) return -1; int best = -1; float bd = 1.6f; for (int k = c - 2; k <= c + 2; ++k) if (at[(size_t) k] >= 0) { const float dd = std::abs (pk[(size_t) at[(size_t) k]].pos - pos); if (dd < bd) { bd = dd; best = at[(size_t) k]; } } return best; };
        // up to four notes: a note is a peak with at least four of its first eight overtones present
        std::vector<int> order ((size_t) pk.size()); for (int i = 0; i < (int) pk.size(); ++i) order[(size_t) i] = i; std::sort (order.begin(), order.end(), [&] (int x, int y) { return pk[(size_t) x].lv > pk[(size_t) y].lv; });
        int notesFound = 0;
        for (int round = 0; round < 4; ++round)
        {
            float bestScore = 0, bestF0 = -1;
            for (int oi = 0; oi < std::min (8, (int) order.size()); ++oi)
            {
                const P& q = pk[(size_t) order[(size_t) oi]]; if (q.used) continue;
                for (int h = 1; h <= 5; ++h)
                {
                    const float f0 = q.pos - lg[h]; if (f0 < 4) break; int m8 = 0, m16 = 0, fresh = 0, miss6 = 0;
                    for (int k = 1; k <= 16; ++k) { const int j = find (f0 + lg[k]); if (j >= 0) { ++m16; if (k <= 8) ++m8; if (! pk[(size_t) j].used) ++fresh; } else if (k <= 6) ++miss6; }
                    if (m8 < 4 || fresh < 3 || (find (f0) < 0 && find (f0 + lg[2]) < 0)) continue;
                    const float score = m16 - 1.5f * miss6 - 0.01f * h; if (score > bestScore + 0.5f || (score > bestScore - 0.5f && bestF0 >= 0 && f0 < bestF0 - 40 && score >= bestScore * 0.9f)) { bestScore = score; bestF0 = f0; }
                }
            }
            if (bestF0 < 0 || bestScore < 3.5f) break;
            const int note = (int) std::lround (bestF0 / 8.0); int idx[26]; for (int k = 1; k <= 24; ++k) { idx[k] = find (bestF0 + lg[k]); l12[(size_t) k] = idx[k] >= 0 ? pk[(size_t) idx[k]].lv : -999.0f; } idx[25] = -1; l12[25] = -999.0f;
            for (int k = 25; k <= 48; ++k) { const int j = find (bestF0 + lg[k]); if (j >= 0) pk[(size_t) j].used = 1; }
            ++notesFound;
            for (int k = 1; k <= 24; ++k)
            {
                if (idx[k] < 0) continue; pk[(size_t) idx[k]].used = 1; const float pos = pk[(size_t) idx[k]].pos; ++usedCnt[(size_t) std::lround (pos)];
                // against the overtones two away on either side: the same kind (odd or even), so a hollow tone is not mistaken
                if (k <= 2) { if (idx[k + 2] >= 0) h1s.push_back ({ f, pos, l12[(size_t) k] - l12[(size_t) (k + 2)], l12[(size_t) k], note, std::clamp ((int) (bestF0 / kPerOct), 0, 9), k }); continue; }
                if (k + 2 > 24 || idx[k - 2] < 0 || idx[k + 2] < 0) continue;
                devs.push_back ({ f, pos, l12[(size_t) k] - 0.5f * (l12[(size_t) (k - 2)] + l12[(size_t) (k + 2)]), l12[(size_t) k], note, k });
            }
        }
        for (const auto& q : pk) if (! q.used && (notesFound == 0 || q.pr >= 14.0f)) orphans.push_back ({ f, q.pos, q.pr, q.lv, notesFound, 0 });
    }
    // the two lowest overtones: against what is usual for notes in the same octave (needs three different notes there)
    for (auto& h : h1s) h1diff[h.oct][h.k - 1].push_back (h.diff);
    { float ref[10][2]; bool ok[10][2]; for (int o = 0; o < 10; ++o) for (int k = 0; k < 2; ++k) { ok[o][k] = h1diff[o][k].size() >= (size_t) (fps * 1.0); ref[o][k] = ok[o][k] ? detail::medianOf (h1diff[o][k]) : 0.0f; std::vector<int> seen (140, 0); int kinds = 0; for (auto& h : h1s) if (h.oct == o && h.k == k + 1 && h.note >= 0 && h.note < 140 && ! seen[(size_t) h.note]++) ++kinds; ok[o][k] = ok[o][k] && kinds >= 3; }
      for (auto& h : h1s) if (ok[h.oct][h.k - 1]) devs.push_back ({ h.frame, h.pos, h.diff - ref[h.oct][h.k - 1], h.lv, h.note, h.k }); }

    // the two maps: the usual dev of a note's overtone at each frequency, and the usual height of a loose peak there
    const int minCnt = std::max (8, (int) (fps * 0.4)); std::vector<float> gain ((size_t) nb, 0.0f), gainO ((size_t) nb, 0.0f), tmp; std::vector<uint8_t> hasD ((size_t) nb, 0), hasO ((size_t) nb, 0);
    {
        std::vector<double> s ((size_t) nb, 0.0), so ((size_t) nb, 0.0); std::vector<int> n ((size_t) nb, 0), no ((size_t) nb, 0);
        for (auto& d : devs) { const int b = (int) std::lround (d.pos); if (b >= 0 && b < nb) { s[(size_t) b] += d.v; ++n[(size_t) b]; } }
        const int segLen = (int) (fps * 8.0), nSeg = frames > segLen * 5 ? frames / segLen + 1 : 0; std::vector<float> segS ((size_t) (nSeg * nb), 0.0f); std::vector<int> segN ((size_t) (nSeg * nb), 0);
        if (nSeg > 0) for (auto& d : devs) { const int b = (int) std::lround (d.pos), g = d.frame / segLen; if (b >= 0 && b < nb && g < nSeg) { segS[(size_t) (g * nb + b)] += d.v; ++segN[(size_t) (g * nb + b)]; } }
        for (auto& d : orphans) { const int b = (int) std::lround (d.pos); if (b >= 0 && b < nb) { so[(size_t) b] += d.v; ++no[(size_t) b]; } }
        std::vector<float> cpo ((size_t) nb, -1.0f), raw ((size_t) nb, 0.0f);
        for (int b = bLo; b < bHi; ++b)
        {
            { double ws = 0, wn = 0; int c = 0; for (int d = -3; d <= 3; ++d) { const double w = 4 - std::abs (d); ws += w * s[(size_t) (b + d)]; wn += w * n[(size_t) (b + d)]; c += n[(size_t) (b + d)]; }      // different notes' overtones land a little apart: pool 37 cents either side
              if (c >= minCnt) { raw[(size_t) b] = (float) (ws / wn); hasD[(size_t) b] = 1; }
              for (int g = 0; g + 1 < nSeg; ++g)      // two stretches together, sliding: 16 s
              { double a = 0, an = 0; int cc = 0; for (int d = -3; d <= 3; ++d) for (int q = g; q <= g + 1; ++q) { const double w = 4 - std::abs (d); a += w * segS[(size_t) (q * nb + b + d)]; an += w * segN[(size_t) (q * nb + b + d)]; cc += segN[(size_t) (q * nb + b + d)]; }
                if (cc >= minCnt * 2 && a / an - 1.0 > raw[(size_t) b]) { raw[(size_t) b] = (float) (a / an - 1.0); hasD[(size_t) b] = 1; } } }
            { double ws = 0, wn = 0; int co = 0; for (int d = -3; d <= 3; ++d) { const double w = 4 - std::abs (d); ws += w * so[(size_t) (b + d)]; wn += w * no[(size_t) (b + d)]; co += no[(size_t) (b + d)]; } if (co >= minCnt * 3) cpo[(size_t) b] = (float) (ws / wn); }
        }
        for (int b = bLo; b < bHi; ++b)
        {
            if (cpo[(size_t) b] < 0) continue; const int lo = b < seam ? bLo : std::max (bLo, seam), hi = b < seam ? std::min (bHi, seam) : bHi; tmp.clear();
            for (int k = std::max (lo, b - 40); k < std::min (hi, b + 41); ++k) if (std::abs (k - b) > 3) tmp.push_back (cpo[(size_t) k] >= 0 ? cpo[(size_t) k] : 6.0f);      // where nothing turned up: the least a peak can be
            gainO[(size_t) b] = cpo[(size_t) b] - detail::medianOf (tmp); hasO[(size_t) b] = 1;
        }
        for (int b = bLo; b < bHi; ++b)
        {
            if (! hasD[(size_t) b]) continue; const int lo = b < seam ? bLo : std::max (bLo, seam), hi = b < seam ? std::min (bHi, seam) : bHi; tmp.clear();
            for (int k = std::max (lo, b - 40); k < std::min (hi, b + 41); ++k) if (std::abs (k - b) > 5 && hasD[(size_t) k]) tmp.push_back (raw[(size_t) k]);
            gain[(size_t) b] = raw[(size_t) b] - (tmp.size() >= 6 ? std::min (0.0f, detail::medianOf (tmp)) : 0.0f);      // never above what the overtones themselves say
        }
    }
    const int bHigh = (int) std::lround (hzToBin (kHighHz)); std::vector<float> gainH; std::vector<uint8_t> hasH;      // above 4 kHz: highSearch()
    struct Cand { int b; float s; bool loose, high; }; std::vector<Cand> cands;
    for (int pass = 0; pass < 2; ++pass)
    {
        const auto& g = pass == 0 ? gain : gainO; const auto& has = pass == 0 ? hasD : hasO;
        for (int b = bLo; b < std::min (bHi, bHigh); ++b)
        {
            if (! has[(size_t) b] || g[(size_t) b] < (pass == 1 ? st.minProminence + 1.5f : st.minProminence)) continue; bool peak = true;
            for (int d = -6; d <= 6 && peak; ++d) if (d != 0 && has[(size_t) (b + d)] && g[(size_t) (b + d)] > g[(size_t) b]) peak = false;
            if (peak) cands.push_back ({ b, g[(size_t) b], pass == 1, false });
        }
    }
    std::stable_sort (cands.begin(), cands.end(), [] (const Cand& a, const Cand& c) { return a.high != c.high ? a.high : a.loose != c.loose ? ! a.loose : a.s > c.s; }); if (cands.size() > 64) cands.resize (64);      // what the notes show comes first
    auto byPos = [] (const Pk& a, const Pk& c) { return a.pos < c.pos; }; std::sort (devs.begin(), devs.end(), byPos); std::sort (orphans.begin(), orphans.end(), byPos);

    // --- a rough idea of where the hits are (for the "outlasts its neighbours" test)
    std::vector<int> onsets; for (size_t i = 3; i + 1 < act.size(); ++i) { const int f = act[i]; if (f < 3 || have[(size_t) (f - 3)] != 3) continue; if (level[(size_t) f] - level[(size_t) (f - 3)] > 9.0f && (onsets.empty() || f - onsets.back() > (int) (fps * 0.12))) onsets.push_back (f); }

    for (const auto& c : cands)
    {
        Exhibit e; const int b = c.b; const int lo = b < seam ? 0 : seam, hi = b < seam ? seam : nb; e.prominenceDb = c.s;
        const auto& G = c.high ? gainH : c.loose ? gainO : gain; const auto& has = c.high ? hasH : c.loose ? hasO : hasD; std::vector<Pk> hiRecs;
        // how wide: down to half its height, or to where nothing was ever played
        int l = b, r = b; while (l > lo + 1 && b - l < 24 && has[(size_t) (l - 1)] && G[(size_t) (l - 1)] > c.s * 0.5f) --l; while (r < hi - 2 && r - b < 24 && has[(size_t) (r + 1)] && G[(size_t) (r + 1)] > c.s * 0.5f) ++r;
        const float widthBins = (float) (r - l + 1); e.widthCents = widthBins * 1200.0f / kPerOct; e.q = (float) (1.0 / (std::pow (2.0, widthBins / (2.0 * kPerOct)) - std::pow (2.0, -widthBins / (2.0 * kPerOct))));
        if (e.q < st.minQ) continue;
        const int hw = std::max (2, (int) std::lround (widthBins * 0.6f));
        const auto& src = c.high ? hiRecs : c.loose ? orphans : devs;
        // its peaks: where exactly, when, under which notes, and how far above what is normal
        const auto p0 = std::lower_bound (src.begin(), src.end(), (float) (b - hw) - 0.5f, [] (const Pk& a, float v) { return a.pos < v; });
        const auto p1 = std::lower_bound (src.begin(), src.end(), (float) (b + hw) + 0.5f, [] (const Pk& a, float v) { return a.pos < v; });
        const float need = c.high ? std::max (3.0f, c.s * 0.5f) : c.loose ? (c.s * 0.5f + 6.0f) : std::max (2.0f, c.s * 0.4f); std::vector<uint8_t> hot ((size_t) frames, 0), inSec ((size_t) frames, 0); std::vector<int> notes (140, 0), harms (26, 0);
        // where in the song: its average over 6 s must reach half of what made it a candidate (a resonance that lives in one
        // part of the song is strong there and absent elsewhere); parts closer than 3 s are one, and a part lasts 2 s at least
        {
            std::vector<std::pair<int, float>> recs; for (auto it = p0; it != p1; ++it) recs.push_back ({ it->frame, it->v }); std::sort (recs.begin(), recs.end());
            const int half = (int) (fps * 3.0), gap = (int) (fps * 3.0), minLen = (int) (fps * 2.0); const float lim = c.high ? need : c.loose ? need : std::max (2.5f, c.s * 0.5f); size_t lo2 = 0, hi2 = 0; double sum = 0; int start = -1, last = -1;
            auto close = [&] { if (start >= 0 && last - start >= minLen) { e.sections.push_back ({ (float) (start / fps), (float) ((last + 1) / fps) }); e.seconds += (float) ((last - start + 1) / fps); for (int f = start; f <= last; ++f) inSec[(size_t) f] = 1; } start = -1; };
            for (size_t i = 0; i < recs.size(); ++i)
            {
                const int f = recs[i].first; while (hi2 < recs.size() && recs[hi2].first <= f + half) sum += recs[hi2++].second; while (recs[lo2].first < f - half) sum -= recs[lo2++].second;
                const int n = (int) (hi2 - lo2); if (n < minCnt / 2 || sum / n < lim) continue;
                if (start >= 0 && f - last > gap) close(); if (start < 0) start = f; last = f;
            }
            close();
        }
        if (e.sections.empty()) continue;
        double wm = 0, wq = 0, ws = 0, fm = 0, lm = 0, lq = 0, gs = 0, gq = 0; int nHot = 0, nAll = 0, amongNotes = 0, lowOnes = 0; std::vector<float> noteSum (140, 0.0f); std::vector<int> noteCnt (140, 0);
        for (auto it = p0; it != p1; ++it)
        {
            if (! inSec[(size_t) it->frame]) continue; ++nAll; gs += it->v; gq += (double) it->v * it->v; if (! c.loose && it->note >= 0 && it->note < 140) { noteSum[(size_t) it->note] += it->v; ++noteCnt[(size_t) it->note]; } if (it->v < need) continue; hot[(size_t) it->frame] = 1; ++nHot;
            lm += it->lv; lq += (double) it->lv * it->lv; const double cents = (it->pos - b) * 1200.0 / kPerOct, w = it->v; wm += w * cents; wq += w * cents * cents; ws += w; fm += w * it->pos;
            if (! c.loose && it->note >= 0 && it->note < 140) ++notes[(size_t) it->note]; if (it->h > 0 && it->h < 26) ++harms[(size_t) it->h]; if (c.loose && it->note > 0) ++amongNotes; if (it->h == 1 || it->h == 2) ++lowOnes;
        }
        if (nHot < minCnt || ws <= 0) continue;
        if (! c.loose && ! c.high) e.prominenceDb = std::max (c.s, (float) (gs / nAll));      // what it is worth where it lives
        e.freq = binToHz (fm / ws); e.jitterCents = (float) std::sqrt (std::max (0.0, wq / ws - (wm / ws) * (wm / ws))); e.loose = c.loose; e.high = c.high; e.hitShare = (float) nHot / std::max (1, nAll); e.amongNotes = (float) amongNotes / std::max (1, nHot); e.baseShare = (float) lowOnes / std::max (1, nHot);
        { int mt = 0; for (int k = std::max (0, b - hw); k <= std::min (nb - 1, b + hw); ++k) mt += usedCnt[(size_t) k]; e.looseShare = c.loose ? (float) nHot / (nHot + mt) : 0.0f; e.levelSpread = (float) std::sqrt (std::max (0.0, lq / nHot - (lm / nHot) * (lm / nHot))); }
        e.devSpread = (float) std::sqrt (std::max (0.0, gq / nAll - (gs / nAll) * (gs / nAll)));
        { const int cmin = std::max (4, (int) (fps * 0.12)); int heard = 0, agree = 0; for (int k = 0; k < 140; ++k) if (noteCnt[(size_t) k] >= cmin) { ++heard; if (noteSum[(size_t) k] / noteCnt[(size_t) k] >= need) ++agree; } e.agreement = heard > 0 ? (float) agree / heard : 0.0f; e.notesHeard = heard; }
        { const int cmin = std::max (4, (int) (fps * 0.12)); for (int k = 0; k < 140; ++k) if (notes[(size_t) k] >= cmin) ++e.contexts; for (int k = 1; k < 26; ++k) if (harms[(size_t) k] >= cmin) ++e.overtones; }
        { int inS = 0, hotS = 0; for (int f : act) for (auto& sc : e.sections) if (f >= sc.from * fps && f < sc.to * fps) { ++inS; hotS += hot[(size_t) f]; break; } e.presence = inS > 0 ? (float) hotS / inS : 0.0f; }
        { const double semis = 12.0 * std::log2 (e.freq / 440.0); e.gridCents = (float) (std::abs (semis - std::round (semis)) * 100.0); }
        // is it one of a family? A note shows at twice and three times its frequency too; a resonance stands alone.
        for (double m : { 2.0, 3.0, 0.5, 1.0 / 3.0, 1.5, 4.0 }) { const int k = (int) std::lround (hzToBin (e.freq * m)); if (k > bLo + 2 && k < bHi - 2) { float g = 0; for (int d = -2; d <= 2; ++d) g = std::max (g, gain[(size_t) (k + d)]); if (g >= std::max (st.minProminence, c.s * 0.5f)) ++e.family; } }

        // after the hits: its level against its neighbours', late (150-320 ms) minus early (0-45 ms), and how fast each falls
        if (onsets.size() >= 3)
        {
            const int a0 = std::max (lo, b - 40), a1 = std::min (hi, b + 41), x0 = std::max (lo, b - hw - 2), x1 = std::min (hi, b + hw + 3);
            const int n1 = std::max (2, (int) (fps * 0.045)), l0 = (int) (fps * 0.15), l1 = (int) (fps * 0.32), span = (int) (fps * 0.4); std::vector<double> cb ((size_t) span, 0.0), nbv ((size_t) span, 0.0); int used = 0;
            for (int o : onsets)
            {
                if (o + span >= frames) continue; bool ok = true; for (int k = 0; k < span && ok; ++k) ok = have[(size_t) (o + k)] == 3; if (! ok) continue;
                for (int k = 0; k < span; ++k) { const uint8_t* row = &grid[(size_t) (o + k) * nb]; int mv = 0; for (int j = std::max (lo, b - hw); j <= std::min (hi - 1, b + hw); ++j) mv = std::max (mv, (int) row[j]); int sum = 0, cnt = 0; for (int j = a0; j < a1; ++j) if (j < x0 || j >= x1) { sum += row[j]; ++cnt; } cb[(size_t) k] += mv * 0.5; nbv[(size_t) k] += cnt ? sum * 0.5 / cnt : 0.0; }
                ++used;
            }
            if (used >= 3)
            {
                auto avg = [&] (const std::vector<double>& v, int a, int z) { double s = 0; for (int k = a; k < z; ++k) s += v[(size_t) k]; return s / std::max (1, z - a) / used; };
                e.tailDb = (float) ((avg (cb, l0, l1) - avg (nbv, l0, l1)) - (avg (cb, 0, n1) - avg (nbv, 0, n1)));
                auto slope = [&] (const std::vector<double>& v) { double sx = 0, sy = 0, sxx = 0, sxy = 0; int n = 0; for (int k = n1; k < span; ++k) { const double x = k / fps, y = v[(size_t) k] / used; sx += x; sy += y; sxx += x * x; sxy += x * y; ++n; } return (n * sxy - sx * sy) / std::max (1e-9, n * sxx - sx * sx); };
                const double sc = std::min (-1.0, slope (cb)), sn = std::min (-1.0, slope (nbv)); e.ringSeconds = (float) std::clamp (30.0 / -sc - 30.0 / -sn, 0.0, 5.0);      // time to fall 30 dB, the difference
            }
        }
        e.confidence = (float) confidenceOf (e, st.w, st.expectHits);
        e.kind = e.confidence < 0.5f ? 2 : (e.loose && e.tailDb > 6.0f && e.ringSeconds > 0.08f ? 1 : 0);
        e.cutDb = std::clamp (e.prominenceDb * 0.8f, 3.0f, 12.0f); e.reason = describe (e);
        bool dup = false; for (auto& o : out) if (std::abs (1200.0 * std::log2 (o.freq / e.freq)) < std::max (60.0f, 0.6f * (o.widthCents + e.widthCents))) dup = true;      // not twice the same thing
        if (! dup) out.push_back (std::move (e));
    }
    highSearch (st, out);
    std::sort (out.begin(), out.end(), [] (const Exhibit& a, const Exhibit& c) { return a.confidence > c.confidence; }); if ((int) out.size() > st.maxExhibits) out.resize ((size_t) st.maxExhibits);
    return out;
}

// Above 4 kHz there are no notes to compare with. There the question is the plain one: is there a narrow peak in the
// long-term spectrum that stands above the smooth shape around it, and in which parts of the song does it?
inline void Analyzer::highSearch (const Settings& st, std::vector<Exhibit>& out) const
{
    const int nSeg = (int) fineSeg.size(); if (nSeg < 1 || fkn < 64 || st.maxHz <= kHighHz) return;
    const double binHz = sr / fineN; const int kLo = std::max (24, (int) (kHighHz / binHz) - fk0), kHi = std::min (fkn - 24, (int) (std::min (st.maxHz, 13500.0) / binHz) - fk0); if (kHi - kLo < 32) return;
    std::vector<int> heard; for (int g = 0; g < nSeg; ++g) if (fineCnt[(size_t) g] >= 4 && ! fineSeg[(size_t) g].empty()) heard.push_back (g); if (heard.empty()) return;
    // silence does not count: a stretch must be within 50 dB of the loudest
    { std::vector<double> lv; double top = -300; for (int g : heard) { double e = 0; for (int k = kLo; k < kHi; ++k) e += fineSeg[(size_t) g][(size_t) k]; lv.push_back (10 * std::log10 (e / fineCnt[(size_t) g] + 1e-20)); top = std::max (top, lv.back()); } std::vector<int> keep; for (size_t i = 0; i < heard.size(); ++i) if (lv[i] > top - 50) keep.push_back (heard[i]); heard.swap (keep); }
    if (heard.empty()) return;
    std::vector<float> tmp;
    // What a peak is measured against: not the valleys around it (every overtone of every held note stands 10 dB above
    // those) but the other peaks a third of an octave either side: the middle one of their stronger half. A whistle, or
    // an overtone lifted by a resonance, must stand above its fellow peaks.
    auto shapeAt = [&] (const std::vector<float>& db, int k)
    {
        const int absK = fk0 + k, a = std::max (6, (int) (absK / 1.26) - fk0), z = std::min (fkn - 6, (int) (absK * 1.26) - fk0 + 1); tmp.clear();
        for (int j = a; j < z; ++j) { if (std::abs (j - k) <= 10) continue; const float v = db[(size_t) j]; if (v > db[(size_t) (j - 1)] && v >= db[(size_t) (j + 1)] && v > db[(size_t) (j - 3)] && v > db[(size_t) (j + 3)] && v > db[(size_t) (j - 6)] && v > db[(size_t) (j + 6)]) tmp.push_back (v); }
        if (tmp.size() < 6) { tmp.clear(); for (int j = a; j < z; j += 8) if (std::abs (j - k) > 10) tmp.push_back (db[(size_t) j]); return detail::medianOf (tmp); }
        std::sort (tmp.begin(), tmp.end(), std::greater<float>()); return tmp[tmp.size() / 4];
    };
    auto toDb = [&] (const std::vector<int>& segs, std::vector<float>& db) { std::vector<double> acc ((size_t) fkn, 0.0); int c = 0; for (int g : segs) { const float* a = fineSeg[(size_t) g].data(); for (int k = 0; k < fkn; ++k) acc[(size_t) k] += a[k]; c += fineCnt[(size_t) g]; } db.resize ((size_t) fkn); for (int k = 0; k < fkn; ++k) db[(size_t) k] = (float) (10.0 * std::log10 (acc[(size_t) k] / std::max (1, c) + 1e-20)); };
    // candidates: from the whole, and from every 16 s of it
    std::vector<std::pair<float, int>> cand; std::vector<float> db;
    auto collect = [&] (const std::vector<int>& segs, float penalty)
    {
        toDb (segs, db);
        for (int k = kLo; k < kHi; ++k)
        {
            bool peak = true; for (int d = -6; d <= 6 && peak; ++d) if (d != 0 && db[(size_t) (k + d)] > db[(size_t) k]) peak = false; if (! peak) continue;
            const float g = db[(size_t) k] - shapeAt (db, k) - penalty; if (g >= 4.0f) cand.push_back ({ g, k });
        }
    };
    collect (heard, 0.0f);
    if (heard.size() > 8) for (size_t i = 0; i + 4 <= heard.size(); i += 2) collect (std::vector<int> (heard.begin() + (long) i, heard.begin() + (long) i + 4), 1.0f);
    std::sort (cand.begin(), cand.end(), [] (const auto& a, const auto& c) { return a.first > c.first; });
    // overtones lifted by one resonance (within 4 % of each other) are one find
    std::vector<std::pair<float, int>> uniq; for (auto& c : cand) { bool dup = false; for (auto& u : uniq) if (std::abs (u.second - c.second) <= 8 || std::abs (std::log2 ((double) (fk0 + u.second) / (fk0 + c.second))) < 0.04) dup = true; if (! dup) uniq.push_back (c); if (uniq.size() >= 40) break; }
    // per stretch: how far each candidate stands out, and where exactly its top is
    std::vector<std::vector<float>> segDb (heard.size()); for (size_t i = 0; i < heard.size(); ++i) toDb ({ heard[i] }, segDb[i]);
    std::vector<Exhibit> found;
    for (auto& c : uniq)
    {
        const int k = c.second; const float need = std::max (3.0f, c.first * 0.5f); Exhibit e; e.high = true; std::vector<int> on; double pm = 0, pq = 0, fm = 0, fq = 0; int start = -1, last = -1;
        auto close = [&] { if (start >= 0) { e.sections.push_back ({ (float) (start * kSegSeconds), (float) ((last + 1) * kSegSeconds) }); e.seconds += (float) ((last - start + 1) * kSegSeconds); } start = -1; };
        for (size_t i = 0; i < heard.size(); ++i)
        {
            const auto& d = segDb[i]; int mk = k; for (int j = k - 3; j <= k + 3; ++j) if (d[(size_t) j] > d[(size_t) mk]) mk = j;
            const float pr = d[(size_t) mk] - shapeAt (d, mk); if (pr < need) continue;
            const float u = d[(size_t) (mk - 1)], v = d[(size_t) mk], w2 = d[(size_t) (mk + 1)], den = u - 2 * v + w2, off = den < -0.01f ? std::clamp (0.5f * (u - w2) / den, -0.5f, 0.5f) : 0.0f;
            const double hz = (fk0 + mk + off) * binHz; on.push_back ((int) i); pm += pr; pq += (double) pr * pr; fm += hz; fq += hz * hz;
            if (start >= 0 && heard[i] - last > 2) close(); if (start < 0) start = heard[i]; last = heard[i];      // a gap of one stretch (4 s) does not end a part
        }
        close(); const int n = (int) on.size(); if (n < 2) continue;      // 8 s at least
        e.freq = fm / n; e.prominenceDb = (float) (pm / n); e.levelSpread = (float) std::sqrt (std::max (0.0, pq / n - (pm / n) * (pm / n)));
        e.jitterCents = (float) (1200.0 * std::log2 (1.0 + std::sqrt (std::max (0.0, fq / n - (fm / n) * (fm / n))) / e.freq)); e.hitShare = e.presence = (float) n / heard.size();
        // its width, on the average of the stretches where it is there
        { std::vector<int> segs; for (int i : on) segs.push_back (heard[(size_t) i]); toDb (segs, db); int mk = k; for (int j = k - 3; j <= k + 3; ++j) if (db[(size_t) j] > db[(size_t) mk]) mk = j; int l = mk, r = mk; while (l > 1 && mk - l < 400 && db[(size_t) (l - 1)] > db[(size_t) mk] - 3.0f) --l; while (r < fkn - 2 && r - mk < 400 && db[(size_t) (r + 1)] > db[(size_t) mk] - 3.0f) ++r;
          // an overtone of a held note has fellows at equal steps above and below it; a whistle or a ring has not
          const int reach = std::min ({ (int) (0.08 * (fk0 + mk)), mk - 8, fkn - 8 - mk });
          for (int d = 12; d < reach; ++d)
          {
              const float up = db[(size_t) (mk + d)]; if (up < db[(size_t) mk] - 8.0f || up < db[(size_t) (mk + d - 1)] || up < db[(size_t) (mk + d + 1)] || up < db[(size_t) (mk + d - 4)] + 3.0f || up < db[(size_t) (mk + d + 4)] + 3.0f) continue;
              float dn = -300; for (int j = -2; j <= 2; ++j) dn = std::max (dn, db[(size_t) (mk - d + j)]);
              if (dn >= up - 6.0f && dn >= db[(size_t) (mk - d - 5)] + 3.0f && dn >= db[(size_t) (mk - d + 5)] + 3.0f) { ++e.comb; d += 6; }
          }
          const double wHz = std::max (binHz * 1.44, (r - l + 1) * binHz); e.q = (float) (e.freq / wHz); e.widthCents = (float) (1200.0 * std::log2 ((e.freq + wHz / 2) / (e.freq - wHz / 2))); }
        if (e.q < st.minQ) continue;
        { const double semis = 12.0 * std::log2 (e.freq / 440.0); e.gridCents = (float) (std::abs (semis - std::round (semis)) * 100.0); }
        e.cutDb = std::clamp (e.prominenceDb * 0.8f, 3.0f, 12.0f); found.push_back (std::move (e));
    }
    // is it alone up there, or one of a row of similar peaks (the overtones of a held note)?
    for (auto& e : found) for (auto& o : found) if (&o != &e && std::abs (std::log2 (o.freq / e.freq)) < 1.0 / 3.0 && o.prominenceDb >= e.prominenceDb * 0.6f && o.presence >= e.presence * 0.5f) ++e.crowd;
    // does it pulse with the hits (a ring in a hat or cymbal) or sit there steadily? Frame by frame, its level against its surroundings.
    for (auto& e : found)
    {
        const int b = (int) std::lround (hzToBin (e.freq)); if (b < seam + 20 || b >= kBins - 20) continue; double m = 0, q = 0; int n = 0;
        for (int f = 0; f < frames; ++f)
        {
            if (have[(size_t) f] != 3) continue; const double t = f / fps; bool in = false; for (auto& sc : e.sections) if (t >= sc.from && t < sc.to) { in = true; break; } if (! in) continue;
            const uint8_t* row = &grid[(size_t) f * kBins]; const int v = std::max ({ row[b - 1], row[b], row[b + 1] }); int sum = 0; for (int k = 6; k <= 16; ++k) sum += row[b - k] + row[b + k];
            const double d = 0.5 * (v - sum / 22.0); m += d; q += d * d; ++n;
        }
        if (n > 8) e.pulse = (float) std::sqrt (std::max (0.0, q / n - (m / n) * (m / n)));
    }
    for (auto& e : found) { e.confidence = (float) confidenceOf (e, st.w, st.expectHits); e.kind = e.confidence < 0.5f ? 2 : 0; e.reason = describe (e); out.push_back (std::move (e)); }
}
}
