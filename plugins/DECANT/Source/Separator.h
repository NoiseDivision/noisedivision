#pragma once
// Splits a song into drums, bass, other and vocals with a hybrid transformer model the user points DECANT at, run
// on this computer (nothing is uploaded). The model runs at 44.1 kHz; songs at other rates are resampled for it and
// the stems resampled back. Long songs are split into overlapping pieces that run on several cores at once.
#include <array>
#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace dc
{
class Separator
{
public:
    Separator();
    ~Separator();
    // A model file (.bin). False, with a reason in `err`, if it is not one this build can read.
    bool load (const std::string& path, std::string& err);
    bool loaded() const { return model != nullptr; }
    const std::string& path() const { return modelPath; }

    // mix: interleaved stereo, n frames at `sr`. Fills out[k] (interleaved stereo, n frames at `sr`) for drums, bass,
    // other, vocals. progress gets 0..1 now and then from worker threads. False if cancelled or failed (`err` says).
    bool run (const float* mix, long n, double sr, std::array<std::vector<float>, 4>& out,
              const std::function<void (float)>& progress, const std::atomic<bool>& cancel, int threads, std::string& err);

private:
    struct Model;
    std::unique_ptr<Model> model;
    std::string modelPath;
};

// What a model file is, without loading it: its kind and how DECANT names it.
struct ModelInfo { bool ok = false; int kind = -1; std::string name, detail; };   // kind 0: 4-source, 2: fine-tuned
ModelInfo modelInfo (const std::string& path);

// Windowed-sinc resampling of interleaved stereo (any ratio). Returns the new frames.
std::vector<float> resampleStereo (const float* x, long n, double from, double to, long* framesOut);
}
