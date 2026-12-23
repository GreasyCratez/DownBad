# DownBad for MPC

DownBad is a BAD MOOD-style insert effect for standalone Akai MPCs: a wet channel, a micro-looper and a saturator.

![DownBad PEDAL page](docs/screenshots/downbad.png)

* **Wet channel:** Soup (spectral reverb), Relay (equal-volume repeats), Flip (staggered harmonies). Freeze holds all three.
* **Micro-looper:** it records all the time. Burst (sliced steps), Radio (five stations), Mask (disguises loud parts).
* **GLUE:** a saturator at the end of the chain.
* **CLOCK:** one sample rate for the wet channel and the looper, 2k to 64k. The dry signal does not go through it.
* Hidden options, 16 dip switches, ramping, tap tempo, MPC tempo sync, two preset slots.
* **BENT page:** six circuit bends. They have no effect while BEND is down.

Each knob value is the MIDI CC value of the original pedal ([docs/CC-MAP.md](docs/CC-MAP.md)).
The full manual is [docs/MANUAL.md](docs/MANUAL.md).

Not affiliated with or endorsed by the makers of the original hardware.

## Requirements

* MPC OS 3.10.1 or later.
* On the MPC, go to **Preferences > Enhancements (Beta)**. Turn on **Enable Enhancements** and **External Plugin Support**.

## Install

**OpenMPC Plugin Manager:** the [OpenMPC catalog](https://open-mpc.github.io/) lists DownBad (id `downbad`). In the
Plugin Manager, select DownBad, then select **Apply**. The MPC restarts one time.

**By hand:**

1. Download `DownBad-<version>-mpc-sdk.zip` from the [Releases](../../releases) page.
2. Unzip it.
3. Copy the folder `GreasyCratez - VST - DownBad` into the folder `VST2 Plugins` at the root of an MPC drive.
4. Restart the MPC.
5. Add an insert effect: **External VST Plugins > GreasyCratez > DownBad**.

The same folder works on 32-bit and 64-bit MPCs. To remove DownBad, delete the folder.

## MPC Sample (Knob FX)

DownBad also runs on the MPC Sample as Knob FX. It needs firmware 1.4.0 or later.

1. On the MPC Sample, go to **MIDI Config > Dev Enhancements (Beta)**.
2. Turn on **Custom Plug-In Support**.
3. From the **Project** screen, enter **SD Card Access** mode. The microSD card shows as a drive on the computer.
4. Copy the folder `GreasyCratez - VST - DownBad` into the folder `VST2 Plugins` at the top of the card.
5. Eject the card on the computer. Then exit **SD Card Access** mode.

The MPC Sample has no plugin screen. These six knobs are the full control set:

| Knob | Parameter | Shift + knob | Parameter |
|---|---|---|---|
| 1 | Time | 1 | Clock |
| 2 | Modify (wet) | 2 | Glue |
| 3 | Mix | 3 | Wet Mode (Soup / Relay / Flip) |

The wet channel is on when the effect loads.

## Pages and Q-Links

Touch a control to select its Q-Link bank. The PEDAL and HIDDEN pages use vertical banks: each bank is one column
of four, read from top to bottom. The DIPS, MIDI and BENT pages use horizontal banks: each bank is one row of four,
read from left to right.

**PEDAL** (the pedal face; the hidden options panel is on the right). Column banks.

| Q-Link | Bank 1 (wet) | Bank 2 (centre) | Bank 3 (looper) |
|---|---|---|---|
| 1 (top) | Time | Mix | Length |
| 2 | Modify (wet) | Clock | Modify (loop) |
| 3 | Wet Mode | Routing | Loop Mode |
| 4 (bottom) | Wet On | Preset | Loop On |

**HIDDEN** (the same screen; the Q-Links control the hidden options panel). Column banks.

| Q-Link | Bank 1 | Bank 2 | Bank 3 |
|---|---|---|---|
| 1 (top) | Cross | Balance | Fade |
| 2 | EQ | Glue | Blend |
| 3 | Sync | Volume | Cross Input |
| 4 (bottom) | Freeze | Ramp Speed | Overdub |

Spread Solo is a touch control only.

**DIPS** (the two dip switch banks). Row banks: each bank is four adjacent switches, left to right.

| Bank | Switches |
|---|---|
| 1 | Ramp Time, Ramp Mod W, Ramp Clock, Ramp Mod L |
| 2 | Ramp Length, Bounce, Sweep, Polarity |
| 3 | Miso, Spread, Dry Kill, Trails |
| 4 | Latch, Half, Smooth, Dry Glue |

**MIDI** (sync, expression, output, Soup step rate, and the CC chart). Row banks.

| Bank | Controls, left to right |
|---|---|
| 1 | Volume, Clk Div Wet, Clk Div Loop, Expression |
| 2 | Step Rate |

MIDI Clock, Ramping, Exp Active, EQ Target, MIDI Ch, Tap, Save L and Save R are touch controls only.

**BENT** (the circuit board). Row banks.

| Bank | Controls, left to right |
|---|---|
| 1 (top row) | Hop, Warble, Howl, Bleed |
| 2 (bottom row) | Fry, Hiccup, Hop Mode, Bend |

**Program mode** (row banks, left to right):

| Bank | Controls |
|---|---|
| 1 | Time, Modify (wet), Mix, Clock |
| 2 | Length, Modify (loop), Glue, Volume |
| 3 | Cross, EQ, Balance, Blend |
| 4 | Fade, Ramp Speed, Wet On, Loop On |

### Gallery

| | |
|---|---|
| ![PEDAL](docs/skin-preview/DownBad%20-%20PEDAL.png) | ![HIDDEN](docs/skin-preview/DownBad%20-%20HIDDEN.png) |
| ![DIPS](docs/skin-preview/DownBad%20-%20DIPS.png) | ![MIDI](docs/skin-preview/DownBad%20-%20MIDI.png) |
| ![BENT](docs/skin-preview/DownBad%20-%20BENT.png) | |

## Tested on

From [tested.json](tested.json):

| Version | Device | MPC OS | Date |
|---|---|---|---|
| 0.1.0 | MPC Key 61 | 3.10.1.12 | 2026-12-05 |
| 0.1.2 | MPC Key 61 | 3.10.1.12 | 2026-12-07 |
| 0.2.0 | MPC Key 61 | 3.10.1.12 | 2026-12-10 |
| 0.2.1 | MPC Key 61 | 3.10.1.12 | 2026-12-14 |
| 0.2.2 | MPC Key 61 | 3.10.1.12 | 2026-12-14 |
| 0.3.0 | MPC Key 61 | 3.11.0.12 | 2026-12-22 |

It was not tested on a 64-bit MPC or on an MPC Sample.

## Build from source

Put this folder in `plugins/DownBad` of the [Akai MPC Plugin SDK](https://github.com/inmusic-software/mpc-plugin-builder-sdk).
Then run `python tools/build_all.py` (Python with Pillow).

## Contact

Found a bug? Open an issue here with the plugin version, your MPC model and MPC OS version.
Anything else: [support@greasy.wtf](mailto:support@greasy.wtf). New releases and announcements:
[Discord](https://greasy.wtf/discord). Made something with it? We love being tagged:
[X @GreasyCratez](https://x.com/GreasyCratez) · [Instagram @greasy.wtf](https://instagram.com/greasy.wtf),
or post it in #show-and-tell on [Discord](https://greasy.wtf/discord).
All GreasyCratez plugins: [greasy.wtf/cratez](https://greasy.wtf/cratez).

## Licence

MIT ([LICENSE](LICENSE)). All DSP is original. Skin fonts: Barlow Semi Condensed and Sedgwick Ave (SIL Open Font
License, [tools/fonts/](tools/fonts/)). Built with the Akai MPC Plugin SDK.

## Changes

* **0.3.0** (2026-12-22): the pedal and its hidden panel are drawn in 3D: crimson enamel with the striped sun, black knobs, a raised DOWNBAD, charcoal hidden panel with a rust sun. Small words are larger. Every control keeps its place, order and Q-Link. Sound and parameters unchanged.
* **0.2.2** (2026-12-14): the effect is never louder than the input. The user heard DownBad louder than bypass; the new `wet_check` test (every program, 4 input levels, MIX 0 / 25 / 50 / 75 / 100) measured +2.9 dB at the default and up to +12.7 dB on Relay Pile-Up. Two causes: dry and effect were both at full level at noon (about +3 dB where they meet), and the wet channels (stacked Relay repeats, Soup resynthesis, GLUE makeup) had no ceiling. Now the two MIX legs are equal power (crossover unchanged, each -3 dB at noon) and a wet-level governor holds the effect at or below the held power of what you played (400 ms, hold decays over ~4 s, so reverb tails, FREEZE and a playing loop keep their level but cannot climb above the input). Not applied while BENT HOWL is up. wet_check: 0 FAIL on 19 rows, load defaults -1.5 dB, MIX 100 -3.5 .. -8.5 dB. Saved projects get a little quieter at noon MIX and on the loudest wet settings. Peak on a hot input fell from 1.28 to 0.91. Bent: Feedback Fever is a howl program and exempt (it still screams, +32 dB). Tested on the MPC Key 61 2026-12-14.
* **0.2.1** (2026-12-12): picking a preset in the MPC's PRESET menu now moves the knobs on the screen to the preset's values. Before, the sound changed but the knobs kept showing the old settings. Sound and parameters unchanged.
* **0.2.0** (2026-12-07): Soup STEP RATE (new parameter 60, MIDI page, Q-Link bank 2). Sets how fast Soup's
  synthetic half steps its spectrum (the sample-and-hold swirl). Auto (the default) keeps the pedal's behaviour, so
  saved projects sound the same: wet MODIFY 100-127 steps it, 90 ms to 20 ms. Any other value steps Soup at that rate
  whenever its synth is heard (from wet MODIFY 16 up): 250 ms to 12 ms, or a note value (1/4 to 1/64) with MIDI
  Clock Follow. MIDI Clock is now one FOLLOW button to make room.
* **0.1.2** (2026-12-06): Soup fix. The resynthesis half of Soup played 12 fixed pitches, so from about MODIFY 15 up every key sounded the same chord. Each band's oscillator now follows the pitch it hears, so Soup plays the notes you play. Level unchanged (within 0.3 dB); Soup costs about 0.5 % more CPU.
* **0.1.1** (2026-12-06): Level-matched: switching it on no longer jumps in volume against the dry signal (mix law: dry and wet both unity at noon MIX, so default Volume is now 46 instead of 64; with DRY GLUE the Volume knob now also trims the glued output, so Stereo Crusher can be levelled; Volume 64 is unchanged there). Programs Synth Broth, Grumpy Pad, Relay Pile-Up, Bent: Bad Wiring and Stereo Crusher carry their own Volume. Bent: Feedback Fever is a howl program and exempt.
* **0.1.0** First release.
