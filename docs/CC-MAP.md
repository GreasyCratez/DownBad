# DownBad CC map

Each DownBad parameter value is the value that the original pedal reads on its MIDI CC. Thus you can send a value from
the plugin to the pedal without a change. Source: the original pedal's manual and MIDI chart. The default MIDI channel
is 2. The map is in `src/bad_params.h` (`kCC`). The MIDI page of the skin shows it too.

| Plugin parameter | CC | Values the pedal reads |
|---|---|---|
| Time | 14 | 0-127 |
| Mix | 15 | 0-127 |
| Length | 16 | 0-127 |
| Modify Wet | 17 | 0-127 (Relay: number of repeats, max = infinite; Flip: the chord) |
| Clock | 18 | stepped: 2k 0-4, 3k 5-15, 4k 16-28, 6k 29-40, 8k 41-53, 12k 54-69, 16k 70-83, 24k 84-95, 32k 96-109, 48k 110-121, 64k 122-127 |
| Modify Loop | 19 | 0-127 (Radio: stations at 0 / 32 / 63 / 97 / 127) |
| Ramp Speed | 20 | 0-127 |
| Wet Mode | 21 | Soup 0-1, Relay 2, Flip >2 |
| Routing | 22 | In 0-1, In+Loop 2, Loop >2 |
| Loop Mode | 23 | Burst 0-1, Radio 2, Mask >2 |
| Cross (hidden) | 24 | 0-127 |
| Balance (hidden) | 25 | 0-127 |
| Fade (hidden) | 26 | 0-127 |
| EQ (hidden) | 27 | 0-127, noon flat |
| Glue (hidden) | 28 | 0-127 |
| Blend (hidden) | 29 | 0-127 |
| Volume (hidden) | 30 | 0-127, noon unity |
| Sync (hidden) | 31 | Loop>Wet 0-1, off 2, Wet>Loop >2 |
| Spread Solo (hidden) | 32 | Wet only 0-1, both 2, Loop only >2 |
| Cross Input (hidden) | 33 | Wet>Loop 0-1, Input 2, Loop>Wet >2 |
| MIDI Clock | 51 | 0 ignore, >0 follow |
| Ramping | 52 | 0 stop, >0 run |
| Clk Div Wet / Loop | 53 / 54 | 0 1/32, 1 1/16, 2 1/8T, 3 1/8, 4 dotted 1/8, 5 1/4, 6 1/2, 7 whole |
| Dips CONTROL: Time, Modify W, Clock, Modify L, Length, Bounce, Sweep (B 0 / T >0), Polarity (F 0 / R >0) | 61-68 | off 0, on 1+ |
| Dips CUSTOMIZE: Miso, Spread, Dry Kill, Trails, Latch, Half, Smooth, Dry Glue | 71-78 | off 0, on 1+ |
| EQ Target | 85 | Wet 0-1, Both 2, Loop >2 |
| Tap | 93 | any value > 0 |
| Expression | 100 | 0-127 |
| Loop On (footswitch) | 102 | off 0, on 1+ |
| Wet On (footswitch) | 103 | off 0, on 1+ |
| Freeze | 105 | off 0, on 1+ |
| Overdub | 106 | off 0, on 1+ |
| Preset | PC | PC 1 = right slot, PC 2 = left slot |
| BENT page, Exp Active, Save L/R, MIDI Ch, Step Rate | - | plugin only |

## Control the pedal from the MPC

The MPC gives insert effects no MIDI input, and it ignores MIDI from plugins. Thus DownBad on an MPC track cannot send
MIDI to the pedal. To control the pedal with the same layout, use an MPC MIDI track:

1. Connect the MPC MIDI output to the MIDI input of the pedal. Use a TRS MIDI adapter if the pedal has a TRS jack.
2. Set the pedal to MIDI channel 2.
3. Make a MIDI track that sends to that port on channel 2.
4. Assign the Q-Links of the track to the CCs in the order of the DownBad PEDAL page:
   column 1: 14, 17, 21, 103; column 2: 15, 18, 22, (none); column 3: 16, 19, 23, 102.
5. For the HIDDEN page, use column 1: 24, 27, 31, 105; column 2: 25, 28, 30, 20; column 3: 26, 29, 33, 106.
6. Record or draw CC automation on the track. A value from DownBad gives the same setting on the pedal.
