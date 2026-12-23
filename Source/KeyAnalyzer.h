// Copyright (c) Johan Plus Kei, Kazufumi Nishida
#pragma once
// Real-time pitch-class analysis (audio thread, no allocation after prepare).
//   FFT 16384 (hann), hop 4096. Bins 100-2000 Hz fold into 12 pitch classes (weight 1 - 2*|distance to the semitone|, linear magnitude).
//   bass: 80-250 Hz. chroma = leaky sum (time constant 10 s) of the frame vectors, each frame divided by its own sum (so loud parts do not dominate).
//   roll: the last 128 frames (per-frame chroma, scaled to the frame maximum) for the ROLL view.
#include <array>
#include <atomic>
#include <cmath>
#include <vector>
#include <juce_dsp/juce_dsp.h>

namespace csn
{
class KeyAnalyzer
{
public:
    static constexpr int kOrder = 14, kN = 1 << kOrder, kHop = 4096, kFrames = 128;

    KeyAnalyzer() : fft (kOrder), window ((size_t) kN, juce::dsp::WindowingFunction<float>::hann, false) {}
    void prepare (double sr)
    {
        sampleRate = sr; ring.assign ((size_t) kN, 0.0f); fftBuf.assign ((size_t) kN * 2, 0.0f);
        wp = 0; sinceHop = 0; decay = (float) std::exp (-(double) kHop / (10.0 * sr));
        clearAll();
    }
    void requestReset() { resetReq = true; }
    void push (const float* mono, int n)
    {
        if (resetReq.exchange (false)) clearAll();
        for (int i = 0; i < n; ++i)
        {
            ring[(size_t) wp] = mono[i]; wp = (wp + 1) & (kN - 1);
            hopEnergy += (double) mono[i] * mono[i];
            if (++sinceHop >= kHop) { sinceHop = 0; frame(); hopEnergy = 0.0; }
        }
    }
    /** accumulated, 0..1 (maximum = 1). Read from the message thread. */
    float getChroma (int pc) const { return chroma[(size_t) pc].load (std::memory_order_relaxed); }
    float getBass (int pc) const { return bass[(size_t) pc].load (std::memory_order_relaxed); }
    float getRoll (int frame, int pc) const { return roll[(size_t) (frame * 12 + pc)].load (std::memory_order_relaxed); }
    int rollHead() const { return head.load(); }          // index of the NEXT frame to be written
    int getLastPc() const { return lastPc.load(); }        // strongest pitch class of the most recent sounding frame (the analogue of the last note)
    int frameCount() const { return frames.load(); }       // frames analysed since the last reset
    float getLevelDb() const { return levelDb.load(); }
    bool hasSound() const { return frames.load() > 0 && accSum > 0.0f; }

private:
    void clearAll()
    {
        acc.fill (0.0f); accBass.fill (0.0f); tail.fill (0.0f); accSum = 0.0f; cand = -1; pend = -1; latched = -1; pendValid = false;
        for (auto& c : chroma) c = 0.0f;
        for (auto& c : bass) c = 0.0f;
        for (auto& r : roll) r = 0.0f;
        head = 0; frames = 0; hopEnergy = 0.0; lastPc = -1;
    }
    void frame()
    {
        const float rms = (float) std::sqrt (hopEnergy / kHop);
        levelDb = rms > 1.0e-6f ? 20.0f * std::log10 (rms) : -120.0f;
        int ri = wp;
        for (int i = 0; i < kN; ++i) { fftBuf[(size_t) i] = ring[(size_t) ri]; ri = (ri + 1) & (kN - 1); }
        window.multiplyWithWindowingTable (fftBuf.data(), (size_t) kN);
        std::fill (fftBuf.begin() + kN, fftBuf.end(), 0.0f);
        fft.performFrequencyOnlyForwardTransform (fftBuf.data());
        std::array<float, 12> f {}, b {};
        const double binHz = sampleRate / kN;
        auto fold = [&] (double lo, double hi, std::array<float, 12>& out)
        {
            for (int k = (int) std::ceil (lo / binHz); k <= (int) std::floor (hi / binHz) && k < kN / 2; ++k)
            {
                const double m = 69.0 + 12.0 * std::log2 ((double) k * binHz / 440.0), r = std::round (m), dev = std::abs (m - r);
                const float w = (float) std::max (0.0, 1.0 - 2.0 * dev);
                if (w > 0.0f) out[(size_t) (((int) r % 12 + 12) % 12)] += w * fftBuf[(size_t) k];
            }
        };
        fold (100.0, 2000.0, f); fold (80.0, 250.0, b);
        float sum = 0.0f, bsum = 0.0f, mx = 0.0f;
        for (int i = 0; i < 12; ++i) { sum += f[(size_t) i]; bsum += b[(size_t) i]; mx = std::max (mx, f[(size_t) i]); }
        const bool sounding = levelDb.load() > -60.0f && sum > 0.0f;
        const int slot = head.load();
        for (int i = 0; i < 12; ++i) roll[(size_t) (slot * 12 + i)] = sounding ? f[(size_t) i] / mx : 0.0f;
        head = (slot + 1) % kFrames;
        if (sounding)
        {
            for (int i = 0; i < 12; ++i) { acc[(size_t) i] = acc[(size_t) i] * decay + f[(size_t) i] / sum; accBass[(size_t) i] = accBass[(size_t) i] * decay + (bsum > 0 ? b[(size_t) i] / bsum : 0.0f); }
            ++frames;
            {   // the last note: the latest sounding frame (averaging over several frames was tried and was worse: 56/64), minus the 3rd harmonic of the note a fifth below, then the strongest class
                for (int i = 0; i < 12; ++i) tail[(size_t) i] = tail[(size_t) i] * 0.0f + 1.0f * f[(size_t) i] / sum;
                float best = -1.0f; int bi = 0;
                for (int i = 0; i < 12; ++i) { const float g = tail[(size_t) i] - 0.3f * tail[(size_t) ((i + 5) % 12)]; if (g > best) { best = g; bi = i; } }
                cand = bi; if (latched < 0) lastPc = bi;
                if (levelDb.load() > -40.0f) { pend = bi; pendValid = true; } }
        }
        else
        {
            for (int i = 0; i < 12; ++i) { acc[(size_t) i] *= decay; accBass[(size_t) i] *= decay; }
            // a pause = the end of a phrase: the last note before it is the "last note" (held until the next phrase ends)
            if (pendValid && levelDb.load() < -55.0f) { latched = pend; lastPc = pend; pendValid = false; }
        }
        accSum = 0.0f; float am = 0.0f, bm = 0.0f;
        for (int i = 0; i < 12; ++i) { accSum += acc[(size_t) i]; am = std::max (am, acc[(size_t) i]); bm = std::max (bm, accBass[(size_t) i]); }
        for (int i = 0; i < 12; ++i) { chroma[(size_t) i] = am > 0 ? acc[(size_t) i] / am : 0.0f; bass[(size_t) i] = bm > 0 ? accBass[(size_t) i] / bm : 0.0f; }
    }

    juce::dsp::FFT fft;
    juce::dsp::WindowingFunction<float> window;
    std::vector<float> ring, fftBuf;
    int wp = 0, sinceHop = 0;
    double sampleRate = 48000.0, hopEnergy = 0.0;
    float decay = 0.99f, accSum = 0.0f;
    int cand = -1, pend = -1, latched = -1; bool pendValid = false;
    std::array<float, 12> acc {}, accBass {}, tail {};
    std::array<std::atomic<float>, 12> chroma {}, bass {};
    std::array<std::atomic<float>, (size_t) kFrames * 12> roll {};
    std::atomic<int> head { 0 }, frames { 0 }, lastPc { -1 };
    std::atomic<float> levelDb { -120.0f };
    std::atomic<bool> resetReq { false };
};
}
