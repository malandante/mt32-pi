Drum kits
=========

The drum machine plays one sound per MIDI note, on General MIDI's drum map
(36 bass drum, 38 snare, 42 closed hi-hat, 46 open hi-hat, 49 crash...).

Kit 0 is the Golem's own: made by synthesis when the Pi starts, in the manner
of the analogue drum machines, with a sound for every General MIDI drum note
from 35 to 81. It needs nothing on the card.

Your own kits: a folder here per kit, numbered 1 onwards in name order (up
to 31). In each folder, a WAV file per note, its name starting with the
note's number:

    drums/
      01_Rock/
        36_kick.wav
        38_snare.wav
        42_hat_closed.wav
        46_hat_open.wav

- WAV: PCM 8, 16, 24 or 32 bits, or 32-bit float; mono or stereo; any sample
  rate (converted when loading). Up to 10 seconds a sound.
- A note the kit lacks plays kit 0's.
- [drums] memory in mt32-pi.cfg (64 MB) caps the samples; kits that do not
  fit are left out. The Pi's log lists the kits and any file it skipped.

Program Change on a channel picks its kit. From the Next: ".golem engine
drums" and ".golem patch N" (every channel), or ".golem channel 10 drums" to
play a song's drums here and the rest on another engine. Button 2 in drums
mode picks the next kit.
