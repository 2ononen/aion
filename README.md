# AION

Generative ambient worlds for the **M-VAVE Pocket AMP**. Each world plays on its own, for as long as you let it: a
drone, slow chord pads, sparks (bells, glass, plucked strings), and its weather, through a chorus, a ping-pong tape
echo and a shimmer reverb. Plug in your guitar and play into the same echo and reverb, or play
USB MIDI notes over it.

A sibling of [PLEROMA](https://github.com/2ononen/Pleroma) (Sonicake Pocket Master) and
[EMPYREAN](https://github.com/2ononen/empyrean) (M-VAVE FM-1). Built on [Pendel](https://github.com/hugelton/Pendel),
the open Pocket AMP firmware by Hügelton Instruments, and the path [SKRATCH // WOB](https://github.com/mhellar/wobblelooperpocketamp) opened.

![The twenty-five worlds](https://2ononen.github.io/aion/worlds.png)

**[Play it in the browser](https://2ononen.github.io/aion/)** (the firmware's own code, screen included) ·
**[Install it](https://2ononen.github.io/aion/install/)** · **[Manual](docs/MANUAL.md)**

## The worlds

| | World | Key | Weather | Sparks |
| --- | --- | --- | --- | --- |
| 1 | **HALCYON**, dawn over a calm sea | D major | surf | glass |
| 2 | **NYX**, night, and the wind outside | A minor | wind | bells |
| 3 | **BOREAS**, ice and the north wind | E dorian, quartal | wind, whistling | high glass |
| 4 | **LETHE**, a slow river, rain on it | F pentatonic | rain | plucked strings |
| 5 | **HYPERION**, the sun, and the light it throws | C lydian | fire | chimes |
| 6 | **TARTARUS**, the deep below the deep | B♭ phrygian | the void | low bells |
| 7 | **HESPERIDES**, a garden at dusk, birds in it | G mixolydian | birds | plucked strings |
| 8 | **ASTERION**, between the stars | F♯ dorian | stars | glass |
| 9 | **ARMAGEDDON**, the sky burns | G phrygian dominant | fire | tolling low bells |
| 10 | **ESCHATON**, the end of days | F locrian | the void | low bells |
| 11 | **ELYSIUM**, the fields above the clouds, a choir | E lydian | stars | soft plucked strings |
| 12 | **GEHENNA**, the pit | F# altered | fire | harsh metal bells |
| 13 | **ATLANTIS**, the drowned city, a choir | D dorian | surf | soft bells in long echoes |
| 14 | **PROMETHEUS**, analog cinema | G harmonic minor | rain | resonant brass swells, booms, a slow lead |
| 15 | **CHRONOS**, pulse | A minor | a faint void | organ arpeggios and a heartbeat |
| 16 | **HEPHAESTUS**, glass and metal | C phrygian dominant | a faint void | resonator bowls, gongs, bowed glass |
| 17 | **AETHER**, grain clouds (your guitar too; HOLD freezes them) | E lydian | stars | grains |

Each world has its own scene on the screen, moved by the sound: the sun's path on the sea, snow driven by the wind,
ripples where the rain and the plucks land, birds that fly across when they sing.

## Controls

| Control | What it does |
| --- | --- |
| **Knob** | **TAPE**: the whole world's speed, −12 to +7 semitones. It glides there, like a tape changing speed |
| **PUSH + turn** | the value in the footer: DENSITY, EVOLVE, SPACE, ECHO, MOTION, WEATHER, GUITAR, BRIGHT, SHIMMER, DRONE (50 = the world as designed; EVOLVE is 5 to 30 seconds a chord, 15 at first) |
| **PUSH** | the next value |
| **LEFT / RIGHT** | the previous / next world, a 5-second morph: the drone glides to the new key, the weather crosses over |
| **LEFT held** | HOLD while held: it builds (rising tone, quickening heartbeat) over a sustained world; let go for the drop |
| **RIGHT held** | MUTATE: a new key, the chords in a new order, new drift |
| **VOL+** | HOLD on / off |
| **VOL−** | MUTATE |
| **HOME** | the scene ↔ all seven values; held 1.5 s: every value back to 50, the tape to 0 |
| **Volume knob** | the volume |
| **USB MIDI** | notes: a voice in the world's colour · CC 1 MOTION · CC 64 HOLD · CC 70–79 (or 20–29) the ten values · program change: the world |

## Install

Plug the Pocket AMP into a computer with a USB **data** cable, open the
**[installer](https://2ononen.github.io/aion/install/)** in Chrome or Edge, and press Install. The firmware is also on
each build's page in the Actions tab, and on the releases page.

Two builds come out of every run: `aion-X.Y.Z.fwsc` (what the installer installs) and `aion-X.Y.Z-usbaudio.fwsc`,
which adds Pendel's 2-in / 2-out USB audio (record AION into a computer, or send the computer's sound into the world).

**Back to stock:** get the official firmware from [M-VAVE](https://www.m-vave.com/download) and use the installer's
"Return to the official firmware". AION keeps no settings on the unit. Flashing is at your own risk; if an install is
cut off, the unit stays in update mode and the installer finishes it.

**Not yet tested on a Pocket AMP.** Everything below the hardware layer runs here on a computer: the same engine, app
and screen code as the firmware. On the unit, `p` on Pendel's USB serial console shows the audio
interrupt's longest time (`audio_us_max`) against a block's 1451 µs.

## Build

GitHub Actions builds everything on each push (`.github/workflows/build.yml`): the tests, the sounds, the screens, the
browser player, the firmware and the site. One-time: **Settings → Pages → Source: GitHub Actions**. A tag `v1.0.1`
makes that version and a release.

On a computer:

```
make            # the engine's tests: every world with four seeds, the extremes, HOLD for ten minutes, MUTATE x50
make wav        # and the WAVs in build/wav/ (a tour through every world, and a minute of each)
make screens    # the screens in build/screens/, each world's scene as a GIF
make player     # the browser player: docs/index.html (clang and wasm-ld)
make strict     # the firmware's sources as a 32-bit target sees them; no float, no 64-bit arithmetic
```

The firmware needs the JieLi pi32v2 toolchain, the AC79 SDK's three package files and pendel-bsp (the workflow fetches
all three, pinned): `make gen && JIELI_TOOLCHAIN=... AC79_SDK=... firmware/pa/build.sh`.

## How it is made

- `src/dsp/aion.c`: the engine, fixed point (Q15 in 32 bits, no floating point, no 64-bit multiplies, as felucca-bsp's
  CPU notes ask). Per world: a drone (three partials, two detuned oscillators each, two-pole low-pass), eight pad voices
  on band-limited wavetables, six sparks (two-operator FM or a Karplus-Strong string), a weather generator. Then a
  chorus, a ping-pong echo whose time slews like tape, and an 8-line feedback-delay reverb (Hadamard) with diffusion,
  moving lines and an octave shimmer. About 207 KB of buffers, from the BSP's pool.
- `src/app/app.c`: the controls. The engine runs in the audio interrupt; the buttons and MIDI reach it through two
  queues it empties at the start of each block.
- `src/ui/aion_ui.c`: the scenes, on Pendel's canvas (`gfx.c`) and fonts.
- `firmware/pa/`: Pendel's firmware glue, unchanged but for the names.

## Licence

[GPL-3.0-only](LICENSE), as Pendel; pendel-bsp is MPL-2.0; the fonts keep their own licences
([LICENSING.md](LICENSING.md), [CREDITS.md](CREDITS.md)).

M-VAVE and Pocket AMP are trademarks of their respective owners. Neither Pendel nor AION is affiliated with or
endorsed by them.
