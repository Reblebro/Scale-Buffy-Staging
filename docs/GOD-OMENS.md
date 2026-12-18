# "god." ambient omens

`src/god-omen.hpp` is a small portable module that decides when `"god."` makes an extra presence cue while stalking. It does not own audio playback or move the creature. `game-expedition.cpp` feeds it the current stalk state and passes any cue to `witnessOmenSound(kind, pan, strength)` on a separate mixer slot. The existing combat/stare cue keeps its own `witnessSound(pan, strength)`.

## Cue kinds

| Kind | When it can play | Strength | Sound shape |
| --- | --- | --- | --- |
| `NearDrag` | not watched, range 3 to under 14 body scales | 0.55 to 0.95, louder when closer | 2.6 s low wet pulsing drag |
| `DistantSnap` | not watched, range 10 to 34 | 0.25 to 0.52 | 0.55 s short dry crack |
| `DistantCry` | not watched, range 34 to 64 | 0.22 to 0.34 | 2.8 s falling wail with tremolo |
| `WatchedBreath` | watched, range 8 to 20 | 0.51 to 0.62 | 2.2 s soft held breath |

- Range is measured in body-scale units, the same unit used by the existing stalk range checks.
- The game counts `"god."` as watched only within 20 body scales. A watched flag beyond 20 is treated as not watched, so the distance cues still play.
- Cues are silent while inactive, outside range 3 to 64, or with non-finite input.
- The first cue waits 3.5 to 7 seconds after activation. Later cues are 5 to 11 seconds apart.
- When two kinds are eligible, the same kind never plays twice in a row.
- The direction uses the lateral pan of `"god."` relative to the player and is always clamped to -1 to 1. All four kinds stay on that same side; distant cues use a narrower stereo spread.
- Output is deterministic for a given seed and input sequence. The game seeds the director from the world seed, so different worlds use different cue timing and order.

## Audio routing and quiet states

- Ambient omens play on their own mixer slot (`witnessOmenSound`), separate from the existing combat/stare cue (`witnessSound`). An omen can no longer occupy the slot and silently drop a combat cue.
- When the stalk becomes quiet (feed, concealed, retreat, inspect, inventory, pause or any loss of active capture or combat), `stopWitnessOmen()` cuts the omen clip with a 5 ms fade to zero instead of letting the rest of the omen clip play over the quiet state or stopping on a hard click. Capture loss, combat loss and a dead or respawning witness are handled at the top of `updateWitness` so early health and mode returns cannot skip the stop.
- Starting or loading a world resets the omen director, including worlds without a stored seed, and cuts any omen clip still playing from the previous world.
- Each omen starts only when its slot is free. The 5 to 11 second gap is longer than the longest omen clip (2.8 seconds), so omens from this layer do not queue up behind each other. Empty, silent or non-finite strength requests are ignored before they can occupy the slot.

## Limits

- Feeding, concealed and retreat modes do not send ambient cues.
- The four omen kinds share the existing stereo mixer and procedural clip path. `src/god-omen-audio.hpp` gives each kind its own length and waveform shape, and there are no new audio assets. Combat cues still use the original `"god."` sound.
- Audio quality and mix were not heard by the author. The clip generator is checked for distinct kinds, finite samples, safe levels, determinism and clamped pan; a human playtest is still needed.
- This is an audio presence layer. It does not add damage, movement, saves or new geometry.

## Offline audio preview

To listen to the four clips without loading world assets, build the preview tool on a machine with a C++ compiler:

```
g++ -std=c++20 -O2 -Isrc tools/omen-audio-preview.cpp -o /tmp/omen-audio-preview
/tmp/omen-audio-preview /tmp/omen-preview
```

It writes `01-near-drag.wav`, `02-distant-snap.wav`, `03-watched-breath.wav` and `04-distant-cry.wav` at typical in-game strength and pan values. These are the raw clips, before mixer ambience and master gain. The game still plays the same generator through the shared mixer.

## Human playtest checklist

- Listen to the four WAV files from the preview tool. `NearDrag` should feel like a wet, close drag, `DistantSnap` a short dry crack, `WatchedBreath` a soft held breath and `DistantCry` a distant falling wail.
- In game, watch for a stalk while `"god."` is hidden and listen for a drag when close, a snap at middle range or a cry far away.
- Look straight at `"god."` within range and listen for the softer held breath.
- Open the pause menu or inventory, let the creature feed or hide, and confirm an omen clip cuts off instead of playing under the menu or quiet mode.
- Confirm the short stare cue still plays after 0.4 seconds of sight, even when an omen is also active.
- To tune loudness or shape, adjust coefficients in `src/god-omen-audio.hpp` and strength ranges in `src/god-omen.hpp`, then run `python3 -B -m unittest tests.test_god_omen` and update `tests/god-omen-audio.cpp` levels if the expected RMS changes.
