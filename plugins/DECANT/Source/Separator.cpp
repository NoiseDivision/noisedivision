#include "Separator.h"
#include "model.hpp"
#include <algorithm>
#include <cstdio>
#include <cstdint>
#include <cmath>
#include <thread>

namespace dc
{
struct Separator::Model
{
    int kind = 0;
    std::vector<std::unique_ptr<demucscpp::demucs_model>> m;      // one, or four specialists (fine-tuned: drums, bass, other, vocals)
};

namespace
{
const char* kFtStems[4] = { "drums", "bass", "other", "vocals" };
// "..._ft_vocals-..." -> which stem, and the path with another stem's name in its place
int ftStem (const std::string& path, size_t& at)
{
    const auto slash = path.find_last_of ("/\\"); const size_t from = slash == std::string::npos ? 0 : slash + 1;
    for (int k = 0; k < 4; ++k) { const std::string key = std::string ("_ft_") + kFtStems[k]; const auto p = path.find (key, from); if (p != std::string::npos) { at = p + 4; return k; } }
    return -1;
}
std::string ftSibling (const std::string& path, size_t at, int from, int to)
{ std::string s = path; s.replace (at, std::string (kFtStems[from]).size(), kFtStems[to]); return s; }
}

ModelInfo modelInfo (const std::string& path)
{
    ModelInfo i; FILE* f = std::fopen (path.c_str(), "rb");
    if (f == nullptr) { i.detail = "the file can't be opened"; return i; }
    uint32_t magic = 0; const size_t got = std::fread (&magic, sizeof (magic), 1, f); std::fclose (f);
    if (got != 1 || (magic != 0x646d6334 && magic != 0x646d6336)) { i.detail = "not a model file DECANT can read"; return i; }
    size_t at = 0; const int ft = ftStem (path, at);
    if (magic == 0x646d6336) { i.detail = "6-source models aren't used by DECANT. Choose the 4-source or fine-tuned model."; return i; }
    if (ft >= 0)
    {   bool all = true; for (int k = 0; k < 4; ++k) { FILE* g = std::fopen (ftSibling (path, at, ft, k).c_str(), "rb"); if (g) std::fclose (g); else all = false; }
        if (! all) { i.detail = "fine-tuned needs all four files (_ft_drums, _ft_bass, _ft_other, _ft_vocals) in one folder"; return i; }
        i.ok = true; i.kind = 2; i.name = "FINE-TUNED"; i.detail = "Best quality: a specialist for each stem. About 4x slower."; }
    else { i.ok = true; i.kind = 0; i.name = "4-SOURCE"; i.detail = "Balanced speed and quality. The usual choice."; }
    return i;
}

Separator::Separator() = default;
Separator::~Separator() = default;

bool Separator::load (const std::string& path, std::string& err)
{
    const auto info = modelInfo (path);
    if (! info.ok) { err = info.detail; return false; }
    auto fresh = std::make_unique<Model>(); fresh->kind = info.kind;
    std::vector<std::string> files { path };
    if (info.kind == 2) { size_t at = 0; const int ft = ftStem (path, at); files.clear(); for (int k = 0; k < 4; ++k) files.push_back (ftSibling (path, at, ft, k)); }
    for (const auto& file : files)
    {   auto m = std::make_unique<demucscpp::demucs_model>(); bool ok = false;
        try { ok = demucscpp::load_demucs_model (file, m.get()); }
        catch (const std::exception& e) { err = e.what(); return false; }
        catch (...) { err = "the file could not be read"; return false; }
        if (! ok) { err = "not a model file DECANT can read"; return false; }
        fresh->m.push_back (std::move (m)); }
    model = std::move (fresh); modelPath = path; return true;
}

namespace
{
struct Cancelled {};
constexpr double kModelRate = 44100.0;

double bessel0 (double x) { double s = 1, t = 1; for (int k = 1; k < 30; ++k) { t *= (x / (2 * k)) * (x / (2 * k)); s += t; } return s; }
}

std::vector<float> resampleStereo (const float* x, long n, double from, double to, long* framesOut)
{
    const double ratio = to / from; const long m = (long) std::floor ((double) n * ratio);
    if (framesOut) *framesOut = m;
    std::vector<float> y ((size_t) (2 * std::max (0L, m)));
    if (std::abs (ratio - 1.0) < 1e-12) { std::copy (x, x + 2 * m, y.begin()); return y; }
    const int half = 32; const double cut = std::min (1.0, ratio) * 0.97, beta = 8.0, i0b = bessel0 (beta), pi = 3.14159265358979323846;
    // a table of the windowed sinc at 512 steps per sample
    const int steps = 512; std::vector<float> tab ((size_t) (half * steps + 2));
    for (int i = 0; i <= half * steps + 1; ++i)
    {   const double t = (double) i / steps; const double w = t >= half ? 0.0 : bessel0 (beta * std::sqrt (1 - (t / half) * (t / half))) / i0b;
        tab[(size_t) i] = (float) (t == 0 ? cut : cut * std::sin (pi * cut * t) / (pi * cut * t) * w); }
    auto kern = [&] (double t) { t = std::abs (t); if (t >= half) return 0.0; const double p = t * steps; const int i = (int) p; const double f = p - i; return (double) tab[(size_t) i] + f * (tab[(size_t) i + 1] - tab[(size_t) i]); };
    for (long j = 0; j < m; ++j)
    {
        const double c = (double) j / ratio; const long base = (long) std::floor (c);
        double l = 0, r = 0;
        for (long i = base - half + 1; i <= base + half; ++i)
        {   if (i < 0 || i >= n) continue; const double k = kern (c - (double) i); l += k * x[2 * i]; r += k * x[2 * i + 1]; }
        y[(size_t) (2 * j)] = (float) l; y[(size_t) (2 * j + 1)] = (float) r;
    }
    return y;
}

bool Separator::run (const float* mix, long n, double sr, std::array<std::vector<float>, 4>& out,
                     const std::function<void (float)>& progress, const std::atomic<bool>& cancel, int threads, std::string& err)
{
    if (! model) { err = "no model loaded"; return false; }
    if (n <= 0) { err = "nothing to separate"; return false; }
    long m = n; std::vector<float> at44 = resampleStereo (mix, n, sr, kModelRate, &m);
    if (cancel.load()) { err = "stopped"; return false; }

    // pieces: at least 20 s each, overlapping by 3 s, crossfaded where they meet
    const long minPiece = (long) (20 * kModelRate), overlap = (long) (3 * kModelRate);
    const int T = (int) std::clamp ((long) threads, 1L, std::max (1L, m / minPiece));
    const long core = (m + T - 1) / T;
    std::vector<std::array<std::vector<float>, 4>> part ((size_t) T);
    std::vector<std::atomic<float>> prog ((size_t) T); for (auto& p : prog) p.store (0.0f);
    std::vector<std::string> errs ((size_t) T);
    auto report = [&] { float s = 0; for (auto& p : prog) s += p.load(); if (progress) progress (0.02f + 0.96f * s / (float) T); };
    auto work = [&] (int t)
    {
        const long a = std::max (0L, t * core - overlap), b = std::min (m, (t + 1) * core + overlap), len = b - a;
        try
        {
            Eigen::MatrixXf in (2, len);
            for (long i = 0; i < len; ++i) { in (0, i) = at44[(size_t) (2 * (a + i))]; in (1, i) = at44[(size_t) (2 * (a + i) + 1)]; }
            const int M = (int) model->m.size();
            for (int mi = 0; mi < M; ++mi)
            {
                auto cb = [&] (float f, const std::string&) { if (cancel.load()) throw Cancelled {}; prog[(size_t) t].store (std::clamp ((mi + f) / (float) M, 0.0f, 1.0f)); report(); };
                const Eigen::Tensor3dXf res = demucscpp::demucs_inference (*model->m[(size_t) mi], in, cb);
                for (int k = 0; k < 4; ++k)
                {   if (M == 4 && k != mi) continue;                       // fine-tuned: each stem from its own specialist
                    auto& v = part[(size_t) t][(size_t) k]; v.assign ((size_t) (2 * len), 0.0f);
                    for (long i = 0; i < len; ++i) for (int c = 0; c < 2; ++c)
                        v[(size_t) (2 * i + c)] = res (k, c, i); }
            }
        }
        catch (const Cancelled&) { errs[(size_t) t] = "stopped"; }
        catch (const std::exception& e) { errs[(size_t) t] = e.what(); }
        catch (...) { errs[(size_t) t] = "the separation failed"; }
    };
    // always on fresh threads of normal priority (the caller may be a low-priority background thread)
    { std::vector<std::thread> pool; for (int t = 0; t < T; ++t) pool.emplace_back (work, t); for (auto& th : pool) th.join(); }
    for (auto& e : errs) if (! e.empty()) { err = e; return false; }

    // join the pieces at 44.1 kHz
    std::array<std::vector<float>, 4> whole;
    for (int k = 0; k < 4; ++k)
    {   auto& w = whole[(size_t) k]; w.assign ((size_t) (2 * m), 0.0f);
        for (int t = 0; t < T; ++t)
        {   const long a = std::max (0L, t * core - overlap), b = std::min (m, (t + 1) * core + overlap);
            const long fadeInEnd = t > 0 ? std::min (b, t * core + overlap) : a, fadeOutStart = t < T - 1 ? std::max (a, (t + 1) * core - overlap) : b;
            const auto& v = part[(size_t) t][(size_t) k];
            for (long i = a; i < b; ++i)
            {   double g = 1;
                if (i < fadeInEnd) g = (double) (i - a) / (double) std::max (1L, fadeInEnd - a);
                if (i >= fadeOutStart) g = std::min (g, (double) (b - i) / (double) std::max (1L, b - fadeOutStart));
                for (int c = 0; c < 2; ++c) w[(size_t) (2 * i + c)] += (float) (g * v[(size_t) (2 * (i - a) + c)]); } } }
    part.clear();
    for (int k = 0; k < 4; ++k)
    {   long back = n; out[(size_t) k] = resampleStereo (whole[(size_t) k].data(), m, kModelRate, sr, &back);
        out[(size_t) k].resize ((size_t) (2 * n), 0.0f); }
    if (progress) progress (1.0f);
    return true;
}
}
