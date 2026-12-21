// QnBench: how much CPU and memory QUENCH takes. Build in Release. Each line is one setting, run on 20 s of a made-up drum loop.
//   "% of a core" is the time to process a second of sound, as a share of that second, on this machine.
//   "allocations" counts calls to operator new on the audio thread while processing (it should be 0).
#include "Common.h"
#include <chrono>
#if defined (__linux__)
 #include <malloc.h>
#endif
static std::atomic<long> gAllocs { 0 }; static thread_local bool gCounting = false;
void* operator new (std::size_t n) { if (gCounting) ++gAllocs; if (void* p = std::malloc (n ? n : 1)) return p; throw std::bad_alloc(); }
void* operator new[] (std::size_t n) { if (gCounting) ++gAllocs; if (void* p = std::malloc (n ? n : 1)) return p; throw std::bad_alloc(); }
void operator delete (void* p) noexcept { std::free (p); } void operator delete (void* p, std::size_t) noexcept { std::free (p); }
void operator delete[] (void* p) noexcept { std::free (p); } void operator delete[] (void* p, std::size_t) noexcept { std::free (p); }
static long heapNow()
{
   #if defined (__linux__)
    const auto m = mallinfo2(); return (long) (m.uordblks + m.hblkhd);
   #else
    return 0;
   #endif
}
template <typename Proc, typename Setup> static void run (const char* name, int block, double secs, Setup&& setup)
{
    const double sr = 48000; const auto drums = sig::drums (sr, 16);
    const long before = heapNow(); auto p = std::make_unique<Proc>(); p->setRateAndBufferSizeDetails (sr, block); p->prepareToPlay (sr, block); setup (*p);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (150); const long heap = heapNow() - before;
    juce::MidiBuffer m; juce::AudioBuffer<float> b (p->getTotalNumInputChannels() > 2 ? 4 : 2, block); int pos = 0;
    auto pass = [&] (double s) { for (int n = (int) (s * sr / block); n > 0; --n) { b.clear(); for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, drums, c, pos % (drums.getNumSamples() - block), block); pos += block; p->processBlock (b, m); } };
    pass (2.0); double best = 1e9; gAllocs = 0;
    for (int rep = 0; rep < 3; ++rep) { gCounting = true; const auto t0 = std::chrono::steady_clock::now(); pass (secs); const double t = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count(); gCounting = false; best = std::min (best, t / secs); }
    std::printf ("%-34s block %4d   %5.2f %% of a core   %ld allocations   %.2f MB held\n", name, block, best * 100.0, gAllocs.load(), (double) heap / 1048576.0);
}
int main()
{
    juce::ScopedJuceInitialiser_GUI gui; using P = QuenchProcessor;
    run<P> ("default (LEVEL, clean)", 512, 20, [] (P&) {});
    run<P> ("default, small blocks", 32, 20, [] (P&) {});
    run<P> ("PUNCH, warm", 512, 20, [] (P& p) { p.pickJob (qn::Punch); p.setParam ("character", 1); p.setParam ("amount", 80); });
    run<P> ("TAME, grit, look-ahead", 512, 20, [] (P& p) { p.pickJob (qn::Tame); p.setParam ("character", 2); p.setParam ("amount", 100); });
    run<P> ("grit, unlinked, safe", 512, 20, [] (P& p) { p.setParam ("character", 2); p.setParam ("amount", 100); p.setParam ("link", 0); p.setParam ("safe", 1); });
    run<P> ("grit, QUALITY 4x", 512, 20, [] (P& p) { p.setParam ("character", 2); p.setParam ("amount", 100); p.setParam ("quality", 2); });
    run<P> ("grit, QUALITY 8x", 512, 20, [] (P& p) { p.setParam ("character", 2); p.setParam ("amount", 100); p.setParam ("quality", 3); });
    run<P> ("BEAT 1/4 (no host tempo here)", 512, 20, [] (P& p) { p.setParam ("beat", 3); });
    return 0;
}
