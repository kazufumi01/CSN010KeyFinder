// Copyright (c) Johan Plus Kei, Kazufumi Nishida
#include "PluginProcessor.h"
#include "PluginEditor.h"

juce::AudioProcessorValueTreeState::ParameterLayout KeyFinderProcessor::createLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;
    p.push_back (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { pid::src, 1 }, "Source", juce::StringArray { "DEMO", "TRACK" }, 0));
    p.push_back (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { pid::autoSrc, 1 }, "Auto", true));
    p.push_back (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { pid::drone, 1 }, "Drone", false));
    return { p.begin(), p.end() };
}

KeyFinderProcessor::KeyFinderProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true).withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
    analyzer.prepare (sampleRate);
}

bool KeyFinderProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo()
        && (l.getMainInputChannelSet() == juce::AudioChannelSet::stereo() || l.getMainInputChannelSet() == juce::AudioChannelSet::mono());
}

void KeyFinderProcessor::prepareToPlay (double sr, int maxBlock)
{
    sampleRate = sr;
    player.prepare (sr); analyzer.prepare (sr); kbSynth.prepare (sr);
    tmp.setSize (2, juce::jmax (512, maxBlock)); mono.assign ((size_t) juce::jmax (512, maxBlock), 0.0f);
    ansTA = ansTonic();
    player.post (csn::makeQuestion (juce::jlimit (0, 15, qSample()), qShift(), sr));
}

void KeyFinderProcessor::newQuestion()
{
    juce::Random r;
    int s = qSample();
    for (int tries = 0; tries < 8 && s == qSample(); ++tries) s = r.nextInt (16);
    const int shift = r.nextInt (12) - 5;
    uiState.setProperty ("qSample", s, nullptr); uiState.setProperty ("qShift", shift, nullptr);
    setAnsTonic (-1); setAnsMode (-1); setChecked (false); setRevealed (false); setHints (0);
    player.post (csn::makeQuestion (s, shift, sampleRate));
    analyzer.requestReset();
    player.setRunning (true);
}

void KeyFinderProcessor::startTour()
{
    player.setRunning (false);
    player.post (csn::makeTour (sampleRate));
    analyzer.requestReset();
    player.setRunning (true);
}

void KeyFinderProcessor::stopAll() { player.setRunning (false); }

void KeyFinderProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals nd;
    const int n = buffer.getNumSamples();
    if (n > tmp.getNumSamples() || buffer.getNumChannels() < 2) return;   // host sent more than announced: pass through

    bool hp = false;
    if (auto* ph = getPlayHead()) if (auto pos = ph->getPosition()) hp = pos->getIsPlaying();
    hostPlaying = hp;
    const bool wantAuto = apvts.getRawParameterValue (pid::autoSrc)->load() > 0.5f;
    if (hp && ! hostWas.load() && wantAuto && player.isRunning()) { player.setRunning (false); analyzer.requestReset(); }   // AUTO: the DAW starts -> listen to the track
    hostWas = hp;
    const bool track = apvts.getRawParameterValue (pid::src)->load() > 0.5f || (wantAuto && hp);
    if (track != useTrack.load()) { useTrack = track; if (track) player.setRunning (false); analyzer.requestReset(); }

    const bool userDrone = apvts.getRawParameterValue (pid::drone)->load() > 0.5f && ansTA.load() >= 0;
    player.setDronePc (userDrone ? ansTA.load() : -1);
    float* L = buffer.getWritePointer (0); float* R = buffer.getWritePointer (1);
    if (getTotalNumInputChannels() == 1 && track) std::copy (L, L + n, R);

    if (! track)
    {
        player.render (L, R, n);    // the demo replaces the input
    }
    else if (userDrone)
    {
        float* dl = tmp.getWritePointer (0); float* dr = tmp.getWritePointer (1);
        std::fill (dl, dl + n, 0.0f); std::fill (dr, dr + n, 0.0f);
        player.renderDroneOnly (dl, dr, n);
        for (int i = 0; i < n; ++i) { L[i] += dl[i] * 0.6f; R[i] += dr[i] * 0.6f; }   
    }
    if (! userDrone)   // the analysis pauses while your own drone sounds (it would add the answer's tonic to what is measured)
    {
        for (int i = 0; i < n; ++i) mono[(size_t) i] = 0.5f * (L[i] + R[i]);
        analyzer.push (mono.data(), n);
    }
    {   // mini keyboard notes (not analysed)
        int s1, n1, s2, n2; kbFifo.prepareToRead (kbFifo.getNumReady(), s1, n1, s2, n2);
        for (int i = 0; i < n1; ++i) kbSynth.noteOn (csn::midiHz ((double) kbBuf[(size_t) (s1 + i)]), (int) (0.8 * sampleRate), 0.2f);
        for (int i = 0; i < n2; ++i) kbSynth.noteOn (csn::midiHz ((double) kbBuf[(size_t) (s2 + i)]), (int) (0.8 * sampleRate), 0.2f);
        kbFifo.finishedRead (n1 + n2);
        kbSynth.render (L, R, n);
    }
}

juce::AudioProcessorEditor* KeyFinderProcessor::createEditor() { return new KeyFinderEditor (*this); }

void KeyFinderProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    juce::ValueTree root ("KEYFINDER");
    root.appendChild (apvts.copyState(), nullptr);
    root.appendChild (uiState.createCopy(), nullptr);
    if (auto xml = root.createXml()) copyXmlToBinary (*xml, dest);
}

void KeyFinderProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
    {
        auto root = juce::ValueTree::fromXml (*xml);
        auto st = root.getChildWithName ("STATE");
        if (st.isValid()) apvts.replaceState (st);
        auto ui = root.getChildWithName ("UI");
        if (ui.isValid()) uiState.copyPropertiesFrom (ui, nullptr);
        ansTA = ansTonic();
        player.post (csn::makeQuestion (juce::jlimit (0, 15, qSample()), qShift(), sampleRate));
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new KeyFinderProcessor(); }
