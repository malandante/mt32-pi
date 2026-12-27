# Changelog

All notable changes to this project will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.0.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

### Added

- Golem `SET_PARAMETER 0F`, the level of the Next's sound where the Golem
  mixes it (`next_input`), in percent, changed at once (`.golem set next`).
  `SAVE` writes it as `next_input_gain`.
- Golem `SET_PARAMETER 28` and `[audio] i2s_trim`: the Pi's I²S clock moved
  by -64 to +62 ppm to match the Next's, which spaces out the faint regular
  click heard through the Next (a sample read twice or skipped where the two
  crystals differ). Changed at once from the Next (`.golem set clock`);
  `SAVE` writes it.

### Fixed

- `config.txt` keeps the Pi's HDMI on (`hdmi_force_hotplug=1`): with the
  amplifier or TV off or on another input when the Pi started, the Golem's
  HDMI sound stayed silent until the next restart.
- Memory: everything but FluidSynth (the MT-32, OPL3, MiniSynth, DX7 and
  drum engines, the drum kits and Circle itself) shared 32 MB, half of it
  taken at start-up; the drum kits alone (`[drums] memory`, 64 MB by default)
  could not fit. Now 128 MB, still leaving the SoundFonts some 800 MB on a
  1 GB board. The drum machine no longer loses about 2 MB at every start,
  nor a block per WAV file over 512 KB (Circle never reuses those).
- The MT-32 engine ignores a DT1 to 09 00 00-0B 7F 7F, as an MT-32 does.
  Munt wrote it past the end of its memory, over its factory settings, and
  the next MT-32 reset (every `.golem play`) then stopped the Pi.
- A failure once the Golem is running (a panic or a CPU exception) restarts
  the Pi, back in about 10 seconds, instead of stopping it with the last bit
  of sound looping and no answer to the Next.

## [golem-1.5.0] - 2026-12-24

Use it with golem-next 1.5.0 on the Next, for `.golem channel`, `.golem
audio`, the new engines and the CPU line of `.golem status`. Three more
engines (MiniSynth, DX7, a drum machine), several engines at once, and the
audio route and CPU readings for the Next. If you keep your old `config.txt`,
change `arm_freq=1500`, `arm_freq_min=600` and `over_voltage=0` in `[pi4]`
for the CPU speed to follow the music (with the old lines the Pi stays at
600 MHz). Checked on a ZX Spectrum Next with a Raspberry Pi 4, 21-24
December 2026; the DX7 with its initial voice only and the drum machine with
its own kit (cartridges and WAV kits not yet on hardware).

### Added

- Golem `SET_PARAMETER 09`, the audio route: where the audio goes
  (`output_device`: PWM, HDMI or I²S) and whether the Next's own sound is
  mixed in (`next_input`), so `.golem status` can show it and `.golem audio`
  change it without taking the card out. A new route is saved to
  `golem-audio.cfg` (read after `golem.cfg`) and the Pi restarts to apply it.
  Readable, not writable, in the settings area, section `00`, byte `09`.
- Golem `SET_PARAMETER` `0A`-`0E`, read-only readings: CPU clock, audio
  load (now and the highest since the last query), SoC temperature, and the
  times the output ran dry. For `.golem status`.
- Pi 4: the CPU speed follows the audio work, with no restart. It runs at
  600 MHz and goes to 1500 MHz (the Pi 4's own speed) when rendering takes
  half of the time at 600; back to 600 when the work would fit in 40 % there
  for 5 seconds. Needs the new `[pi4]` lines of `config.txt`
  (`arm_freq=1500`, `arm_freq_min=600`, `over_voltage=0`); with the old ones
  nothing changes.
- The mixer: several engines at once. Each MIDI channel can play on its own
  engine (`[golem] channel_engines = 1:minisynth, 10:soundfont`; Golem
  `SET_PARAMETER 10`-`1F`, saved by `SAVE`); the rest follow the active
  engine. The engines playing are rendered and summed, clipped at full scale;
  system messages and SysEx reach them all. Host test of the channel map
  (`tests/test_channelmap.cpp`).
- A sixth engine: a drum machine (`include/drums/engine.h`). One-shot
  sounds by MIDI note on General MIDI's drum map, on every channel it gets
  (through the mixer, usually `channel_engines = 10:drums`). Kit 0 is the
  Golem's own, made by synthesis at start-up in the manner of the analogue
  drum machines: 40 sounds, notes 35-81 (`include/drums/analogue.h`). Kits 1
  onwards are the folders of `SD:drums`, in name order, a WAV file per note
  named after it (`36_kick.wav`): PCM 8-32 bits or float, mono or stereo,
  any rate (resampled on loading); a note a kit lacks plays kit 0's. Program
  Change picks the channel's kit; velocity, volume, expression and pan;
  repeated notes and the closed hi-hat cut the earlier sound with a 5 ms
  fade. `[drums] kit`, `voices` (32), `gain` (0.6) and `memory` (64 MB);
  `default_synth = drums`. Golem `SET_SYNTH 5`, availability bit 5,
  `SET_PARAMETER 7` is the kit with the drums active, saved by `SAVE`;
  button 2 in drums mode picks the next kit. Host test: WAV formats, the kit,
  velocity, cuts, voices, pan, kits (`tests/test_drums.cpp`).
- A fifth engine: DX7, Synth_Dexed (the engine of Dexed and MiniDexed;
  GPL-3.0) as a submodule in `external/synth_dexed`, with a stand-in for the
  few CMSIS functions it uses (`include/dx7/arm_math.h`). Every MIDI channel
  is a DX7 of its own (`include/dx7/engine.h`): its voice, volume,
  expression, pan, sustain and sostenuto, pitch bend (RPN 0 for the range,
  two semitones by default), modulation wheel, breath, foot and channel
  pressure. Voices come from DX7 cartridges, the 32-voice `.syx` files of
  `SD:dx7` in name order (none are packaged; without them, INIT VOICE).
  Program Change 0-127 reaches voice 0-31 of the channel's cartridge and the
  three after it; Bank Select picks the cartridge; DX7 SysEx (a voice, a
  cartridge, a voice parameter) changes the channel in its device number.
  Voice data is clamped to the DX7's ranges first. `[dx7] cartridge`,
  `patch`, `voices` (16 per channel) and `gain`; `default_synth = dx7`;
  `channel_engines = 2:dx7`. Golem `SET_SYNTH 4`, availability bit 4,
  `SET_PARAMETER 8` (cartridge) and `7` (the patch of the active engine,
  DX7 or MiniSynth), saved by `SAVE`; button 2 in DX7 mode picks the next
  program. Host test: tuning, bend, volume and pan, sustain, cartridges,
  Bank Select, SysEx, unpacking against Synth_Dexed's own and render lengths
  (`tests/test_dx7.cpp`).
- A fourth engine: MiniSynth, the virtual analogue synthesizer of MiniSynth Pi
  by R. Stange (GPL-3.0-or-later), its sound code in `src/minisynth`. Two
  oscillators, resonant low-pass filter, two envelopes, three LFOs and reverb;
  patches are MiniSynth Pi's own files, `SD:minisynth/patch0.txt` to
  `patch47.txt` (six examples included). `[minisynth] patch`, `voices` (16)
  and `gain`; `default_synth = minisynth`. Golem `SET_SYNTH 3`, availability
  bit 3, `SET_PARAMETER 7` (patch), saved by `SAVE`; button 2 in MiniSynth
  mode picks the next patch. Changes from MiniSynth Pi: all voices on the
  audio core; the oscillators keep a fractional phase, so they stay in tune
  (C8 was about 70 cents sharp); the filter stays below Nyquist at any sample
  rate; the oldest note gives up its voice; sustain pedal, pitch bend (two
  semitones), All Sound Off, Reset All Controllers and All Notes Off. Host
  test: tuning, notes, sustain, stealing, channels, programs, patch files and
  speed (`tests/test_minisynth.cpp`).

### Fixed

- MiniSynth: square, sawtooth and pulse are band-limited (PolyBLEP) and the
  sine table is interpolated: high notes (C7, C8) no longer buzz with
  aliasing. A retriggered or stolen voice starts its attack from the level it
  had instead of from 0 (no click).
- MiniSynth: less work per voice. The filter works out its coefficients only
  when the cutoff moves (at most every 4th sample); LFOs at modulation 0 and
  the second VCO in unison are left out. Sixteen voices of a patch take about
  40 % fewer instructions.
- MiniSynth: volume (CC 7) and expression (CC 11) are each channel's, on top
  of the patch's volume, with the General MIDI curve. CC 7 used to set the
  patch's volume (MiniSynth Pi's map): a General MIDI song played 13 to
  20 dB louder than on the other engines, and left the patch changed.
- MiniSynth: a DC blocker (10 Hz high-pass) on the output. Chords of pulse
  waves through a low cutoff (STRNG-MACH) came out almost all offset, which
  drove the loudness limiter and the Next's input to silence from the
  seventh note.

## [golem-1.4.0] - 2026-12-11

Use it with golem-next 1.4.0 on the Next: its GSEQ library and `.golem play`
now send Active Sensing, so a Next reset with F4 in the middle of a song
leaves no note hanging (see Fixed). If you keep your old
`mt32-pi.cfg`, change `loudness = off` to `loudness = auto` in `[golem]`
(a `golem.cfg` written by `.golem save` keeps its own `loudness` line, and it
wins). Checked on a ZX Spectrum Next with a Raspberry Pi 4, 10-11 December
2026.

### Added

- Ready for the Golem out of the box: `output_device = i2s` is now the
  default and the packaged `mt32-pi.cfg` needs no editing (31250 baud and
  `gpio_thru = off` already were).
- All the Next's sound through the Golem is no longer experimental:
  `[audio] next_input` with `output_device = pwm` (or `hdmi`) is the setup
  for a VGA monitor or a monitor without speakers. A limiter at unity gain
  keeps the synth plus the Next's sound from clipping.
- The headphone jack (PWM) made the most of: `[audio] pwm_oversampling`
  (on by default: the PWM at twice the sample rate, through a half-band
  interpolator) and `pwm_dither` (`off`, `on`, `shaped`*: TPDF dither, and
  with the oversampling third-order noise shaping with zeros at 0 and
  12 kHz). The levels are computed in the firmware and reach Circle's PWM
  conversion exactly; silence stays still, also after a reverb tail (50 ms
  under -90 dBFS: FluidSynth never gets back to zero after the first note,
  and the dither's hiss stayed on). Host test: 20 Hz-16 kHz error of a
  quiet tone 8.5 dB below the plain conversion, without its distortion.
  On a Pi 4's jack, by ear: the plain conversion crackles and sounds
  metallic; dither without oversampling still crackles with music; only
  oversampling with shaping is clean. With it, `[golem] loudness = auto`
  (the new default) turns the loudness on: the hiss is lower next to
  louder music. `auto` is off with `i2s` and `hdmi`, as before.

### Fixed

- Active Sensing: when the sender stops sending (the Next reset with F4 in
  the middle of a song), 330 ms later the sound is cut only if keys are
  still down; sustain pedals still down are lifted instead, so what they
  hold fades. Before, it was cut always, so a song that ended normally lost
  the fade of its last notes and reverb; now that the Next sends Active
  Sensing while music plays, that mattered. Many MIDI files end with the
  pedal down: counting it as a key clipped every later tail (seen in the
  1.4.0 test session). General MIDI, GS and MT-32 resets clear the state.
  Host test: `tests/test_heldkeys.cpp`.
- `next_input`: a whine and crackle over the Next's sound at 48 kHz. The
  Next's I2S data came back too late for the Pi to read it reliably (worse
  with the Golem Link's resistors and cable). The link now runs at its own
  rate, `next_input_rate` (32000 by default), and the Next's sound is
  converted to `sample_rate`.
- The SD card ships with GeneralUser GS again: golem-1.2.0 went out without
  it (its Google Drive download failed silently). It now comes from its
  author's GitHub repository, and a package without it is not built.
- A click when an MT-32 reset arrived while a reverb tail was still sounding
  (Munt cuts it at once), and when a new OPL3 player replaced one still
  releasing notes (stop, GM System On, bank change): the sound now fades out
  in 5 ms, the cut is made in silence and it fades back in. The MIDI that
  follows waits meanwhile, so its order is kept.

## [golem-1.3.0] - 2026-11-09

For golem-next 1.3.0 (`.gparam`). Checked on a Next with a Raspberry Pi 4,
except native RQ1 (no Next program sends it yet: host tests only).

### Added

- Sound-parameter protocol (golem-next `docs/sound-params.md`), OPL3 part,
  the same as golemd's: `GET_INFO` (0x07, capability bit 7), `PARAM_WRITE`
  (0x08), `PARAM_READ` (0x09) and `BLOB` (0x0C). The OPL3 instruments of the
  working bank can be read and edited one by one (area 01, heard at once), as
  can the bank directory and header (area 02); the whole bank can be read out
  or uploaded as a WOPL or WOPLX file. Area 10 shares the `SET_PARAMETER`
  settings and adds the OPL3 emulator, chips and gain.
- The OPL3 working bank: edits and an uploaded bank survive GM System On (sent
  before each song) and the stop sweep, until another bank is chosen.
- Sound-parameter protocol, MT-32 part: area 00 (the MT-32's memory with
  Roland's addresses, read and written), area 04 (the ROM timbres, read-only),
  area 10 section 01 (MT-32 gain, reverb gain, resampler quality, reversed
  stereo and a forced reverb on or off) and `BLOB` type 04 (an MT-32 dump of
  DT1 messages, read out or uploaded). Native RQ1 from the Next is answered
  with DT1, as an MT-32 does; Munt does not answer it.
- Sound-parameter protocol, FluidSynth part: area 10 section 02 (reverb,
  chorus with its type, polyphony and gain of what plays) and `BLOB` type 03
  (the effects as a `.cfg` profile, read out or uploaded). SoundFont profiles
  also take `chorus_type` (sine, triangle) and `polyphony`.

### Changed

- `fx` on (`SET_PARAMETER` 1) no longer forces the reverb and the chorus on:
  they are as the SoundFont's profile (or what was written) says. Off still
  silences both.

## [golem-1.2.0] - 2026-10-21

For golem-next 1.2.0. golem-1.1.0 was never published: its changes are here.

### Added

- USB MIDI output (`[midi] usb_out = off|on|bridge`): MIDI from the GPIO
  serial port (the Next) and network MIDI also goes to up to four USB MIDI
  devices; `bridge` keeps the built-in synth silent. Set from the Next with the
  Golem command `SET_USB_OUT` (`.golem usb`); `READY` carries the mode and the
  device count.
- `[midi] usb_in_thru`: MIDI from USB devices (a keyboard) is also forwarded to
  the USB outputs.
- Golem command `SET_PARAMETER` (0x05, capability bit 5): payload parameter and
  value, 0x7F only reports; `READY` carries both. Parameters: 0 master volume
  0-100 (what the buttons and the encoder change), 1 FluidSynth reverb and
  chorus on/off, 2 MT-32 MIDI channels standard/alternate, 3 USB input thru
  on/off. Set from the Next with `.golem set`. Settings last until power-off.
- Golem command `SAVE` (0x06, capability bit 6): payload 0 writes `golem.cfg`
  with the current engine, ROM set, SoundFont, MT-32 MIDI channels, USB
  options, volume and effects; 1 deletes it. `golem.cfg` is read after
  `mt32-pi.cfg` and overrides it. Written to `golem.tmp` and renamed, so a
  failed write leaves the previous file. `.golem save [clear]` on the Next.
- `[golem]` options `volume` (0-100), `effects` (-1 keep, 0 off, 1 on) and
  `keys`.
- Keyboard to the Next (`[golem] keys`, `SET_PARAMETER` 4, `.golem set keys`):
  MIDI from USB devices and the Pisound also goes out of the GPIO serial port
  to the Next, as whole messages (dropped, never cut, if the transmit buffer
  is full) between the Golem replies. Real-time bytes are not sent.
- OPL3 FM synthesis, a third engine next to MT-32 and FluidSynth: libADLMIDI
  (GPL-3.0/LGPL-2.1, pinned at v1.6.2.1) with the Nuked and DOSBox emulators and
  its 79 embedded General MIDI banks, built without the grey-zone ones.
  `default_synth = opl3`; `[opl3]` options `bank`, `emulator`, `chips` and
  `gain`. Golem `SET_SYNTH` 2 (`.golem engine opl3`), status availability
  bit 2, `SET_PARAMETER` 5 for the bank (`.golem set bank`), and `SAVE` writes
  the bank. WOPL bank files in `SD:opl3/` follow the embedded banks (79
  onwards, alphabetical, up to 127). Each bank change builds a new player, so
  the sound does not depend on the banks used before. Button 1 cycles through the available engines; button 2 selects
  the next bank in OPL3 mode.

- Loudness (`[golem] loudness`, `loudness_gain`; Golem `SET_PARAMETER` 6,
  `.golem set loud`): the synth's output is raised by a fixed gain (4.0 by
  default, chosen by ear with BASS-NX; a chord measured with `REG 44`
  stays far below full scale at 3.0) through a stereo-linked look-ahead limiter (64 frames, release
  200 ms, soft clip above 0.95), so the music is louder in the Next's mix
  without clipping. `SAVE` writes it. Host test: exact gain below the
  threshold, settles at -1 dB, catches sudden peaks, recovers, keeps the
  stereo image.
- Experimental `[audio] next_input` and `next_input_gain`: the Next sends the
  output of its mixer back to the Pi over I2S (PCM_DIN, GPIO 20, with NextReg
  `$A2` bit 4 set); the Pi receives it (Circle I2S in both directions, as clock
  master, sending silence) and mixes it with the synth on the PWM or HDMI
  output. DC blocker for the mixer's resting level, ring buffer between the
  receive interrupt and the audio task. Host test models the Next core's I2S
  transmitter bit by bit against the Pi's receiver.

### Changed

- GeneralUser GS effects profile: shorter reverb (room size 0.4, damping
  0.4, level 0.4 instead of 0.7, 0.19 and 0.5); the tail lasted over 4 s.
- GPIO serial MIDI stays enabled when USB MIDI devices are attached (upstream
  turned it off), so the Next and a USB keyboard play the synth together.
- USB serial and USB MIDI/Pisound input each have their own MIDI parser.
- Golem requests arriving from USB are ignored (replies always go to the GPIO
  serial port).

### Fixed

- OPL3: a file in `opl3` with the `.wopl` name that is not a bank (a web
  page saved by mistake) is left out at boot. Before, it took a bank number
  and selecting it made the Golem client time out while the Pi read it.
- OPL3: a faint whistle or hum after a song, at the pitch of its last notes.
  A voice at rest still outputs -1 instead of 0 in the negative half of its
  sine, at the last pitch (the real chip does the same, and Nuked OPL3
  emulates it); with a voice panned hard to one side that 1 LSB reached the
  DAC. A rendered buffer that never goes beyond 1 LSB is now silence. Found
  by replaying a MIDI capture from the Pi on the host.
- MT-32 MIDI channel assignment and master volume survive an MT-32 reset
  SysEx and a ROM set change. Before, `midi_channels = alternate` and the
  volume set with the buttons or encoder went back to the factory values as
  soon as a game or player sent the reset.
- The audio task converted each chunk into a zero-length array
  (`n + bI2S ? 0 : 1` parses as `(n + bI2S) ? 0 : 1`), writing over its
  float buffer on the stack. Present upstream since 2022.

### Tested

- Raspberry Pi 4 and Pi 3 on the ZX Spectrum Next: `.golem status`, MT-32 and
  General MIDI songs, `.golem usb` with no device; Roland UM-ONE with a
  JV-1010 (`off`, `on`, `bridge`); a DIN keyboard through the UM-ONE playing
  FluidSynth.
- Raspberry Pi 4, 18 and 21 October 2026, golem-next 1.2.0 through HDMI to a
  TV: `SET_PARAMETER` (volume with MT-32, FluidSynth and OPL3, effects, MT-32
  alternate channels surviving Monkey Island's SysEx, keys, bank, loudness),
  `SAVE`, keys to the Next with `.midimon`; OPL3 with Nuked on banks 72, 58
  and a WOPL file, stopped at many moments with nothing left sounding (checked
  with a capture of the MIDI received, replayed on the host); the Next's
  audio input silent while its I2S is off; loudness level measured on the
  Next and gain 4.0 chosen by ear; the GeneralUser GS reverb. Not on the Pi 3,
  and the PWM output not checked.

### Note

- Through the Next's minijack, quiet sounds crackle; through HDMI they are
  clean. It is the Next's analogue converter, the same with official mt32-pi.
- A faint click can be heard when an MT-32 reset arrives while a reverb tail
  is still sounding: Munt cuts it at once. A short fade is planned for the
  next version.

## [golem-1.0.1] - 2026-10-08

### Fixed

- The SD card package of golem-1.0.0 only had the Raspberry Pi 4 kernel. It now
  has the kernels for Pi 2/3 (32-bit), Pi 3 (64-bit) and Pi 4.

### Note

- No SoundFont is included: put at least one `.sf2` in `soundfonts/` for General
  MIDI (for example GeneralUser GS).

## [golem-1.0.0] - 2026-10-08

Golem fork of mt32-pi 0.13.1, for golem-next 1.0.0 on the ZX Spectrum Next. This
is not an official mt32-pi release; please report problems to
https://github.com/malandante/mt32-pi/issues, not to the mt32-pi author.

### Added

- Golem control protocol over the MIDI UART (`F0 7D 47 4C 4D 01 ...`): engine,
  ROM set and SoundFont changes and a status query, each answered with
  `ACCEPTED`, then `READY`, `STATUS` or `ERROR`, matched by transaction. The
  original mt32-pi SysEx commands are unchanged. See
  `docs/golem-control-protocol.md`.

### Fixed

- Serial MIDI output is sent byte for byte (no NL to CR+NL translation), so
  replies reach the Next intact.

## [0.13.1] - 2023-03-18

### Changed

- Replaced rotary encoder routines with a much more robust algorithm borrowed from [FlashFloppy](https://github.com/keirf/flashfloppy).
- Kernels are now gzip-compressed, which saves some SD card space and may slightly reduce loading times.

### Fixed

- Memory corruption/crashing caused by faulty ring buffer dequeue implementation.
- Updater: self-update URL was incorrect after the main git branch was renamed. Please manually re-download `mt32pi_updater.py`.

## [0.13.0] - 2023-02-23

### Added

- Ability to reverse global left and right audio channels (new configuration file option) to work around broken hardware (issue #307).
- Support for CP2104 (and possibly other members of CP210x family) USB serial devices (issue #305). Thanks to @gritd and @ajhuitsing for reporting/finding a solution!
  * This is currently achieved by applying a temporary patch to Circle to remove a part number check in the CP2102 driver.

### Changed

- Update to circle-stdlib v16/Circle Step 45.1.
- Update ARM toolchains to 11.3.rel1.
- Update to libmt32emu v2.7.0.
- Update to FluidSynth v2.3.1.
- Update to inih r56.
- Volume up/down buttons in the `simple_buttons` control scheme now repeat and accelerate when pressed and held (issue #323).
- Updater: `config.txt` is now replaced on update, however the `avoid_warnings` setting is preserved (the only setting that matters to most users).
- Updater: improved error handling.
- Installer: less often-selected Wi-Fi countries have been moved to a separate list.

### Fixed

- Incorrect I²C clock speed with recent Raspberry Pi firmware versions (issue #292). This was caused by core clock frequency scaling by the GPU firmware. Changes to `config.txt` have been added to ensure the I²C clock is stable by locking the core frequency to 250MHz. The newer Raspberry Pi firmware has been restored.
- Some USB MIDI controllers which make use of interrupt endpoints [would not be usable](https://github.com/rsta2/circle/issues/316) (e.g. some Novation models).
- Installer: invalid Wi-Fi countries removed from list according to driver source.
- Installer: if using a wpa_supplicant.conf copied from a MiSTer system, invalid lines are now removed (e.g. "ctrl_interface") as they will fail under mt32-pi.

## [0.12.1] - 2022-06-14

### Fixed

- I²C communications failure on MiSTer introduced with newer Raspberry Pi firmware. The previous firmware version has been restored until this is resolved.

## [0.12.0] - 2022-06-13

### Added

- Support for SSD1305 displays via a temporary hack (assume SSD1305 when `width` is set to 132). Further details in the wiki.
- Support for WM8960 DACs (e.g. Waveshare WM8960 Audio HAT).

### Changed

- Update to circle-stdlib v15.13/Circle Step 44.5.
- Update to libmt32emu v2.6.3.
- Update to FluidSynth v2.2.7.
- The `i2c_dac_address` and `i2c_dac_init` configuration options have been deprecated and have no longer have any effect. DACs requiring initialization are now automatically detected.
- The `[fluidsynth.soundfont.x]` sections have now been deprecated. SoundFont effects profiles must now be stored in separate .cfg files, with the same file name as the SoundFont (minus extension). This means that file index no longer influences SoundFont settings. See `soundfonts/GeneralUser GS v1.511.cfg` for an example.
- The maximum number of SoundFonts has been increased to 512.
- Updater: deprecated options are now removed when merging configs.
- Installer: missing tools (e.g. `dialog`, `jq`) are now reported if they are missing from the system.

### Fixed

- HDMI audio channels were reversed.
- USB MIDI device stability improvements.

## [0.11.3] - 2022-04-13

### Changed

- Update to inih r55.

### Fixed

- Ethernet connectivity was broken on some Raspberry Pi models. Thanks to Sal Bugliarisi, retro and MorkMikael for the reports!
- Network disconnection/reconnection notifications were broken.

## [0.11.2] - 2022-03-25

### Added

- Support for network MIDI via raw UDP socket (new configuration file option). This is compatible with [MiSTer MidiLink](https://github.com/bbond007/MiSTer_MidiLink).
- New Bash/Python scripts for making the installation/update process easier, especially on MiSTer FPGA (see the [scripts directory](https://github.com/dwhinham/mt32-pi/tree/master/scripts) for download/information).

### Changed

- Update to circle-stdlib v15.12/Circle Step 44.4.1.
- Update to FluidSynth v2.2.6.
- Update to inih r54.

## [0.11.1] - 2022-03-10

### Added

- Implemented RNFR/RNTO (file/directory renaming) in the FTP server.
- Support for SSD1312 OLED displays via new horizontal mirroring configuration file option - thanks @nikitalita!

### Changed

- Update to libmt32emu v2.6.1.
  * This update adds support for MT-32 ROM versions 2.06, 2.07 and CM-32LN ROM version 1.00 (CM-32LN is untested).
- Update to FluidSynth v2.2.5.
- MT-32 LCD emulation replaced with new libmt32emu v2.6+ display emulation.
- FluidSynth's master volume gain is now an effects profile setting and can be overridden on a per-SoundFont basis (issue #248). Thanks to @c0d3h4x0r for the suggestion!

### Fixed

- A bug in the config file reader (unterminated string) could cause the last entry in the file to be read as a corrupted value if the file ended without a newline.
- Some FTP commands could work without being logged in.
- Some DAC accessories which make use of a hardware "mute" pin (e.g. Adafruit I²S Audio Bonnet) could be held in a muted state due to a conflict with the Blokas Pisound driver's probing routine (issue #233). The driver now resets these GPIO pins to the initial power-on state, which should fix this issue. Thanks to @htamas2 for the report!
- Sudden loud noise caused by switching SoundFonts whilst receiving MIDI data (issue #247). Any note-on messages received whilst busy switching SoundFonts are now discarded. Thanks to @c0d3h4x0r for the report!

## [0.11.0] - 2021-12-12

### Added

- Support for the new Raspberry Pi Zero 2 W.
  * You **must** update `config.txt`, otherwise the Zero 2 W will boot the 32-bit Raspberry Pi 2 kernel, which will result in lower performance.
  * This model requires new boot firmware and Wi-Fi firmware - make sure you update `bootcode.bin`, `fixup*.dat`, `start*.elf`, and the contents of the `firmware` directory.
  * PWM audio is available on GPIO pins 12/13 for this model.
- Experimental embedded FTP server for performing updates/config changes without replacing the SD card (new configuration file options).
  * This FTP server is a very basic implementation which DOES NOT feature any kind of transport layer security/encryption. Therefore, you should NOT enable this feature on a public network or expose the Raspberry Pi to the Internet.
  * The FTP server is disabled by default.
- Support for Yamaha MU-series SysEx text messages, and bitmap messages when using a graphical display.

### Changed

- Update to circle-stdlib v15.10/Circle Step 44.3.
- Update ARM toolchains to 10.3-2021.07.
- Update to libmt32emu v2.5.3.
- Update to FluidSynth v2.2.4.
- The default FluidSynth polyphony value has been reduced from 256 to 200 to account for the lower out-of-the-box performance of the Pi Zero 2 W.
  * For the vast majority of use cases, this will have no noticable difference.
  * If you prefer, a +200MHz overclock can be applied to the Zero 2 W match the performance of the Raspberry Pi 3B (1.2GHz), in which case you can use the original higher polyphony value of 256. Commented-out example of how to do this is now provided in `config.txt`.
  * Heatsink/cooling recommended to ensure stability if you decide to do the above.

### Fixed

- "WiFi disconnected!" would be shown on the LCD when Ethernet was disconnected.
- The SoundFont loading "spinner" was broken since v0.10.0.

## [0.10.3] - 2021-09-03

### Fixed

- Broken UART error handling since v0.10.2 which would result in erratic, false MIDI activity under some circumstances. Many thanks to WiteWulf and Alex Mitchell for the report!

## [0.10.2] - 2021-08-11

### Added

- Ability to swap the MT-32 stereo channels in order to work around bugs in games that are not aware of the MT-32's reversed panpot value interpretation (new configuration file option and custom SysEx message).

### Changed

- MIDI and UART related warnings are now hidden unless verbose mode is enabled in the configuration file. This is a preventative measure against false bug reports stemming from buggy games/user equipment, and to improve aesthetics (real synthesizers tend to silently ignore harmless stray MIDI bytes).

### Fixed

- Guru Meditation that could occur if non-default mt32emu options were specified but the synth was unavailable due to missing ROMs.

## [0.10.1] - 2021-08-01

### Changed

- Update to libmt32emu v2.5.2.
- Update to FluidSynth v2.2.2.
- The default value for `usb_serial_baud_rate` is now 38400 to reflect the most common use case (connecting to a vintage PC with SoftMPU).

### Fixed

- The MIDI level meters could get stuck under certain circumstances (issue #142).
- Sending a MIDI reset SysEx would cause the MIDI level meters to instantly zero rather than fall off gradually.
- Sending a Yamaha XG reset SysEx will now reset the MIDI level meters.
- SC-55 text SysEx messages of length <32 were not being displayed.

## [0.10.0] - 2021-06-26

### Added

- Brand new boot splash logo when using graphical displays - many thanks to James Sparkman for the excellent pixel art conversion!
  * You can re-enable verbose startup messages with a new configuration file option.
- Basic networking support (Wi-Fi or Ethernet) - read the new `[network]` section of the configuration file to learn how to enable and set it up.
  * In order to use Wi-Fi, firmware must be copied to the root of the SD card (new `firmware` directory in release package), and SSID/password must be added to `wpa_supplicant.conf` (example file in release package).
- Support for receiving MIDI over the network via Wi-Fi or Ethernet using the RTP-MIDI/AppleMIDI protocol.
  * macOS users can use this feature without any additional software (see [Apple documentation](https://support.apple.com/en-gb/guide/audio-midi-setup/ams1012/mac)).
  * Windows users can use [rtpMIDI by Tobias Erichsen](https://www.tobias-erichsen.de/software/rtpmidi/rtpmidi-tutorial.html).
  * Linux users can use [rtpmidid by David Moreno](https://github.com/davidmoreno/rtpmidid).
- Ability to configure FluidSynth reverb/chorus effects (new configuration file options).
  * Defaults can be set in the `[fluidsynth]` section.
  * Additional sections can be added to create "profiles" that override the defaults for specific SoundFonts.
  * An example section has been added for GeneralUser GS (assumed to be at index 0) as recommended by S. Christian Collins.
- The rotary encoder direction can now be reversed (new configuration file option).
- Ability to use the HDMI port for digital audio (new configuration value for `output_device`). This allows you to use inexpensive HDMI audio extractors or VGA+audio dongles to get better audio quality out of the Raspberry Pi (compared to the headphone jack).
- Additional boot files for the Compute Module 4 and Raspberry Pi 400 are now included.
  * The Raspberry Pi 400 is untested.
- Ability to use USB serial devices for MIDI input (CDC class devices, CH341, CP2102, FT231x, PL2303); a new configuration file option has been added to allow setting the desired baud rate.

### Changed

- Update to circle-stdlib v15.8/Circle Step 44.1.
- Update to libmt32emu v2.5.0.
- Update to FluidSynth v2.2.1.
- Complete overhaul of LCD code.
  * MIDI level meters now account for channel volume and expression properly and are much more responsive.
  * Long text messages (e.g. SoundFont names) are now scrolled, short text messages are now centered.
  * Basic support for smaller 16-character wide screens has been added.
- The activity LED no longer illuminates for System Common or System Real-Time messages.
- Default clock speeds/voltages have been lowered for Pi 4/CM4 in config.txt for reduced energy usage and SoC temperature.
- Reduced energy usage when LCD and MiSTer control interface are both disabled (core suspended).
- "GM Mode On"/"GS Reset" SysEx messages are now handled by new internal FluidSynth code which also changes how MIDI Bank Select messages are interpreted. Additionally, "XG Reset" SysEx messages are now handled.

### Fixed

- USB plug/unplug events now bring mt32-pi out of power saving mode.
- Some USB MIDI devices that violate the USB specification were unusable (discussion #102) - a workaround in the USB driver has been implemented. Thanks to @fabbrimichele for reporting and @rsta2 for the fix!
- Hang on "Init USB" when no USB controller is present (e.g. a Compute Module 4-based system with no external XHCI controller). Huge thanks to Serdaco for donating the CM4 and I/O board for testing!
- Boot failure on the 1GB Raspberry Pi 4/CM4 because of a bug in the memory allocator.
- The MIDI level meters would often miss fast notes (e.g. percussion).

## [0.9.1] - 2021-03-20

### Fixed

- The `gpio_baud_rate` option was broken in v0.9.0. Thanks to Scandy for the quick report and testing the fix!

## [0.9.0] - 2021-03-19

### Added

- The number of seconds to wait before a SoundFont begins loading after using the switch button can now be adjusted (new configuration file option).
- MT-32 ROMs and SoundFonts can now be loaded from USB mass storage devices.
  * This feature should be considered **unstable/experimental** - some USB disk/Raspberry Pi combinations can encounter freezes/crashes.
  * SoundFonts will be rescanned and the indices updated if a USB storage device is inserted or removed.
  * USB storage devices must be FAT32 formatted.
  * MT-32 ROMs must be located under a `roms` directory on the root of the device.
  * SoundFonts must be located under a `soundfonts` directory on the root of the device.
  * Only one USB storage device is supported at a time.
  * The SoundFont index continues counting after the last SD card SoundFont index. If there are no SoundFonts on the SD card, the first USB storage SoundFont starts at index zero.
  * Special thanks to @rsta2 for providing important USB driver fixes and mmmonkey Pete for donating a Raspberry Pi 3B for testing!
- Ability to set master volume gain and reverb gain for mt32emu (new configuration file options).

### Changed

- Update to circle-stdlib v15.6/Circle Step 43.3.
- Update to inih r53.
- Update to FluidSynth v2.1.8.
- Update ARM toolchains to 10.2-2020.11.
- Config file options are now case-insensitive.
- The `usb` configuration option has been moved to the `[system]` section. Please update your configuration file if you use this option.

### Fixed

- Large files mistakenly placed in the `roms` directory could cause mt32-pi to crash on startup (issue #93).

### Removed

- Old ROM loading behavior now removed. If you have `MT32_CONTROL.ROM`/`MT32_PCM.ROM` files in the root of your SD card, please move them to the `roms` subdirectory otherwise they will fail to load.
- Unused USB drivers removed (kernel size reduced).
- Unused C standard library functions now removed by linker (kernel size reduced).

## [0.8.5] - 2021-02-10

### Fixed

- 128x32 SSD1306 displays were broken (flickering) since 0.8.4.

## [0.8.4] - 2021-02-07

### Added

- USB plug & play support for MIDI interfaces.
  * You can now connect/disconnect USB MIDI devices at runtime and they will be used instead of the GPIO MIDI interface when present.
- Support for SH1106 OLED displays - many thanks to @arananet for donating a screen!

### Changed

- Update to libmt32emu v2.4.2.
- Update to FluidSynth v2.1.7.
- Rotary encoder now has an acceleration curve applied to it when turned quickly.
- The SoundFont name is now displayed before loading when using a button to cycle through them.

### Fixed

- Some USB MIDI devices were not being detected at startup.
- "LCD-Auto" mode for MiSTer was broken because of a bug in the SSD1306 framebuffer difference-checking code.
- Rapidly-changing panning values [could cause pops/clicks](https://github.com/FluidSynth/fluidsynth/issues/768) in FluidSynth - many thanks to @Asbrandt for reporting and @derselbst for the quick fix!
  * This was particularly noticable in the Descent Level 1 soundtrack's bassline, for example.
  * A temporary patch has been applied until FluidSynth v2.1.8 is released.

## [0.8.3] - 2021-01-16

### Added

- FluidSynth is now reset when a "GM Mode On" or "GS Reset" SysEx message is received.
- FluidSynth is now reconfigured when GS "Use For Rhythm Part" SysEx messages are received for songs that use multiple drum kits.

### Fixed

- Switching MT-32 ROM sets via button press would fail if the next ROM set wasn't present. For example, if an MT-32 "new" set wasn't present, then pressing the button would not switch from "old" to CM-32L as expected.

## [0.8.2] - 2021-01-06

### Changed

- Update to FluidSynth v2.1.6.

### Fixed

- Missing part level bar segments and "glitchy" rendering when using HD44780 LCDs.
- Missing part level bar "bases" when using HD44780 LCDs.
- Backlight would not be turned off/on for supported I²C HD44780 LCDs when entering/exiting power saving mode.

## [0.8.1] - 2021-01-03

### Fixed

- Boot failure on Raspberry Pi 4 due to inability to allocate heap.

## [0.8.0] - 2021-01-03

### Added

- Support for the SSD1309 using the `ssd1306_i2c` driver - many thanks to @flynnsbit for testing!
- Support for the [Blokas Pisound](https://blokas.io/pisound/) - many thanks to @sigkill for providing the device for development!
- Support for configuration using [MiSTer FPGA](https://github.com/MiSTer-devel/Main_MiSTer/wiki)'s OSD via an I²C control interface in certain cores - many thanks to @sorgelig for collaborating and implementing the MiSTer side!
- Support for physical buttons and rotary encoders with two "simple" control schemes (new configuration file option).
  * `simple_buttons` allows connecting 4 buttons for switching synth, switching MT-32 ROM/SoundFont, decreasing and increasing volume.
  * `simple_encoder` allows connecting 2 buttons and a rotary encoder (with button). Volume is adjusted by turning the encoder, encoder button will be enabled in a future release.
  * Menu system/additional button features will come in future releases; this is just to get basic functionality implemented.
  * Details on how to wire these controls will be made available in the wiki.
- Animated loading "spinner" for when large SoundFonts are being loaded.
  * This will probably be replaced with a progress bar in the future.
- Support for Roland SC-55 "graphics" messages when using a graphical display.
  * A good example of this is the Roland "Star Games" demo MIDI (`STARGAME.MID`).
- Ability to set master volume gain for FluidSynth (new configuration file option).

### Changed

- SD card I/O speed increased by up to ~180% for cards that support High Speed mode (almost all cards available for purchase today).
  * This should dramatically reduce SoundFont loading times.
- MT-32 ROM/SoundFont switch messages are now only shown when the appropriate synth is active.
- A message is now displayed on the LCD for a second just before entering power saving mode.

### Fixed

- Switching MT-32 ROM sets whilst MIDI was playing could cause a crash.
- Switching SoundFonts too often (especially large ones, and especially while MIDI is playing) could result in a crash due to an out-of-memory condition.
  * This has been solved with some upstream fixes by [the FluidSynth team](https://github.com/FluidSynth/fluidsynth/issues/727) combined with a custom memory allocator that should prevent fragmentation. Many thanks to @derselbst and @jjceresa for their help!
- Power saving mode would never be entered whilst in SoundFont mode if the user had switched SoundFonts.

## [0.7.1] - 2020-11-26

### Added

- "Loading" message when switching SoundFonts.

### Changed

- Update to GeneralUser GS v1.511.
  * This is a currently-unpublished version from the author, who has made several important fixes to the SoundFont to improve compatibility with FluidSynth v2.1.0+.
- Update to circle-stdlib v15.5/Circle Step 43.2.
- Part level meters in SoundFont mode now have "bases".

### Fixed

- Incorrect `-dirty` suffix on version string on clean builds (again!).
- Crash when using USB MIDI interface in SoundFont mode, or when resuming from power saving mode.
- Hang on startup if unsupported LCD size is set in configuration file.

## [0.7.0] - 2020-11-22

### Added

- FluidSynth synthesizer engine v2.1.5 for using SoundFonts for General MIDI support and more.
  * You can switch between MT-32 and SoundFont mode at runtime using SysEx.
  * SoundFonts can be switched at runtime using SysEx, with some caveats for large SoundFonts (see FAQ section of README).
  * New configuration file options for changing default synthesizer and SoundFont.
- GeneralUser GS v1.471 included as default SoundFont - many thanks to S. Christian Collins for kindly giving permission!
- Ability to invert the display orientation for SSD1306 (new configuration file option).
- Support for 64 pixel high SSD1306 OLED displays - many thanks to @ctrl_alt_rees for donating a screen!
- Ability to set I2C clock speed (new configuration file option).
  * This is useful for allowing larger displays to refresh at a faster speed; see config file for details.
- Power saving mode with configurable timeout (new configuration file option).
  * The CPU clock speed will be lowered, audio device stopped, and LCD backlight turned off (when possible) after a configurable number of seconds to save energy.
  * Any MIDI activity will instantly bring the system out of power saving mode.
- Undervoltage/throttling detection - `mt32-pi` will now warn the user when the firmware detects an undervoltage/CPU throttling condition.

### Changed

- Update to circle-stdlib v15.4.
- New multi-core architecture; audio rendering and LCD updates moved to their own dedicated CPU cores, leaving MIDI and interrupt processing on the primary core.
- Kernels for Pi 3 and 4 are now compiled for AArch64 (64-bit) for better performance.
  * When upgrading, you **must** replace the `config.txt` file on your SD card and add the new `armstub8-rpi4.bin` file for Pi 4.
  * You should remove old `kernel*.img` files from your SD card.
  * It's recommended that you clear your SD card (except for your `roms` directory) and reconfigure `mt32-pi` for this release.
- Synth engines now compiled with more aggressive optimizations enabled to benefit from ARM NEON instructions.
- Due to the above three changes, it's possible that Raspberry Pi 2 may be more usable with this release, but this is **untested**.
- Kernel size significantly reduced by removing mt32emu ROM loader dependency on C++ iostreams.
- Improved layout of 4-line HD44780 LCD.
  * MT-32 status line moved to bottom row.
  * Part levels now 3 rows high.
- Default sample rate and chunk size reduced to 48000Hz and 256 samples.

### Fixed

- SSD1306 text alignment was off by one pixel.
- SSD1306 part level meters' top pixels would flicker with long sustained notes.
- Part level meters would suddenly snap to a lower level if a quiet note followed a loud note instead of falling off.
- Possibility of overflowing text in HD44780 Print() function.

## [0.6.2] - 2020-10-18

### Fixed

- USB MIDI was broken since 0.6.0.

### Changed

- SSD1306 font updated to perfectly match the original MT-32's Sanyo DM2011 font.

## [0.6.1] - 2020-10-13

### Changed

- Update to libmt32emu v2.4.1.
- Update to circle-stdlib v15.3/Circle Step 43.1.
- Update to inih r52.
- Boot speed improved by another ~0.3 seconds when `usb = on` thanks to improvements in Circle Step 43.1.
  * If updating from an old version, make sure you replace `config.txt` to benefit from a couple of other boot optimizations.

### Fixed

- Correct version string is now extracted from ROM 2.04 when switching to it.
- The `none` option for `i2c_dac_init` was broken in v0.6.0.
- Spacing between status row text and part level meters on SSD1306 improved.

## [0.6.0] - 2020-10-04

### Added

- Ability to configure initial MIDI channel assignment (new configuration file option).
- Ability to set custom baud rates for GPIO MIDI (new configuration file option).
  * This could be useful for those wanting to use [SoftMPU](http://bjt42.github.io/softmpu/)'s serial MIDI mode.
- Multiple ROM sets can now be used and switched between using custom SysEx commands. See new `README.md` section and config file for full details.
  * Please move your `MT32_CONTROL.ROM` and `MT32_PCM.ROM` into a new subdirectory called `roms`.
  * For now, the old locations are still checked as a fallback, but this may be removed in a later version.

### Changed

- Update to circle-stdlib v15.2/Circle Step 43.
- Boot speed improved by ~0.5 seconds by using `start_cd.elf`/`start4cd.elf` and `fixup_cd.dat`/`fixup4cd.dat`.
  * If updating from an old version, make sure you replace `config.txt` and add the new `*.elf` and `*.dat` files when updating your SD card to benefit from this.
- LCD/OLED part level meters moved to the upper row(s).
- Config file parsing now more efficient.

### Fixed

- Left/right channels were backwards when using PWM (headphone jack) - thanks @ctrl_alt_rees and YouTube viewers.

## [0.5.0] - 2020-09-19

### Added

- Program change messages are now shown on the LCD.

### Changed

- Activity LED now flashes when other types of messages are received (e.g. SysEx or control changes).

### Fixed

- Complete rewrite of the MIDI parser code.
  * USB and GPIO MIDI streams are now handled by a single code path.
  * Corrupt SysEx messages (e.g. from cheap/no-name MIDI interfaces) will no longer cause `mt32-pi` to hang (issue #25).
  * 2-byte Running Status messages are now handled correctly (issue #26).
- Active Sensing race condition fixed and timeout increased to 330ms as recommended by the MIDI 1.0 Specification.

## [0.4.0] - 2020-09-02

### Added

- Software "MIDI thru" for GPIO interface (new configuration file option).

### Changed

- Update to circle-stdlib v15.1/Circle Step 42.1.
- Enhanced error reporting for GPIO MIDI parser.

### Fixed

- Hanging/missing notes when GPIO MIDI interface used with some modern MIDI sources that transmit using Running Status optimizations.
  * Many thanks to @thorr2, @nswaldman, @icb-, @glaucon1984, @Braincell1973, @Higgy69, and @olliraa for patiently reporting, testing and brainstorming the cause of this critical issue.
- MIDI messages could be passed to `mt32emu` with the wrong length.

## [0.3.1] - 2020-08-08

### Added

- Missing sample `[lcd]` config section from `mt32-pi.cfg`.

### Fixed

- Incorrect `-dirty` suffix on version string on clean builds.
- Possibility of overflowing text in SSD1306 Print() function.
- Rhythm part on SSD1306 was inverted on activity instead of being blocked out.

## [0.3.0] - 2020-08-03

### Added

- Initial support for HD44780 (4-bit direct and I2C) character LCDs and SSD1306 128x32 graphical OLEDs.
  * Configuration file changes required - please check documentation.

## [0.2.1] - 2020-07-14

### Fixed

- Crash when using `resampler_quality = none` - thanks @nswaldman.

## [0.2.0] - 2020-07-14

### Added

- Configuration file system - see available options inside `mt32-pi.cfg`.
- Support for PCM5xxx series DACs connected via I2S - tested with PCM5242 and PCM5122. See `README.md` and config file for details.

## [0.1.0] - 2020-07-10

### Added

- Initial version.

[unreleased]: https://github.com/dwhinham/mt32-pi/compare/v0.13.1..HEAD
[0.13.1]: https://github.com/dwhinham/mt32-pi/compare/v0.13.0..v0.13.1
[0.13.0]: https://github.com/dwhinham/mt32-pi/compare/v0.12.1..v0.13.0
[0.12.1]: https://github.com/dwhinham/mt32-pi/compare/v0.12.0..v0.12.1
[0.12.0]: https://github.com/dwhinham/mt32-pi/compare/v0.11.3..v0.12.0
[0.11.3]: https://github.com/dwhinham/mt32-pi/compare/v0.11.2..v0.11.3
[0.11.2]: https://github.com/dwhinham/mt32-pi/compare/v0.11.1..v0.11.2
[0.11.1]: https://github.com/dwhinham/mt32-pi/compare/v0.11.0..v0.11.1
[0.11.0]: https://github.com/dwhinham/mt32-pi/compare/v0.10.3..v0.11.0
[0.10.3]: https://github.com/dwhinham/mt32-pi/compare/v0.10.2..v0.10.3
[0.10.2]: https://github.com/dwhinham/mt32-pi/compare/v0.10.1..v0.10.2
[0.10.1]: https://github.com/dwhinham/mt32-pi/compare/v0.10.0..v0.10.1
[0.10.0]: https://github.com/dwhinham/mt32-pi/compare/v0.9.1..v0.10.0
[0.9.1]: https://github.com/dwhinham/mt32-pi/compare/v0.9.0..v0.9.1
[0.9.0]: https://github.com/dwhinham/mt32-pi/compare/v0.8.5..v0.9.0
[0.8.5]: https://github.com/dwhinham/mt32-pi/compare/v0.8.4..v0.8.5
[0.8.4]: https://github.com/dwhinham/mt32-pi/compare/v0.8.3..v0.8.4
[0.8.3]: https://github.com/dwhinham/mt32-pi/compare/v0.8.2..v0.8.3
[0.8.2]: https://github.com/dwhinham/mt32-pi/compare/v0.8.1..v0.8.2
[0.8.1]: https://github.com/dwhinham/mt32-pi/compare/v0.8.0..v0.8.1
[0.8.0]: https://github.com/dwhinham/mt32-pi/compare/v0.7.1..v0.8.0
[0.7.1]: https://github.com/dwhinham/mt32-pi/compare/v0.7.0..v0.7.1
[0.7.0]: https://github.com/dwhinham/mt32-pi/compare/v0.6.2..v0.7.0
[0.6.2]: https://github.com/dwhinham/mt32-pi/compare/v0.6.1..v0.6.2
[0.6.1]: https://github.com/dwhinham/mt32-pi/compare/v0.6.0..v0.6.1
[0.6.0]: https://github.com/dwhinham/mt32-pi/compare/v0.5.0..v0.6.0
[0.5.0]: https://github.com/dwhinham/mt32-pi/compare/v0.4.0..v0.5.0
[0.4.0]: https://github.com/dwhinham/mt32-pi/compare/v0.3.1..v0.4.0
[0.3.1]: https://github.com/dwhinham/mt32-pi/compare/v0.3.0..v0.3.1
[0.3.0]: https://github.com/dwhinham/mt32-pi/compare/v0.2.1..v0.3.0
[0.2.1]: https://github.com/dwhinham/mt32-pi/compare/v0.2.0..v0.2.1
[0.2.0]: https://github.com/dwhinham/mt32-pi/compare/v0.1.0..v0.2.0
[0.1.0]: https://github.com/dwhinham/mt32-pi/releases/tag/v0.1.0
