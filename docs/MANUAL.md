# AION manual

AION turns the Pocket AMP into a small world that plays itself. You don't have to touch it: leave it running and it
keeps changing, chord by chord, for hours. The buttons steer it.

## The screen

- **The header**: the world (during a change, the one it's going to, with a line filling under it) and its key. On
  the right: **TAPE** when the tape isn't at 0, and **HOLD** while the world is held.
- **The scene**: the world's picture, moved by the sound. The sun breathes with the pads, ripples appear where drops
  and plucks land, the stars fly past faster when the tape runs faster, and everything stops still under HOLD.
- **The footer**: the value that PUSH + turn sets, its bar and its number, and a dot that lights when the guitar plays.

## Playing

**Change world:** tap LEFT or RIGHT. The world morphs over about five seconds: the drone glides to the new key, the
weather fades across, new chords begin in the new world's colours, and the picture dips and comes back as the new one.

**Bend time:** turn the knob. TAPE runs from −12 (half speed, an octave down) to +7 semitones. It glides like a tape
changing speed, with a slight wow (more with MOTION). Turn it while the echo rings: the repeats keep their pitch,
the world moves under them.

**Hold:** hold LEFT, or tap VOL+ to latch it. The chords stop changing, no new sparks fall and the weather fades out,
while the drone and the pads sustain and the reverb keeps what it has. Guitar and MIDI still play over it. A change of
world or a MUTATE under HOLD brings one new chord, then holds again.

**The build and the drop:** while held, a tone climbs two octaves, the drone opens and a heartbeat quickens, full
after about 8 seconds (the bar at the top). Let go after a second or more and it drops: a deep hit and a new chord.

**Mutate:** hold RIGHT, or tap VOL−. A new key (a fourth, a fifth, a third or a step away), the chords in a new order, the
sparks in a new register, new drift.

**The values:** tap PUSH to choose one, hold PUSH and turn to set it. 50 is the world as designed; the knob catches
at 50 on the way past.

| Value | What it does |
| --- | --- |
| DENSITY | how many voices a chord has (2 to 6), how often the chords change, how often the sparks fall |
| EVOLVE | how fast the world moves on: 5 to 30 seconds a chord, its slow drifts with it (15 at first) |
| SPACE | the reverb's length (about 1 s to 40 s) and how much goes into it |
| ECHO | how much goes into the echo, and how long it repeats |
| MOTION | the drift: detune, the drone's breathing, the chorus, the tape's wow |
| WEATHER | the weather's level, from none to twice the world's |
| GUITAR | the guitar's level, dry and into the echo and reverb (0: off) |
| BRIGHT | darker or brighter than the world's design |
| SHIMMER | the octave-up reverb: none, the world's (50), or a lot |
| DRONE | the drone's level: off to twice |

**HOME** shows all seven at once; HOME again goes back to the scene. Hold HOME 1.5 s to put every value back to 50
and the tape to 0.

## Playing over it

**Guitar:** plug in as usual. The guitar goes through a soft gate (so a quiet input doesn't hiss into a 40-second
reverb) into the echo and the reverb with the world. Play slow notes in the world's key (it's on the header);
MUTATE changes it.

**MIDI:** USB MIDI notes play a soft voice in the world's colour (bell-like or glassy, as its sparks). The sustain
pedal (CC 64) holds. CC 1 sets MOTION; CC 70 to 79 (or 20 to 29) set the ten values in order; a program change
picks the world (0 to 24). The Pocket AMP is a USB device: a keyboard plugs into a computer, and a MIDI bridge
(SKRATCH // WOB's `tools/midi_bridge.py`, or any MIDI router) passes it on.

## The worlds

1. **HALCYON**: dawn over a calm sea. D major, warm pads in sevenths and ninths, glass, the surf.
2. **NYX**: night, and the wind outside. A minor, a hollow drone, slow bells, a low wind.
3. **BOREAS**: ice and the north wind. E dorian in fourths, high glass, a whistling wind, lots of shimmer.
4. **LETHE**: a slow river, rain on it. F pentatonic, plucked strings with long echoes, rain.
5. **HYPERION**: the sun, and the light it throws. C lydian, organ-like pads, chimes, a crackling fire, the most shimmer.
6. **TARTARUS**: the deep below the deep. B♭ phrygian, a heavy low drone, rare low bells, the void, the longest reverb.
7. **HESPERIDES**: a garden at dusk. G mixolydian, plucked strings, birds singing in phrases.
8. **ASTERION**: between the stars. F♯ dorian, glass falling through a long echo, starlight pings.
9. **ARMAGEDDON**: the sky burns. G phrygian dominant, a saw drone with a deep sub, tolling low bells, fire and rumble.
10. **ESCHATON**: the end of days. F locrian, the lowest drone, very slow chords, the void, a black sun and falling ash.
11. **ELYSIUM**: the fields above the clouds. E lydian, a choir with slow vibrato, soft plucked strings, faint starlight.
12. **GEHENNA**: the pit. A low choir, harsh metal bells, fire.
13. **ATLANTIS**: the drowned city. A choir and soft bells under a muffled swell, fish and bubbles.
14. **PROMETHEUS** (analog cinema): brass chords that open as they swell, a boom on each change, a slow lead, rain.
15. **CHRONOS** (pulse): an organ arpeggio that builds over each chord, with a heartbeat. DENSITY sets its speed.
16. **HEPHAESTUS** (glass and metal): struck bowls, gongs and bowed glass ringing in long space.
17. **AETHER** (grain clouds): the world and your guitar cut into grains, some reversed or an octave off. HOLD freezes
    what it has recorded and keeps playing it.

## If something goes wrong

AION saves nothing on the unit, so a restart always brings it back to HALCYON with every value at 50.

Pendel's safety net is still there: if the firmware ever stops (a crash, or a main loop that hangs for 3 s), the unit
drops into its boot loader, from where an install always works again. The installer can also return the unit to
M-VAVE's own firmware.

**Four more:** ANUBIS (a sliding reed flute over a frame drum, pyramids and camels), LEVIATHAN (whale calls in the deep), DAEDALUS (8-bit arpeggios in a maze) and ORPHEUS (a worn music box with record dust). DENSITY sets the speed of ANUBIS's drum, DAEDALUS and ORPHEUS; EVOLVE and DENSITY set how often the whales call.

**And three:** INFERNO (nine tolls, each a semitone lower, and falling wails; DENSITY sets the pace), AVALON (harp runs and chimes round a circle of runes) and SYLVANUS (jungle drums, marimba and bird calls).
