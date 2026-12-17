# Adagio · independent voicing preview

The preview retains all of the original Fuchs & Möhr felt-upright recordings,
the credited Salamander mechanical sounds, the editor, preset bytes and
parameter IDs. Patches from version 1.0 load without conversion; they sound
different in the preview because the playback engine was refined. Install
only one Adagio bundle per profile when comparing.

## What changed

- Each note's original recorded layers are calibrated for stereo energy and
  short-window phase correlation. Their spectral changes remain; crossing a
  layer boundary no longer causes the measured small velocity reversals.
- The already-releasing strings follow subsequent partial-pedal moves, with
  a smoothed damper transition. Same-key repeats retire the old voice so
  later pedal moves cannot revive that strike.
- Release noises vary with the force and duration of the strike; the pedal
  transitions are discrete mechanical noises, not mechanical noise on every
  automation update. The noises no longer feed the room. A broad restrained
  shelf affects the captured strings; it does not produce new notes.
- Earlier reflections and a shorter room keep the piano closer. No fresh
  sample library, live physics-modelled instrument, added compressor, or
  oscillator layer was introduced.

## Reproduce the sound comparison

Build the baseline from Git commit 76e102d in a separate checkout and keep
its trusted Adagio processor unchanged. Build this preview separately.
Run (absolute paths recommended):

~~~sh
python3 tools/voicing_ab.py build/tests/adagio_audio before/Adagio.so after/Adagio.so comparison
~~~

Both WAV files are produced from the very same generated, original,
format-0 MIDI performance. The file is saved along with the WAVs. The
test translates MIDI CC64 to this instrument's Pedal parameter; the user
can do the same via automation. The exact same playback harness loads
both processors. At 48 kHz it measures EBU R128 integrated loudness and
true peak; only one constant gain per file is applied, then the audio is
rounded to 24-bit PCM. The report records gain, level, peaks and SHA-256
of both processors and the MIDI file. No commercial piano recording or
external audio effect is involved in this comparison.

The explicit DSP tests check the early attack energy at all 127 MIDI
velocities on six representative keys, two-direction half-pedal with
sample-accurate predecessor checks, same-key repedalling, and the isolated
room's late decay. These complement the earlier 264 checks across the full
88-key range. These are engineering measurements, not a subjective audio
approval or a listening comparison with Native Instruments NOIRE Felt.
