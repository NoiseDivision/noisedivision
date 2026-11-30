#include "PluginProcessor.h"
#include "PluginEditor.h"

VitalsProcessor::VitalsProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                                       .withInput ("Sidechain", juce::AudioChannelSet::stereo(), false))   // for the masking map
{
    engine.side = &sideRing;
    state.getOrCreateChildWithName ("SET", nullptr);
    engine.linkId = vt::Link::get().join (&engine);
}

VitalsProcessor::~VitalsProcessor()
{
    *alive = false; refAnalyser.cancel();
    vt::Link::get().leave (engine.linkId);
    strip.reset(); shotWindow.reset();
}

void VitalsProcessor::loadReference (const juce::File& f, bool ask)
{
    if (! f.existsAsFile()) { refProblem = "Can't find " + f.getFileName(); return; }
    state.setProperty ("refPath", f.getFullPathName(), nullptr);
    refProblem.clear();
    std::weak_ptr<bool> ok = alive;
    refAnalyser.start (f, [this, ok, ask] (std::shared_ptr<const vt::RefProfile> p, juce::String why)
    {
        if (ok.expired() || ! *ok.lock()) return;
        if (p == nullptr) { refProblem = why; return; }
        engine.refProfile = p; engine.refShown = (bool) state.getProperty ("refShown", true);
        if (ask && onReferenceReady) onReferenceReady();
    });
}

void VitalsProcessor::clearReference()
{
    refAnalyser.cancel(); engine.refProfile.reset(); refProblem.clear();
    state.removeProperty ("refPath", nullptr);
}

bool VitalsProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto out = l.getMainOutputChannelSet();
    if (! ((out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo()) && out == l.getMainInputChannelSet())) return false;
    if (l.inputBuses.size() > 1)
    {
        const auto sc = l.getChannelSet (true, 1);
        if (! (sc.isDisabled() || sc == juce::AudioChannelSet::mono() || sc == juce::AudioChannelSet::stereo())) return false;
    }
    return true;
}

void VitalsProcessor::prepareToPlay (double sampleRate, int)
{
    meters.prepare (sampleRate);
    host.rate.store (sampleRate);
}

void VitalsProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals nd;
    const int n = buffer.getNumSamples(), nc = juce::jmin (2, buffer.getNumChannels(), juce::jmax (1, getMainBusNumInputChannels()));
    if (n == 0 || nc == 0) return;
    for (int c = nc; c < getTotalNumOutputChannels(); ++c) buffer.clear (c, 0, n);
    const float* l = buffer.getReadPointer (0);
    const float* r = nc > 1 ? buffer.getReadPointer (1) : nullptr;
    // the host's position, stamped with where this block lands in the ring
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            host.playing.store (pos->getIsPlaying());
            if (auto b = pos->getBpm()) host.bpm.store (*b);
            if (auto q = pos->getPpqPosition()) { host.ppq.store (*q); host.hasPpq.store (true); host.atSample.store (ring.written.load()); }
            else host.hasPpq.store (false);
            if (auto ts = pos->getTimeSignature()) { host.num.store (ts->numerator); host.den.store (ts->denominator); }
        }
    meters.process (l, r, n);
    ring.push (l, r, n);
    // the sidechain (when the DAW routes a track into it): kept beside the main signal, sample for sample
    auto* scBus = getBus (true, 1);
    const bool scOn = scBus != nullptr && scBus->isEnabled() && scBus->getNumberOfChannels() > 0 && buffer.getNumChannels() >= getTotalNumInputChannels();
    engine.sideOn.store (scOn);
    if (scOn)
    {
        auto sb = scBus->getBusBuffer (buffer);
        const float* sl = sb.getReadPointer (0); const float* sr = sb.getNumChannels() > 1 ? sb.getReadPointer (1) : nullptr;
        sideRing.push (sl, sr, n);
        if (sb.getMagnitude (0, n) > 1.0e-4f) engine.sideHeardMs.store (juce::Time::getMillisecondCounterHiRes());
    }
}

void VitalsProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void VitalsProcessor::setStateInformation (const void* d, int size)
{
    if (auto xml = getXmlFromBinary (d, size))
    {
        auto t = juce::ValueTree::fromXml (*xml);
        if (t.hasType ("VITALS"))
        {
            // the settings tree is shared with open modules: copy into it, don't replace it
            auto set = state.getOrCreateChildWithName ("SET", nullptr);
            set.copyPropertiesFrom (t.getChildWithName ("SET"), nullptr);
            state.copyPropertiesFrom (t, nullptr);
            for (auto c : t) if (! c.hasType ("SET")) { state.removeChild (state.getChildWithName (c.getType()), nullptr); state.appendChild (c.createCopy(), nullptr); }
            // the project's reference: analysed again (quietly: no question about the layout)
            const juce::File ref (state.getProperty ("refPath").toString());
            if (state.getProperty ("refPath").toString().isNotEmpty() && ref.existsAsFile() && (engine.refProfile == nullptr || engine.refProfile->name != ref.getFileNameWithoutExtension()))
                juce::MessageManager::callAsync ([this, ok = std::weak_ptr<bool> (alive), ref] { if (! ok.expired()) loadReference (ref, false); });
        }
    }
}

juce::AudioProcessorEditor* VitalsProcessor::createEditor() { return new VitalsEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new VitalsProcessor(); }
