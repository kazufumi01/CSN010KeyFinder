// Copyright (c) Johan Plus Kei, Kazufumi Nishida
#pragma once
// Built-in sound of Key Finder: a small additive synth, the question melody loop, the TOUR (a fixed walk through the 6 methods) and the drone.
// Level rule (jpk-lab-core DemoLevel.h): average (gated RMS) <= -18 dBFS, peak <= -6 dBFS. The gain is calibrated per program by rendering it once.
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>
#include <juce_core/juce_core.h>
#include "DemoLevel.h"
#include "Samples.h"

namespace csn
{
inline float midiHz (double m) { return (float) (440.0 * std::pow (2.0, (m - 69.0) / 12.0)); }

class Synth
{
public:
    void prepare (double sr) { sampleRate = sr; for (auto& v : voices) v.on = false; drone = {}; }
    void noteOn (float hz, int dur, float vol)
    {
        Voice* v = nullptr;
        for (auto& x : voices) if (! x.on) { v = &x; break; }
        if (v == nullptr) v = &voices[0];   // steal the oldest slot (never allocates)
        *v = {}; v->on = true; v->hz = hz; v->dur = dur; v->vol = vol;
    }
    void setDrone (int pc) { drone.want = pc; }
    void silence() { for (auto& v : voices) v.on = false; drone.want = -1; }
    /** Adds to L / R (mono-in-stereo). */
    void render (float* L, float* R, int n)
    {
        const int att = (int) (0.012 * sampleRate), dec = (int) (0.18 * sampleRate), rel = (int) (0.25 * sampleRate);
        static const float part[5] { 1.0f, 0.25f, 0.11f, 0.04f, 0.02f };
        static const int   pn[5]   { 1, 2, 3, 5, 7 };
        for (auto& v : voices)
        {
            if (! v.on) continue;
            const double inc = 2.0 * 3.14159265358979 * v.hz / sampleRate;
            for (int i = 0; i < n; ++i)
            {
                float env;
                if (v.age < att) env = (float) v.age / (float) att;
                else if (v.age < dec) env = 1.0f - 0.45f * (float) (v.age - att) / (float) (dec - att);
                else env = 0.55f;
                if (v.age > v.dur) { const float r = 1.0f - (float) (v.age - v.dur) / (float) rel; if (r <= 0.0f) { v.on = false; break; } env *= r; }
                float s = 0.0f;
                for (int p = 0; p < 5; ++p) if (v.hz * (float) pn[p] < 6000.0f) s += part[p] * (float) std::sin (v.ph * pn[p]);
                s *= env * v.vol;
                L[i] += s; R[i] += s;
                v.ph += inc; if (v.ph > 6.283185307179586) v.ph -= 6.283185307179586;
                ++v.age;
            }
        }
        // drone: tonic, fifth and octave, soft saw partials. Fades out before the pitch changes.
        for (int i = 0; i < n; ++i)
        {
            const float target = (drone.want >= 0 && drone.want == drone.pc) ? 0.07f : 0.0f;
            drone.g += (target - drone.g) * (1.0f / (float) (0.12 * sampleRate));
            if (drone.g < 1.0e-4f && drone.want != drone.pc) { drone.pc = drone.want; }
            if (drone.pc < 0) continue;
            float s = 0.0f;
            for (int k = 0; k < 3; ++k)
            {
                const double hz = midiHz ((k == 0 ? 36 : k == 1 ? 43 : 48) + drone.pc);
                for (int p = 1; p <= 5; ++p) s += (float) std::sin (drone.ph[k] * p) / (float) p;
                drone.ph[k] += 2.0 * 3.14159265358979 * hz / sampleRate; if (drone.ph[k] > 6.283185307179586) drone.ph[k] -= 6.283185307179586;
            }
            s *= drone.g * 0.45f;
            L[i] += s; R[i] += s;
        }
    }
private:
    struct Voice { bool on = false; float hz = 0, vol = 0; int age = 0, dur = 0; double ph = 0.0; };
    struct Drone { int pc = -1, want = -1; float g = 0.0f; double ph[3] { 0, 0, 0 }; };
    std::array<Voice, 24> voices;
    Drone drone;
    double sampleRate = 48000.0;
};

struct Ev { int64_t start = 0; float hz = 0; int dur = 0; float vol = 0.22f; };

/** One thing to play: a question melody (loops) or the tour (plays once). Built on the message thread, swapped in on the audio thread. */
struct Program
{
    std::vector<Ev> ev;
    int64_t length = 0;               // loop length (question) or total length (tour), in samples
    float gain = 1.0f;
    bool tour = false;
    int sampleIdx = 0, shift = 0;
    std::vector<double> stageStartSec;   // tour: start of each of the 6 stages
    std::vector<int64_t> droneFrom, droneTo; std::vector<int> dronePc;   // tour: drone windows
    int bpm = 92;
};

inline constexpr int kTourStages = 6;

inline void addChord (Program& p, int64_t start, double sec, double sr, const int* midis, int n)
{ for (int i = 0; i < n; ++i) p.ev.push_back ({ start, midiHz (midis[i]), (int) (sec * sr), 0.16f }); }

inline void addMelody (Program& p, const std::vector<Note>& mel, int shift, int64_t start, double sr, int bpm, int64_t* endOut)
{
    const double spb = 60.0 / bpm; double t = 0.0;
    for (auto& n : mel) { p.ev.push_back ({ start + (int64_t) (t * sr), midiHz (n.m + shift), (int) (n.d * spb * 0.92 * sr), 0.22f }); t += n.d * spb; }
    if (endOut != nullptr) *endOut = start + (int64_t) (t * sr);
}

inline void finish (Program& p, double sr)
{
    std::stable_sort (p.ev.begin(), p.ev.end(), [] (const Ev& a, const Ev& b) { return a.start < b.start; });
    // calibrate: render once with a fresh synth
    Synth s; s.prepare (sr);
    jpk::lab::demolevel::Meter meter (sr);
    std::vector<float> L (512), R (512);
    size_t idx = 0; int64_t pos = 0;
    while (pos < p.length)
    {
        const int n = (int) std::min<int64_t> (512, p.length - pos);
        std::fill (L.begin(), L.end(), 0.0f); std::fill (R.begin(), R.end(), 0.0f);
        int off = 0;
        while (off < n)
        {
            while (idx < p.ev.size() && p.ev[idx].start <= pos + off) { s.noteOn (p.ev[idx].hz, p.ev[idx].dur, p.ev[idx].vol); ++idx; }
            int chunk = n - off;
            if (idx < p.ev.size()) chunk = (int) std::min<int64_t> (chunk, p.ev[idx].start - (pos + off));
            chunk = std::max (1, chunk);
            s.render (L.data() + off, R.data() + off, chunk); off += chunk;
        }
        for (int i = 0; i < n; ++i) meter.push (L[(size_t) i], R[(size_t) i]);
        pos += n;
    }
    p.gain = meter.gain() * 0.989f;   // -0.1 dB: stay under the limit also when a loop is cut at a different place
}

inline Program makeQuestion (int sampleIdx, int shift, double sr, int bpm = 92)
{
    Program p; p.sampleIdx = sampleIdx; p.shift = shift; p.bpm = bpm;
    int64_t end = 0;
    addMelody (p, samples()[(size_t) sampleIdx].notes, shift, (int64_t) (0.15 * sr), sr, bpm, &end);
    p.length = end + (int64_t) (60.0 / bpm * 1.5 * sr);
    finish (p, sr);
    return p;
}

/** TOUR: the six methods on a fixed C major melody (sample 2). Stage k starts at stageStartSec[k]. */
inline Program makeTour (double sr, int bpm = 92)
{
    Program p; p.tour = true; p.bpm = bpm; p.sampleIdx = 1;
    const auto& mel = samples()[1].notes; const double spb = 60.0 / bpm;
    double melSec = 0; for (auto& n : mel) melSec += n.d * spb;
    double t = 0.3;
    auto S = [&] (double sec) { return (int64_t) (sec * sr); };
    // 1 HOME: the melody
    p.stageStartSec.push_back (t); int64_t e; addMelody (p, mel, 0, S (t), sr, bpm, &e); t += melSec + 1.2;
    // 2 LAST: first note, then the last note twice
    p.stageStartSec.push_back (t);
    p.ev.push_back ({ S (t + 0.2), midiHz (mel.front().m), (int) (1.0 * sr), 0.22f });
    p.ev.push_back ({ S (t + 1.9), midiHz (mel.back().m), (int) (1.5 * sr), 0.22f });
    p.ev.push_back ({ S (t + 4.0), midiHz (mel.back().m), (int) (1.5 * sr), 0.22f });
    t += 6.0;
    // 3 DRONE: melody over a C drone
    p.stageStartSec.push_back (t); p.droneFrom.push_back (S (t)); p.dronePc.push_back (0);
    addMelody (p, mel, 0, S (t + 0.5), sr, bpm, &e); t += melSec + 2.0; p.droneTo.push_back (S (t));
    // 4 SCALE: the notes of the melody, low to high
    p.stageStartSec.push_back (t);
    { static const int sc[7] { 60, 62, 64, 65, 67, 69, 71 }; for (int i = 0; i < 7; ++i) p.ev.push_back ({ S (t + 0.2 + i * 0.5), midiHz (sc[i]), (int) (0.45 * sr), 0.22f }); }
    t += 5.0;
    // 5 THIRD: major chord, minor chord, again
    p.stageStartSec.push_back (t);
    { const int maj[3] { 60, 64, 67 }, mnr[3] { 60, 63, 67 };
      addChord (p, S (t + 0.2), 2.0, sr, maj, 3); addChord (p, S (t + 2.6), 2.0, sr, mnr, 3);
      addChord (p, S (t + 5.0), 2.0, sr, maj, 3); addChord (p, S (t + 7.4), 2.0, sr, mnr, 3); }
    t += 10.0;
    // 6 LOOK-ALIKES: C major vs its relative A minor (same notes)
    p.stageStartSec.push_back (t);
    { const int cmaj[3] { 60, 64, 67 }, amin[3] { 57, 60, 64 };
      addChord (p, S (t + 0.2), 2.0, sr, cmaj, 3); addChord (p, S (t + 2.6), 2.0, sr, amin, 3);
      addChord (p, S (t + 5.0), 2.0, sr, cmaj, 3); addChord (p, S (t + 7.4), 2.0, sr, amin, 3); }
    t += 10.0;
    p.length = S (t);
    finish (p, sr);
    return p;
}

/** Audio-thread player. The editor posts a Program with post(); play() renders it. */
class DemoPlayer
{
public:
    void prepare (double sr) { sampleRate = sr; synth.prepare (sr); }
    void post (Program&& np)
    {
        { const juce::SpinLock::ScopedLockType l (lock); std::swap (pending, np); pendingReady = true; }
        // np now holds the old pending program and is destroyed here, on the message thread, outside the lock
    }
    void setRunning (bool r) { running = r; }
    bool isRunning() const { return running.load(); }
    void setDronePc (int pc) { userDrone = pc; }   // -1 off
    int stage() const { return tourStage.load(); }
    int loops() const { return loopCount.load(); }
    double positionSec() const { return (double) posA.load() / sampleRate; }
    bool tourActive() const { return cur.tour && running.load(); }

    /** Writes the demo (overwrites L / R). */
    void render (float* L, float* R, int n)
    {
        if (pendingReady.load())
        {
            const juce::SpinLock::ScopedTryLockType l (lock);
            if (l.isLocked()) { std::swap (cur, pending); pendingReady = false; pos = 0; idx = 0; synth.silence(); loopCount = 0; tourStage = -1; }
        }
        std::fill (L, L + n, 0.0f); std::fill (R, R + n, 0.0f);
        if (! running.load() || cur.length <= 0) { if (wasRunning) { synth.silence(); wasRunning = false; tourStage = -1; } return; }
        if (! wasRunning) { wasRunning = true; pos = 0; idx = 0; synth.silence(); }
        int off = 0;
        while (off < n)
        {
            if (pos >= cur.length)
            {
                if (cur.tour) { running = false; synth.silence(); tourStage = -1; return; }
                pos = 0; idx = 0; ++loopCount;
            }
            while (idx < cur.ev.size() && cur.ev[idx].start <= pos) { synth.noteOn (cur.ev[idx].hz, cur.ev[idx].dur, cur.ev[idx].vol); ++idx; }
            int chunk = (int) std::min<int64_t> (n - off, cur.length - pos);
            if (idx < cur.ev.size()) chunk = (int) std::min<int64_t> (chunk, std::max<int64_t> (1, cur.ev[idx].start - pos));
            // drone: the tour has its own windows, otherwise the user's choice
            int dp = userDrone.load();
            if (cur.tour) { dp = -1; for (size_t k = 0; k < cur.droneFrom.size(); ++k) if (pos >= cur.droneFrom[k] && pos < cur.droneTo[k]) dp = cur.dronePc[k]; }
            synth.setDrone (dp);
            synth.render (L + off, R + off, chunk);
            pos += chunk; off += chunk;
        }
        for (int i = 0; i < n; ++i) { L[i] *= cur.gain; R[i] *= cur.gain; }
        posA = pos;
        if (cur.tour) { int s = -1; const double sec = (double) pos / sampleRate; for (size_t k = 0; k < cur.stageStartSec.size(); ++k) if (sec >= cur.stageStartSec[k]) s = (int) k; tourStage = s; }
    }
    /** Drone only, for TRACK: ADDS the drone to L / R (the caller scales it). */
    void renderDroneOnly (float* L, float* R, int n)
    {
        synth.setDrone (userDrone.load());
        synth.render (L, R, n);
    }

private:
    double sampleRate = 48000.0;
    Synth synth;
    Program cur, pending;
    juce::SpinLock lock;
    std::atomic<bool> pendingReady { false }, running { false };
    bool wasRunning = false;
    int64_t pos = 0; size_t idx = 0;
    std::atomic<int> userDrone { -1 }, tourStage { -1 }, loopCount { 0 };
    std::atomic<int64_t> posA { 0 };
};
}
