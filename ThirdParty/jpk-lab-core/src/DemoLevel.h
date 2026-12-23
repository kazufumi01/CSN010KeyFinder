#pragma once
// jpk-lab-core — DemoLevel (0.1.13): one level rule for every built-in Demo of the MSN series.
//   average (gated RMS)  <= -18 dBFS   (0 VU in the usual -18 dBFS = 0 VU alignment, EBU R68)
//   peak                 <= -6 dBFS    (headroom for a hidden boost; broadcast limits programme peaks to 9 dB below FS)
// The gain is whichever of the two is stricter. Decided 2026-12-17 (peak -6 chosen by the user; -10 would force the
// average to about -25 dBFS for these high-crest synthetic loops).
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace jpk::lab::demolevel
{
constexpr float kRefRmsDb  = -18.0f;
constexpr float kPeakCeilDb = -6.0f;

/** Feed the stereo loop sample by sample, then ask for the gain (dB) that puts it at the Demo level. */
struct Meter
{
    explicit Meter (double sampleRate) : blk ((int) std::max (1.0, sampleRate * 0.05)) {}
    void push (float l, float r)
    {
        peak = std::max (peak, std::max (std::abs (l), std::abs (r)));
        be += 0.5 * ((double) l * l + (double) r * r);
        if (++n % blk == 0) { const double ms = be / blk; if (ms > 1.0e-7) { sum += ms; ++cnt; } be = 0.0; }   // 50 ms blocks, silence (< -70 dB) left out
    }
    float rmsDb()  const { return cnt > 0 ? (float) (10.0 * std::log10 (sum / (double) cnt)) : kRefRmsDb; }
    float peakDb() const { return peak > 1.0e-9f ? 20.0f * std::log10 (peak) : -120.0f; }
    /** dB to add: the stricter of "average to -18" and "peak to -6", limited to +-30 dB. */
    float gainDb() const { return std::clamp (std::min (kRefRmsDb - rmsDb(), kPeakCeilDb - peakDb()), -30.0f, 30.0f); }
    float gain() const { return std::pow (10.0f, gainDb() / 20.0f); }
private:
    int blk; double be = 0.0, sum = 0.0; long long cnt = 0, n = 0; float peak = 0.0f;
};
}
