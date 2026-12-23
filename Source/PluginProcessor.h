// Copyright (c) Johan Plus Kei, Kazufumi Nishida
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>
#include "DemoEngine.h"
#include "KeyAnalyzer.h"
#include "KeyDetect.h"

namespace pid { inline constexpr const char* src = "src"; inline constexpr const char* autoSrc = "auto"; inline constexpr const char* drone = "drone"; }

class KeyFinderProcessor : public juce::AudioProcessor
{
public:
    KeyFinderProcessor();
    ~KeyFinderProcessor() override = default;

    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;
    juce::ValueTree uiState { "UI" };
    csn::DemoPlayer player;
    csn::KeyAnalyzer analyzer;
    /** Mini keyboard: the editor posts MIDI note numbers, the audio thread plays them (after the analysis, so they are not measured). */
    void playKey (int midi) { int s1, n1, s2, n2; kbFifo.prepareToWrite (1, s1, n1, s2, n2); if (n1 > 0) { kbBuf[(size_t) s1] = midi; kbFifo.finishedWrite (1); } }

    bool isJapanese() const { return (bool) uiState.getProperty ("ja", true); }
    void setJapanese (bool b) { uiState.setProperty ("ja", b, nullptr); }
    // question
    int qSample() const { return (int) uiState.getProperty ("qSample", 1); }
    int qShift() const { return (int) uiState.getProperty ("qShift", 0); }
    void newQuestion();
    void startTour();
    void stopAll();
    bool isTour() const { return player.tourActive(); }
    // answer (tonic 0..11 / -1, mode 0 major 1 minor / -1)
    int ansTonic() const { return (int) uiState.getProperty ("ansT", -1); }
    int ansMode() const { return (int) uiState.getProperty ("ansM", -1); }
    void setAnsTonic (int t) { uiState.setProperty ("ansT", t, nullptr); ansTA = t; }
    void setAnsMode (int m) { uiState.setProperty ("ansM", m, nullptr); }
    bool isChecked() const { return (bool) uiState.getProperty ("checked", false); }
    void setChecked (bool b) { uiState.setProperty ("checked", b, nullptr); }
    bool isRevealed() const { return (bool) uiState.getProperty ("revealed", false); }
    void setRevealed (bool b) { uiState.setProperty ("revealed", b, nullptr); }
    int hints() const { return (int) uiState.getProperty ("hints", 0); }
    void setHints (int n) { uiState.setProperty ("hints", juce::jlimit (0, 6, n), nullptr); }
    bool autoHint() const { return (bool) uiState.getProperty ("autoHint", false); }
    void setAutoHint (bool b) { uiState.setProperty ("autoHint", b, nullptr); }
    int sampleRateInt() const { return (int) sampleRate; }
    /** DEMO question is the source and the answer is known. */
    bool answerKnown() const { return ! useTrack.load(); }
    bool trackSource() const { return useTrack.load(); }
    bool hostIsPlaying() const { return hostPlaying.load(); }
    void resetAnalysis() { analyzer.requestReset(); }

private:
    csn::Synth kbSynth; juce::AbstractFifo kbFifo { 32 }; std::array<int, 32> kbBuf {};
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    double sampleRate = 48000.0;
    std::atomic<int> ansTA { -1 };
    std::atomic<bool> useTrack { false }, hostPlaying { false }, hostWas { false };
    juce::AudioBuffer<float> tmp;
    std::vector<float> mono;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KeyFinderProcessor)
};
