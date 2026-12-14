# DownBad manual

DownBad is a stereo insert effect for standalone MPCs. It has a wet channel, a micro-looper and a saturator (GLUE).
The wet channel and the looper run at one sample rate, CLOCK. The dry signal does not go through CLOCK.

Most knobs have a range of 0 to 127. This range is the MIDI CC range of the original pedal. The screen shows the
value in its unit (seconds, dB, steps or names). [CC-MAP.md](CC-MAP.md) gives the CC number of each control.

## 1. Signal flow

1. The input goes to the dry path and to the effect core.
2. The core runs at the CLOCK rate. Low CLOCK values give longer loops, longer echoes and more grit.
3. The micro-looper records the input and the wet output all the time, also when it is off.
4. ROUTING selects what the wet channel hears: the input, the input and the loop, or the loop only.
5. GLUE saturates the effect signal. VOLUME sets its level.
6. MIX sets the balance of the dry signal and the effect signal.

## 2. Pages

| Page | Function key | Contents |
|---|---|---|
| PEDAL | 1 | The pedal face: wet strip, centre strip, looper strip. The hidden options panel is on the right. |
| HIDDEN | 2 | The same screen. The Q-Links control the hidden options panel. |
| DIPS | 3 | The CONTROL and CUSTOMIZE dip switch banks, with a note for each switch. |
| MIDI | 4 | Sync, expression, preset save, tap tempo, MIDI channel, and the CC chart. |
| BENT | 5 | Six circuit bends, Hop Mode and the BEND switch. |

Touch controls:

* Drag a knob to change it. Double-tap a knob to open the large editor.
* Touch a legend (SOUP, RELAY, FLIP and so on) to select that position of a toggle. You can also drag the lever.
* Touch a footswitch to turn its channel on or off.

The Q-Link banks of each page are in the README ("Pages and Q-Links").

## 3. PEDAL page

### Wet strip

| Control | Range | Function |
|---|---|---|
| Time | 0-127 | Soup: decay, 0.4 s to 30 s. Relay: spacing of the repeats (or a note value with MIDI Clock Follow). Flip: lag between the note entries, 0 to 0.75 s ("Together" at 0). |
| Modify (wet) | 0-127 | Soup: from natural reverb ("Natural") to resynthesis ("Synth"); from 100 the spectrum steps (sample and hold, faster clockwise; see Step Rate on the MIDI page). Relay: number of repeats, 1 to 12, then "Infinite". Flip: the chord (one of 48). |
| Wet Mode | Soup / Relay / Flip | Selects the wet effect. |
| Wet On | Off / On | The wet footswitch. Default: on. The LED shows on and freeze. |

### Centre strip

| Control | Range | Function |
|---|---|---|
| Mix | 0-127 | Dry and effect balance. At noon both are at full level. |
| Clock | 0-127 | Core sample rate: 2k, 3k, 4k, 6k, 8k, 12k, 16k, 24k, 32k, 48k, 64k. With the SMOOTH dip, the rate changes continuously. |
| Routing | In / In+Loop / Loop | What the wet channel hears. |
| Preset | Left / Live / Right | Live: the controls as they are. Left or Right: plays the sound stored in that slot. |

### Looper strip

| Control | Range | Function |
|---|---|---|
| Length | 0-127 | Burst: how much of each step plays (1/8 step to full step). Radio: one function per station (see below). Mask: the disguise (Reverse, Oct Down, Oct Up, Robot, Crush, Smear). |
| Modify (loop) | 0-127 | Burst: input threshold, -12 dB to -66 dB. Radio: tunes the station. Mask: threshold, -6 dB to -54 dB. |
| Loop Mode | Burst / Radio / Mask | Selects the looper effect. |
| Loop On | Off / On | The loop footswitch. Off: the looper still records. On: the loop plays. |

Radio stations (Modify loop at 0, 32, 63, 97, 127) and the function of Length:

| Station | Length |
|---|---|
| Tape | Speed and direction: 4x, 2x, 1x, 0.5x, reverse or forward |
| Ambient | Time stretch, x1.00 to x0.06, pitch kept |
| Orchestral | 1 to 6 voices, one octave down and up |
| Shoegaze | Selects a frozen moment of the loop (1 to 16) |
| Dance | Speed changes per loop: 1, 2, 4, 8 or 16 |

Between two stations you hear static and a mix of the two stations.

## 4. HIDDEN options

| Control | Range | Function |
|---|---|---|
| Cross | 0-127 (None, then %) | The envelope of one channel opens the level of the other channel and bends its pitch. |
| EQ | 0-127 (Dark / Flat / Thin) | Tilt filter. Below noon: low-pass, 300 Hz to 18 kHz. Above noon: high-pass, 20 Hz to 3 kHz. |
| Sync | Loop>Wet / Off / Wet>Loop | Loop>Wet: the loop length follows the wet time. Wet>Loop: Relay spacing and Flip lag become fractions of the loop. |
| Freeze | Off / On | Holds the wet sound. |
| Balance | 0-127 (Wet / Even / Loop) | Level of the wet channel against the loop. |
| Glue | 0-127 (%) | Saturation. Above approximately 55 %: wave folding and fewer bits. |
| Spread Solo | Wet / Both / Loop | Where the SPREAD dip applies. Touch only. |
| Ramp Speed | 0-127 | Ramp period, 30 s to 0.1 s. |
| Fade | 0-127 ("No Fade" at 127) | While Overdub is on, older material gets quieter on each pass. |
| Blend | 0-127 (None, then %) | When the loop goes through the wet channel, Blend adds the dry loop back. |
| Cross Input | Wet>Loop / Input / Loop>Wet | The source for Cross. |
| Overdub | Off / On | Adds new input to the playing loop. |
| Volume | 0-127 ("Off", then dB) | Effect level. Noon = 0 dB, 127 = approximately +8.9 dB. |

## 5. DIPS page

Each dip switch is Off or On. The dips are saved with each preset.

| Dip | Bank | Function |
|---|---|---|
| Ramp Time, Ramp Mod W, Ramp Clock, Ramp Mod L, Ramp Length | CONTROL | These knobs move with the ramp or with Expression. |
| Bounce | CONTROL | On: continuous motion. Off: one ramp when a channel turns on. |
| Sweep | CONTROL | Bottom: the knob sets the top of the range. Top: the knob sets the bottom. |
| Polarity | CONTROL | Fwd or Rev: the direction of Expression. |
| Miso | CUSTOMIZE | Mono input, stereo output. |
| Spread | CUSTOMIZE | Stereo spread: wide spectra, ping-pong repeats, panned notes. |
| Dry Kill | CUSTOMIZE | No dry signal. |
| Trails | CUSTOMIZE | The wet sound continues after Wet On goes off. |
| Latch | CUSTOMIZE | Kept for the CC map and presets. Freeze and Overdub are always switches here. |
| Half | CUSTOMIZE | Half the loop buffer: the loop is half as long. |
| Smooth | CUSTOMIZE | CLOCK changes continuously, not in steps. |
| Dry Glue | CUSTOMIZE | GLUE also acts on the dry signal. |

## 6. MIDI page

| Control | Range | Function |
|---|---|---|
| Volume | 0-127 | The same Volume as on the HIDDEN panel. |
| Clk Div Wet, Clk Div Loop | 1/32, 1/16, 1/8T, 1/8, 1/8D, 1/4, 1/2, 1/1 | The note value of one MPC beat for the wet channel and the loop. Default 1/4. |
| Expression | 0-127 | Moves the CONTROL-dip knobs when Exp Active is on. |
| MIDI Clock | FOLLOW button | Lit: Relay time, loop length and Step Rate follow the MPC tempo. Default: off (Ignore). |
| Ramping | Stop / Run | Stop holds the ramp at its position. |
| Exp Active | Off / On | On: Expression replaces the ramp. |
| Tap | button | Touch two or more times to set the Relay time (with Clk Div Wet). Move Time to leave tap tempo. |
| Save Left, Save Right | buttons | Store the current sound in the left or right preset slot. |
| EQ Target | Wet / Both / Loop | Where EQ applies. |
| MIDI Ch | 1-16 | Kept for the CC map. The plugin sends no MIDI. Default 2. |
| Step Rate | Auto, 250 ms to 12 ms (Follow: 1/4 to 1/64) | How fast Soup's synthetic half steps its spectrum (sample and hold). Auto (default): as the pedal, wet MODIFY 100-127 steps it (90 ms to 20 ms), smooth below 100. Any other value: stepped at this rate whenever the synth is heard (wet MODIFY 16 up). Q-Link bank 2. Plugin only (no pedal CC). Since 0.2.0. |

## 7. BENT page

The bends have no effect while BEND is down. With BEND down, the output is the same as without the BENT page.

| Control | Range | Function |
|---|---|---|
| Hop | 0-127 (Off, then %) | The clock jumps to other steps and back. |
| Warble | 0-127 (Off, then %) | Vibrato and drift on all clocked sound. |
| Howl | 0-127 (Off, then %) | Sends the output back to the input. GLUE holds the feedback. |
| Bleed | 0-127 (Off, then %) | The loop and wet buffers mix into each other. |
| Fry | 0-127 (Off, then %) | Starved GLUE: asymmetric, gated distortion. |
| Hiccup | 0-127 (Off, then %) | The output skips and repeats short parts. |
| Hop Mode | 5ths / Oct / Chaos | Where Hop jumps: by fifths along the clock steps, by octaves, or to any step. |
| Bend | Off / On | Turns all bends on. |

## 8. Programs

| # | Name | Description |
|---|---|---|
| 1 | Init | All defaults. Soup on. |
| 2 | Cloud Soup | Long Soup reverb. |
| 3 | Synth Broth | Soup with more resynthesis, Spread on. |
| 4 | Grumpy Pad | Long, resynthesised Soup at a lower clock, with Glue. |
| 5 | Three Knocks | Relay with a small number of repeats. |
| 6 | Relay Pile-Up | Relay with infinite repeats, Spread on, Glue. |
| 7 | Lo-Fi Slapback | Short Relay at a low clock with Glue. |
| 8 | Power Fifths | Flip, notes together, a fifth. |
| 9 | Staggered Choir | Flip, notes enter one after another, Spread on. |
| 10 | Octave Grit | Flip octave with high Glue. |
| 11 | Burst Chopper | Burst looper. Wet off. |
| 12 | Late Night Radio | Radio, Ambient station. Wet off. |
| 13 | Dial Surfer | Radio with the loop Modify knob on a ramp. |
| 14 | Masked Up | Mask looper. Wet off. |
| 15 | Stereo Crusher | Mix at 0, Dry Glue on, high Glue: a stereo saturator. |
| 16 | Bent: Bad Wiring | Soup with Hop and Warble. |
| 17 | Bent: Feedback Fever | Relay with Howl and Fry. |
| 18 | Bent: Skipping Disc | Flip with Hiccup, Bleed and Hop by octaves. |

Programs 11 to 14 start with Loop On off. Turn on Loop On to hear the loop.

## 9. Procedures

### Make a loop

1. Play audio through the track.
2. Touch the loop footswitch (Loop On). The loop plays what you just played.
3. Turn Length and Modify (loop) to change the loop.
4. Touch the loop footswitch again to stop the loop.

### Add to a loop

1. Make a loop.
2. On the HIDDEN panel, touch OVERDUB.
3. Play new material. It adds to the loop.
4. Turn Fade below 127 to make older material quieter on each pass.
5. Touch OVERDUB again to stop.

### Store and recall a sound

1. Set the controls.
2. On the MIDI page, touch SAVE L (or SAVE R).
3. Set the Preset toggle to L (or R) to play the stored sound. The controls on the screen do not move.
4. Move a control to take control of that value again.
5. Set the Preset toggle to LIVE to use all controls as they are.

The preset slots are saved with the project. The footswitch states are not part of a preset.

### Sync to the MPC tempo

1. On the MIDI page, set MIDI Clock to FOLLOW.
2. Set Clk Div Wet and Clk Div Loop to the note value of one beat.
3. Turn Time. With Relay, Time selects a note value.

### Use DownBad as a stereo saturator

1. Set Wet On and Loop On to off.
2. Set Mix to 0.
3. On the DIPS page, set Dry Glue to on.
4. Turn Glue to set the amount.

### Use the circuit bends

1. Open the BENT page.
2. Set BEND to up.
3. Turn one bend at a time from Off.
4. Set BEND to down to go back to the stock sound.

## 10. Limits

* The MPC gives effects no MIDI input. DownBad sends no MIDI.
* The MPC has no expression pedal input for plugins. Use the Expression parameter.
* Freeze and Overdub are switches. There is no footswitch hold.
* Not modelled: the analog dry path, true bypass, the footswitch gestures of the hidden menu, factory reset.
* The algorithms are interpretations of the original manual. The sound is not the same as the original pedal.
* On the MPC Sample, only the six Knob FX parameters are available (README).

## 11. CPU

One instance at the 64k clock uses approximately 0.7 % to 1.1 % of real time on an x86 PC (DSP test). Lower clocks
use less. The CPU load on an MPC was not measured. Version 0.1.0 was played on an MPC Key 61 (tested.json).
