// Copyright (c) Johan Plus Kei, Kazufumi Nishida
#pragma once
// Key decision logic. Same result as compose-apps/key-detect.js (the master). Checked against test/key-test-vectors.json (tolerance 1e-4).
//   score = Krumhansl-Kessler correlation + 0.25 (last note = tonic) + 0.05 (first note = tonic) - 0.3 per used pitch class outside the scale + 0.1 (minor, leading tone used)
// For audio there is no first / last note: pass -1 for both.
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>
#include "Samples.h"

namespace csn
{
inline constexpr double kKkMaj[12] { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 };
inline constexpr double kKkMin[12] { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 };
inline constexpr int kMajorScale[7] { 0, 2, 4, 5, 7, 9, 11 };
inline constexpr int kMinorScale[7] { 0, 2, 3, 5, 7, 8, 10 };

struct KeyScore { int t = 0; bool minor = false; double corr = 0.0, score = 0.0; int outside = 0; bool leading = false; };

inline double pearson (const double* x, const double* y)
{
    double mx = 0, my = 0;
    for (int i = 0; i < 12; ++i) { mx += x[i]; my += y[i]; }
    mx /= 12; my /= 12;
    double a = 0, b = 0, c = 0;
    for (int i = 0; i < 12; ++i) { const double dx = x[i] - mx, dy = y[i] - my; a += dx * dy; b += dx * dx; c += dy * dy; }
    return (b > 0 && c > 0) ? a / std::sqrt (b * c) : 0.0;
}

/** hist: weight of each pitch class (beats or accumulated energy). usedMask: bit pc set = pitch class is in the music. */
inline std::vector<KeyScore> rankKeys (const std::array<double, 12>& hist, unsigned usedMask, int first, int last)
{
    std::vector<KeyScore> r;
    for (int mode = 0; mode < 2; ++mode)
        for (int t = 0; t < 12; ++t)
        {
            const double* P = mode == 0 ? kKkMaj : kKkMin;
            double rot[12];
            for (int i = 0; i < 12; ++i) rot[i] = P[(i - t + 12) % 12];
            KeyScore k; k.t = t; k.minor = mode == 1;
            k.corr = pearson (hist.data(), rot);
            for (int pc = 0; pc < 12; ++pc)
            {
                if (! (usedMask & (1u << pc))) continue;
                const int rel = (pc - t + 12) % 12;
                bool ok = false;
                if (mode == 0) { for (int s : kMajorScale) ok = ok || s == rel; }
                else { for (int s : kMinorScale) ok = ok || s == rel; ok = ok || rel == 9 || rel == 11; }
                if (! ok) ++k.outside;
                if (mode == 1 && rel == 11) k.leading = true;
            }
            k.score = k.corr + (last == t ? 0.25 : 0.0) + (first == t ? 0.05 : 0.0) - 0.3 * k.outside + (k.leading ? 0.1 : 0.0);
            r.push_back (k);
        }
    std::stable_sort (r.begin(), r.end(), [] (const KeyScore& a, const KeyScore& b) { return a.score > b.score; });
    return r;
}

/** The melody form (question melodies, tests). shift = transposition in semitones. */
inline std::vector<KeyScore> analyzeMelody (const std::vector<Note>& mel, int shift = 0)
{
    std::array<double, 12> hist {}; unsigned used = 0;
    for (auto& n : mel) { const int pc = ((n.m + shift) % 12 + 12) % 12; hist[(size_t) pc] += n.d; used |= 1u << pc; }
    const int first = ((mel.front().m + shift) % 12 + 12) % 12, last = ((mel.back().m + shift) % 12 + 12) % 12;
    return rankKeys (hist, used, first, last);
}

inline const char* pcName (int pc, bool flat)
{
    static const char* S[12] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    static const char* F[12] { "C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B" };
    return (flat ? F : S)[((pc % 12) + 12) % 12];
}
/** Flats for the keys that use flats in their signature. */
inline bool prefersFlat (int t, bool minor)
{
    static const int fm[] { 5, 10, 3, 8, 1 }, fn[] { 2, 7, 0, 5, 10, 3 };
    if (! minor) { for (int x : fm) if (x == t) return true; }
    else { for (int x : fn) if (x == t) return true; }
    return false;
}
}
