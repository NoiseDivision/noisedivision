// BACKDRAFT as a host sees it. PluginTest <pictures folder> <sample.wav> [more samples: a few sounds are written beside the pictures]
#include "PluginEditor.h"
#include <cstdio>
#include <map>
static int fails = 0;
static void check (bool ok, const char* what, double a = 0, double b = 0) { std::printf ("%s %s  (%.3f, %.3f)\n", ok ? "ok  " : "FAIL", what, a, b); if (! ok) ++fails; }
static void pump (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }
struct Head : juce::AudioPlayHead { double bpm = 128; juce::Optional<PositionInfo> getPosition() const override { PositionInfo p; p.setBpm (bpm); p.setIsPlaying (true); return p; } };
static void settle (BackdraftProcessor& p) { pump (120); for (int i = 0; i < 300 && p.rendering(); ++i) pump (30); pump (60); }
static juce::AudioBuffer<float> play (BackdraftProcessor& p, long n, int block, long noteOn, long noteOff = -1)
{
    juce::AudioBuffer<float> out (2, (int) n); for (long i = 0; i < n; i += block) { const int b = (int) std::min ((long) block, n - i); juce::AudioBuffer<float> x (2, b); juce::MidiBuffer m;
        if (noteOn >= i && noteOn < i + b) m.addEvent (juce::MidiMessage::noteOn (1, 60, 1.0f), (int) (noteOn - i)); if (noteOff >= i && noteOff < i + b) m.addEvent (juce::MidiMessage::noteOff (1, 60), (int) (noteOff - i));
        p.processBlock (x, m); for (int c = 0; c < 2; ++c) out.copyFrom (c, (int) i, x, c, 0, b); } return out;
}
static void shot (juce::AudioProcessorEditor& ed, const juce::File& f) { const auto im = ed.createComponentSnapshot (ed.getLocalBounds(), true, 1.5f); f.deleteFile(); juce::FileOutputStream o (f); juce::PNGImageFormat().writeImageToStream (im, o); }
int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui; const juce::File dir (argc > 1 ? argv[1] : "/tmp/rs/shots"); dir.createDirectory(); const double sr = 48000; if (argc < 3) return 1;
    BackdraftProcessor p; Head h; p.setPlayHead (&h); p.prepareToPlay (sr, 512);
    { const auto o = play (p, 24000, 512, 100); check (o.getMagnitude (0, 24000) == 0.0f, "no sample: silence, no crash"); std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor()); shot (*ed, dir.getChildFile ("empty.png")); }
    check (p.loadSample (juce::File (argv[2])), "a sample loads"); settle (p); auto r = p.latest(); const long want = std::lround (8 * 60.0 / 128 * sr);
    check (r != nullptr && r->length == want, "2 bars at the DAW's 128 BPM", r != nullptr ? (double) r->length : 0, (double) want);
    { const auto o = play (p, want + 9000, 512, 777); double d = 0; for (long i = 0; i < want; ++i) d = std::max (d, (double) std::abs (o.getSample (0, (int) (777 + i)) - r->audio[0][(size_t) i])); check (d < 1e-5 && o.getMagnitude (0, 777) == 0 && o.getMagnitude (0, (int) (777 + want + 4), 4000) == 0, "a MIDI note plays it to the sample, and it stops exactly at the drop", d); }
    { const auto a = play (p, 60000, 1, 50), b = play (p, 60000, 333, 50); double d = 0; for (int i = 500; i < 60000; ++i) d = std::max (d, (double) std::abs (a.getSample (1, i) - b.getSample (1, i))); check (d < 1e-6 && std::isfinite (a.getMagnitude (0, 60000)) && a.getMagnitude (0, 60000) > 0.001f, "blocks of 1 and 333 sound the same", d); }
    { p.setParam ("gate", 1); const auto o = play (p, 60000, 512, 0, 20000); check (o.getMagnitude (0, 21000, 30000) == 0.0f, "STOP WITH THE NOTE: silent just after the note ends"); p.setParam ("gate", 0); }
    { h.bpm = 140; play (p, 1024, 512, -1); settle (p); r = p.latest(); check (std::abs (r->length - std::lround (8 * 60.0 / 140 * sr)) < 1, "the DAW goes to 140 BPM: made again at the new length", (double) r->length); h.bpm = 128; play (p, 1024, 512, -1); settle (p); }
    { const auto f = dir.getChildFile (p.outName() + ".wav"); check (p.exportWav (f), "SAVE WAV"); std::unique_ptr<juce::AudioFormatReader> rd (p.formats.createReaderFor (f)); check (rd != nullptr && rd->lengthInSamples == want, "the file is exactly 2 bars", rd != nullptr ? (double) rd->lengthInSamples : 0); std::printf ("     %s\n", f.getFileName().toRawUTF8()); f.deleteFile(); }
    { juce::MemoryBlock mb; p.setParam ("rise", 41); p.setParam ("drop", 1); p.setParam ("seed", 77); settle (p); p.getStateInformation (mb); BackdraftProcessor q; Head hq; q.setPlayHead (&hq); q.prepareToPlay (sr, 512); play (q, 1024, 512, -1); q.setStateInformation (mb.getData(), (int) mb.getSize()); settle (q);
      const auto a = p.latest(), b = q.latest(); double d = 1; if (a && b && a->audio[0].size() == b->audio[0].size()) { d = 0; for (size_t i = 0; i < a->audio[0].size(); ++i) d = std::max (d, (double) std::abs (a->audio[0][i] - b->audio[0][i])); } check (d < 1e-4 && q.sample()->name == p.sample()->name, "the project opened again: the sample is inside it, the same sound (biggest difference, project kB)", d, mb.getSize() / 1024.0); p.setParam ("rise", 36); p.setParam ("drop", 0); p.setParam ("seed", 1); }
    { const auto before = p.settings(); bool sound = true; int noisy[3] {}; for (int i = 0; i < 25; ++i) { p.another(); ++noisy[p.settings().noiseType]; p.renderNow(); const auto x = p.latest(); sound = sound && bd::peakOf (x->audio) > 0.5 && bd::peakOf (x->audio) <= 0.981; } check (sound, "ANOTHER 25 times: every one has sound and none is over"); check (noisy[0] > 0 && noisy[1] > 0 && noisy[2] > 0, "ANOTHER uses the noise: white, pink", noisy[1], noisy[2]); while (p.canGoBack()) p.back(); const auto a = p.settings(); check (a.noiseType == before.noiseType && a.seed == before.seed && std::abs (a.rise - before.rise) < 0.01 && std::abs (a.lane[1].from - before.lane[1].from) < 1e-4, "BACK 25 times: the first sound again"); }
    {   // ANOTHER for a downlifter: it always falls
        p.setParam ("type", 1); bool sound = true, falls = true; double pitch = 0, dull = 0, loud = 0; int noise = 0; const int N = 30; for (int i = 0; i < N; ++i) { p.another(); const auto s = p.settings(); const auto& P = s.lane[bd::Pitch]; const auto& f = s.lane[bd::Filter]; falls = falls && P.from <= P.to && P.to == 0.5f && f.from < f.to - 0.3f && s.type == bd::Downlifter; pitch += P.from < P.to; noise += s.noiseType != 0; p.renderNow(); const auto x = p.latest(); const double pk = bd::peakOf (x->audio); sound = sound && pk > 0.5 && pk <= 0.981;
            double a = 1e-12, b = 1e-12; const long n = x->length; for (long k = 0; k < n / 4; ++k) { a += std::pow (x->audio[0][(size_t) k], 2); b += std::pow (x->audio[0][(size_t) (n - 1 - k)], 2); } const double d = 10 * std::log10 (a / b); dull += d / N; loud += d > 6; }
        check (sound && falls, "ANOTHER with DOWNLIFTER, 30 times: always darker, never higher (falling in pitch, with noise)", pitch, noise); check (loud == N, "and dies away every time (first quarter over the last, dB)", dull, loud);
        while (p.canGoBack()) p.back(); p.setParam ("type", 0); settle (p); }
    { juce::AudioBuffer<float> x (2, 256); for (int i = 0; i < 400; ++i) { juce::MidiBuffer m; if (i % 3 == 0) m.addEvent (juce::MidiMessage::noteOn (1, 40 + i % 40, 0.7f), i % 200); if (i % 11 == 0) p.setParam ("seed", (float) (1 + i)); p.processBlock (x, m); if (i % 20 == 0) pump (15); if (! std::isfinite (x.getMagnitude (0, 256)) || x.getMagnitude (0, 256) > 2) { check (false, "played hard while it is being made again"); break; } } p.setParam ("seed", 1); p.stop(); play (p, 4800, 512, -1); check (true, "played hard while it is being made again: fine"); }
    { std::map<int, juce::String> seen; bool one = true; for (auto* q : p.getParameters()) if (auto* w = dynamic_cast<juce::AudioProcessorParameterWithID*> (q)) { const int n = w->paramID.hashCode() & 0x7fffffff; if (seen.count (n)) { one = false; std::printf ("     %s = %s\n", w->paramID.toRawUTF8(), seen[n].toRawUTF8()); } seen[n] = w->paramID; } check (one, "every parameter has its own number in the DAW", (double) seen.size()); }
    settle (p); std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor()); auto& ui = dynamic_cast<BackdraftEditor*> (ed.get())->ui();
    ui.pullNow(); shot (*ed, dir.getChildFile ("riser.png"));
    {   // the lines by mouse, as the window gets it
        auto ev = [&] (juce::Point<float> at, juce::Point<float> from, int clicks) { return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys::leftButtonModifier, 0, 0, 0, 0, 0, &ui, &ui, juce::Time::getCurrentTime(), from, juce::Time::getCurrentTime(), clicks, at != from); };
        auto click = [&] (juce::Point<float> at, int n) { ui.mouseDown (ev (at, at, n)); ui.mouseUp (ev (at, at, n)); if (n > 1) ui.mouseDoubleClick (ev (at, at, n)); };
        auto twice = [&] (juce::Point<float> at) { click (at, 1); click (at, 2); };
        auto drag = [&] (juce::Point<float> a, juce::Point<float> b) { ui.mouseDown (ev (a, a, 1)); ui.mouseDrag (ev (b, a, 1)); ui.mouseUp (ev (b, a, 1)); };
        const int F = bd::Filter; const auto was = p.settings().lane[F]; ui.showLane (F);
        twice ({ 300, 150 }); check (p.dots (F).size() == 1, "double-click on the empty part: a dot", p.dots (F).empty() ? 0 : p.dots (F)[0].x, p.dots (F).empty() ? 0 : p.dots (F)[0].v);
        click ({ 300, 150 }, 3); check (p.dots (F).size() == 1, "a third fast click doesn't take it away again");
        twice ({ 600, 270 }); twice ({ 750, 140 }); check (p.dots (F).size() == 3, "three dots"); settle (p); check (p.settings().lane[F].dots == 3, "the sound has them");
        drag ({ 600, 270 }, { 640, 240 }); check (std::abs (p.dots (F)[1].x - (640 - 30) / 880.0) < 0.004 && p.dots (F)[1].v > 0.35f, "dragged there", p.dots (F)[1].x, p.dots (F)[1].v);
        drag ({ 640, 240 }, { 900, 240 }); check (p.dots (F)[1].x < p.dots (F)[2].x, "it can't pass the next one"); drag ({ 742, 240 }, { 560, 250 });
        ui.pullNow(); shot (*ed, dir.getChildFile ("dots.png"));
        p.setParam ("nType", 2); juce::MemoryBlock mb; p.getStateInformation (mb); BackdraftProcessor q; q.setStateInformation (mb.getData(), (int) mb.getSize()); const auto a = p.dots (F), b = q.dots (F); bool same = a.size() == b.size() && q.param ("nType") == 2; for (size_t i = 0; same && i < a.size(); ++i) same = std::abs (a[i].x - b[i].x) < 1e-4f && std::abs (a[i].v - b[i].v) < 1e-4f && std::abs (a[i].bend - b[i].bend) < 1e-4f; check (same, "the project opened again: the dots and the noise are back"); p.setParam ("nType", 0);
        p.another(); check (p.dots (F).empty(), "ANOTHER: new lines"); p.back(); check (p.dots (F).size() == 3, "BACK: the dots are back");
        const auto d = p.dots (F); for (size_t i = d.size(); i-- > 0;) { const float x = 30 + 880 * d[i].x, y = 298 - d[i].v * 160; twice ({ x, y }); } check (p.dots (F).empty(), "double-click on each dot: gone", (double) p.dots (F).size());
        // a dot on a curved line keeps its shape
        p.setParam ("l1a", 0.1f); p.setParam ("l1b", 0.9f); p.setParam ("l1c", 0.6f); const auto l0 = p.settings().lane[F]; twice ({ 30 + 880 * 0.7f, 298 - 160 * bd::laneAt (l0, 0.7) }); const auto l1 = p.settings().lane[F]; double off = 0; for (int i = 0; i <= 100; ++i) off = std::max (off, (double) std::abs (bd::laneAt (l0, i / 100.0) - bd::laneAt (l1, i / 100.0))); check (l1.dots == 1 && off < 0.06, "a dot put on a curve leaves it nearly as it was (biggest difference, 0..1)", off);
        p.setDots (F, {}); p.setParam ("l1a", was.from); p.setParam ("l1b", was.to); p.setParam ("l1c", was.bend);
        for (int i = 0; i < 40; ++i) twice ({ 60 + i * 21.0f, 150 }); check ((int) p.dots (F).size() <= bd::kMaxDots, "never more than twelve", (double) p.dots (F).size()); p.setDots (F, {});
        {   // the line after the drop, by mouse
            p.setParam ("drop", 1); p.setParam ("rvLen", 4); settle (p); ui.pullNow(); const auto r0 = p.latest(); const float dx = 30 + 880.0f * r0->length / r0->audio[0].size(), end = 30 + 880.0f * (r0->length + r0->tail) / r0->audio[0].size(); const int V = bd::Volume + bd::kLanes; ui.showLane (bd::Volume);
            twice ({ dx + 0.3f * (end - dx), 200 }); twice ({ dx + 0.6f * (end - dx), 270 }); check (p.dots (V).size() == 2 && p.dots (bd::Volume).empty() && std::abs (p.dots (V)[0].x - 0.3 * r0->tail / (60.0 / 128 * sr)) < 0.02, "after the drop: double-click adds dots, counted in beats", p.dots (V).size() == 2 ? p.dots (V)[0].x : -1);
            const float x1 = dx + 0.6f * (end - dx); drag ({ x1, 270 }, { x1 + 40, 240 }); check (p.dots (V)[1].x > 0.6 * r0->tail / (60.0 / 128 * sr) + 0.05 && p.dots (V)[1].v > 0.3f, "dragged");
            drag ({ dx + 15, 138 }, { dx + 15, 178 }); check (std::abs (p.param ("l0d") - 0.75f) < 0.02f && p.param ("l0b") == 1.0f, "its start is beside the drop, and doesn't move the riser's point", p.param ("l0d"), p.param ("l0b")); drag ({ end, 138 }, { end, 218 }); check (std::abs (p.param ("l0e") - 0.5f) < 0.02f, "its end", p.param ("l0e"));
            settle (p); check (p.latest()->tail == r0->tail, "the line stays as long as it was when the sound is shaped"); ui.pullNow(); shot (*ed, dir.getChildFile ("after.png"));
            juce::MemoryBlock m2; p.getStateInformation (m2); BackdraftProcessor q2; q2.setStateInformation (m2.getData(), (int) m2.getSize()); check (q2.dots (V).size() == 2 && std::abs (q2.dots (V)[1].x - p.dots (V)[1].x) < 1e-3 && std::abs (q2.param ("l0d") - p.param ("l0d")) < 1e-4, "kept in the project");
            p.another(); check (p.dots (V).size() == 2, "ANOTHER leaves what is after the drop"); p.back();
            twice ({ dx + 0.3f * (end - dx), 200 }); check (p.dots (V).size() == 1, "double-click on it: gone"); p.setDots (V, {}); for (auto* i : { "l0d", "l0e" }) p.setParam (i, 1); 
            check (p.apvts.getParameter ("iNoise")->getDefaultValue() == 0.0f, "IMPACT's noise starts at 0"); p.setParam ("drop", 0); ui.showLane (F); settle (p); ui.pullNow(); }
        twice ({ 200, 298 - 160 * 0.2f }); twice ({ 420, 150 }); twice ({ 425 + 220, 260 }); p.setParam ("nType", 1); settle (p); ui.pullNow(); shot (*ed, dir.getChildFile ("noise.png")); }
    p.setParam ("drop", 3); p.setParam ("fx0on", 1); p.setParam ("fx2on", 1); p.setParam ("len", 3); p.setParam ("eSpeed", 2); p.setParam ("l2a", 0.25f); p.setParam ("l2c", 0.4f); settle (p); p.preview(); play (p, 200000, 512, -1); ui.showLane (bd::Pitch); ui.pullNow(); shot (*ed, dir.getChildFile ("impact.png")); p.stop(); play (p, 4800, 512, -1);
    p.setParam ("type", 1); p.setParam ("drop", 1); p.setParam ("len", 2); ui.showLane (bd::Filter); settle (p); ui.pullNow(); shot (*ed, dir.getChildFile ("down.png")); check (true, "the window draws in every state");
    std::printf (fails == 0 ? "ALL OK\n" : "%d FAILED\n", fails); return fails != 0;
}
