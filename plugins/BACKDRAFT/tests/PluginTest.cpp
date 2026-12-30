// BACKDRAFT as a host sees it. PluginTest <pictures folder> <sample.wav> [more samples: a few sounds are written beside the pictures]
#include "PluginEditor.h"
#include <cstdio>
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
    { const auto before = p.settings(); bool sound = true; for (int i = 0; i < 25; ++i) { p.another(); p.renderNow(); const auto x = p.latest(); sound = sound && bd::peakOf (x->audio) > 0.5 && bd::peakOf (x->audio) <= 0.981; } check (sound, "ANOTHER 25 times: every one has sound and none is over"); while (p.canGoBack()) p.back(); const auto a = p.settings(); check (a.seed == before.seed && std::abs (a.rise - before.rise) < 0.01 && std::abs (a.lane[1].from - before.lane[1].from) < 1e-4, "BACK 25 times: the first sound again"); }
    { juce::AudioBuffer<float> x (2, 256); for (int i = 0; i < 400; ++i) { juce::MidiBuffer m; if (i % 3 == 0) m.addEvent (juce::MidiMessage::noteOn (1, 40 + i % 40, 0.7f), i % 200); if (i % 11 == 0) p.setParam ("seed", (float) (1 + i)); p.processBlock (x, m); if (i % 20 == 0) pump (15); if (! std::isfinite (x.getMagnitude (0, 256)) || x.getMagnitude (0, 256) > 2) { check (false, "played hard while it is being made again"); break; } } p.setParam ("seed", 1); p.stop(); play (p, 4800, 512, -1); check (true, "played hard while it is being made again: fine"); }
    settle (p); std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor()); auto& ui = dynamic_cast<BackdraftEditor*> (ed.get())->ui();
    ui.pullNow(); shot (*ed, dir.getChildFile ("riser.png"));
    p.setParam ("drop", 3); p.setParam ("fx0on", 1); p.setParam ("fx2on", 1); p.setParam ("len", 3); p.setParam ("eSpeed", 2); p.setParam ("l2a", 0.25f); p.setParam ("l2c", 0.4f); settle (p); p.preview(); play (p, 200000, 512, -1); ui.showLane (bd::Pitch); ui.pullNow(); shot (*ed, dir.getChildFile ("impact.png")); p.stop(); play (p, 4800, 512, -1);
    p.setParam ("type", 1); p.setParam ("drop", 1); p.setParam ("len", 2); ui.showLane (bd::Filter); settle (p); ui.pullNow(); shot (*ed, dir.getChildFile ("down.png")); check (true, "the window draws in every state");
    std::printf (fails == 0 ? "ALL OK\n" : "%d FAILED\n", fails); return fails != 0;
}
