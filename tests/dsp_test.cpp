// DSP tests for src/bad_engine.h (no plugin framework). Build: tools/run_tests.py.
#include "bad_engine.h"
#include "bad_params.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <memory>
#include <vector>

using namespace bad;
static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { ++fails; std::printf("FAIL line %d: ", __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

static const float FS = 48000.0f;
static const int B = 128;

struct Run
{
    std::unique_ptr<Engine> e{ new Engine() };   // fresh engine per run (the engine holds big buffers)
    std::vector<float> L, R;
    explicit Run(const Settings& s) { e->prepare(FS); e->set(s); }
    template <class F> void feed(int n, F f, const Settings& s)
    {
        L.assign((size_t)n, 0.0f); R.assign((size_t)n, 0.0f);
        std::vector<float> a(B), b(B);
        for (int i = 0; i < n; i += B)
        {
            const int m = std::min(B, n - i);
            for (int k = 0; k < m; ++k) { a[(size_t)k] = f(i + k); b[(size_t)k] = a[(size_t)k]; }
            e->set(s);
            e->process(a.data(), b.data(), a.data(), b.data(), m);
            for (int k = 0; k < m; ++k) { L[(size_t)(i + k)] = a[(size_t)k]; R[(size_t)(i + k)] = b[(size_t)k]; }
        }
    }
    float rms(int from, int to) const
    {
        double s = 0; for (int i = from; i < to; ++i) s += (double)L[(size_t)i] * L[(size_t)i] + (double)R[(size_t)i] * R[(size_t)i];
        return (float)std::sqrt(s / std::max(1, 2 * (to - from)));
    }
    bool finite() const { for (size_t i = 0; i < L.size(); ++i) if (!std::isfinite(L[i]) || !std::isfinite(R[i])) return false; return true; }
    float peak() const { float p = 0; for (size_t i = 0; i < L.size(); ++i) p = std::max(p, std::max(std::fabs(L[i]), std::fabs(R[i]))); return p; }
};

static float sine(int t, float hz = 440.0f, float a = 0.5f) { return a * std::sin(2.0f * kPi * hz * (float)t / FS); }
static float noiseAt(int t) { uint32_t x = (uint32_t)t * 2654435761u; x ^= x >> 13; x *= 0x5bd1e995u; x ^= x >> 15; return ((float)(x & 0xFFFF) / 32768.0f - 1.0f) * 0.3f; }

static Settings wetOnly(int mode)
{
    Settings s; s.wetOn = true; s.wetMode = mode; s.mix = 127; s.dryKill = true; s.glue = 0; return s;
}

static void testTables()
{
    CHECK(stepOf(kClockTop, 0.0f) == 0 && stepOf(kClockTop, 127.0f) == 10 && stepOf(kClockTop, 60.0f) == 5, "clock steps");
    CHECK(clockHz(127, false) == 64000.0f && clockHz(0, false) == 2000.0f, "clock Hz");
    // 48 distinct chords, one to four notes, never fewer notes further clockwise
    int prevN = 0; bool distinct = true;
    for (int i = 0; i < kNumChords; ++i)
    {
        const int m = chordMask(i), n = popcount6(m);
        CHECK(n >= 1 && n <= 4 && n >= prevN, "chord %d has %d notes", i, n);
        prevN = n;
        for (int j = 0; j < i; ++j) if (chordMask(j) == m) distinct = false;
    }
    CHECK(distinct, "chords distinct");
    CHECK(chordOf(0) == 0 && chordOf(127) == 47, "chord ends");
    CHECK(relayRepeats(0) == 1 && relayRepeats(127) == kRelayInf + 1, "relay repeat range");
    CHECK(maskOf(0) == 0 && maskOf(127) == kNumMasks - 1 && burstOf(127) == kNumBurstSizes - 1, "mask / burst zones");
    CHECK(std::fabs(volumeGain(64) - 1.0f) < 1e-6f && volumeGain(0) == 0.0f, "volume noon = unity");
    CHECK(badp::kNumParams == 61, "61 parameters (%d)", (int)badp::kNumParams);
}

static void testBypassAndDry()
{
    // nothing on: the output is the input (GLUE off the dry path)
    Settings s; s.glue = 90;
    Run r(s);
    r.feed(9600, [](int t) { return sine(t); }, s);
    float err = 0; for (int i = 0; i < 9600; ++i) err = std::max(err, std::fabs(r.L[(size_t)i] - sine(i)));
    CHECK(err < 1e-6f, "bypass is clean (err %g)", (double)err);
    // DRY GLUE with MIX at 0 and a channel on: a saturator, still finite and bounded
    Settings g; g.wetOn = true; g.mix = 0; g.dryGlue = true; g.glue = 127;
    Run rg(g);
    rg.feed(9600, [](int t) { return sine(t, 220.0f, 0.9f); }, g);
    CHECK(rg.finite() && rg.peak() < 2.0f && rg.rms(4800, 9600) > 0.05f, "dry glue saturator (peak %g)", (double)rg.peak());
}

static void testWetModes()
{
    for (int mode = 0; mode < 3; ++mode)
    {
        for (int clk : { 127, 60, 0 })
        {
            Settings s = wetOnly(mode); s.clock = (float)clk; s.time = mode == kRelay ? 20.0f : 70.0f; s.modW = 70;   // Relay: echoes land inside the window
            Run r(s);
            r.feed(48000, [](int t) { return t < 24000 ? sine(t, 330.0f) : 0.0f; }, s);
            CHECK(r.finite(), "mode %d clock %d finite", mode, clk);
            CHECK(r.peak() < 4.0f, "mode %d clock %d bounded (%g)", mode, clk, (double)r.peak());
            CHECK(r.rms(6000, 24000) > 0.01f, "mode %d clock %d makes sound (%g)", mode, clk, (double)r.rms(6000, 24000));
        }
        // silence in, silence out
        Settings s = wetOnly(mode);
        Run r(s);
        r.feed(24000, [](int) { return 0.0f; }, s);
        CHECK(r.peak() < 1e-6f, "mode %d silent", mode);
    }
}

static void testRelayRepeats()
{
    // an impulse, 3 repeats at TIME T: equal energy around T, 2T, 3T and nothing at 4T
    Settings s = wetOnly(kRelay); s.modW = 20; s.time = 40;   // relayRepeats(20) = 3
    CHECK(relayRepeats(20.0f) == 3, "3 repeats at 20 (%d)", relayRepeats(20.0f));
    const float T = relayFromKnob(40) / 64000.0f * FS;     // host samples
    Run r(s);
    const int n = (int)(T * 5.5f);
    r.feed(n, [](int t) { return t >= 100 && t < 140 ? 0.5f : 0.0f; }, s);
    auto win = [&](float c) { return r.rms((int)c + 60, (int)c + 220); };
    const float e1 = win(T), e2 = win(2 * T), e3 = win(3 * T), e4 = win(4 * T);
    CHECK(e1 > 0.005f && std::fabs(e2 / e1 - 1.0f) < 0.15f && std::fabs(e3 / e1 - 1.0f) < 0.15f, "equal repeats %g %g %g", (double)e1, (double)e2, (double)e3);
    CHECK(e4 < 0.05f * e1, "no 4th repeat (%g vs %g)", (double)e4, (double)e1);
    // infinite: still there long after
    Settings inf = s; inf.modW = 127;
    Run ri(inf);
    ri.feed(n, [](int t) { return t >= 100 && t < 140 ? 0.5f : 0.0f; }, inf);
    CHECK(ri.rms((int)(4 * T) + 60, (int)(4 * T) + 220) > 0.3f * e1, "infinite keeps repeating");
}

static int zeroCrossings(const std::vector<float>& x, int from, int to)
{
    int z = 0; for (int i = from + 1; i < to; ++i) if ((x[(size_t)i - 1] < 0.0f) != (x[(size_t)i] < 0.0f)) ++z; return z;
}

static void testFlipOctave()
{
    // chord with just +8va (bit 5 = mask 32): find it, feed 300 Hz, expect about 600 Hz
    int idx = -1; for (int i = 0; i < kNumChords; ++i) if (chordMask(i) == 32) idx = i;
    CHECK(idx >= 0, "+8va chord exists");
    Settings s = wetOnly(kFlip); s.modW = ((float)idx + 0.5f) * 128.0f / (float)kNumChords; s.time = 0;
    CHECK(chordOf(s.modW) == idx, "chord pick");
    Run r(s);
    r.feed(48000, [](int t) { return sine(t, 300.0f, 0.4f); }, s);
    const float hz = (float)zeroCrossings(r.L, 12000, 48000) / 2.0f / (36000.0f / FS);
    CHECK(std::fabs(hz - 600.0f) < 40.0f, "flip +8va: %g Hz", (double)hz);
}

static void testSoupDecay()
{
    float tail[2];
    for (int k = 0; k < 2; ++k)
    {
        Settings s = wetOnly(kSoup); s.time = k ? 110.0f : 10.0f; s.modW = 0;
        Run r(s);
        r.feed(96000, [](int t) { return t < 4800 ? noiseAt(t) : 0.0f; }, s);
        tail[k] = r.rms(48000, 96000);
    }
    CHECK(tail[1] > 20.0f * tail[0] + 1e-5f, "longer TIME, longer tail (%g vs %g)", (double)tail[1], (double)tail[0]);
    // synthetic side and freeze: finite, makes sound, freeze sustains
    Settings s = wetOnly(kSoup); s.modW = 127; s.time = 60;
    Run r(s);
    r.feed(48000, [](int t) { return sine(t, 440.0f, 0.4f); }, s);
    Settings f = s; f.freeze = true;
    r.feed(96000, [](int) { return 0.0f; }, f);
    CHECK(r.finite() && r.rms(72000, 96000) > 0.005f, "soup freeze holds a pad (%g)", (double)r.rms(72000, 96000));
}

static void testLooper()
{
    for (int mode = 0; mode < 3; ++mode)
    {
        Settings s; s.mix = 127; s.dryKill = true; s.loopMode = mode; s.glue = 0; s.modL = 64; s.length = 100;
        s.clock = 83;   // 16k: the buffer holds 4 s
        Run r(s);
        r.feed(4 * 48000, [](int t) { return sine(t, 220.0f + 220.0f * (float)((t / 12000) % 3), 0.4f); }, s);
        Settings on = s; on.loopOn = true;
        r.feed(4 * 48000, [](int t) { return t % 24000 < 600 ? 0.6f * noiseAt(t) : 0.0f; }, on);   // hits: scramble
        CHECK(r.finite() && r.peak() < 4.0f, "loop mode %d finite / bounded", mode);
        CHECK(r.rms(48000, 4 * 48000) > 0.02f, "loop mode %d plays (%g)", mode, (double)r.rms(48000, 4 * 48000));
    }
    // every radio station plays something
    for (int st = 0; st < kNumStations; ++st)
    {
        Settings s; s.mix = 127; s.dryKill = true; s.loopMode = kRadio; s.modL = kStationAt[st]; s.glue = 0; s.clock = 83;
        Run r(s);
        r.feed(3 * 48000, [](int t) { return sine(t, 330.0f, 0.4f); }, s);
        Settings on = s; on.loopOn = true;
        r.feed(3 * 48000, [](int) { return 0.0f; }, on);
        CHECK(r.finite() && r.rms(24000, 3 * 48000) > 0.02f, "station %s plays (%g)", kStationName[st], (double)r.rms(24000, 3 * 48000));
    }
}

// The BENT rule: with Bend down every bend knob is ignored and the output is bit-identical to the stock pedal.
static void testBendDownIdentical()
{
    for (int mode = 0; mode < 3; ++mode)
    {
        Settings a = wetOnly(mode); a.loopOn = false; a.glue = 40; a.cross = 50;
        Settings b = a;
        b.bHop = 127; b.bWarble = 127; b.bHowl = 127; b.bBleed = 127; b.bFry = 127; b.bHiccup = 127; b.bHopMode = kHopChaos;
        Run ra(a), rb(b);
        ra.feed(48000, [](int t) { return sine(t, 330.0f) + noiseAt(t); }, a);
        rb.feed(48000, [](int t) { return sine(t, 330.0f) + noiseAt(t); }, b);
        bool same = true; for (int i = 0; i < 48000; ++i) if (ra.L[(size_t)i] != rb.L[(size_t)i] || ra.R[(size_t)i] != rb.R[(size_t)i]) same = false;
        CHECK(same, "bend down is bit-identical (mode %d)", mode);
        // bend up: everything at max stays finite and bounded (HOWL is held by GLUE)
        Settings c = b; c.bend = true; c.loopOn = true;
        Run rc(c);
        rc.feed(5 * 48000, [](int t) { return t < 48000 ? sine(t, 330.0f) : 0.0f; }, c);
        CHECK(rc.finite() && rc.peak() < 8.0f, "bend up mode %d finite / bounded (peak %g)", mode, (double)rc.peak());
        bool differs = false; for (int i = 0; i < 48000; ++i) if (rc.L[(size_t)i] != ra.L[(size_t)i]) differs = true;
        CHECK(differs, "bend up changes the sound (mode %d)", mode);
    }
}

static void testCross()
{
    // CROSS from the input: a silent input closes the wet channel; loud input opens it
    Settings s = wetOnly(kRelay); s.modW = 127; s.cross = 127; s.crossIn = kCrossInput; s.time = 20;
    Run r(s);
    r.feed(24000, [](int t) { return sine(t, 330.0f); }, s);
    const float open = r.rms(12000, 24000);
    r.feed(24000, [](int) { return 0.0f; }, s);
    CHECK(r.finite() && open > 0.02f && r.rms(12000, 24000) < 0.2f * open, "cross gates (%g -> %g)", (double)open, (double)r.rms(12000, 24000));
}

static void benchmark()
{
    struct Case { const char* name; int wet, loop; bool wetOn, loopOn; float modW, modL; };
    const Case cases[] = { { "soup", kSoup, 0, true, false, 120, 0 }, { "relay x12", kRelay, 0, true, false, 120, 0 },
                           { "flip 4 notes", kFlip, 0, true, false, 127, 0 }, { "burst", 0, kBurst, false, true, 0, 64 },
                           { "radio between", 0, kRadio, false, true, 0, 80 }, { "mask", 0, kMask, false, true, 0, 100 },
                           { "worst: flip+radio+cross+bend", kFlip, kRadio, true, true, 127, 80 } };
    for (const Case& c : cases)
    {
        Settings s; s.wetMode = c.wet; s.loopMode = c.loop; s.wetOn = c.wetOn; s.modW = c.modW; s.modL = c.modL; s.mix = 90;
        s.cross = 60; s.eq = 30; s.glue = 90;
        if (c.name[0] == 'w') { s.bend = true; s.bHop = 60; s.bWarble = 60; s.bFry = 60; s.bHiccup = 60; s.bBleed = 60; s.routing = kRouteInLoop; }
        Run r(s);
        r.feed(48000, [](int t) { return sine(t) + noiseAt(t); }, s);
        if (c.loopOn) s.loopOn = true;
        const int n = 10 * 48000;
        const auto t0 = std::chrono::steady_clock::now();
        r.feed(n, [](int t) { return sine(t) + noiseAt(t); }, s);
        const double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        std::printf("  cpu %-30s %5.2f %% of real time (64k clock, this PC)\n", c.name, 100.0 * sec / 10.0);
        CHECK(r.finite(), "%s finite", c.name);
    }
}

// Soup's resynthesis must play the notes it hears. Before 0.1.2 its oscillators sat on 12 fixed band centres, so a
// 196 Hz note came out at 214 Hz, 262 Hz at 304 Hz: every key gave the same chord. Measure the strongest output
// frequency of a fully synthetic Soup (MODIFY 110: mostly synthetic) for notes between bands.
static float strongestHz(const std::vector<float>& x, int from, int len)
{
    float best = 0.0f, bh = 0.0f;
    for (float hz = 80.0f; hz < 1200.0f; hz *= 1.003f)
    {
        double re = 0, im = 0;
        for (int i = 0; i < len; i += 2)
        {
            const double w = 0.5 - 0.5 * std::cos(2.0 * kPi * i / len), ph = 2.0 * kPi * hz * i / FS;
            re += w * x[(size_t)(from + i)] * std::cos(ph); im += w * x[(size_t)(from + i)] * std::sin(ph);
        }
        const float pw = (float)(re * re + im * im);
        if (pw > best) { best = pw; bh = hz; }
    }
    return bh;
}

static void testSoupFollowsPitch()
{
    const float notes[] = { 196.0f, 261.63f, 329.63f };
    for (float hz : notes)
    {
        Settings s = wetOnly(kSoup); s.modW = 110; s.time = 64;
        Run r(s);
        r.feed((int)(FS * 0.6f), [&](int t) { const float tt = (float)t / FS; return 0.4f * std::sin(2.0f * kPi * hz * tt) * std::exp(-2.0f * tt); }, s);
        const float out = strongestHz(r.L, (int)(FS * 0.25f), 8192);
        const float k = std::round(out / hz);   // the note or one of its harmonics, within 3 %
        CHECK(k >= 1.0f && std::fabs(out / (k * hz) - 1.0f) < 0.03f, "soup synth follows pitch: in %.1f Hz, out %.1f Hz", (double)hz, (double)out);
    }
}

// STEP RATE (0.2.0): 0 = Auto; otherwise Soup steps at the set rate even below wet MODIFY 100, where Auto glides.
static void testSoupStepRate()
{
    CHECK(stepAuto(0.0f) && !stepAuto(1.0f), "step rate 0 = Auto");
    CHECK(std::fabs(stepFreeSec(1.0f) - 0.250f) < 1e-4f && std::fabs(stepFreeSec(127.0f) - 0.012f) < 1e-3f, "step rate 250 .. 12 ms");
    CHECK(stepFreeSec(30.0f) > stepFreeSec(90.0f), "step rate: clockwise is faster");
    CHECK(stepSyncIdx(1.0f) == 0 && stepSyncIdx(127.0f) == kNumStepSync - 1, "step rate sync ends");
    auto render = [](float stepSec, float modW)
    {
        Settings s = wetOnly(kSoup); s.modW = modW; s.time = 70; s.stepSec = stepSec;
        auto r = std::make_unique<Run>(s);
        r->feed((int)(FS * 1.2f), [&](int t) { return t < (int)(FS * 0.3f) ? noiseAt(t) : 0.0f; }, s);
        return r;
    };
    auto a = render(0.0f, 60), b = render(0.15f, 60), c = render(0.012f, 127);
    CHECK(a->finite() && b->finite() && c->finite() && b->peak() < 4.0f && c->peak() < 4.0f, "step rate output finite and bounded");
    CHECK(b->rms((int)(FS * 0.4f), (int)(FS * 1.0f)) > 1e-4f, "step rate output not silent");
    double diff = 0; for (size_t i = 0; i < a->L.size(); ++i) diff += std::fabs(a->L[i] - b->L[i]);
    CHECK(diff / (double)a->L.size() > 1e-4, "step rate steps below MODIFY 100 (differs from Auto)");
}

int main()
{
    testTables();
    testBypassAndDry();
    testWetModes();
    testRelayRepeats();
    testFlipOctave();
    testSoupDecay();
    testSoupFollowsPitch();
    testSoupStepRate();
    testLooper();
    testBendDownIdentical();
    testCross();
    benchmark();
    std::printf(fails ? "dsp_test: %d FAILED\n" : "dsp_test: all passed\n", fails);
    return fails ? 1 : 0;
}
