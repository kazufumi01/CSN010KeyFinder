// Copyright (c) Johan Plus Kei, Kazufumi Nishida
// Renders the editor to PNG: question (before / after CHECK), TRACK, tour stage.
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "PluginEditor.h"

static void run (KeyFinderProcessor& p, double sec)
{
    juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer midi;
    for (int k = 0; k < (int) (sec * 48000 / 512); ++k) { b.clear(); p.processBlock (b, midi); }
}
static void shot (KeyFinderProcessor& p, const juce::File& f, int help = -1)
{
    KeyFinderEditor ed (p); ed.setBounds (0, 0, KeyFinderView::kW, KeyFinderView::kH);
    ed.tickForSnapshot();
    if (help >= 0) ed.previewHelp (help);
    auto img = ed.createComponentSnapshot (ed.getLocalBounds(), true, 2.0f);
    f.deleteFile(); juce::FileOutputStream os (f); juce::PNGImageFormat().writeImageToStream (img, os);
}
int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const juce::File dir (juce::File::getCurrentWorkingDirectory().getChildFile (argc > 1 ? argv[1] : "shots"));
    dir.createDirectory();
    { KeyFinderProcessor p; p.setPlayConfigDetails (2, 2, 48000.0, 512); p.prepareToPlay (48000.0, 512);
      p.player.setRunning (true); run (p, 14.0); p.setHints (4); shot (p, dir.getChildFile ("q_hints.png"));
      p.setHints (5); p.setAnsTonic (((csn::samples()[(size_t) p.qSample()].tonic + p.qShift() + 120) % 12 + 9) % 12); p.setAnsMode (csn::samples()[(size_t) p.qSample()].minor ? 0 : 1); p.setChecked (true); shot (p, dir.getChildFile ("q_wrong.png"));
      p.setAnsTonic ((csn::samples()[(size_t) p.qSample()].tonic + p.qShift() + 120) % 12); p.setAnsMode (csn::samples()[(size_t) p.qSample()].minor ? 1 : 0); p.setChecked (true); p.setRevealed (true); p.setHints (6);
      shot (p, dir.getChildFile ("q_checked.png"), 1); }
    { KeyFinderProcessor p; p.setPlayConfigDetails (2, 2, 48000.0, 512); p.prepareToPlay (48000.0, 512);
      p.startTour(); run (p, 24.0); shot (p, dir.getChildFile ("tour.png")); }
    { KeyFinderProcessor p; p.setPlayConfigDetails (2, 2, 48000.0, 512); p.prepareToPlay (48000.0, 512);
      p.apvts.getParameter (pid::src)->setValueNotifyingHost (1.0f);
      juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer midi;
      for (int k = 0; k < (int) (12.0 * 48000 / 512); ++k) { for (int i = 0; i < 512; ++i) { const double t = (double) (k * 512 + i) / 48000.0; const float s = (float) (0.1 * (std::sin (2 * 3.14159265 * 196.0 * t) + std::sin (2 * 3.14159265 * 246.94 * t) + std::sin (2 * 3.14159265 * 293.66 * t))); b.setSample (0, i, s); b.setSample (1, i, s); } p.processBlock (b, midi); }
      shot (p, dir.getChildFile ("track.png")); }
    {   // mini keyboard makes sound (TRACK, silent input)
        KeyFinderProcessor p; p.setPlayConfigDetails (2, 2, 48000.0, 512); p.prepareToPlay (48000.0, 512);
        p.apvts.getParameter (pid::src)->setValueNotifyingHost (1.0f);
        juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer midi; b.clear(); p.processBlock (b, midi);
        float quiet = b.getMagnitude (0, 512); p.playKey (60); float pk = 0;
        for (int k = 0; k < 20; ++k) { b.clear(); p.processBlock (b, midi); pk = juce::jmax (pk, b.getMagnitude (0, 512)); }
        std::printf ("KEYBOARD: silent %.4f, after key %.4f peak (%s)\n", quiet, pk, pk > 0.05f && pk < 0.5f && quiet == 0.0f ? "OK" : "NG");
    }
    return 0;
}
