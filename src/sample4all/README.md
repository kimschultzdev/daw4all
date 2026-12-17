# sample4all

The portable engine consists of sample4all.h and sample4all.c. It uses C11
and libm. Keep the GPL-3.0-or-later licence and copyright notices. Build
the standalone test from the daw4all root with the following command.

```sh
cc -std=c11 -O2 -Isrc/sample4all test/sample4all.c src/sample4all/sample4all.c -lm -o /tmp/sample4all-test
/tmp/sample4all-test
```

## Host contract

1. Call sa_init once before starting audio. The shared bank contains 48
   original drum hits and four pitched sources at 24 kHz. The first three
   presets are kits. Divide each of the eight preset macro values by 127.
2. For drums, map a MIDI note through sa_pad and skip an unmapped result.
   For pitched presets use pad zero. MIDI note 60 plays at the source rate.
   Use sa_factory or supply a borrowed SaSource with mono or interleaved
   stereo float PCM and its sample rate. The voice produces mono output.
3. Allocate SaVoice objects in the host. Call sa_start on note-on, then
   sa_next once per output sample until it returns zero. Keep the exact
   source alive and unchanged until playback finishes. For mutually
   exclusive hats call sa_choke on older hat voices in that channel,
   passing the delay in output frames before the new hit.
4. The host applies ADSR, ignores note-off in SA_SHOT, releases SA_GATE
   and SA_LOOP on note-off and handles voice stealing. Looping repeats
   the selected range. Tone and gain stay live. The other controls latch
   on each attack. Use an output limiter when mixing multiple voices.

The host supplies audio and controller drivers, decoding, the override
table per preset and pad, envelopes, voice allocation, mixing, UI and
project storage. In daw4all these integrations live in synth.c, song.c,
audio.c, edit.c and ui.c. A separate app can replace all of them without
pulling in SDL, wave4all or seq4all through the sample4all core.
