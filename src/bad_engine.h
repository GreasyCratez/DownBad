// bad_engine.h - DownBad DSP: a "wet channel + micro-looper + glue" engine with the controls of the original pedal
// and its own algorithms.
//
// SPDX-License-Identifier: MIT
//
// Header-only and free of the plugin framework so tests/dsp_test.cpp can drive it directly. All DSP is original.
//
// Signal flow (from the original pedal's manual; the interpretations are in docs/DESIGN.md):
//
//   in ──┬───────────────────────────────────────────── dry (analog on the pedal: never clocked) ──┐
//        │                                                                                         │ MIX
//        └─► resampler ─► [ CLOCK-rate core ]  ─► reconstruction ─► GLUE ─► VOLUME ──────────────────┴─► out
//                          │
//                          ├─ MICRO-LOOPER (always listening: records input + wet output while bypassed)
//                          │     BURST  onset-sliced steps; loud input scrambles the pattern
//                          │     RADIO  five stations (Tape, Ambient, Orchestral, Shoegaze, Dance), static between
//                          │     MASK   loud parts of the loop are disguised (reverse, octaves, robot, crush, smear)
//                          │
//                          ├─ ROUTING: the wet channel hears the input, input + loop, or the loop
//                          │
//                          └─ WET CHANNEL
//                                SOUP   a reverb that is analysed into 12 bands and resynthesised by oscillators that
//                                       follow the pitch heard in each band (MODIFY: synthetic)
//                                RELAY  a fixed number of equal-volume repeats (no decay); max = infinite, piles up
//                                FLIP   a harmoniser: up to four notes of a 48-chord table, entering one after another
//
//   CROSS: one channel's envelope modulates the other's amplitude and pitch (CROSS INPUT picks who drives whom).
//   EQ: a tilt on the wet channel, the loop, or both. GLUE: the end-of-chain saturator / destroyer (DRY GLUE: dry too).
//
// CLOCK is the sample rate of the core: 2k..64k in the pedal's eleven harmonised steps (or continuous with SMOOTH).
// Buffers count core samples, so halving the clock halves the speed and doubles the length of loops and echoes.
// All knob values are the pedal's MIDI values (0..127 floats), so a value here equals the CC value on the pedal.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace bad {

constexpr int kLoopMax = 65536;          // FULL loop buffer, core samples (power of two): 1 s at 64k, 32 s at 2k
constexpr int kLoopHalf = 32768;         // HALF dip switch: half the loop length
constexpr int kWetMax = 131072;          // wet ring (Relay, Flip), core samples (power of two)
constexpr int kFdnMax = 8192;            // Soup's feedback delay lines (power of two)
constexpr int kModMax = 1024;            // CROSS pitch-modulation delay (power of two)
constexpr int kHicMax = 32768;           // BENT Hiccup ring, host samples (power of two)
constexpr int kBands = 12;               // Soup analysis / resynthesis bands
constexpr float kPi = 3.14159265358979f;

// ----------------------------------------------------------------------------------------------------------------
// Pedal value tables. Upper bound of each step, inclusive.
// ----------------------------------------------------------------------------------------------------------------
constexpr int kNumClockSteps = 11;
constexpr float kClockHz[kNumClockSteps] = { 2000, 3000, 4000, 6000, 8000, 12000, 16000, 24000, 32000, 48000, 64000 };
constexpr int kClockTop[kNumClockSteps] = { 4, 15, 28, 40, 53, 69, 83, 95, 109, 121, 127 };
constexpr const char* kClockName[kNumClockSteps] = { "2k", "3k", "4k", "6k", "8k", "12k", "16k", "24k", "32k", "48k", "64k" };

// Radio station Tape: LENGTH = speed and direction
constexpr int kTapeTop[8] = { 4, 23, 42, 61, 84, 97, 119, 127 };
constexpr float kTapeSpeed[8] = { -4.0f, -2.0f, -1.0f, -0.5f, 0.5f, 1.0f, 2.0f, 4.0f };
constexpr const char* kTapeName[8] = { "4x Rev", "2x Rev", "1x Rev", ".5x Rev", ".5x Fwd", "1x Fwd", "2x Fwd", "4x Fwd" };

constexpr int kSyncTimeTop[6] = { 12, 36, 61, 84, 110, 127 };   // synced TIME (Relay): note values in quarter notes
constexpr float kSyncTimeQ[6] = { 0.125f, 0.25f, 1.0f / 3.0f, 0.5f, 0.75f, 1.0f };
constexpr const char* kSyncTimeName[6] = { "1/32", "1/16", "1/8T", "1/8", "1/8D", "1/4" };
constexpr int kNumDivs = 8;                                     // clock division: what one host beat counts as
constexpr float kDivQ[kNumDivs] = { 0.125f, 0.25f, 1.0f / 3.0f, 0.5f, 0.75f, 1.0f, 2.0f, 4.0f };
constexpr const char* kDivName[kNumDivs] = { "1/32", "1/16", "1/8T", "1/8", "1/8D", "1/4", "1/2", "1/1" };

// Soup STEP RATE (MIDI page, 0.2.0): how fast the synthetic Soup steps its spectrum (sample and hold).
// 0 = Auto (the pedal: wet MODIFY 100..127 sets it, 90 ms .. 20 ms, smooth below 100). 1..127 = always stepped while
// the synth is heard, slow to fast: free 250 ms .. 12 ms, or with MIDI Clock "Follow" a note value at the MPC tempo.
constexpr int kNumStepSync = 8;
constexpr float kStepSyncQ[kNumStepSync] = { 1.0f, 0.5f, 1.0f / 3.0f, 0.25f, 1.0f / 6.0f, 0.125f, 1.0f / 12.0f, 0.0625f };
constexpr const char* kStepSyncName[kNumStepSync] = { "1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32", "1/32T", "1/64" };
inline bool stepAuto(float v) { return v < 0.5f; }
inline float stepFreeSec(float v) { return 0.250f * std::pow(0.048f, std::clamp((v - 1.0f) / 126.0f, 0.0f, 1.0f)); }
inline int stepSyncIdx(float v) { return std::clamp((int)((v - 1.0f) * (float)kNumStepSync / 127.0f), 0, kNumStepSync - 1); }

// Radio: the five stations across looper MODIFY (MIDI manual CC19 positions)
constexpr int kNumStations = 5;
constexpr float kStationAt[kNumStations] = { 0.0f, 32.0f, 63.0f, 97.0f, 127.0f };
constexpr const char* kStationName[kNumStations] = { "Tape", "Ambient", "Orchestral", "Shoegaze", "Dance" };
enum Station { kStTape, kStAmbient, kStOrch, kStShoe, kStDance };

// Mask: LENGTH picks the disguise
constexpr int kNumMasks = 6;
constexpr const char* kMaskName[kNumMasks] = { "Reverse", "Oct Down", "Oct Up", "Robot", "Crush", "Smear" };
inline int maskOf(float length) { return std::clamp((int)(std::clamp(length, 0.0f, 127.0f) / 127.0f * (float)kNumMasks), 0, kNumMasks - 1); }

// Burst: LENGTH = step size (fraction of each slice played before the next step)
constexpr int kNumBurstSizes = 5;
constexpr float kBurstSize[kNumBurstSizes] = { 0.125f, 0.25f, 0.5f, 0.75f, 1.0f };
constexpr const char* kBurstName[kNumBurstSizes] = { "1/8 Step", "1/4 Step", "1/2 Step", "3/4 Step", "Full Step" };
inline int burstOf(float length) { return std::clamp((int)(std::clamp(length, 0.0f, 127.0f) / 127.0f * (float)kNumBurstSizes), 0, kNumBurstSizes - 1); }

// Relay: MODIFY = number of repeats 1..12, the last step = infinite
constexpr int kRelayInf = 12;
inline int relayRepeats(float modW) { return std::clamp((int)(std::clamp(modW, 0.0f, 127.0f) / 128.0f * 13.0f) + 1, 1, kRelayInf + 1); }

// Flip: 48 chords built from -Oct, -5th, -4th, +4th, +5th, +Oct; one to four notes, more notes further clockwise
// (6 single notes, 15 pairs, 15 triads, 12 four-note chords). Bit k of a chord mask = kFlipSemi[k].
constexpr int kNumChords = 48;
constexpr int kFlipSemi[6] = { -12, -7, -5, 5, 7, 12 };
constexpr const char* kFlipName[6] = { "-8va", "-5", "-4", "+4", "+5", "+8va" };
inline int popcount6(int m) { int c = 0; for (int k = 0; k < 6; ++k) c += (m >> k) & 1; return c; }
inline int chordMask(int idx)
{
    static const int take[5] = { 0, 6, 15, 15, 12 };
    idx = std::clamp(idx, 0, kNumChords - 1);
    for (int notes = 1; notes <= 4; ++notes)
    {
        int seen = 0;
        for (int m = 1; m < 64; ++m)
        {
            if (popcount6(m) != notes) continue;
            if (seen >= take[notes]) break;
            if (idx == 0) return m;
            --idx; ++seen;
        }
    }
    return 1;
}
inline int chordOf(float modW) { return std::clamp((int)(std::clamp(modW, 0.0f, 127.0f) / 128.0f * (float)kNumChords), 0, kNumChords - 1); }

template <int N>
inline int stepOf(const int (&top)[N], float v)
{
    const int iv = (int)std::lround(std::clamp(v, 0.0f, 127.0f));
    for (int i = 0; i < N; ++i) if (iv <= top[i]) return i;
    return N - 1;
}

inline float clockHz(float v, bool smooth)
{
    if (smooth) return 2000.0f * std::pow(32.0f, std::clamp(v, 0.0f, 127.0f) / 127.0f);
    return kClockHz[stepOf(kClockTop, v)];
}

// Ramping waveform morph: Triangle 0-14, Square 15-54, Sine 55-80, Random 81-126, Smooth Random 127.
inline float waveMorph(float v)
{
    static const float anchors[5] = { 7.0f, 34.5f, 67.5f, 103.5f, 127.0f };
    v = std::clamp(v, 0.0f, 127.0f);
    if (v <= anchors[0]) return 0.0f;
    for (int i = 0; i < 4; ++i)
        if (v <= anchors[i + 1]) return (float)i + (v - anchors[i]) / (anchors[i + 1] - anchors[i]);
    return 4.0f;
}

// Effect volume (CC30): noon = unity, 0 = silent, max = about +9 dB.
inline float volumeGain(float v) { v = std::clamp(v, 0.0f, 127.0f); return std::pow(v / 64.0f, 1.5f); }
// Relay TIME (free running): the spacing of the repeats in core samples.
inline float relayFromKnob(float time) { return 256.0f * std::pow(65536.0f / 256.0f, std::clamp(time, 0.0f, 127.0f) / 127.0f); }
// Flip TIME: the lag between harmony notes, seconds (0 = all at once).
inline float flipLagSec(float time) { const float t = std::clamp(time, 0.0f, 127.0f) / 127.0f; return 0.75f * t * t; }
// Soup TIME: decay (RT60), seconds.
inline float soupDecaySec(float time) { return 0.4f * std::pow(75.0f, std::clamp(time, 0.0f, 127.0f) / 127.0f); }

// ----------------------------------------------------------------------------------------------------------------
// Small helpers
// ----------------------------------------------------------------------------------------------------------------
struct Rng
{
    uint32_t s = 0x9E3779B9u;
    float next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (float)(s >> 8) * (1.0f / 8388608.0f) - 1.0f; }   // -1..1
    float uni() { return 0.5f * next() + 0.5f; }
};

inline float softClip(float x)   // transparent below ~0.5, never above 1
{
    if (x > -0.25f && x < 0.25f) return x * (1.0f - 0.2963f * x * x);
    x = std::clamp(x, -3.0f, 3.0f);
    return x * (27.0f + x * x) / (27.0f + 9.0f * x * x);
}

inline float clampAudio(float x) { return x > 4.0f ? 4.0f : (x < -4.0f ? -4.0f : (x == x ? x : 0.0f)); }

template <int SIZE>
struct Allpass   // Schroeder allpass, integer delay
{
    float buf[SIZE] = {};
    int w = 0;
    float run(float x, int d, float g)
    {
        d = std::clamp(d, 1, SIZE - 1);
        int r = w - d; if (r < 0) r += SIZE;
        const float y = buf[r];
        const float v = x + g * y;
        buf[w] = v;
        if (++w == SIZE) w = 0;
        return y - g * v;
    }
    void clear() { std::memset(buf, 0, sizeof buf); w = 0; }
};

// Grain window, ph 0..1: two grains half a period apart sum to exactly 1, without a sin() per sample.
inline float hann(float ph)
{
    float t = ph < 0.5f ? 2.0f * ph : 2.0f - 2.0f * ph;
    t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
    return t * t * (3.0f - 2.0f * t);
}

// ----------------------------------------------------------------------------------------------------------------
// Settings for one block. Knobs are 0..127 pedal values, after ramping.
// ----------------------------------------------------------------------------------------------------------------
enum WetMode { kSoup, kRelay, kFlip };
enum Routing { kRouteIn, kRouteInLoop, kRouteLoop };
enum LoopMode { kBurst, kRadio, kMask };
enum Sync { kSyncLoopToWet, kSyncNone, kSyncWetToLoop };
enum SpreadSolo { kSpreadWetOnly, kSpreadBoth, kSpreadLoopOnly };
enum CrossIn { kCrossWetToLoop, kCrossInput, kCrossLoopToWet };
enum EqTarget { kEqWet, kEqBoth, kEqLoop };
enum HopMode { kHopFifths, kHopOctaves, kHopChaos };

struct Settings
{
    float time = 64, modW = 64, mix = 64, clock = 127, length = 127, modL = 64;
    int wetMode = kSoup, routing = kRouteIn, loopMode = kBurst;
    bool wetOn = false, loopOn = false;
    float cross = 0, eq = 64, balance = 64, glue = 20, fade = 127, blend = 0, volume = 64;
    int sync = kSyncNone, spreadSolo = kSpreadBoth, crossIn = kCrossInput, eqTarget = kEqWet;
    bool half = false, freeze = false, overdub = false;
    bool miso = false, spread = false, dryKill = false, trails = false, smooth = false, dryGlue = false;
    double quarterSec = 0.0;                  // > 0: Relay TIME follows the host tempo (seconds per quarter note)
    float divWet = 1.0f, divLoop = 1.0f;      // quarter notes per beat (clock division)
    double tapSec = 0.0;                      // > 0: tap tempo sets the Relay time
    float stepSec = 0.0f;                     // > 0: Soup STEP RATE, seconds per spectrum step (0 = Auto)
    // BENT page: all of these do nothing while bend is false (the stock pedal).
    bool bend = false;
    float bHop = 0, bWarble = 0, bHowl = 0, bBleed = 0, bFry = 0, bHiccup = 0;   // 0..127
    int bHopMode = kHopFifths;
};

// ----------------------------------------------------------------------------------------------------------------
// The engine
// ----------------------------------------------------------------------------------------------------------------
class Engine
{
public:
    enum LoopState { kListening, kPlaying };

    Engine()
    {
        loopL_.assign(kLoopMax, 0.0f); loopR_.assign(kLoopMax, 0.0f);
        wetL_.assign(kWetMax, 0.0f);  wetR_.assign(kWetMax, 0.0f);
        for (auto& f : fdn_) f.assign(kFdnMax, 0.0f);
        hicL_.assign(kHicMax, 0.0f); hicR_.assign(kHicMax, 0.0f);
        Rng r{ 0x2468ACE1u };
        for (int b = 0; b < kBands; ++b) bandDetune_[b] = 1.0f + 0.006f * r.next();
    }

    void prepare(float fs)
    {
        fs_ = fs > 1000.0f && fs < 400000.0f ? fs : 48000.0f;
        reset();
    }

    void reset()
    {
        std::fill(loopL_.begin(), loopL_.end(), 0.0f); std::fill(loopR_.begin(), loopR_.end(), 0.0f);
        clearWet();
        acc_ = 0.0; inPrevL_ = inPrevR_ = 0.0f;
        y0L_ = y0R_ = y1L_ = y1R_ = 0.0f;
        lpL1_ = lpL2_ = lpR1_ = lpR2_ = 0.0f;
        dcXL_ = dcXR_ = dcYL_ = dcYR_ = 0.0f;
        lw_ = 0; state_ = kListening; loopLen_ = kLoopMax; loopStart_ = 0; pos_ = 0.0;
        loopGain_ = 0.0f; wetInGain_ = 0.0f; wetOutGain_ = 1.0f; dryGain_ = 1.0f; effGain_ = 0.0f; postGain_ = 1.0f;
        prevWetOn_ = prevLoopOn_ = false; wetSilent_ = true;
        envIn_ = envWet_ = envLoop_ = 0.0f;
        govIn_ = govRef_ = govOut_ = 0.0f; govGain_ = 1.0f;
        fcSmooth_ = fcTarget_;
        lastWetOutL_ = lastWetOutR_ = 0.0f;
        std::memset(modWL_, 0, sizeof modWL_); std::memset(modWR_, 0, sizeof modWR_);
        std::memset(modLL_, 0, sizeof modLL_); std::memset(modLR_, 0, sizeof modLR_);
        modW_ = 0; crossEnvS_ = 0.0f;
        eqWL_ = eqWR_ = eqLL_ = eqLR_ = EqState{};
        resetLoopVoices();
        // BENT
        bendMul_ = 1.0f; bendCtl_ = 0; hopMul_ = 1.0f; hopTimer_ = 0; warblePh_ = 0.0f; warbleRw_ = 0.0f; warbleRate_ = 6.0f;
        lastOutL_ = lastOutR_ = 0.0f; fryEnv_ = 0.0f; fryBias_ = 0.0f; fryMute_ = 0; fryOpen_ = true;
        hicW_ = 0; hicLeft_ = 0; hicLen_ = 0; hicPos_ = 0; hicStart_ = 0;
        std::fill(hicL_.begin(), hicL_.end(), 0.0f); std::fill(hicR_.begin(), hicR_.end(), 0.0f);
    }

    // --- read-outs ------------------------------------------------------------------------------------------------
    LoopState loopState() const { return state_; }
    float clockNow() const { return fc_; }
    int bufLen() const { return s_.half ? kLoopHalf : kLoopMax; }
    int loopLength() const { return loopLen_; }
    int burstSteps() const { return nSlices_; }
    float loopSeconds() const { return (float)(state_ == kPlaying ? loopLen_ : bufLen()) / std::max(fc_, 1.0f); }

    void set(const Settings& s)
    {
        if (s.loopOn && !prevLoopOn_) engageLoop(s);
        if (!s.loopOn && prevLoopOn_) state_ = kListening;
        if (s.wetOn && !prevWetOn_ && !s.trails) clearWet();
        prevLoopOn_ = s.loopOn; prevWetOn_ = s.wetOn;
        s_ = s;
        if (!s_.bend) { bendMul_ = 1.0f; hopMul_ = 1.0f; }
        if (!s_.loopOn) state_ = kListening;
        fcTarget_ = clockHz(s.clock, s.smooth);
        if (fcSmooth_ <= 0.0f) fcSmooth_ = fcTarget_;
        if (!s.smooth) fcSmooth_ = fcTarget_;
        if (fc_ <= 0.0f) { fc_ = fcTarget_; updateCoefs(); }
        blockSetup();
    }

    // In place is fine: each frame's input is read before its output is written.
    void process(const float* inL, const float* inR, float* outL, float* outR, int n)
    {
        const float m = std::clamp(s_.mix / 127.0f, 0.0f, 1.0f);
        const bool anyOn = s_.wetOn || s_.loopOn;
        // level-matched, 2026-12-14: dry and effect used to be BOTH at full level at noon, which sums ~3 dB louder than
        // the input in the middle of the knob (wet_check: +2.9 dB at MIX 64 on every program). The two legs are now
        // normalised to equal power, so the crossover stays where it was (dry full left of noon, effect full right of
        // it) but the sum never exceeds the input: -3 dB each at noon.
        const float dryRaw = s_.dryKill ? 0.0f : (anyOn ? std::min(1.0f, 2.0f * (1.0f - m)) : 1.0f);
        const float effRaw = std::min(1.0f, 2.0f * m);
        const float legNorm = anyOn ? 1.0f / std::max(1.0f, std::sqrt(dryRaw * dryRaw + effRaw * effRaw)) : 1.0f;
        const float dryT = dryRaw * legNorm;
        // level-matched, 2026-12-06: with DRY GLUE the volume used to act only on the effect, so at MIX 0 (a stereo
        // saturator) the knob did nothing and the crushed output could not be trimmed. Now VOLUME follows the
        // GLUE stage there (volume 64 = unity, as before).
        const float volG = volumeGain(s_.volume);
        const float effT = effRaw * legNorm * (s_.dryGlue ? 1.0f : volG);
        const float postT = s_.dryGlue ? volG : 1.0f;
        const float sm = 1.0f - std::exp(-1.0f / (0.010f * fs_));   // 10 ms gain smoothing (host rate)
        const float smClock = 1.0f - std::exp(-1.0f / (0.030f * fs_));
        // Wet-level governor (2026-12-14): the effect may never be louder than what went in. Short-term power of the
        // input and of the effect leg are tracked alike (400 ms); the effect is pulled down when its power exceeds the
        // held input power (the hold decays over ~4 s, so reverb tails, a frozen wet channel and a playing loop keep
        // their level, but cannot climb above what was played). Skipped for the BENT HOWL feedback (meant to scream).
        const float aMs = 1.0f - std::exp(-1.0f / (0.400f * fs_));
        const float refDecay = std::exp(-1.0f / (4.0f * fs_));
        const float gAtk = 1.0f - std::exp(-1.0f / (0.030f * fs_)), gRel = 1.0f - std::exp(-1.0f / (0.400f * fs_));
        const bool govHold = s_.freeze || state_ == kPlaying || s_.loopOn;
        const bool govOff = s_.bend && s_.bHowl > 0.5f;
        for (int i = 0; i < n; ++i)
        {
            float xL = inL[i];
            float xR = s_.miso ? xL : inR[i];
            const float dL = xL, dR = xR;   // the dry signal (the pedal's analog path)
            if (s_.bend)
            {
                if (--bendCtl_ <= 0) bendControl(xL, xR);
                if (s_.bHowl > 0.5f)
                {   // HOWL: the output jack wired back to the input
                    xL = clampAudio(xL + howlG_ * lastOutL_);
                    xR = clampAudio(xR + howlG_ * lastOutR_);
                }
            }
            // clock
            if (s_.smooth) fcSmooth_ += smClock * (fcTarget_ - fcSmooth_);
            fc_ = s_.smooth ? fcSmooth_ : fcTarget_;
            if (s_.bend) fc_ = std::clamp(fc_ * bendMul_, 100.0f, 70000.0f);
            if (--coefCtl_ <= 0)
            {   // coefficients follow the clock at most every 16 samples (and only when it moved 0.2 %)
                coefCtl_ = 16;
                if (std::fabs(fc_ - coefFc_) > 0.002f * coefFc_) updateCoefs();
            }
            const double step = (double)fc_ / (double)fs_;
            acc_ += step;
            while (acc_ >= 1.0)
            {
                acc_ -= 1.0;
                const float t = (float)(1.0 - acc_ / step);   // the core sample falls between two host samples
                const float cL = inPrevL_ + (xL - inPrevL_) * t;
                const float cR = inPrevR_ + (xR - inPrevR_) * t;
                float yL, yR;
                coreTick(cL, cR, yL, yR);
                y0L_ = y1L_; y0R_ = y1R_; y1L_ = yL; y1R_ = yR;
            }
            inPrevL_ = xL; inPrevR_ = xR;
            const float ft = (float)acc_;
            float eL = y0L_ + (y1L_ - y0L_) * ft;
            float eR = y0R_ + (y1R_ - y0R_) * ft;
            lpL1_ += recon_ * (eL - lpL1_); lpL2_ += recon_ * (lpL1_ - lpL2_); eL = lpL2_;
            lpR1_ += recon_ * (eR - lpR1_); lpR2_ += recon_ * (lpR1_ - lpR2_); eR = lpR2_;
            dryGain_ += sm * (dryT - dryGain_);
            effGain_ += sm * (effT - effGain_);
            postGain_ += sm * (postT - postGain_);
            // input power (what the player sent) and the held reference
            govIn_ += aMs * (0.5f * (dL * dL + dR * dR) - govIn_);
            govRef_ = govHold ? std::max(govRef_, govIn_) : std::max(govIn_, govRef_ * refDecay);
            float oL, oR;
            if (s_.dryGlue)
            {   // DRY GLUE: the whole output goes through GLUE (MIX at 0 = a stereo saturator)
                oL = dL * dryGain_ + eL * effGain_;
                oR = dR * dryGain_ + eR * effGain_;
                glue(oL, oR);
                if (s_.bend) bentOut(oL, oR);
                oL *= postGain_; oR *= postGain_;
                govern(oL, oR, govOut_, govGain_, govOff, aMs, gAtk, gRel);
            }
            else
            {
                glue(eL, eR);
                if (s_.bend) bentOut(eL, eR);
                govern(eL, eR, govOut_, govGain_, govOff, aMs, gAtk, gRel);   // the effect leg only; the dry stays untouched
                oL = dL * dryGain_ + eL * effGain_;
                oR = dR * dryGain_ + eR * effGain_;
            }
            lastOutL_ = oL; lastOutR_ = oR;
            outL[i] = oL;
            outR[i] = oR;
        }
    }

    // Pulls l/r down so that their short-term power does not exceed the held input power (see process()).
    void govern(float& l, float& r, float& ms, float& g, bool off, float aMs, float gAtk, float gRel)
    {
        ms += aMs * (0.5f * (l * l + r * r) - ms);
        const float want = off ? 1.0f : std::min(1.0f, std::sqrt(govRef_ / (ms + 1e-12f)));
        g += (want < g ? gAtk : gRel) * (want - g);
        l *= g; r *= g;
    }

    // Length the wet channel's TIME stands for, in core samples (Sync: the loop follows the wet channel).
    float wetTimeSamples() const
    {
        switch (s_.wetMode)
        {
            case kSoup: return soupDecaySec(s_.time) * std::max(fc_, 1000.0f);
            case kRelay: return relayTarget();
            default:
            {
                const float lag = flipLagSec(s_.time) * std::max(fc_, 1000.0f);
                return lag > 64.0f ? 4.0f * lag : 8.0f * flipWindow_;
            }
        }
    }

private:
    // ===== GLUE: the end-of-chain saturator / destroyer ===========================================================
    // Low: warm asymmetric saturation. Past ~55 %: wave folding and fewer bits ("destroyer"). A DC blocker follows.
    void glue(float& l, float& r)
    {
        l = glueOne(l); r = glueOne(r);
        const float yl = l - dcXL_ + 0.9995f * dcYL_; dcXL_ = l; dcYL_ = yl; l = yl;
        const float yr = r - dcXR_ + 0.9995f * dcYR_; dcXR_ = r; dcYR_ = yr; r = yr;
    }
    float glueOne(float x) const
    {
        float y = softClip(x * glueDrive_ + glueBias_) - glueBias0_;
        if (glueDestroy_ > 0.0f)
        {
            const float z = y * (1.0f + 2.5f * glueDestroy_);
            float t = z + 1.0f;
            t -= 4.0f * std::floor(t * 0.25f);
            const float folded = (t < 2.0f ? t : 4.0f - t) - 1.0f;
            y += (folded - y) * glueDestroy_;
            y = std::nearbyint(y * glueQ_) / glueQ_;
        }
        return y * glueMakeup_;
    }

    // ===== core tick at the clock rate ===========================================================================
    void coreTick(float xL, float xR, float& yL, float& yR)
    {
        const float sm = smCore_;
        const float aIn = std::fabs(xL) + std::fabs(xR);
        envIn_ += (aIn > envIn_ ? envAtk_ : envRel_) * (aIn - envIn_);

        // --- micro-looper ---
        float lL = 0.0f, lR = 0.0f;
        loopGain_ += sm * ((s_.loopOn ? 1.0f : 0.0f) - loopGain_);
        if (state_ == kListening)
        {   // always listening: the input and whatever the wet channel is making
            loopL_[lw_] = xL + lastWetOutL_;
            loopR_[lw_] = xR + lastWetOutR_;
            lw_ = (lw_ + 1) & (kLoopMax - 1);
        }
        else loopTick(xL, xR, lL, lR);
        lL *= loopGain_; lR *= loopGain_;
        const float aLoop = std::fabs(lL) + std::fabs(lR);
        envLoop_ += (aLoop > envLoop_ ? envAtk_ : envRel_) * (aLoop - envLoop_);

        // --- CROSS onto the loop (driven by the wet channel or the input) ---
        if (crossAmt_ > 0.0f && s_.crossIn != kCrossLoopToWet)
            crossMod(modLL_, modLR_, lL, lR, s_.crossIn == kCrossInput ? envIn_ : envWet_);
        if (eqLoop_) { eqRun(eqLL_, lL); eqRun(eqLR_, lR); }

        // --- routing into the wet channel ---
        float wiL = xL, wiR = xR;
        const bool both = s_.wetOn && s_.loopOn;
        bool loopThroughWet = false;
        if (both)
        {
            if (s_.routing == kRouteInLoop) { wiL = xL + lL; wiR = xR + lR; loopThroughWet = true; }
            else if (s_.routing == kRouteLoop) { wiL = lL; wiR = lR; loopThroughWet = true; }
        }
        if (bleed_ > 0.0f) { wiL += bleed_ * lR; wiR += bleed_ * lL; }   // BENT Bleed: loop RAM crosstalk
        wetInGain_ += sm * (((s_.wetOn && !s_.freeze) ? 1.0f : 0.0f) - wetInGain_);
        wiL *= wetInGain_; wiR *= wetInGain_;

        // --- wet channel ---
        float wL = 0.0f, wR = 0.0f;
        const bool wetAlive = s_.wetOn || (s_.trails && !wetSilent_) || wetOutGain_ > 1e-4f;
        if (wetAlive)
        {
            const bool fr = s_.freeze && s_.wetOn;
            switch (s_.wetMode)
            {
                case kSoup: soupTick(wiL, wiR, fr, wL, wR); break;
                case kRelay: relayTick(wiL, wiR, fr, wL, wR); break;
                default: flipTick(wiL, wiR, fr, wL, wR); break;
            }
            if (eqWet_) { eqRun(eqWL_, wL); eqRun(eqWR_, wR); }
            const float outT = (s_.wetOn || s_.trails) ? 1.0f : 0.0f;
            wetOutGain_ += sm * (outT - wetOutGain_);
            wL *= wetOutGain_; wR *= wetOutGain_;
            const float lvl = std::fabs(wL) + std::fabs(wR);
            silentCount_ = lvl > 1e-5f ? 0 : silentCount_ + 1;
            wetSilent_ = silentCount_ > 4096;
        }
        const float aWet = std::fabs(wL) + std::fabs(wR);
        envWet_ += (aWet > envWet_ ? envAtk_ : envRel_) * (aWet - envWet_);
        // --- CROSS onto the wet channel (driven by the loop or the input) ---
        if (crossAmt_ > 0.0f && s_.crossIn != kCrossWetToLoop)
            crossMod(modWL_, modWR_, wL, wR, s_.crossIn == kCrossInput ? envIn_ : envLoop_);
        modW_ = (modW_ + 1) & (kModMax - 1);
        lastWetOutL_ = wL; lastWetOutR_ = wR;

        // --- a loop that went through the wet channel is replaced by its wet version (BLEND mixes it back) ---
        if (loopThroughWet)
        {
            const float b = std::clamp(s_.blend / 127.0f, 0.0f, 1.0f);
            lL *= b; lR *= b;
        }
        const float b = std::clamp(s_.balance / 127.0f, 0.0f, 1.0f);
        const float wetBal = std::min(1.0f, 2.0f * (1.0f - b)), loopBal = std::min(1.0f, 2.0f * b);
        yL = wL * wetBal + lL * loopBal;
        yR = wR * wetBal + lR * loopBal;
        if (bleed_ > 0.0f && state_ == kPlaying)
        {   // BENT Bleed, the other way: the wet output leaks into the loop RAM at the playhead
            const int i = loopIndex(pos_);
            loopL_[i] = clampAudio(loopL_[i] * 0.9995f + 0.25f * bleed_ * wL);
            loopR_[i] = clampAudio(loopR_[i] * 0.9995f + 0.25f * bleed_ * wR);
        }
    }

    // CROSS: the modulator's envelope opens the target's level (a sidechain "follow") and bends its pitch through a
    // short delay whose length follows the envelope (a hit pulls the pitch down, the release lets it back up).
    void crossMod(float* bufL, float* bufR, float& l, float& r, float env)
    {
        const float e = std::min(1.0f, 2.5f * env);
        crossEnvS_ += crossSm_ * (e - crossEnvS_);
        bufL[modW_] = l; bufR[modW_] = r;
        const float d = 2.0f + crossAmt_ * 160.0f * crossEnvS_;
        const float rp = (float)(modW_ + kModMax) - d;
        const int i0 = (int)rp;
        const float f = rp - (float)i0;
        const int a = i0 & (kModMax - 1), bb = (i0 + 1) & (kModMax - 1);
        const float pl = bufL[a] + (bufL[bb] - bufL[a]) * f;
        const float pr = bufR[a] + (bufR[bb] - bufR[a]) * f;
        const float g = 1.0f - crossAmt_ + crossAmt_ * e;
        l = pl * g; r = pr * g;
    }

    // EQ: a tilt. Below noon a low-pass closes (removes highs), above noon a high-pass opens (removes lows).
    struct EqState { float lp1 = 0, lp2 = 0, hp = 0, hpx = 0; };
    void eqRun(EqState& st, float& x) const
    {
        if (eqMode_ < 0)
        {
            st.lp1 += eqA_ * (x - st.lp1); st.lp2 += eqA_ * (st.lp1 - st.lp2); x = st.lp2;
        }
        else if (eqMode_ > 0)
        {
            const float y = eqR_ * (st.hp + x - st.hpx); st.hpx = x; st.hp = y;
            x = y;
        }
    }

    void updateCoefs()
    {
        if (!(fc_ >= 100.0f && fc_ <= 70000.0f)) fc_ = std::clamp(fcTarget_ > 0.0f ? fcTarget_ : 64000.0f, 100.0f, 70000.0f);
        coefFc_ = fc_;
        smCore_ = 1.0f - std::exp(-1.0f / (0.005f * fc_));     // 5 ms
        recon_ = 1.0f - std::exp(-2.0f * kPi * std::min(0.42f * fc_, 0.45f * fs_) / fs_);
        envAtk_ = 1.0f - std::exp(-1.0f / (0.002f * fc_));
        envRel_ = 1.0f - std::exp(-1.0f / (0.080f * fc_));
        crossSm_ = 1.0f - std::exp(-1.0f / (0.004f * fc_));
        // Soup bands: band-pass analysis filters (RBJ, constant 0 dB peak, Q 3: neighbours overlap at about -4 dB, so
        // every partial between 150 Hz and 7.5 kHz lands in at least one band). The resynthesis oscillators do not sit
        // on these centres: each follows the pitch its band hears (soupTick), so the synth plays the notes played.
        for (int b = 0; b < kBands; ++b)
        {
            const float hz = bandCentre(b);
            const bool live = hz < 0.42f * fc_;
            bandLive_[b] = live;
            if (!live) continue;
            const float w = 2.0f * kPi * hz / fc_;
            const float alpha = std::sin(w) / (2.0f * 3.0f);
            const float a0 = 1.0f + alpha;
            bp_[b].b0 = alpha / a0; bp_[b].a1 = -2.0f * std::cos(w) / a0; bp_[b].a2 = (1.0f - alpha) / a0;
            setOsc(b);
        }
        flipWindow_ = std::max(64.0f, 0.045f * fc_);
        fdnLp_ = 1.0f - std::exp(-2.0f * kPi * std::min(6500.0f, 0.45f * fc_) / fc_);
        for (int k = 0; k < 4; ++k)
            fdnLen_[k] = std::clamp((int)(kFdnMs[k] * 0.001f * fc_), 8, kFdnMax - 2);
        clockExtras();
        blockSetup();
    }

public:
    // Per-block constants that depend on parameters (and the clock).
    void blockSetup()
    {
        const float fc = std::max(fc_ > 0 ? fc_ : fcTarget_, 100.0f);
        xfInc_ = 1.0f / std::max(64.0f, 0.040f * fc);
        // Soup
        const float rt = std::max(0.05f, soupDecaySec(s_.time));
        for (int k = 0; k < 4; ++k) fdnG_[k] = std::exp2(-9.966f * (float)fdnLen_[k] / (rt * fc));
        const float rel = 0.05f * std::pow(80.0f, std::clamp(s_.time / 127.0f, 0.0f, 1.0f));   // 50 ms .. 4 s
        bandRel_ = 1.0f - std::exp(-1.0f / (rel * fc));
        bandAtk_ = 1.0f - std::exp(-1.0f / (0.006f * fc));
        const float mw = std::clamp(s_.modW / 127.0f, 0.0f, 1.0f);
        soupSynth_ = std::clamp((mw - 0.12f) / 0.75f, 0.0f, 1.0f);
        soupFrame_ = mw > 0.78f ? (int)(fc * (0.090f - 0.07f * (mw - 0.78f) / 0.22f)) : 0;   // stepped spectra
        if (s_.stepSec > 0.0f) soupFrame_ = std::max(16, (int)(fc * std::clamp(s_.stepSec, 0.005f, 4.0f)));   // STEP RATE
        if (frameCtr_ > soupFrame_) frameCtr_ = soupFrame_;    // a faster rate takes over at once
        static const float bandPan[kBands] = { -0.2f, 0.5f, -0.7f, 0.3f, -0.4f, 0.8f, -0.9f, 0.6f, -0.3f, 0.9f, -0.6f, 0.2f };
        const float bw = spreadWet() ? 1.0f : 0.35f;
        for (int b = 0; b < kBands; ++b)
        {
            const float p = bandPan[b] * bw;
            bandGL_[b] = std::sqrt(0.5f * (1.0f - p));
            bandGR_[b] = std::sqrt(0.5f * (1.0f + p));
        }
        // Flip
        const int mask = chordMask(chordOf(s_.modW));
        nVoices_ = 0;
        float lag = flipLagSec(s_.time) * fc;
        if (s_.sync == kSyncWetToLoop && state_ == kPlaying)
        {
            static const float fr[6] = { 0.0f, 1.0f / 32, 1.0f / 16, 1.0f / 8, 1.0f / 6, 1.0f / 4 };
            lag = (float)loopLen_ * fr[std::min(5, (int)(std::clamp(s_.time, 0.0f, 127.0f) / 127.0f * 6.0f))];
        }
        lag = std::min(lag, ((float)kWetMax - 6.0f * flipWindow_) / 3.0f);
        for (int k = 0; k < 6; ++k)
        {
            if (!((mask >> k) & 1)) continue;
            Voice& v = voice_[nVoices_];
            v.ratio = std::exp2((float)kFlipSemi[k] / 12.0f);
            v.lag = lag * (float)nVoices_;
            ++nVoices_;
        }
        voiceGain_ = 0.85f / (1.0f + 0.3f * (float)(nVoices_ - 1));
        // EQ
        const float eq = std::clamp(s_.eq, 0.0f, 127.0f);
        eqMode_ = eq < 60.0f ? -1 : (eq > 67.0f ? 1 : 0);
        if (eqMode_ < 0)
        {
            const float hz = 300.0f * std::pow(60.0f, (eq / 60.0f));   // 300 Hz .. 18 kHz
            eqA_ = 1.0f - std::exp(-2.0f * kPi * std::min(hz, 0.45f * fc) / fc);
        }
        else if (eqMode_ > 0)
        {
            const float hz = 20.0f * std::pow(150.0f, (eq - 67.0f) / 60.0f);   // 20 Hz .. 3 kHz
            eqR_ = std::exp(-2.0f * kPi * std::min(hz, 0.45f * fc) / fc);
        }
        eqWet_ = eqMode_ != 0 && s_.eqTarget != kEqLoop;
        eqLoop_ = eqMode_ != 0 && s_.eqTarget != kEqWet;
        // CROSS, GLUE
        crossAmt_ = std::clamp(s_.cross / 127.0f, 0.0f, 1.0f);
        // looper thresholds: BURST MODIFY = sensitivity (-12 .. -66 dB), MASK MODIFY = threshold (-6 .. -54 dB)
        const float ml = std::clamp(s_.modL / 127.0f, 0.0f, 1.0f);
        burstThr_ = std::pow(10.0f, (-12.0f - 54.0f * ml) / 20.0f);
        maskThr_ = std::pow(10.0f, (-6.0f - 48.0f * ml) / 20.0f);
        const float g = std::clamp(s_.glue / 127.0f, 0.0f, 1.0f);
        glueDrive_ = 1.0f + 11.0f * g * g;
        glueBias_ = 0.3f * g;
        glueBias0_ = softClip(glueBias_);
        glueDestroy_ = g > 0.55f ? (g - 0.55f) / 0.45f : 0.0f;
        glueQ_ = std::exp2(11.0f - 8.0f * glueDestroy_);
        glueMakeup_ = 1.0f / (1.0f + 0.9f * g);
        bleed_ = s_.bend ? 0.6f * std::clamp(s_.bBleed / 127.0f, 0.0f, 1.0f) : 0.0f;
    }

private:
    // ===== micro-looper ==========================================================================================
    void resetLoopVoices()
    {
        nSlices_ = 1; stepI_ = 0; stepOff_ = 0.0; stepPos_ = 0.0;
        for (int k = 0; k < 8; ++k) { sliceAt_[k] = 0.0; sliceLen_[k] = 0.0; pattern_[k] = k; rev_[k] = false; }
        tapePos_ = 0.0; ambCenter_ = 0.0; shoeMoment_ = -1.0; dancePos_ = 0.0; danceCtr_ = 0.0; danceIdx_ = 0;
        for (auto& p : orchPos_) p = 0.0;
        for (auto& g : ambG_) g = Grain{};
        for (auto& gs : shoeG_) for (auto& g : gs) g = Grain{};
        for (auto& g : maskG_) g = Grain{};
        ambG_[1].ph = 0.5f; maskG_[1].ph = 0.5f;
        for (auto& gs : shoeG_) gs[1].ph = 0.5f;
        staticLp_ = staticBp1_ = staticBp2_ = 0.0f; whistlePh_ = 0.0f; radioHp_ = radioHpX_ = 0.0f; orchLp_ = orchLpR_ = 0.0f;
        maskEnv_ = 0.0f; maskMix_ = 0.0f; maskOn_ = false; maskAnchor_ = 0.0; crushL_ = crushR_ = 0.0f; crushCtr_ = 0;
        robotC_ = 1.0f; robotS_ = 0.0f; maskSide_ = 0;
    }

    void engageLoop(const Settings& s)
    {
        const int buf = s.half ? kLoopHalf : kLoopMax;
        int len = buf;
        if (s.sync == kSyncLoopToWet)
        {
            const Settings keep = s_; s_ = s;
            len = (int)std::clamp(wetTimeSamples(), 64.0f, (float)buf);
            s_ = keep;
        }
        else if (s.quarterSec > 0.0)
        {   // follow the tempo: the longest power-of-two number of beats that fits the buffer
            const double unit = s.quarterSec * s.divLoop * (double)clockHz(s.clock, s.smooth);
            if (unit >= 32.0 && unit <= buf)
            {
                double l = unit;
                while (l * 2.0 <= buf) l *= 2.0;
                len = (int)l;
            }
        }
        loopLen_ = std::max(len, 64);
        loopStart_ = (lw_ - loopLen_) & (kLoopMax - 1);
        state_ = kPlaying;
        pos_ = 0.0;
        resetLoopVoices();
        analyseBurst();
    }

    // BURST: slice the loop at its strongest onsets (up to 8 steps). Runs once when the loop is engaged
    // (64 energy chunks over at most 65536 samples: well under a millisecond).
    void analyseBurst()
    {
        constexpr int C = 64;
        float e[C];
        const int chunk = std::max(1, loopLen_ / C);
        for (int c = 0; c < C; ++c)
        {
            float acc = 0.0f;
            for (int k = 0; k < chunk; ++k)
            {
                const int i = (loopStart_ + c * chunk + k) & (kLoopMax - 1);
                acc += std::fabs(loopL_[i]) + std::fabs(loopR_[i]);
            }
            e[c] = acc;
        }
        float on[C], mx = 0.0f;
        for (int c = 0; c < C; ++c) { on[c] = std::max(0.0f, e[c] - e[(c + C - 1) % C]); mx = std::max(mx, on[c]); }
        int starts[8] = { 0 };
        int n = 1;
        bool used[C] = {};
        used[0] = true;
        while (n < 8 && mx > 0.0f)
        {
            int best = -1; float bv = 0.12f * mx;
            for (int c = 1; c < C; ++c)
            {
                if (used[c] || on[c] <= bv) continue;
                bool nearOther = false;
                for (int k = 0; k < n; ++k) if (std::abs(starts[k] - c) < 3) nearOther = true;
                if (nearOther) continue;
                best = c; bv = on[c];
            }
            if (best < 0) break;
            used[best] = true;
            starts[n++] = best;
        }
        if (n < 4) { n = 8; for (int k = 0; k < 8; ++k) starts[k] = k * C / 8; }   // no clear hits: an even grid
        std::sort(starts, starts + n);
        nSlices_ = n;
        for (int k = 0; k < n; ++k)
        {
            sliceAt_[k] = (double)starts[k] * chunk;
            const double end = k + 1 < n ? (double)starts[k + 1] * chunk : (double)loopLen_;
            sliceLen_[k] = std::max(32.0, end - sliceAt_[k]);
            pattern_[k] = k; rev_[k] = false;
        }
        stepI_ = 0; stepOff_ = 0.0;
    }

    int loopIndex(double p) const
    {
        double q = p;
        if (q < 0.0 || q >= (double)loopLen_) { q = std::fmod(q, (double)loopLen_); if (q < 0) q += loopLen_; }
        return (loopStart_ + (int)q) & (kLoopMax - 1);
    }
    void readLoop(double p, float& l, float& r) const
    {
        double q = p;
        if (q < 0.0 || q >= (double)loopLen_) { q = std::fmod(q, (double)loopLen_); if (q < 0) q += loopLen_; }
        const int i0 = (int)q;
        const float f = (float)(q - i0);
        const int a = (loopStart_ + i0) & (kLoopMax - 1);
        const int b = (loopStart_ + (i0 + 1 >= loopLen_ ? 0 : i0 + 1)) & (kLoopMax - 1);
        l = loopL_[a] + (loopL_[b] - loopL_[a]) * f;
        r = loopR_[a] + (loopR_[b] - loopR_[a]) * f;
    }

    void overdubAt(double p, float xL, float xR)
    {
        if (!s_.overdub) return;
        const int i = loopIndex(p);
        // FADE: below max the old material decays on every pass while overdubbing (the looper becomes a delay)
        const float f = std::clamp(s_.fade / 127.0f, 0.0f, 1.0f);
        const float k = f >= 0.995f ? 1.0f : 0.45f + 0.55f * std::sqrt(f);
        loopL_[i] = clampAudio(loopL_[i] * k + xL);
        loopR_[i] = clampAudio(loopR_[i] * k + xR);
    }

    bool spreadLoop() const { return s_.spread && s_.spreadSolo != kSpreadWetOnly; }
    bool spreadWet() const { return s_.spread && s_.spreadSolo != kSpreadLoopOnly; }

    struct Grain { float ph = 0.0f; bool active = false; double start = 0.0; };
    // Two Hann grains of G samples reading the loop at `rate`, each re-seeded at `seed` when it starts again.
    void grainPair(Grain* g, double seed, float rate, double G, float& oL, float& oR)
    {
        const float inc = (float)(1.0 / G);
        for (int k = 0; k < 2; ++k)
        {
            if (!g[k].active || g[k].ph >= 1.0f)
            {
                if (g[k].ph >= 1.0f) g[k].ph -= 1.0f;
                g[k].active = true;
                g[k].start = seed;
            }
            float l, r;
            readLoop(g[k].start + (double)rate * (double)g[k].ph * G, l, r);
            const float w = hann(g[k].ph);
            oL += l * w; oR += r * w;
            g[k].ph += inc;
        }
    }

    static void pan(float& l, float& r, float p)   // p -1..1, equal power on the mono sum
    {
        const float mono = 0.5f * (l + r);
        l = mono * std::sqrt(0.5f * (1.0f - p)) * 1.4142f;
        r = mono * std::sqrt(0.5f * (1.0f + p)) * 1.4142f;
    }

    void loopTick(float xL, float xR, float& oL, float& oR)
    {
        const double L = (double)loopLen_;
        if (s_.loopMode == kBurst) { burstTick(xL, xR, oL, oR); return; }
        if (s_.loopMode == kRadio) radioTick(oL, oR);
        else maskTick(oL, oR);
        overdubAt(pos_, xL, xR);
        pos_ += 1.0;
        if (pos_ >= L) pos_ -= L;
    }

    // --- BURST: steps through the onset slices. LENGTH = how much of each slice a step plays; input louder than the
    // MODIFY threshold rewrites the step it lands on (a random slice, sometimes reversed or repeated) and the new
    // pattern stays until the loop is engaged again.
    void burstTick(float xL, float xR, float& oL, float& oR)
    {
        const int n = std::max(1, nSlices_);
        const int sl = pattern_[stepI_ % n];
        const double len = sliceLen_[sl] * (double)kBurstSize[burstOf(s_.length)];
        const double dur = std::max(32.0, len);
        if (stepOff_ >= dur)
        {
            stepOff_ = 0.0;
            stepI_ = (stepI_ + 1) % n;
            if (envIn_ > burstThr_)
            {
                const float u = rng_.uni();
                const int prev = pattern_[(stepI_ + n - 1) % n];
                pattern_[stepI_] = u < 0.2f ? prev : (int)(rng_.uni() * (float)n * 0.999f);
                rev_[stepI_] = rng_.uni() < 0.25f;
            }
        }
        const int s = pattern_[stepI_ % n];
        const double durNow = std::max(32.0, sliceLen_[s] * (double)kBurstSize[burstOf(s_.length)]);
        const double p = rev_[stepI_] ? sliceAt_[s] + durNow - 1.0 - stepOff_ : sliceAt_[s] + stepOff_;
        float l, r;
        readLoop(p, l, r);
        const double fadeN = std::min(48.0, durNow * 0.25);
        float g = 1.0f;
        if (stepOff_ < fadeN) g = (float)(stepOff_ / fadeN);
        else if (durNow - stepOff_ < fadeN) g = (float)((durNow - stepOff_) / fadeN);
        oL = l * g; oR = r * g;
        if (spreadLoop()) pan(oL, oR, (stepI_ & 1) ? 0.75f : -0.75f);
        pos_ = p;
        overdubAt(p, xL, xR);
        stepOff_ += 1.0;
    }

    // --- RADIO: MODIFY tunes across five stations; between them, static and a heterodyne whistle ---------------
    void radioTick(float& oL, float& oR)
    {
        const float tune = std::clamp(s_.modL, 0.0f, 127.0f);
        oL = oR = 0.0f;
        float clean = 0.0f;
        for (int st = 0; st < kNumStations; ++st)
        {
            const float d = std::fabs(tune - kStationAt[st]);
            const float w = std::clamp(1.0f - (d - 3.0f) / 9.0f, 0.0f, 1.0f);   // in tune within +-3, gone by +-12
            if (w <= 0.0f) continue;
            float l = 0.0f, r = 0.0f;
            stationTick(st, l, r);
            oL += w * l; oR += w * r;
            clean = std::max(clean, w);
        }
        // the radio's band: a gentle high-pass on the way out
        const float mono = 0.5f * (oL + oR);
        const float hp = 0.995f * (radioHp_ + mono - radioHpX_);
        radioHpX_ = mono; radioHp_ = hp;
        oL += 0.6f * (hp - mono); oR += 0.6f * (hp - mono);
        // static between stations (a little even on them)
        const float stat = 0.03f + 0.22f * (1.0f - clean);
        const float wn = rng_.next();
        staticBp1_ += 0.35f * (wn - staticBp1_);
        staticBp2_ += 0.08f * (staticBp1_ - staticBp2_);
        float sn = (staticBp1_ - staticBp2_) * 1.6f;
        if (rng_.uni() < 0.0015f) sn += rng_.next() * 0.8f;                          // crackle
        float nearest = 99.0f;
        for (float at : kStationAt) nearest = std::min(nearest, std::fabs(tune - at));
        whistlePh_ += (300.0f + 160.0f * nearest) / std::max(fc_, 100.0f);
        if (whistlePh_ >= 1.0f) whistlePh_ -= 1.0f;
        const float wh = (whistlePh_ < 0.5f ? 4.0f * whistlePh_ - 1.0f : 3.0f - 4.0f * whistlePh_) * 0.25f * (1.0f - clean);
        const float am = 0.5f + 0.5f * std::min(1.0f, 4.0f * envLoop_);
        oL += stat * sn * am + wh * 0.4f;
        oR += stat * sn * am * 0.9f + wh * 0.4f;
        if (spreadLoop())
        {
            panPh_ += 0.2f / std::max(fc_, 100.0f);
            if (panPh_ >= 1.0f) panPh_ -= 1.0f;
            pan(oL, oR, 0.8f * (panPh_ < 0.5f ? 4.0f * panPh_ - 1.0f : 3.0f - 4.0f * panPh_));
        }
    }

    void stationTick(int st, float& oL, float& oR)
    {
        const double L = (double)loopLen_;
        const float len = std::clamp(s_.length / 127.0f, 0.0f, 1.0f);
        switch (st)
        {
            case kStTape:
            {   // LENGTH = speed and direction
                const float sp = kTapeSpeed[stepOf(kTapeTop, s_.length)];
                readLoop(tapePos_, oL, oR);
                tapePos_ += sp;
                while (tapePos_ < 0) tapePos_ += L;
                while (tapePos_ >= L) tapePos_ -= L;
                break;
            }
            case kStAmbient:
            {   // pitch kept, time slowed: LENGTH = speed (1x at max down to 1/16)
                const float rate = std::exp2(-4.0f * (1.0f - len));
                grainPair(ambG_, ambCenter_, 1.0f, std::clamp(0.12 * (double)fc_, 64.0, L * 0.5), oL, oR);
                ambCenter_ += rate;
                if (ambCenter_ >= L) ambCenter_ -= L;
                break;
            }
            case kStOrch:
            {   // LENGTH = number of voices: an ensemble of drifting playheads, an octave below and above, softened
                static const float sp[6] = { 1.0f, 1.0042f, 0.9963f, 0.5f, 1.0071f, 2.0f };
                static const float gn[6] = { 1.0f, 0.8f, 0.8f, 0.55f, 0.7f, 0.3f };
                static const float pn[6] = { 0.0f, -0.6f, 0.6f, -0.2f, 0.3f, 0.8f };
                const int nv = 1 + (int)(len * 5.99f);
                float norm = 0.0f;
                for (int v = 0; v < nv; ++v)
                {
                    float l, r;
                    readLoop(orchPos_[v], l, r);
                    const float m = 0.5f * (l + r) * gn[v];
                    oL += m * (1.0f - pn[v]); oR += m * (1.0f + pn[v]);
                    norm += gn[v];
                    orchPos_[v] += sp[v];
                    if (orchPos_[v] >= L) orchPos_[v] -= L;
                }
                const float k = 0.8f / std::max(norm, 0.5f);
                oL *= k; oR *= k;
                orchLp_ += orchA_ * (oL - orchLp_); orchLpR_ += orchA_ * (oR - orchLpR_);
                oL = orchLp_; oR = orchLpR_;
                break;
            }
            case kStShoe:
            {   // a frozen moment, layered: as-is, an octave up and reversed. LENGTH picks the moment.
                const double G = std::clamp(0.15 * (double)fc_, 64.0, L * 0.25);
                const double target = len * std::max(0.0, L - 1.0 - 2.5 * G);   // the layers stay inside the loop
                if (shoeMoment_ < 0.0) shoeMoment_ = target;
                shoeMoment_ += 0.0005 * (target - shoeMoment_);
                const float jit = (float)(0.02 * fc_);
                float l = 0.0f, r = 0.0f;
                grainPair(shoeG_[0], shoeMoment_ + jit * rng_.next(), 1.0f, G, l, r);
                oL += l; oR += r;
                l = r = 0.0f;
                grainPair(shoeG_[1], shoeMoment_ + jit * rng_.next(), 2.0f, G, l, r);
                oL += 0.45f * r; oR += 0.45f * l;
                l = r = 0.0f;
                grainPair(shoeG_[2], shoeMoment_ + G + jit * rng_.next(), -1.0f, G, l, r);
                oL += 0.6f * l; oR += 0.6f * r;
                oL *= 0.7f; oR *= 0.7f;
                break;
            }
            default:
            {   // DANCE: normal, half, normal, double... LENGTH = how often it switches (1 to 16 times per loop)
                static const float sp[4] = { 1.0f, 0.5f, 1.0f, 2.0f };
                const double every = L / std::exp2(std::floor(len * 4.99f));
                readLoop(dancePos_, oL, oR);
                dancePos_ += sp[danceIdx_ & 3];
                while (dancePos_ >= L) dancePos_ -= L;
                danceCtr_ += 1.0;
                if (danceCtr_ >= every) { danceCtr_ -= every; danceIdx_ = (danceIdx_ + 1) & 3; if (danceIdx_ == 0) dancePos_ = pos_; }
                break;
            }
        }
    }

    // --- MASK: the loop plays on; wherever it is louder than the MODIFY threshold it is disguised (LENGTH: how) ---
    void maskTick(float& oL, float& oR)
    {
        const double L = (double)loopLen_;
        float l, r;
        readLoop(pos_, l, r);
        const float a = std::fabs(l) + std::fabs(r);
        maskEnv_ += (a > maskEnv_ ? envAtk_ : envRel_) * (a - maskEnv_);
        const bool hot = maskEnv_ > maskThr_;
        if (hot && !maskOn_) { maskAnchor_ = pos_; maskSide_ ^= 1; }
        maskOn_ = hot;
        maskMix_ += smCore_ * ((hot ? 1.0f : 0.0f) - maskMix_);
        if (maskMix_ < 1e-4f) { oL = l; oR = r; return; }
        float mL = 0.0f, mR = 0.0f;
        const double G = std::clamp(0.08 * (double)fc_, 64.0, L * 0.5);
        switch (maskOf(s_.length))
        {
            case 0: grainPair(maskG_, pos_, -1.0f, G, mL, mR); break;               // reverse
            case 1: grainPair(maskG_, pos_, 0.5f, G, mL, mR); break;                // an octave down
            case 2: grainPair(maskG_, pos_ - G, 2.0f, G, mL, mR); break;            // an octave up
            case 3:
            {   // robot: ring modulation at a fixed pitch
                const float c = robotC_ * robotRc_ - robotS_ * robotRs_;
                robotS_ = robotC_ * robotRs_ + robotS_ * robotRc_; robotC_ = c;
                mL = l * robotS_ * 1.6f; mR = r * robotS_ * 1.6f;
                break;
            }
            case 4:
            {   // crush: sample and hold at 1/8 of the clock, 4 bits
                if (--crushCtr_ <= 0) { crushCtr_ = 8; crushL_ = std::nearbyint(l * 7.0f) / 7.0f; crushR_ = std::nearbyint(r * 7.0f) / 7.0f; }
                mL = crushL_; mR = crushR_;
                break;
            }
            default: grainPair(maskG_, maskAnchor_, 1.0f, G, mL, mR); break;       // smear: the masked moment freezes
        }
        if (spreadLoop()) pan(mL, mR, maskSide_ ? 0.8f : -0.8f);
        oL = l + (mL - l) * maskMix_;
        oR = r + (mR - r) * maskMix_;
    }

    // ===== wet channel ===========================================================================================
    void clearWet()
    {
        std::fill(wetL_.begin(), wetL_.end(), 0.0f); std::fill(wetR_.begin(), wetR_.end(), 0.0f);
        ww_ = 0;
        for (auto& f : fdn_) std::fill(f.begin(), f.end(), 0.0f);
        fw_ = 0;
        for (auto& v : fdnLpz_) v = 0.0f;
        for (auto& a : apL_) a.clear();
        for (auto& a : apR_) a.clear();
        for (int b = 0; b < kBands; ++b)
        {
            bp_[b].z1 = bp_[b].z2 = 0.0f; bpT_[b].z1 = bpT_[b].z2 = 0.0f; bandEnv_[b] = 0.0f; bandHeld_[b] = 0.0f; oscX_[b] = 1.0f; oscY_[b] = 0.0f;
            bandHz_[b] = oscHz_[b] = bandCentre(b); zcPrev_[b] = 0.0f; zcT_[b] = 0.0f;
            if (fc_ > 0.0f) setOsc(b);
        }
        oscTick_ = 0; soupEnvMax_ = 0.0f;
        frameCtr_ = 0; renorm_ = 0;
        silentCount_ = 1 << 20; wetSilent_ = true;
        rlyCur_ = rlyOld_ = -1.0f; rlyXf_ = 1.0f;
        for (auto& v : voice_) { v.g[0] = Voice::G{}; v.g[1] = Voice::G{}; v.g[1].ph = 0.5f; }
    }

    float wetAt(const std::vector<float>& b, float d) const   // fractional delay read, d clamped
    {
        d = std::clamp(d, 1.0f, (float)(kWetMax - 2));
        const float rp = (float)(ww_ + kWetMax) - d;
        const int i = (int)rp;
        const float f = rp - (float)i;
        const int i0 = i & (kWetMax - 1);
        return b[i0] + (b[(i0 + 1) & (kWetMax - 1)] - b[i0]) * f;
    }

    // --- SOUP: a 4-line feedback delay network (TIME = decay), analysed into 12 bands and resynthesised with sine
    // oscillators; MODIFY fades from the natural reverb to the synthetic one, and near the top the spectrum is
    // sampled in steps ("more synthetic clockwise"). Freeze holds the spectrum: a pad.
    // Each band measures the pitch it hears (sub-sample zero crossings of its band-pass output, smoothed) and its
    // oscillator plays that pitch, so the resynthesis follows the keys. Before 0.1.2 the oscillators sat on the fixed
    // band centres and every note came out as the same 12-tone chord.
    void soupTick(float xL, float xR, bool frozen, float& oL, float& oR)
    {
        float dL = frozen ? 0.0f : xL, dR = frozen ? 0.0f : xR;
        static const int apD[3] = { 142, 107, 379 };
        const float sc = std::max(0.08f, fc_ / 48000.0f);
        for (int k = 0; k < 3; ++k)
        {
            dL = apL_[k].run(dL, (int)((float)apD[k] * sc), 0.62f);
            dR = apR_[k].run(dR, (int)((float)apD[k] * sc * 1.09f), 0.62f);
        }
        float o[4];
        for (int k = 0; k < 4; ++k)
        {
            const int ri = (fw_ - fdnLen_[k]) & (kFdnMax - 1);
            fdnLpz_[k] += fdnLp_ * (fdn_[k][ri] - fdnLpz_[k]);
            o[k] = fdnLpz_[k] * (frozen ? 1.0f : fdnG_[k]);
        }
        const float h = 0.5f * (o[0] + o[1] + o[2] + o[3]);   // Householder: lossless mixing
        fdn_[0][fw_] = clampAudio(o[0] - h + dL);
        fdn_[1][fw_] = clampAudio(o[1] - h + dR);
        fdn_[2][fw_] = clampAudio(o[2] - h + 0.7f * dL);
        fdn_[3][fw_] = clampAudio(o[3] - h - 0.7f * dR);
        fw_ = (fw_ + 1) & (kFdnMax - 1);
        const float natL = 0.6f * (o[0] + o[2]), natR = 0.6f * (o[1] - o[3]);
        if (soupSynth_ <= 0.0f) { oL = natL; oR = natR; return; }
        // analysis + resynthesis
        const float an = 0.5f * (natL + natR) + 0.25f * (xL + xR);
        const bool hold = soupFrame_ > 0;
        const bool frameNow = hold && --frameCtr_ <= 0;
        if (frameNow) frameCtr_ = soupFrame_;
        const bool renorm = ++renorm_ >= 512;
        if (renorm) renorm_ = 0;
        const bool oscNow = ++oscTick_ >= 32;            // oscillator coefficients follow the tracked pitch every 32 samples
        if (oscNow) oscTick_ = 0;
        const bool retune = !frozen && (hold ? frameNow : oscNow);   // stepped spectra: pitch steps with the frames
        float sL = 0.0f, sR = 0.0f;
        const float envMax = soupEnvMax_;                  // loudest band last sample: quiet bands keep their pitch
        soupEnvMax_ = 0.0f;
        for (int b = 0; b < kBands; ++b)
        {
            if (!bandLive_[b]) continue;
            Biquad& f = bp_[b];
            const float y = f.b0 * an + f.z1;
            f.z1 = -f.a1 * y + f.z2;
            f.z2 = -f.b0 * an - f.a2 * y;
            const float a = std::fabs(y);
            if (!frozen) bandEnv_[b] += (a > bandEnv_[b] ? bandAtk_ : bandRel_) * (a - bandEnv_[b]);
            if (!hold || frameNow) bandHeld_[b] = bandEnv_[b];
            soupEnvMax_ = std::max(soupEnvMax_, bandEnv_[b]);
            // pitch tracker: period between rising zero crossings (linear sub-sample position) of the band signal
            // through the same band-pass once more, so a neighbouring partial (an octave, a fifth) cannot pull it
            Biquad& t = bpT_[b];
            const float yt = f.b0 * y + t.z1;
            t.z1 = -f.a1 * yt + t.z2;
            t.z2 = -f.b0 * y - f.a2 * yt;
            zcT_[b] += 1.0f;
            if (zcPrev_[b] < 0.0f && yt >= 0.0f)
            {
                const float back = yt / (yt - zcPrev_[b]);          // how far before this sample the crossing was, 0..1
                const float period = zcT_[b] - back;
                zcT_[b] = back;
                const float hz = fc_ / std::max(period, 1.0f);
                const float c = bandCentre(b);
                if (!frozen && bandEnv_[b] > std::max(1e-4f, 0.2f * envMax) && hz > 0.55f * c && hz < 1.8f * c)
                    bandHz_[b] += 0.3f * (hz - bandHz_[b]);
            }
            if (zcT_[b] > 1.0e6f) zcT_[b] = 1.0e6f;
            zcPrev_[b] = yt;
            if (retune) { oscHz_[b] = bandHz_[b]; setOsc(b); }
            const float x0 = oscX_[b];
            oscX_[b] = x0 * oscC_[b] - oscY_[b] * oscS_[b];
            oscY_[b] = x0 * oscS_[b] + oscY_[b] * oscC_[b];
            if (renorm)
            {
                const float k = 1.5f - 0.5f * (oscX_[b] * oscX_[b] + oscY_[b] * oscY_[b]);
                oscX_[b] *= k; oscY_[b] *= k;
            }
            const float v = bandHeld_[b] * oscY_[b];
            sL += v * bandGL_[b]; sR += v * bandGR_[b];
        }
        sL *= 2.3f; sR *= 2.3f;   // 2.6 before 0.1.2: the wider (Q 3) bands carry about 1 dB more
        oL = natL * (1.0f - 0.85f * soupSynth_) + sL * soupSynth_;
        oR = natR * (1.0f - 0.85f * soupSynth_) + sR * soupSynth_;
    }

    // --- RELAY: a fixed number of equal-volume repeats with no decay (MODIFY: 1-12); the last step is infinite and
    // piles up like a looper. TIME changes cross-fade to the new spacing. Spread: repeats alternate sides.
    float relayTarget() const
    {
        float t;
        if (s_.tapSec > 0.0) t = (float)(s_.tapSec * s_.divWet * fc_);
        else if (s_.sync == kSyncWetToLoop && state_ == kPlaying)
        {   // TIME moves in steps related to the micro-loop length
            static const float fr[6] = { 1.0f / 16, 1.0f / 8, 1.0f / 4, 1.0f / 3, 1.0f / 2, 1.0f };
            t = (float)loopLen_ * fr[std::min(5, (int)(std::clamp(s_.time, 0.0f, 127.0f) / 127.0f * 6.0f))];
        }
        else if (s_.quarterSec > 0.0) t = (float)(s_.quarterSec * s_.divWet * kSyncTimeQ[stepOf(kSyncTimeTop, s_.time)] * fc_);
        else t = relayFromKnob(s_.time);
        const int n = relayRepeats(s_.modW);
        const float room = (float)(kWetMax - 8) / (float)std::min(n, kRelayInf);
        while (t > room) t *= 0.5f;   // too long for the buffer at this clock: halve
        return std::max(t, 16.0f);
    }

    float relaySum(const std::vector<float>& b, float T, int n, bool odd) const
    {
        float a = 0.0f;
        for (int k = odd ? 1 : 2; k <= n; k += 2) a += wetAt(b, T * (float)k);
        return a;
    }

    void relayTick(float xL, float xR, bool frozen, float& oL, float& oR)
    {
        const float target = relayTarget();
        if (rlyCur_ < 0.0f) rlyCur_ = target;
        if (rlyXf_ >= 1.0f && std::fabs(target - rlyCur_) > 0.5f) { rlyOld_ = rlyCur_; rlyCur_ = target; rlyXf_ = 0.0f; }
        int n = relayRepeats(s_.modW);
        const bool inf = n > kRelayInf || frozen;
        const bool spread = spreadWet();
        float rL, rR;
        auto tapAt = [&](float T, float& l, float& r) {
            if (inf) { l = wetAt(wetL_, T); r = wetAt(wetR_, T); return; }
            if (spread)
            {   // odd repeats on the left, even on the right
                l = relaySum(wetL_, T, n, true) + relaySum(wetR_, T, n, true);
                r = relaySum(wetL_, T, n, false) + relaySum(wetR_, T, n, false);
                l *= 0.5f; r *= 0.5f;
            }
            else { l = relaySum(wetL_, T, n, true) + relaySum(wetL_, T, n, false); r = relaySum(wetR_, T, n, true) + relaySum(wetR_, T, n, false); }
        };
        tapAt(rlyCur_, rL, rR);
        if (rlyXf_ < 1.0f)
        {
            float pL, pR;
            tapAt(rlyOld_, pL, pR);
            const float g = 0.5f - 0.5f * std::cos(kPi * rlyXf_);
            rL = pL + (rL - pL) * g; rR = pR + (rR - pR) * g;
            rlyXf_ += xfInc_;
        }
        const float inL = frozen ? 0.0f : xL, inR = frozen ? 0.0f : xR;
        if (inf)
        {   // infinite: every repeat goes round again at full level (soft-limited so it piles up, never explodes)
            if (spread) { wetL_[ww_] = softClip(inL + rR); wetR_[ww_] = softClip(inR + rL); }
            else { wetL_[ww_] = softClip(inL + rL); wetR_[ww_] = softClip(inR + rR); }
        }
        else { wetL_[ww_] = inL; wetR_[ww_] = inR; }
        ww_ = (ww_ + 1) & (kWetMax - 1);
        const float g = inf ? 1.0f : 0.8f;
        oL = rL * g; oR = rR * g;
    }

    // --- FLIP: up to four pitch-shifted notes (two crossfading grains each) of the chord MODIFY picks, each one
    // entering TIME later than the one before. Freeze stops the buffer: the chord repeats.
    void flipTick(float xL, float xR, bool frozen, float& oL, float& oR)
    {
        if (!frozen)
        {
            wetL_[ww_] = xL; wetR_[ww_] = xR;
            ww_ = (ww_ + 1) & (kWetMax - 1);
        }
        oL = oR = 0.0f;
        const float W = flipWindow_;
        const bool spread = spreadWet();
        static const float vpan[4] = { -0.7f, 0.7f, -0.25f, 0.25f };
        for (int v = 0; v < nVoices_; ++v)
        {
            Voice& vo = voice_[v];
            float vl = 0.0f, vr = 0.0f;
            for (auto& g : vo.g)
            {
                if (g.ph >= 1.0f || g.len <= 0.0f)
                {
                    if (g.ph >= 1.0f) g.ph -= 1.0f;
                    g.len = W;
                    g.ratio = vo.ratio;
                    g.off0 = (g.ratio >= 1.0f ? (g.ratio - 1.0f) * g.len : 0.0f) + 2.0f + vo.lag;
                }
                const float off = g.off0 + (1.0f - g.ratio) * g.ph * g.len;
                const float w = hann(g.ph);
                vl += w * wetAt(wetL_, off);
                vr += w * wetAt(wetR_, off);
                g.ph += 1.0f / g.len;
            }
            if (spread) pan(vl, vr, vpan[v]);
            oL += vl; oR += vr;
        }
        oL *= voiceGain_; oR *= voiceGain_;
    }

    // ===== BENT page ===============================================================================================
    // Control rate (every 32 host samples while BEND is up):
    //   HOP     the CLOCK selector's wiper bounces: the clock jumps to other steps and back (HOP MODE: by fifths and
    //           fourths along the pedal's own clock table, by octaves, or anywhere), so everything jumps in pitch.
    //   WARBLE  a wobbly wire on the clock: vibrato plus drift on everything that runs on the clock.
    //   HOWL    the output wired back to the input: feedback that the GLUE stage holds at the edge.
    //   BLEED   crosstalk between the loop RAM and the wet RAM (see coreTick).
    //   FRY     the GLUE op-amp starved: lopsided gated fuzz that sputters on quiet passages.
    //   HICCUP  a dirty buffer: the output skips and repeats little chunks, like a scratched CD.
    void bendControl(float xL, float xR)
    {
        bendCtl_ = 32;
        const float blk = 32.0f / fs_;
        const float hop = std::clamp(s_.bHop / 127.0f, 0.0f, 1.0f);
        const float wb = std::clamp(s_.bWarble / 127.0f, 0.0f, 1.0f);
        if (hop > 0.0f)
        {
            if (hopTimer_ > 0) { if (--hopTimer_ == 0) hopMul_ = 1.0f; }
            else if (brng_.uni() < hop * hop * 0.05f + 0.002f * hop)
            {
                const int span = 1 + (int)(hop * 3.99f);
                const int jump = (brng_.uni() < 0.5f ? -1 : 1) * (1 + (int)(brng_.uni() * (float)span * 0.999f));
                if (s_.bHopMode == kHopFifths)
                {
                    const int st = stepOf(kClockTop, s_.clock);
                    int to = st + jump;
                    if (to < 0 || to >= kNumClockSteps) to = st - jump;
                    to = std::clamp(to, 0, kNumClockSteps - 1);
                    hopMul_ = kClockHz[to] / kClockHz[st];
                }
                else if (s_.bHopMode == kHopOctaves) hopMul_ = std::exp2((float)std::clamp(jump, -2, 2));
                else hopMul_ = std::exp2(-2.5f + 3.5f * brng_.uni());
                hopTimer_ = 1 + (int)((0.04f + 0.36f * brng_.uni()) / blk);
            }
        }
        else hopMul_ = 1.0f;
        float mul = hopMul_;
        if (wb > 0.0f)
        {
            warblePh_ += warbleRate_ * blk;
            if (warblePh_ >= 1.0f) { warblePh_ -= 1.0f; warbleRate_ = 3.5f + 6.0f * brng_.uni(); }
            warbleRw_ = std::clamp(warbleRw_ + 0.08f * brng_.next(), -1.0f, 1.0f);
            const float tri = warblePh_ < 0.5f ? 4.0f * warblePh_ - 1.0f : 3.0f - 4.0f * warblePh_;
            mul *= std::exp2(0.12f * wb * (0.7f * tri + 0.3f * warbleRw_));
        }
        bendMul_ = std::clamp(mul, 0.05f, 4.0f);
        const float hw = std::clamp(s_.bHowl / 127.0f, 0.0f, 1.0f);
        howlG_ = 1.15f * std::pow(hw, 0.7f);
        // FRY: the bias wanders with the level; HICCUP: maybe start a skip
        const float a = std::fabs(xL) + std::fabs(xR);
        fryEnv_ += (a > fryEnv_ ? 0.5f : 0.03f) * (a - fryEnv_);
        fryBias_ += 0.05f * ((0.35f - 0.6f * std::min(fryEnv_, 1.0f)) - fryBias_);
        const float fr = std::clamp(s_.bFry / 127.0f, 0.0f, 1.0f);
        if (fr > 0.0f)
        {
            if (fryMute_ > 0) --fryMute_;
            else if (fryEnv_ < 0.08f * fr && brng_.uni() < 0.3f * fr) fryMute_ = 1 + (int)(brng_.uni() * 6.0f);
            fryOpen_ = fryMute_ == 0;
        }
        else fryOpen_ = true;
        const float hc = std::clamp(s_.bHiccup / 127.0f, 0.0f, 1.0f);
        if (hc > 0.0f && hicLeft_ <= 0 && brng_.uni() < hc * hc * 0.006f + 0.0004f * hc)
        {
            hicLen_ = std::clamp((int)((0.02f + 0.13f * brng_.uni()) * fs_), 64, kHicMax / 2);
            hicLeft_ = hicLen_ * (2 + (int)(brng_.uni() * (1.0f + 6.0f * hc)));
            hicStart_ = (hicW_ - hicLen_) & (kHicMax - 1);
            hicPos_ = 0;
        }
    }

    // FRY and HICCUP on the glued effect signal (host rate)
    void bentOut(float& l, float& r)
    {
        const float fr = std::clamp(s_.bFry / 127.0f, 0.0f, 1.0f);
        if (fr > 0.0f)
        {
            const float dr = 1.0f + 9.0f * fr;
            const float b = fryBias_ * fr;
            float fl = std::clamp((l + b) * dr, -1.0f, 0.7f) - std::clamp(b * dr, -1.0f, 0.7f);
            float frr = std::clamp((r + b) * dr, -1.0f, 0.7f) - std::clamp(b * dr, -1.0f, 0.7f);
            if (!fryOpen_) { fl *= 0.05f; frr *= 0.05f; }
            const float k = std::min(1.0f, fr * 1.0f);
            l += (fl * 0.6f - l) * k;
            r += (frr * 0.6f - r) * k;
        }
        hicL_[hicW_] = l; hicR_[hicW_] = r;
        hicW_ = (hicW_ + 1) & (kHicMax - 1);
        if (hicLeft_ > 0)
        {
            const int i = (hicStart_ + hicPos_) & (kHicMax - 1);
            const int edge = std::min(hicPos_, hicLen_ - 1 - hicPos_);
            const float g = edge < 64 ? (float)edge / 64.0f : 1.0f;
            const float x = std::min(1.0f, (float)std::min(hicLeft_, 256) / 256.0f);   // fade back to live at the end
            l = l * (1.0f - x) + hicL_[i] * g * x;
            r = r * (1.0f - x) + hicR_[i] * g * x;
            if (++hicPos_ >= hicLen_) hicPos_ = 0;
            --hicLeft_;
        }
    }

    struct Biquad { float b0 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0; };
    struct Voice
    {
        struct G { float ph = 0.0f, len = 0.0f, ratio = 1.0f, off0 = 2.0f; };
        G g[2];
        float ratio = 1.0f, lag = 0.0f;
    };
    static constexpr float kFdnMs[4] = { 31.7f, 41.3f, 53.9f, 67.1f };

    Settings s_;
    float fs_ = 48000.0f;
    float fc_ = 0.0f, fcTarget_ = 64000.0f, fcSmooth_ = 0.0f, coefFc_ = -1.0f;
    int coefCtl_ = 0;
    double acc_ = 0.0;
    float inPrevL_ = 0, inPrevR_ = 0, y0L_ = 0, y0R_ = 0, y1L_ = 0, y1R_ = 0;
    float recon_ = 1.0f, lpL1_ = 0, lpL2_ = 0, lpR1_ = 0, lpR2_ = 0;
    float dcXL_ = 0, dcXR_ = 0, dcYL_ = 0, dcYR_ = 0;
    float smCore_ = 0.01f, envAtk_ = 0.1f, envRel_ = 0.001f, crossSm_ = 0.01f;
    float postGain_ = 1.0f, dryGain_ = 1.0f, effGain_ = 0.0f, loopGain_ = 0.0f, wetInGain_ = 0.0f, wetOutGain_ = 1.0f;
    float govIn_ = 0.0f, govRef_ = 0.0f, govOut_ = 0.0f, govGain_ = 1.0f;   // wet-level governor state
    bool prevWetOn_ = false, prevLoopOn_ = false, wetSilent_ = true;
    int silentCount_ = 1 << 20;
    float lastWetOutL_ = 0, lastWetOutR_ = 0;
    float envIn_ = 0, envWet_ = 0, envLoop_ = 0, burstThr_ = 0.1f, maskThr_ = 0.1f;
    // GLUE, CROSS, EQ
    float glueDrive_ = 1, glueBias_ = 0, glueBias0_ = 0, glueDestroy_ = 0, glueQ_ = 2048, glueMakeup_ = 1;
    float crossAmt_ = 0, crossEnvS_ = 0;
    float modWL_[kModMax] = {}, modWR_[kModMax] = {}, modLL_[kModMax] = {}, modLR_[kModMax] = {};
    int modW_ = 0;
    int eqMode_ = 0; float eqA_ = 1, eqR_ = 0.99f; bool eqWet_ = false, eqLoop_ = false;
    EqState eqWL_, eqWR_, eqLL_, eqLR_;
    // BENT
    Rng brng_{ 0x0BADB0D5u };
    float bendMul_ = 1, hopMul_ = 1, warblePh_ = 0, warbleRw_ = 0, warbleRate_ = 6, howlG_ = 0, bleed_ = 0;
    int bendCtl_ = 0, hopTimer_ = 0;
    float lastOutL_ = 0, lastOutR_ = 0, fryEnv_ = 0, fryBias_ = 0;
    int fryMute_ = 0; bool fryOpen_ = true;
    std::vector<float> hicL_, hicR_;
    int hicW_ = 0, hicLeft_ = 0, hicLen_ = 0, hicPos_ = 0, hicStart_ = 0;

    Rng rng_;

    // looper
    std::vector<float> loopL_, loopR_;
    int lw_ = 0, loopLen_ = kLoopMax, loopStart_ = 0;
    LoopState state_ = kListening;
    double pos_ = 0.0;
    float panPh_ = 0.0f;
    // burst
    int nSlices_ = 1, stepI_ = 0;
    double stepOff_ = 0.0, stepPos_ = 0.0, sliceAt_[8] = {}, sliceLen_[8] = {};
    int pattern_[8] = {}; bool rev_[8] = {};
    // radio
    double tapePos_ = 0.0, ambCenter_ = 0.0, shoeMoment_ = -1.0, dancePos_ = 0.0, danceCtr_ = 0.0, orchPos_[6] = {};
    int danceIdx_ = 0;
    Grain ambG_[2], shoeG_[3][2];
    float staticLp_ = 0, staticBp1_ = 0, staticBp2_ = 0, whistlePh_ = 0, radioHp_ = 0, radioHpX_ = 0;
    float orchLp_ = 0, orchLpR_ = 0, orchA_ = 0.3f;
    // mask
    Grain maskG_[2];
    float maskEnv_ = 0, maskMix_ = 0, crushL_ = 0, crushR_ = 0;
    bool maskOn_ = false; int maskSide_ = 0, crushCtr_ = 0;
    double maskAnchor_ = 0.0;
    float robotC_ = 1, robotS_ = 0, robotRc_ = 1, robotRs_ = 0;

    // wet
    std::vector<float> wetL_, wetR_;
    int ww_ = 0;
    // soup
    std::vector<float> fdn_[4];
    int fw_ = 0, fdnLen_[4] = { 2000, 2600, 3400, 4300 };
    float fdnG_[4] = {}, fdnLpz_[4] = {}, fdnLp_ = 0.5f;
    Allpass<2048> apL_[3], apR_[3];
    Biquad bp_[kBands], bpT_[kBands];   // analysis band-passes; bpT_ holds only the tracker's second-stage state
    bool bandLive_[kBands] = {};
    float bandEnv_[kBands] = {}, bandHeld_[kBands] = {}, oscX_[kBands] = {}, oscY_[kBands] = {}, oscC_[kBands] = {}, oscS_[kBands] = {};
    float bandDetune_[kBands] = {}, bandGL_[kBands] = {}, bandGR_[kBands] = {};
    float bandAtk_ = 0.01f, bandRel_ = 0.001f, soupSynth_ = 0.0f;
    int soupFrame_ = 0, frameCtr_ = 0, renorm_ = 0, oscTick_ = 0;
    float soupEnvMax_ = 0.0f;
    float bandHz_[kBands] = {}, oscHz_[kBands] = {}, zcPrev_[kBands] = {}, zcT_[kBands] = {};   // pitch trackers
    static float bandCentre(int b) { return 150.0f * std::pow(50.0f, (float)b / (float)(kBands - 1)); }
    void setOsc(int b)
    {   // two trig calls per band, only when retuning (every 32 samples at most), never per sample
        if (!(oscHz_[b] > 20.0f)) oscHz_[b] = bandCentre(b);
        const float wo = std::min(2.0f * kPi * oscHz_[b] * bandDetune_[b] / fc_, 0.9f * kPi);
        oscC_[b] = std::cos(wo); oscS_[b] = std::sin(wo);
    }
    // relay
    float rlyCur_ = -1.0f, rlyOld_ = -1.0f, rlyXf_ = 1.0f, xfInc_ = 0.001f;
    // flip
    Voice voice_[4];
    int nVoices_ = 0;
    float voiceGain_ = 0.85f, flipWindow_ = 2880.0f;

public:
    // Robot pitch and the orchestral low-pass follow the clock: set with the coefficients.
    void clockExtras()
    {
        const float fc = std::max(fc_, 100.0f);
        robotRc_ = std::cos(2.0f * kPi * std::min(110.0f, 0.4f * fc) / fc);
        robotRs_ = std::sin(2.0f * kPi * std::min(110.0f, 0.4f * fc) / fc);
        orchA_ = 1.0f - std::exp(-2.0f * kPi * std::min(3500.0f, 0.45f * fc) / fc);
    }
};

// ----------------------------------------------------------------------------------------------------------------
// Ramping (BOUNCE / RAMP) and expression: moves the knobs whose CONTROL dip switches are on.
// ----------------------------------------------------------------------------------------------------------------
class Ramper
{
public:
    // Speed (CC20): 0 = one cycle in 30 s, 127 = ten cycles a second.
    static double periodSec(float speed) { return 30.0 * std::pow(1.0 / 300.0, std::clamp(speed, 0.0f, 127.0f) / 127.0); }

    void trigger() { rampPos_ = 0.0; }    // RAMP (bounce off): the one-shot starts when the pedal is turned on
    void reset() { phase_ = 0.0; rampPos_ = 1.0; rndA_ = 0.5f; rndB_ = rng_.uni(); rndHeld_ = rng_.uni(); }

    float advance(double dt, float speed, float waveCC, bool bounce, bool running)
    {
        const double P = periodSec(speed);
        if (!bounce)
        {
            if (running && rampPos_ < 1.0) rampPos_ = std::min(1.0, rampPos_ + dt / (0.5 * P));
            return (float)rampPos_;
        }
        if (running)
        {
            phase_ += dt / P;
            while (phase_ >= 1.0)
            {
                phase_ -= 1.0;
                rndA_ = rndB_; rndB_ = rng_.uni();
                rndHeld_ = rng_.uni();
            }
        }
        const float ph = (float)phase_;
        const float shapes[5] = {
            ph < 0.5f ? 2.0f * ph : 2.0f - 2.0f * ph,
            ph < 0.5f ? 1.0f : 0.0f,
            0.5f - 0.5f * std::cos(2.0f * kPi * ph),
            rndHeld_,
            rndA_ + (rndB_ - rndA_) * (0.5f - 0.5f * std::cos(kPi * ph)),
        };
        const float m = waveMorph(waveCC);
        const int i = std::min(3, (int)m);
        const float f = m - (float)i;
        return shapes[i] + (shapes[i + 1] - shapes[i]) * f;
    }

    // SWEEP bottom = the knob sets the top of the range (moves between 0 and the knob), SWEEP top = the knob sets
    // the bottom (moves between the knob and 127).
    static float apply(float knob, float w, bool sweepTop)
    {
        return sweepTop ? knob + (127.0f - knob) * (1.0f - w) : knob * w;
    }

private:
    double phase_ = 0.0, rampPos_ = 1.0;
    float rndA_ = 0.5f, rndB_ = 0.5f, rndHeld_ = 0.5f;
    Rng rng_;
};

}  // namespace bad
