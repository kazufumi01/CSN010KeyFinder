// Copyright (c) Johan Plus Kei, Kazufumi Nishida
#pragma once
// CSN010 Key Finder UI. Common Songcraft frame (compose-apps/ui-spec.md): TOP bar | TASK | ANSWER (left) | ROLL (centre) | HINT (right) | EXPLAIN dock.
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "JpkFlat.h"
#include "ScalingEditor.h"

class KeyFinderView : public juce::Component, private juce::Timer
{
public:
    explicit KeyFinderView (KeyFinderProcessor&);
    ~KeyFinderView() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void tickForSnapshot() { timerCallback(); }
    void previewHelp (int i) { juce::Component* t[] { &checkBtn, &droneBtn, &tourBtn, &hintBtn }; help.previewFor (*t[juce::jlimit (0, 3, i)]); }

    ZoomButton zoom;
    std::function<void (int, int)> onBaseSizeChanged;
    static constexpr int kW = 1300, kH = 810;

private:
    void timerCallback() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override { if (kbDown >= 0) { kbDown = -1; repaint(); } }
    juce::Rectangle<int> kbKeyRect (int semi) const;
    int kbHit (juce::Point<int>) const;
    bool ja() const { return proc.isJapanese(); }
    juce::String tr (const char* j, const char* e) const { return juce::String::fromUTF8 (ja() ? j : e); }
    void refreshAnalysis();
    void doCheck();
    int focusStep() const;
    bool stepOpen (int i) const;
    juce::String stepValue (int i) const;
    juce::String resultText() const;
    int judge (int& at, int& am) const;   // -2 not available, -1 revealed only, 0 correct, 1 relative, 2 parallel, 3 fifth away, 4 wrong
    void rowHighlights (bool* hi, juce::Colour* hc, juce::String* tag, bool& dimOthers, bool& droneBand) const;
    void paintTop (juce::Graphics&);
    void paintAnswer (juce::Graphics&);
    void paintRoll (juce::Graphics&);
    void paintHint (juce::Graphics&);
    void paintDock (juce::Graphics&);
    void paintIcon (juce::Graphics&, int step, juce::Rectangle<int> r);
    void syncButtons();
    juce::String keyText (int t, bool minor) const { return juce::String (csn::pcName (t, csn::prefersFlat (t, minor))) + (minor ? " MINOR" : " MAJOR"); }

    KeyFinderProcessor& proc;
    jpk::flat::FlatLookAndFeel lnf;
    using FB = jpk::flat::FlatButton;
    using BA = juce::AudioProcessorValueTreeState::ButtonAttachment;
    FB demoBtn { "DEMO", FB::Skin::Bar }, trackBtn { "TRACK", FB::Skin::Bar }, autoBtn { "AUTO", FB::Skin::Bar }, tourBtn { "TOUR", FB::Skin::Bar },
       langBtn { "EN", FB::Skin::Bar }, helpBtn { "HELP", FB::Skin::Bar };
    FB tonicBtn[12]; FB majBtn { "MAJOR" }, minBtn { "MINOR" }, checkBtn { "CHECK" }, revealBtn { "REVEAL", FB::Skin::Outline };
    FB playBtn { "", FB::Skin::Hot }, newBtn { "NEW" }, droneBtn { "DRONE" }, hintBtn { "HINT +1" }, autoHintBtn { "AUTO HINT" };
    std::unique_ptr<BA> autoAtt, droneAtt;
    jpk::flat::CreditLabel credit;
    jpk::flat::HelpBubble help;
    bool helpOn = true;
    int manualFocus = -1, lastLoops = 0, kbDown = -1;
    double hintClock = 0.0;

    // snapshot of the analysis (message thread)
    std::array<double, 12> hist {}; std::array<float, 12> bassC {};
    unsigned usedMask = 0; int lastPc = -1, bassPc = -1;
    std::vector<csn::KeyScore> rank;
    bool sounding = false;
    juce::Rectangle<int> barArea, taskArea, answerArea, rollArea, hintArea, dockArea, stepRow[6], cardR[6], kbArea, resultR, rollGrid, barsR, estR;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KeyFinderView)
};

class KeyFinderEditor : public ScalingEditor<KeyFinderView, KeyFinderProcessor>
{
public:
    explicit KeyFinderEditor (KeyFinderProcessor& p) : ScalingEditor (p, KeyFinderView::kW, KeyFinderView::kH, "CSN010KeyFinder") {}
    void tickForSnapshot() { getView().tickForSnapshot(); }
    void previewHelp (int i) { getView().previewHelp (i); }
};
