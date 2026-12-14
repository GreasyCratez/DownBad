// bad_params.h - DownBad parameter list and its map onto the original pedal's MIDI CCs.
//
// SPDX-License-Identifier: MIT
//
// PARAMETER ORDER IS FROZEN once released (saved projects, the skin, Q-Links and the MPC Sample Knob FX mapping
// depend on it). Only ever append.
//
// Every knob parameter holds the pedal's own MIDI value (0..127) and every toggle the pedal's step, so a plugin value
// is the CC value the real pedal wants (the original pedal's MIDI manual). kCC below is that map; docs/CC-MAP.md prints it and the
// MIDI page draws it. Default MIDI channel 2 (the pedal's default).
//
// Parameter 0 is the effect VOLUME (the pedal's hidden "hold right + MIX", CC30): the MPC nudges parameter 0 on every
// load, and a volume knob is the one control where that does no harm.

#pragma once

namespace badp {

enum P
{
    kVolume,                                   // effect volume (CC30), noon = unity
    // --- pedal face: one column per vertical strip (the Q-Link banks of the PEDAL tab) -----------------------
    kTime, kModW, kWetMode, kWetOn,            // wet channel strip:   TIME, MODIFY, SOUP/RELAY/FLIP, footswitch
    kMix, kClock, kRouting, kPreset,           // centre strip:        MIX (RAMP), CLOCK, routing toggle, preset toggle
    kLength, kModL, kLoopMode, kLoopOn,        // micro-looper strip:  LENGTH, MODIFY, BURST/RADIO/MASK, footswitch
    // --- hidden options (HIDDEN tab): each sits where it lives on the pedal (hold both footswitches) ----------
    kCross, kEq, kSync, kFreeze,               // under TIME, wet MODIFY, wet toggle; FREEZE = wet footswitch hold
    kBalance, kGlue, kSpreadSolo, kRampSpeed,  // under MIX, CLOCK, routing; ramp speed (MIX while ramping)
    kFade, kBlend, kCrossIn, kOverdub,         // under LENGTH, loop MODIFY, loop toggle; OVERDUB = loop footswitch hold
    // --- dip switches: left bank CONTROL (ramping / expression targets), right bank CUSTOMIZE ----------------
    kDipTime, kDipModW, kDipClock, kDipModL, kDipLength, kDipBounce, kDipSweep, kDipPolarity,
    kDipMiso, kDipSpread, kDipDryKill, kDipTrails, kDipLatch, kDipHalf, kDipSmooth, kDipDryGlue,
    // --- MIDI / misc --------------------------------------------------------------------------------------------
    kMidiClock, kRamping, kDivWet, kDivLoop, kTap, kExpression, kExpActive, kMidiCh, kSaveL, kSaveR, kEqTarget,
    // --- BENT page: circuit bends, plugin only, all inert while Bend is down ----------------------------------------
    kBHop, kBWarble, kBHowl, kBBleed, kBFry, kBHiccup, kBHopMode, kBend,
    // --- appended 0.2.0 ---------------------------------------------------------------------------------------------
    kStepRate,                                 // Soup STEP RATE (MIDI page): 0 = Auto (wet MODIFY sets it)
    kNumParams
};

// CC number per parameter (-1 = plugin only, no pedal CC).
constexpr int kCC[kNumParams] = {
    30,
    14, 17, 21, 103,
    15, 18, 22, -1,
    16, 19, 23, 102,
    24, 27, 31, 105,
    25, 28, 32, 20,
    26, 29, 33, 106,
    61, 62, 63, 64, 65, 66, 67, 68,
    71, 72, 73, 74, 75, 76, 77, 78,
    51, 52, 53, 54, 93, 100, -1, -1, -1, -1, 85,
    -1, -1, -1, -1, -1, -1, -1, -1,
    -1,
};

// Three-way toggles: the CC value sent for each position, and how a received value is read (MIDI manual:
// "0, 1" / "2" / ">2").
constexpr int kTriOut[3] = { 0, 2, 127 };
inline int triFromCC(int v) { return v <= 1 ? 0 : (v == 2 ? 1 : 2); }

}  // namespace badp
