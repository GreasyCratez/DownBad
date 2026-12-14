// DownBad.cpp - DownBad: a wet channel + micro-looper + glue effect for standalone MPCs, laid out like a pedal, with
// every control on the original pedal's MIDI CC values.
//
// SPDX-License-Identifier: MIT
//
// The DSP lives in src/bad_engine.h, the parameter list and CC map in src/bad_params.h (both shared with the tests).
// This file feeds the engine, runs ramping / expression / tap tempo, handles the two preset slots of the preset
// toggle, and formats values the way the pedal's manual names them.
//
// Built on MoodRing 0.1.3's crash-hardened design:
//   * DownBad never writes its own parameters and starts no threads. It calls the host only after a preset pick, to
//     report the knobs (gc_preset_report.h).
//   * The LEDs are drawn by the skin straight from Wet On / Freeze / Loop On / Overdub.
//   * TAP and SAVE L/R act on any change of their parameter (each touch flips it), so nothing has to reset them.
//   * The preset toggle works like the pedal's: recalling a slot changes the sound, not the knobs. Each stored value
//     plays until its control is moved, then the control takes over (audio thread only).
//   * prepare()/reset() can arrive on the UI thread while process() runs, so they only raise a flag and the engine is
//     reset at the start of the next block, on the audio thread.
//
// MIDI: the MPC gives effects no MIDI and drops plugin MIDI output, so there is no MIDI code. Parameter values are the
// pedal's CC values; docs/CC-MAP.md shows how to drive the real pedal from an MPC MIDI track with the same numbers.

#include "mpc_plugin.h"
#include "gc_preset_report.h"   // the MPC's knobs follow a preset pick
#include "bad_engine.h"
#include "bad_params.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>   // std::this_thread::yield only: DownBad starts no threads
#include <vector>

using namespace badp;

class DownBad : public mpc::Plugin
{
public:
    DownBad() : mpc::Plugin(makeInfo())
    {
        using namespace mpc;
        auto knob = [&](const char* id, const char* name, float def) { addParam(floatParam(id, name, 0.0f, 127.0f, def, "", 0)); };
        auto tri = [&](const char* id, const char* name, std::vector<std::string> c, int def) { addParam(choiceParam(id, name, std::move(c), def)); };
        knob("volume", "Volume", 46);   // level-matched, 2026-12-06: dry + wet are both unity at noon MIX, so the default sits ~4 dB under pedal unity
        // pedal face
        knob("time", "Time", 64);
        knob("modw", "Modify Wet", 40);
        tri("wetmode", "Wet Mode", { "Soup", "Relay", "Flip" }, 0);
        addParam(boolParam("weton", "Wet On", true));      // on, so the effect is heard on insert (and on the MPC Sample)
        knob("mix", "Mix", 64);
        knob("clock", "Clock", 127);
        tri("routing", "Routing", { "In", "In+Loop", "Loop" }, 1);
        tri("preset", "Preset", { "Left", "Live", "Right" }, 1);
        knob("length", "Length", 127);
        knob("modl", "Modify Loop", 64);
        tri("loopmode", "Loop Mode", { "Burst", "Radio", "Mask" }, 0);
        addParam(boolParam("loopon", "Loop On", false));
        // hidden options
        knob("cross", "Cross", 0);
        knob("eq", "EQ", 64);
        tri("sync", "Sync", { "Loop>Wet", "Off", "Wet>Loop" }, 1);
        addParam(boolParam("freeze", "Freeze", false));
        knob("balance", "Balance", 64);
        knob("glue", "Glue", 20);
        tri("spreadsolo", "Spread Solo", { "Wet", "Both", "Loop" }, 1);
        knob("rampspeed", "Ramp Speed", 64);
        knob("fade", "Fade", 127);
        knob("blend", "Blend", 0);
        tri("crossin", "Cross Input", { "Wet>Loop", "Input", "Loop>Wet" }, 1);
        addParam(boolParam("overdub", "Overdub", false));
        // dip switches
        addParam(boolParam("dip_time", "Ramp Time", false));
        addParam(boolParam("dip_modw", "Ramp Mod W", false));
        addParam(boolParam("dip_clock", "Ramp Clock", false));
        addParam(boolParam("dip_modl", "Ramp Mod L", false));
        addParam(boolParam("dip_length", "Ramp Length", false));
        addParam(boolParam("dip_bounce", "Bounce", false));
        tri("dip_sweep", "Sweep", { "Bottom", "Top" }, 0);
        tri("dip_polarity", "Polarity", { "Fwd", "Rev" }, 0);
        addParam(boolParam("dip_miso", "Miso", false));
        addParam(boolParam("dip_spread", "Spread", false));
        addParam(boolParam("dip_drykill", "Dry Kill", false));
        addParam(boolParam("dip_trails", "Trails", false));
        addParam(boolParam("dip_latch", "Latch", false));
        addParam(boolParam("dip_half", "Half", false));
        addParam(boolParam("dip_smooth", "Smooth", false));
        addParam(boolParam("dip_dryglue", "Dry Glue", false));
        // MIDI / misc
        tri("midiclock", "MIDI Clock", { "Ignore", "Follow" }, 0);
        tri("ramping", "Ramping", { "Stop", "Run" }, 1);
        std::vector<std::string> divs(bad::kDivName, bad::kDivName + bad::kNumDivs);
        tri("divwet", "Clk Div Wet", divs, 5);
        tri("divloop", "Clk Div Loop", divs, 5);
        { Param p = boolParam("tap", "Tap", false); p.automatable = false; addParam(p); }
        knob("expr", "Expression", 0);
        addParam(boolParam("expactive", "Exp Active", false));
        addParam(intParam("midich", "MIDI Ch", 1, 16, 2));
        { Param p = boolParam("savel", "Save Left", false); p.automatable = false; addParam(p); }
        { Param p = boolParam("saver", "Save Right", false); p.automatable = false; addParam(p); }
        tri("eqtarget", "EQ Target", { "Wet", "Both", "Loop" }, 0);
        // BENT page: circuit bends. Plugin-only (no pedal CC); every one is inert while Bend is down.
        knob("b_hop", "Hop", 0);
        knob("b_warble", "Warble", 0);
        knob("b_howl", "Howl", 0);
        knob("b_bleed", "Bleed", 0);
        knob("b_fry", "Fry", 0);
        knob("b_hiccup", "Hiccup", 0);
        tri("b_hopmode", "Hop Mode", { "5ths", "Oct", "Chaos" }, 0);
        addParam(boolParam("b_bend", "Bend", false));
        // appended 0.2.0 (MIDI page): Soup step speed, 0 = Auto (the pedal's behaviour, so old projects sound the same)
        knob("steprate", "Step Rate", 0);
        if (numParams() != kNumParams) mpc::log("DownBad: parameter count mismatch");

        addPrograms();
        for (int i = 0; i < kNumParams; ++i) { eff_[i].store(getNormalised(i)); held_[i].store(false); }
        for (auto& sl : slots_) { sl.valid.store(false); for (auto& v : sl.v) v.store(0.0f); }
    }

    void prepare(double sampleRate, int /*maxBlockSize*/) override
    {
        pendingFs_.store(sampleRate > 1000.0 ? sampleRate : 48000.0, std::memory_order_release);
        resetPending_.store(true, std::memory_order_release);
    }

    void reset() override { resetPending_.store(true, std::memory_order_release); }

    void process(mpc::ProcessContext& ctx) override
    {
        const double newFs = pendingFs_.exchange(0.0, std::memory_order_acq_rel);
        if (newFs > 0.0) { fs_ = newFs; engine_.prepare((float)fs_); resetPending_.store(true); }
        if (resetPending_.exchange(false, std::memory_order_acq_rel)) audioReset();
        int ready = kStageReady;
        if (stage_.compare_exchange_strong(ready, kStageReading, std::memory_order_acq_rel))
        {
            applyStaged();
            stage_.store(kStageIdle, std::memory_order_release);
        }
        updatePresetHold();

        const int n = ctx.numFrames;
        const double dt = (double)n / fs_;
        bad::Settings s;
        s.volume = eff(kVolume);
        s.wetMode = effInt(kWetMode); s.routing = effInt(kRouting); s.loopMode = effInt(kLoopMode);
        s.wetOn = getBool(kWetOn); s.loopOn = getBool(kLoopOn);
        s.cross = eff(kCross); s.eq = eff(kEq); s.balance = eff(kBalance); s.glue = eff(kGlue);
        s.fade = eff(kFade); s.blend = eff(kBlend);
        s.sync = effInt(kSync); s.spreadSolo = effInt(kSpreadSolo); s.crossIn = effInt(kCrossIn); s.eqTarget = effInt(kEqTarget);
        s.freeze = getBool(kFreeze); s.overdub = getBool(kOverdub);
        s.miso = effBool(kDipMiso); s.spread = effBool(kDipSpread); s.dryKill = effBool(kDipDryKill);
        s.trails = effBool(kDipTrails); s.half = effBool(kDipHalf); s.smooth = effBool(kDipSmooth); s.dryGlue = effBool(kDipDryGlue);
        s.mix = eff(kMix);
        s.bend = effBool(kBend);
        s.bHop = eff(kBHop); s.bWarble = eff(kBWarble); s.bHowl = eff(kBHowl); s.bBleed = eff(kBBleed);
        s.bFry = eff(kBFry); s.bHiccup = eff(kBHiccup); s.bHopMode = effInt(kBHopMode);

        // --- ramping / expression on the knobs whose CONTROL dips are on ---
        float time = eff(kTime), modW = eff(kModW), clock = eff(kClock), modL = eff(kModL), length = eff(kLength);
        const bool anyOn = s.wetOn || s.loopOn;
        const bool bounce = effBool(kDipBounce);
        if (anyOn && !prevAnyOn_ && !bounce) ramper_.trigger();   // RAMP: one movement when the pedal turns on
        prevAnyOn_ = anyOn;
        const bool targets = effBool(kDipTime) || effBool(kDipModW) || effBool(kDipClock) || effBool(kDipModL) || effBool(kDipLength);
        if (targets)
        {
            float w;
            if (effBool(kExpActive))
            {
                w = eff(kExpression) / 127.0f;
                if (effInt(kDipPolarity) == 1) w = 1.0f - w;
            }
            else
                w = ramper_.advance(dt, eff(kRampSpeed), 0.0f, bounce, effInt(kRamping) == 1);
            const bool top = effInt(kDipSweep) == 1;
            if (effBool(kDipTime)) time = bad::Ramper::apply(time, w, top);
            if (effBool(kDipModW)) modW = bad::Ramper::apply(modW, w, top);
            if (effBool(kDipClock)) clock = bad::Ramper::apply(clock, w, top);
            if (effBool(kDipModL)) modL = bad::Ramper::apply(modL, w, top);
            if (effBool(kDipLength)) length = bad::Ramper::apply(length, w, top);
        }
        s.time = time; s.modW = modW; s.clock = clock; s.modL = modL; s.length = length;

        // --- tempo: MIDI Clock "Follow" uses the MPC's tempo; tap tempo (each touch of TAP flips the parameter) ---
        const mpc::Transport& tr = ctx.transport;
        if (effInt(kMidiClock) == 1 && tr.valid && tr.tempoValid && tr.bpm > 20.0 && tr.bpm < 1000.0) s.quarterSec = 60.0 / tr.bpm;
        s.divWet = bad::kDivQ[std::clamp(effInt(kDivWet), 0, bad::kNumDivs - 1)];
        s.divLoop = bad::kDivQ[std::clamp(effInt(kDivLoop), 0, bad::kNumDivs - 1)];
        const float tapN = getNormalised(kTap);
        if (tapN != lastTapN_)
        {
            lastTapN_ = tapN;
            if (lastTapSample_ >= 0)
            {
                const double sec = (double)(sampleCount_ - lastTapSample_) / fs_;
                if (sec > 0.03 && sec < 20.0) { tapSec_ = sec; tapTime_ = eff(kTime); }
            }
            lastTapSample_ = sampleCount_;
        }
        if (tapSec_ > 0.0 && std::fabs(eff(kTime) - tapTime_) > 2.0f) tapSec_ = 0.0;   // moving TIME leaves tap tempo
        s.tapSec = tapSec_;
        // --- Soup STEP RATE: 0 = Auto; else free (250 ms .. 12 ms) or, with MIDI Clock Follow, a note value ---
        const float sr = eff(kStepRate);
        if (!bad::stepAuto(sr))
            s.stepSec = s.quarterSec > 0.0 ? (float)(s.quarterSec * bad::kStepSyncQ[bad::stepSyncIdx(sr)]) : bad::stepFreeSec(sr);
        sampleCount_ += n;

        engine_.set(s);
        const float* inL = ctx.inputs[0];
        const float* inR = ctx.numInputs > 1 ? ctx.inputs[1] : ctx.inputs[0];
        float* outL = ctx.outputs[0];
        float* outR = ctx.numOutputs > 1 ? ctx.outputs[1] : ctx.outputs[0];
        engine_.process(inL, inR, outL, outR, n);
    }

    bool formatValue(int index, float v, std::string& out) override
    {
        char buf[40];
        const int iv = (int)std::lround(v);
        auto pct = [&](float x) { std::snprintf(buf, sizeof buf, "%d %%", (int)std::lround(x / 1.27f)); out = buf; };
        switch (index)
        {
            case kVolume:
                if (iv <= 0) { out = "Off"; return true; }
                std::snprintf(buf, sizeof buf, "%+.1f dB", 20.0 * std::log10((double)bad::volumeGain(v)));
                out = buf; return true;
            case kClock:
                if (getBool(kDipSmooth)) { std::snprintf(buf, sizeof buf, "%.1fk", (double)bad::clockHz(v, true) * 0.001); out = buf; }
                else out = bad::kClockName[bad::stepOf(bad::kClockTop, v)];
                return true;
            case kTime:
            {
                const int m = getInt(kWetMode);
                if (m == bad::kSoup) { std::snprintf(buf, sizeof buf, "%.1f s", (double)bad::soupDecaySec(v)); out = buf; return true; }
                if (m == bad::kFlip)
                {
                    const float lag = bad::flipLagSec(v) * 1000.0f;
                    if (lag < 1.0f) { out = "Together"; return true; }
                    std::snprintf(buf, sizeof buf, "%.0f ms", (double)lag); out = buf; return true;
                }
                if (getInt(kMidiClock) == 1) { out = bad::kSyncTimeName[bad::stepOf(bad::kSyncTimeTop, v)]; return true; }
                const float fc = bad::clockHz(get(kClock), getBool(kDipSmooth));
                const float ms = bad::relayFromKnob(v) / fc * 1000.0f;
                std::snprintf(buf, sizeof buf, ms < 1000.0f ? "%.0f ms" : "%.2f s", ms < 1000.0f ? (double)ms : (double)ms * 0.001);
                out = buf; return true;
            }
            case kStepRate:
                if (bad::stepAuto(v)) { out = "Auto"; return true; }
                if (getInt(kMidiClock) == 1) { out = bad::kStepSyncName[bad::stepSyncIdx(v)]; return true; }
                std::snprintf(buf, sizeof buf, "%.0f ms", (double)bad::stepFreeSec(v) * 1000.0); out = buf; return true;
            case kModW:
            {
                const int m = getInt(kWetMode);
                if (m == bad::kRelay)
                {
                    const int r = bad::relayRepeats(v);
                    if (r > bad::kRelayInf) { out = "Infinite"; return true; }
                    std::snprintf(buf, sizeof buf, r == 1 ? "%d repeat" : "%d repeats", r); out = buf; return true;
                }
                if (m == bad::kFlip)
                {
                    const int mask = bad::chordMask(bad::chordOf(v));
                    out.clear();
                    for (int k = 0; k < 6; ++k) if ((mask >> k) & 1) { if (!out.empty()) out += " "; out += bad::kFlipName[k]; }
                    return true;
                }
                if (iv <= 15) { out = "Natural"; return true; }
                std::snprintf(buf, sizeof buf, iv >= 100 ? "Synth %d" : "Soup %d", iv); out = buf; return true;
            }
            case kModL:
            {
                const int m = getInt(kLoopMode);
                if (m == bad::kRadio)
                {
                    int best = 0; float bd = 999.0f;
                    for (int k = 0; k < bad::kNumStations; ++k) { const float d = std::fabs(v - bad::kStationAt[k]); if (d < bd) { bd = d; best = k; } }
                    out = bd <= 3.0f ? bad::kStationName[best] : (bd >= 12.0f ? "Static" : std::string("~") + bad::kStationName[best]);
                    return true;
                }
                if (m == bad::kMask) { std::snprintf(buf, sizeof buf, "%.0f dB", -6.0 - 48.0 * std::clamp(v / 127.0, 0.0, 1.0)); out = buf; return true; }
                std::snprintf(buf, sizeof buf, "%.0f dB", -12.0 - 54.0 * std::clamp(v / 127.0, 0.0, 1.0)); out = buf; return true;
            }
            case kLength:
            {
                const int m = getInt(kLoopMode);
                if (m == bad::kMask) { out = bad::kMaskName[bad::maskOf(v)]; return true; }
                if (m == bad::kBurst) { out = bad::kBurstName[bad::burstOf(v)]; return true; }
                // Radio: what LENGTH means depends on the station
                int best = 0; float bd = 999.0f;
                const float tune = get(kModL);
                for (int k = 0; k < bad::kNumStations; ++k) { const float d = std::fabs(tune - bad::kStationAt[k]); if (d < bd) { bd = d; best = k; } }
                const float len = std::clamp(v / 127.0f, 0.0f, 1.0f);
                switch (best)
                {
                    case bad::kStTape: out = bad::kTapeName[bad::stepOf(bad::kTapeTop, v)]; return true;
                    case bad::kStAmbient: std::snprintf(buf, sizeof buf, "x%.2f", (double)std::exp2(-4.0f * (1.0f - len))); out = buf; return true;
                    case bad::kStOrch: std::snprintf(buf, sizeof buf, "%d voices", 1 + (int)(len * 5.99f)); out = buf; if (len < 0.16f) out = "1 voice"; return true;
                    case bad::kStShoe: std::snprintf(buf, sizeof buf, "Moment %d", 1 + (int)(len * 15.99f)); out = buf; return true;
                    default: std::snprintf(buf, sizeof buf, "%d / loop", (int)std::exp2(std::floor(len * 4.99f))); out = buf; return true;
                }
            }
            case kRampSpeed:
            {
                const double p = bad::Ramper::periodSec(v);
                std::snprintf(buf, sizeof buf, p < 1.0 ? "%.2f s" : "%.1f s", p);
                out = buf; return true;
            }
            case kBalance:
                if (iv == 64 || iv == 63) { out = "Even"; return true; }
                std::snprintf(buf, sizeof buf, iv < 64 ? "Wet %d" : "Loop %d", iv < 64 ? 64 - iv : iv - 64);
                out = buf; return true;
            case kEq:
                if (iv >= 60 && iv <= 67) { out = "Flat"; return true; }
                std::snprintf(buf, sizeof buf, iv < 60 ? "Dark %d" : "Thin %d", iv < 60 ? 60 - iv : iv - 67);
                out = buf; return true;
            case kFade:
                if (iv >= 127) { out = "No Fade"; return true; }
                break;
            case kBlend: case kCross:
                if (iv <= 0) { out = "None"; return true; }
                pct(v); return true;
            case kGlue: pct(v); return true;
            case kTap: case kSaveL: case kSaveR: out = ""; return true;
            case kBHop: case kBWarble: case kBHowl: case kBBleed: case kBFry: case kBHiccup:
                if (iv <= 0) { out = "Off"; return true; }
                pct(v); return true;
            default: break;
        }
        if (index < kNumParams && param(index).kind == mpc::Param::Kind::Float)
        {
            std::snprintf(buf, sizeof buf, "%d", iv);
            out = buf; return true;
        }
        return false;
    }

    // ----- preset slots: saved with the project ---------------------------------------------------------------
    // "DBS1" | u32 nParams | slot L {u8 valid, f32 x n} | slot R {...} | held {u8 x n} | held values {f32 x n}
    void saveExtraState(std::vector<uint8_t>& out) override
    {
        out.clear();
        auto put = [&](const void* p, size_t n) { const uint8_t* b = (const uint8_t*)p; out.insert(out.end(), b, b + n); };
        const uint32_t magic = kMagic, np = kNumParams;
        put(&magic, 4); put(&np, 4);
        for (const SlotA& sl : slots_)
        {
            const uint8_t valid = sl.valid.load() ? 1 : 0;
            put(&valid, 1);
            for (const auto& v : sl.v) { const float f = v.load(); put(&f, 4); }
        }
        for (const auto& h : held_) { const uint8_t b = h.load() ? 1 : 0; put(&b, 1); }
        for (const auto& e : eff_) { const float f = e.load(); put(&f, 4); }
    }

    void loadExtraState(const uint8_t* data, size_t size) override
    {
        uint32_t magic = 0, np = 0;
        if (data == nullptr || size < 8) return;
        std::memcpy(&magic, data, 4); std::memcpy(&np, data + 4, 4);
        // a state from an older version holds fewer parameters (appended later): the rest keep their current values
        if (magic != kMagic || np == 0 || np > (uint32_t)kNumParams) return;
        const size_t slotBytes = 1 + sizeof(float) * np;
        if (size < 8 + 2 * slotBytes + np * (1 + sizeof(float))) return;
        for (;;)
        {
            int st = stage_.load(std::memory_order_acquire);
            if (st != kStageReading && stage_.compare_exchange_weak(st, kStageWriting, std::memory_order_acq_rel)) break;
            std::this_thread::yield();
        }
        size_t pos = 8;
        for (int k = 0; k < 2; ++k)
        {
            staged_.valid[k] = data[pos] != 0; pos += 1;
            for (int i = (int)np; i < kNumParams; ++i) staged_.v[k][i] = getNormalised(i);
            std::memcpy(staged_.v[k], data + pos, sizeof(float) * np); pos += sizeof(float) * np;
        }
        for (int i = 0; i < kNumParams; ++i) staged_.held[i] = i < (int)np && data[pos + i] != 0;
        pos += np;
        for (int i = (int)np; i < kNumParams; ++i) staged_.heldV[i] = getNormalised(i);
        std::memcpy(staged_.heldV, data + pos, sizeof(float) * np);
        stage_.store(kStageReady, std::memory_order_release);   // taken over by the audio thread (applyStaged)
    }

private:
    static constexpr uint32_t kMagic = 0x31534244;   // "DBS1"
    struct SlotA { std::atomic<bool> valid; std::atomic<float> v[kNumParams]; };
    struct Staged { bool valid[2]; float v[2][kNumParams]; bool held[kNumParams]; float heldV[kNumParams]; };

    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo i;
        i.name = "DownBad";
        i.vendor = "GreasyCratez";
        i.uniqueId = MPC_FOURCC('D', 'n', 'B', 'd');   // == "uid" in plugin.json
        i.version = 2010;
        i.isInstrument = false;
        i.numInputs = 2;
        i.numOutputs = 2;
        i.sendsMidi = false;
        i.wantsMidi = false;
        i.tailSamples = 0;     // trails, frozen pads and loops ring on
        return i;
    }

    // Parameters a preset slot stores: everything that shapes the sound, not the footswitch states, the toggle itself,
    // momentary buttons or the MIDI channel.
    static bool inPreset(int i)
    {
        return i != kWetOn && i != kLoopOn && i != kFreeze && i != kOverdub && i != kPreset && i != kTap &&
               i != kMidiCh && i != kSaveL && i != kSaveR;
    }

    float eff(int i) const { return param(i).toPlain(eff_[i].load(std::memory_order_relaxed)); }
    int effInt(int i) const { return (int)std::lround(eff(i)); }
    bool effBool(int i) const { return eff(i) >= 0.5f; }

    // Audio thread only: the preset toggle, the pedal's way (see the top of this file).
    void updatePresetHold()
    {
        for (int k = 0; k < 2; ++k)
        {
            const int p = k == 0 ? kSaveL : kSaveR;
            const float sv = getNormalised(p);
            if (sv == lastSave_[k]) continue;
            lastSave_[k] = sv;
            for (int i = 0; i < kNumParams; ++i) slots_[k].v[i].store(inPreset(i) ? eff_[i].load() : 0.0f);
            slots_[k].valid.store(true);
        }
        const int pr = getInt(kPreset);
        if (pr != lastPreset_)
        {
            lastPreset_ = pr;
            const bool recall = pr != 1 && slots_[pr == 0 ? 0 : 1].valid.load();
            for (int i = 0; i < kNumParams; ++i)
            {
                const bool hold = recall && inPreset(i);
                held_[i].store(hold);
                if (hold) { eff_[i].store(slots_[pr == 0 ? 0 : 1].v[i].load()); heldAt_[i] = getNormalised(i); }
            }
        }
        for (int i = 0; i < kNumParams; ++i)
        {
            const float cur = getNormalised(i);
            if (held_[i].load(std::memory_order_relaxed))
            {
                if (cur == heldAt_[i]) continue;
                held_[i].store(false, std::memory_order_relaxed);
            }
            eff_[i].store(cur, std::memory_order_relaxed);
        }
    }

    void audioReset()
    {
        engine_.reset();
        ramper_.reset();
        prevAnyOn_ = false;
        tapSec_ = 0.0; lastTapSample_ = -1; lastTapN_ = getNormalised(kTap);
        lastSave_[0] = getNormalised(kSaveL); lastSave_[1] = getNormalised(kSaveR);
        lastPreset_ = getInt(kPreset);
        for (int i = 0; i < kNumParams; ++i) { held_[i].store(false); eff_[i].store(getNormalised(i)); }
    }

    void applyStaged()
    {
        for (int k = 0; k < 2; ++k)
        {
            for (int i = 0; i < kNumParams; ++i) slots_[k].v[i].store(staged_.v[k][i]);
            slots_[k].valid.store(staged_.valid[k]);
        }
        for (int i = 0; i < kNumParams; ++i)
        {
            const bool hold = staged_.held[i] && inPreset(i);
            held_[i].store(hold);
            if (hold) { eff_[i].store(staged_.heldV[i]); heldAt_[i] = getNormalised(i); }
        }
    }

    // ----- factory programs: genre and mood names only ---------------------------------------------------------
    void addPrograms()
    {
        std::vector<float> def((size_t)numParams());
        for (int i = 0; i < numParams(); ++i) def[(size_t)i] = param(i).def;
        struct KV { int p; float v; };
        auto prog = [&](const char* name, std::initializer_list<KV> kv) {
            std::vector<float> v = def;
            for (const KV& x : kv) v[(size_t)x.p] = x.v;
            addProgram(name, v);
        };
        prog("Init", {});
        prog("Cloud Soup", { { kTime, 96 }, { kModW, 30 }, { kMix, 70 }, { kEq, 48 } });
        prog("Synth Broth", { { kTime, 80 }, { kModW, 118 }, { kMix, 72 }, { kDipSpread, 1 }, { kVolume, 36 } });
        prog("Grumpy Pad", { { kTime, 110 }, { kModW, 90 }, { kMix, 84 }, { kGlue, 50 }, { kClock, 60 }, { kVolume, 30 } });
        prog("Three Knocks", { { kWetMode, 1 }, { kTime, 50 }, { kModW, 20 }, { kMix, 60 } });
        prog("Relay Pile-Up", { { kWetMode, 1 }, { kTime, 64 }, { kModW, 127 }, { kMix, 64 }, { kDipSpread, 1 }, { kGlue, 45 }, { kVolume, 36 } });
        prog("Lo-Fi Slapback", { { kWetMode, 1 }, { kTime, 14 }, { kModW, 0 }, { kMix, 58 }, { kClock, 40 }, { kGlue, 60 } });
        prog("Power Fifths", { { kWetMode, 2 }, { kTime, 0 }, { kModW, 12 }, { kMix, 60 } });
        prog("Staggered Choir", { { kWetMode, 2 }, { kTime, 60 }, { kModW, 110 }, { kMix, 70 }, { kDipSpread, 1 } });
        prog("Octave Grit", { { kWetMode, 2 }, { kTime, 0 }, { kModW, 4 }, { kMix, 64 }, { kGlue, 80 }, { kClock, 70 } });
        prog("Burst Chopper", { { kWetOn, 0 }, { kLoopOn, 0 }, { kLoopMode, 0 }, { kLength, 70 }, { kModL, 80 }, { kMix, 80 } });
        prog("Late Night Radio", { { kWetOn, 0 }, { kLoopMode, 1 }, { kModL, 32 }, { kLength, 40 }, { kMix, 80 }, { kEq, 40 } });
        prog("Dial Surfer", { { kLoopMode, 1 }, { kModL, 80 }, { kLength, 90 }, { kMix, 78 }, { kDipModL, 1 }, { kDipBounce, 1 }, { kRampSpeed, 30 } });
        prog("Masked Up", { { kWetOn, 0 }, { kLoopMode, 2 }, { kModL, 70 }, { kLength, 30 }, { kMix, 80 } });
        prog("Stereo Crusher", { { kWetOn, 0 }, { kMix, 0 }, { kDipDryGlue, 1 }, { kGlue, 96 }, { kVolume, 42 } });
        prog("Bent: Bad Wiring", { { kTime, 90 }, { kModW, 60 }, { kMix, 70 }, { kBend, 1 }, { kBHop, 70 }, { kBWarble, 40 }, { kVolume, 36 } });
        prog("Bent: Feedback Fever", { { kWetMode, 1 }, { kTime, 40 }, { kModW, 60 }, { kMix, 64 }, { kGlue, 70 }, { kBend, 1 }, { kBHowl, 70 }, { kBFry, 40 } });
        prog("Bent: Skipping Disc", { { kWetMode, 2 }, { kModW, 30 }, { kMix, 64 }, { kBend, 1 }, { kBHiccup, 90 }, { kBBleed, 50 }, { kBHopMode, 1 }, { kBHop, 30 } });
    }

    bad::Engine engine_;
    bad::Ramper ramper_;
    double fs_ = 48000.0;
    bool prevAnyOn_ = false;
    int64_t sampleCount_ = 0, lastTapSample_ = -1;
    double tapSec_ = 0.0;
    float tapTime_ = 0.0f, lastTapN_ = 0.0f;
    std::atomic<double> pendingFs_{ 0.0 };
    std::atomic<bool> resetPending_{ true };
    SlotA slots_[2];
    std::atomic<float> eff_[kNumParams];
    std::atomic<bool> held_[kNumParams];
    float heldAt_[kNumParams] = {};
    float lastSave_[2] = { 0.0f, 0.0f };
    int lastPreset_ = 1;
    enum { kStageIdle, kStageWriting, kStageReady, kStageReading };
    Staged staged_{};
    std::atomic<int> stage_{ kStageIdle };
};

GC_PLUGIN_ENTRY(DownBad)
