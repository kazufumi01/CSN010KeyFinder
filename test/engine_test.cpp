// Copyright (c) Johan Plus Kei, Kazufumi Nishida
// Engine checks: (1) KeyDetect.h == key-detect.js vectors, (2) demo level rule, (3) audio chroma -> key accuracy.
#include <juce_core/juce_core.h>
#include <iostream>
#include <cstdlib>
#include "KeyDetect.h"
#include "DemoEngine.h"
#include "KeyAnalyzer.h"
using namespace csn;

int main()
{
    int fails = 0;
    // (1) vectors
    auto json = juce::JSON::parse (juce::File::getCurrentWorkingDirectory().getChildFile ("key-test-vectors.json"));
    for (int i = 0; i < json.size(); ++i)
    {
        auto r = analyzeMelody (samples()[(size_t) i].notes);
        for (int k = 0; k < 3; ++k)
        {
            auto e = json[i]["top3"][k];
            const bool ok = r[(size_t) k].t == (int) e["t"] && r[(size_t) k].minor == (e["mode"].toString() == "minor") && std::abs (r[(size_t) k].score - (double) e["score"]) < 1e-4;
            if (! ok) { ++fails; std::cout << "VECTOR MISMATCH sample " << i + 1 << " rank " << k << " got t=" << r[(size_t) k].t << " score " << r[(size_t) k].score << "\n"; }
        }
    }
    std::cout << "[1] vectors: " << (fails == 0 ? "ALL OK" : "FAIL") << " (16 samples x top3)\n";

    // (2) level + (3) accuracy
    const double sr = 48000.0; int lvFail = 0, hit = 0, rel = 0, total = 0;
    float worstRms = -99, worstPeak = -99;
    for (int shift : { 0, 3, 7, -4 })
        for (int i = 0; i < 16; ++i)
        {
            DemoPlayer pl; pl.prepare (sr); pl.post (makeQuestion (i, shift, sr)); pl.setRunning (true);
            KeyAnalyzer an; an.prepare (sr);
            jpk::lab::demolevel::Meter m (sr);
            std::vector<float> L (512), R (512), mono (512);
            for (int b = 0; b < (int) (sr * 30 / 512); ++b)
            {
                pl.render (L.data(), R.data(), 512);
                for (int k = 0; k < 512; ++k) { m.push (L[(size_t) k], R[(size_t) k]); mono[(size_t) k] = 0.5f * (L[(size_t) k] + R[(size_t) k]); }
                an.push (mono.data(), 512);
            }
            if (shift == 0) { worstRms = std::max (worstRms, m.rmsDb()); worstPeak = std::max (worstPeak, m.peakDb()); if (m.rmsDb() > -17.9f || m.peakDb() > -5.9f) { ++lvFail; std::cout << "LEVEL sample " << i + 1 << " rms " << m.rmsDb() << " peak " << m.peakDb() << "\n"; } }
            std::array<double, 12> h {}; unsigned used = 0; double mx = 0;
            for (int p = 0; p < 12; ++p) { h[(size_t) p] = an.getChroma (p); mx = std::max (mx, h[(size_t) p]); }
            for (int p = 0; p < 12; ++p) if (h[(size_t) p] >= 0.2 * mx) used |= 1u << p;
            auto r = rankKeys (h, used, -1, an.getLastPc());
            if (shift == 0 && std::getenv ("DBG") && std::atoi (std::getenv ("DBG")) == i + 1) { for (int p = 0; p < 12; ++p) std::cout << pcName (p, false) << " " << h[(size_t) p] << "\n"; std::cout << "last " << an.getLastPc() << "\n"; for (int k = 0; k < 4; ++k) std::cout << pcName (r[(size_t) k].t, false) << (r[(size_t) k].minor ? "m" : "M") << " corr " << r[(size_t) k].corr << " out " << r[(size_t) k].outside << " sc " << r[(size_t) k].score << "\n"; }
            const auto& s = samples()[(size_t) i]; const int at = (s.tonic + shift + 120) % 12;
            ++total;
            if (r[0].t == at && r[0].minor == s.minor) ++hit;
            else { const int relMaj = s.minor ? (at + 3) % 12 : at; const int rm = r[0].minor ? (r[0].t + 3) % 12 : r[0].t; if (relMaj == rm) ++rel; if (shift == 0) std::cout << "  miss sample " << i + 1 << " got " << pcName (r[0].t, false) << (r[0].minor ? "m" : "") << " want " << pcName (at, false) << (s.minor ? "m" : "") << "\n"; }
        }
    std::cout << "[2] level (shift 0): worst RMS " << worstRms << " dBFS (limit -18), worst peak " << worstPeak << " dBFS (limit -6) -> " << (lvFail ? "FAIL" : "OK") << "\n";
    std::cout << "[3] audio detection: exact " << hit << "/" << total << ", of the misses relative-key confusions " << rel << "\n";
    { auto t = makeTour (sr); std::cout << "[4] tour length " << t.length / sr << " s, gain " << 20 * std::log10 (t.gain) << " dB, stages " << t.stageStartSec.size() << "\n"; }
    return (fails || lvFail) ? 1 : 0;
}
