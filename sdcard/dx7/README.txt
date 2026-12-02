DX7 cartridges
==============

The DX7 engine (Synth_Dexed, the engine of Dexed and MiniDexed) plays the
voices of DX7 cartridges: 32-voice SysEx files (.syx) in this folder.

- A cartridge is a DX7 bulk dump of 32 voices: 4104 bytes (or the 4096 bytes
  of the voices alone). Other files are left out; the Pi's log says which.
- Up to 128 cartridges, numbered 0-127 in name order. Naming them
  000_name.syx, 001_name.syx... (as MiniDexed's "sysex/voice" folder) fixes
  their numbers.
- None come with the package. Without them every channel plays INIT VOICE.

Program Change 0-127 on a channel picks voice 0-31 of the channel's cartridge
and of the three after it (so a General MIDI file reaches four cartridges);
Bank Select (CC 0 and 32) picks the cartridge. From the Next:
".golem cartridge N" and ".golem patch N" set every channel; button 2 in DX7
mode picks the next voice. [dx7] in mt32-pi.cfg sets the cartridge, voice,
polyphony and gain at start-up.

Synth_Dexed: https://codeberg.org/dcoredump/Synth_Dexed (GPL-3.0).
