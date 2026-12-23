# DownBad engineering notes

This file gives the signal flow, the algorithms, the CPU load and the limits. The controls copy the original pedal's
manual and MIDI chart. That manual does not give the algorithms. All the DSP here is original.

## Files

| File | Contents |
|---|---|
| `src/bad_engine.h` | The DSP, with no plugin framework: clock core, wet channel, micro-looper, glue, BENT bends |
| `src/bad_params.h` | The parameter order (60 parameters, frozen) and the CC map |
| `src/DownBad.cpp` | Parameters, ramping, expression, tap tempo, preset slots, deferred reset, programs |
| `tools/make_skin.py` | The full skin, drawn from code |
| `tools/bent_spec.py` | The parts on the BENT board, drawn by `tools/bent_board.py` |
| `tests/dsp_test.cpp` | DSP tests (run by `tools/run_tests.py`) |

## Signal flow

```
in --+---------------------------------------------- dry (never clocked) ---------------+
     |                                                                                   | MIX
     +--> resampler --> [ core at CLOCK rate ] --> reconstruction --> GLUE --> VOLUME ----+--> out
                          |
                          +-- micro-looper (records input and wet output all the time)
                          +-- routing: the wet channel hears the input, input + loop, or the loop
                          +-- wet channel: Soup / Relay / Flip
```

## Engine

* **Clock.** The core runs at Fc = 2k to 64k: eleven steps, or a continuous range with SMOOTH. The input goes to the
  core through linear interpolation with no anti-alias filter, so low clocks alias. The output comes back through
  interpolation and a reconstruction low-pass. Buffers count core samples, so the clock scales every time and pitch.
  Filter and oscillator coefficients update every 16 host samples, and only when the clock moves more than 0.2 %.
* **Buffers.** Looper: 65536 core samples (1 s at 64k, 32 s at 2k). HALF dip: 32768. Wet ring: 131072.
* **Soup.** A 4-line feedback delay network (31.7, 41.3, 53.9 and 67.1 ms, Householder mixing) feeds a 12-band
  analyser. TIME sets the decay, 0.4 s to 30 s. The band envelopes drive a resynthesis bank of sine oscillators;
  each oscillator plays the pitch its band hears (zero-crossing tracker, since 0.1.2; before that they sat on the fixed
  band centres and every note came out as the same chord). MODIFY crossfades from
  the natural reverb to the resynthesis; from MODIFY 100 the band levels and pitches are sampled in frames (90 ms
  down to 20 ms). STEP RATE (0.2.0, plugin only) overrides that frame: 250 ms .. 12 ms free, or a note value of the
  host tempo with MIDI Clock Follow, and then steps at any MODIFY where the synth is heard. 0 = Auto (the pedal).
  Freeze stops new input and makes the network lossless.
* **Relay.** Read heads at equal spacing, all at the same level. MODIFY sets 1 to 12 repeats; the last step is
  infinite (soft-clipped feedback). TIME sets the spacing, 256 to 65536 core samples. If the repeats do not fit the
  buffer, the spacing halves until they fit. Spread: odd repeats left, even repeats right.
* **Flip.** Up to four 2-grain pitch shifters. MODIFY selects one of 48 chords made from -Oct, -5th, -4th, +4th, +5th
  and +Oct (6 single notes, 15 pairs, 15 triads, 12 quads). TIME sets the lag between note entries, 0 to 0.75 s.
  Spread pans the notes.
* **Burst.** The engine finds up to 8 onsets in the loop (64 chunks), else it uses an even grid. The looper steps
  through these slices. LENGTH sets how much of each slice plays (1/8 step to full step). Input above the MODIFY
  threshold changes the step order.
* **Radio.** Five stations across MODIFY, at 0, 32, 63, 97 and 127. LENGTH has a different function on each station:
  Tape (speed and direction), Ambient (pitch kept, time slowed 1x to 1/16 by grains), Orchestral (1 to 6 drifting
  play heads, one octave down and up), Shoegaze (a frozen moment, an octave up and reversed), Dance (normal, half
  and double speed, 1 to 16 changes per loop). Between stations: static and a mix of the two stations.
* **Mask.** Parts of the loop louder than the MODIFY threshold change. LENGTH selects the change: Reverse, Oct Down,
  Oct Up, Robot, Crush, Smear.
* **Cross.** The envelope of one channel opens the level of the other channel and bends its pitch through a short
  modulation delay. CROSS INPUT selects the source (wet to loop, input to both, loop to wet).
* **EQ.** A tilt on the wet channel, the loop, or both (EQ Target). At noon it is flat. Below noon a low-pass closes
  (300 Hz to 18 kHz). Above noon a high-pass opens (20 Hz to 3 kHz).
* **Glue.** Low settings: asymmetric soft saturation. Above approximately 55 %: wave folding and bit reduction. Then
  makeup gain and a DC blocker. DRY GLUE puts the dry signal through it too.
* **Mix, Balance, Blend.** Mix: dry is full left of noon and the effect is full right of it; since 0.2.2 the two legs are normalised to equal power (each -3 dB at noon) and a wet-level governor keeps the effect at or below the held input power (not while BENT HOWL is up). Balance: wet only at 0, even at noon,
  loop only at 127. Blend: when the loop goes through the wet channel, its wet version replaces it. BLEND adds the
  dry loop back.
* **Ramping.** The CONTROL dips select the knobs that move. BOUNCE: continuous motion. RAMP SPEED sets the period,
  30 s to 0.1 s. Ramping Stop holds the ramp.

## BENT

The BENT parameters come after the stock parameters (ids `b_*`). With BEND down, all of them have no effect and the
output is bit-identical to the stock engine (DSP test). Hop and Warble multiply the clock; the result stays in
100 Hz to 70 kHz. Howl sends the output back to the input. Bleed mixes the loop and wet buffers. Fry and Hiccup act
on the effect signal after GLUE. Control-rate work runs every 32 host samples. The bends use their own random
generator, so the stock path does not change.

## Interpretations

The original manual does not specify these items. They are choices made for this plugin:

* All algorithms above, all time and decay ranges, the order of the 48 Flip chords, the Radio station sounds, the Mask
  changes and their order, the Glue curve.
* Sync Wet>Loop: Relay spacing and Flip lag become fractions of the loop length.
* Clock division: the note value that one MPC beat equals (quarter note = no change).

## Differences from the original pedal

* **MIDI Clock starts at Ignore.** The MPC always has a tempo.
* **STEP RATE** (0.2.0) is not on the pedal: Soup's step speed apart from MODIFY. At Auto it behaves as the pedal.
* **Freeze and Overdub are switches.** A touch screen has no footswitch hold. LATCH stays for the CC map and presets.
* **MIX stays MIX while ramping.** RAMP SPEED is a separate knob.
* **Expression.** The MPC has no expression input. EXPRESSION (CC100) replaces ramping when Exp Active is on.
* **Wet On starts on.** The effect is audible when you insert it, also on the MPC Sample.
* **Not modelled:** the analog dry path, true bypass, the footswitch gestures of the hidden menu, factory reset.

## 3D face (0.3.0)

`tools/face3d.py` holds the artwork and the hardware of the PEDAL / HIDDEN page in flat page positions. `tools/stomp3d/`
(see its README) renders it in Blender into `tools/chassis/`, and `make_skin.py` reads those pictures, so a normal build
needs no Blender. Both tabs share `bg_pedal.png`. After a change of art or layout: `bake.py`, `check.py`, `build_all.py`.
The hidden panel's knobs are 72 px and sit up to 15 px lower than before, so EVEN and FLAT stand clear above them. Small
print on the sun is maroon because white on orange was too faint.

## Realtime safety

* The plugin starts no threads and does not write its own parameters. Its only host calls report the knobs after a preset pick.
* The skin draws the LEDs from Wet On, Freeze, Loop On and Overdub.
* TAP and SAVE act on each change of their parameter.
* `prepare()` and `reset()` only set flags. The audio thread does the reset at the start of the next block.
* No per-sample `pow`, `exp` or `sin` in the inner loops. Thresholds and gains are calculated per block.

## CPU

DSP test on an x86 PC, 64k clock, percent of real time for one instance:

| Mode | CPU |
|---|---|
| Soup | 1.41 % (0.1.2, pitch tracking; 0.1.0 measured 1.13 %) |
| Relay, 12 repeats | 0.78 % |
| Flip, 4 notes | 0.86 % |
| Burst | 0.67 % |
| Radio, between stations | 0.67 % |
| Mask | 0.79 % |
| Flip + Radio + Cross + all bends | 0.87 % |

These values are from a computer, not from an MPC. Lower clocks use less CPU.
