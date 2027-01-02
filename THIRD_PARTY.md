# Third-party components

Licence texts for everything shipped are in `port/daw4all/licenses/`.

| Component | Used for | Where | Licence |
|--|--|--|--|
| [seq4all](https://github.com/kimschultzdev/seq4all), [wave4all](https://github.com/kimschultzdev/wave4all), [sample4all](https://github.com/kimschultzdev/sample4all) (Kim Schultz) | GEN, WAVE, sampler engines | `third_party/`, copied with `make sync` | GPL-3.0-or-later |
| [Vital](https://github.com/mtytel/vital) by Matt Tytel | inside wave4all's engine | `third_party/wave4all/vital/` | GPL-3.0-or-later |
| Ableton Link | tempo sync | `third_party/link/` | GPL-2.0-or-later |
| asio | networking for Link | `third_party/asio/` | Boost Software License 1.0 |
| signalsmith-stretch, signalsmith-linear | time stretching (WARP) | `third_party/signalsmith-*` | MIT |
| audio-resampler | sample-rate conversion | `third_party/audio-resampler/` | BSD-3-Clause |
| [Virtuosity Drums](https://github.com/sfzinstruments/virtuosity_drums), [Big Rusty Drums](https://github.com/sfzinstruments/karoryfer.big-rusty-drums), [Versilian Community Sample Library](https://github.com/sgossner/VCSL) (Versilian Studios, Karoryfer Samples and contributors) | recordings in the SAMPLE4ALL kits | `port/daw4all/kits/`, made by sample4all's `tools/kits` | CC0-1.0 |
| FreePats, Versilian Studios (VSCO 2 CE, VCSL), Karoryfer Samples, sfzinstruments | recordings in the SAMPLER's instruments | `port/daw4all/sounds/`, made by `tools/sounds`; every source with its commit in `port/daw4all/licenses/RECORDINGS.txt` | CC0-1.0 |
| pffft | FFT | `third_party/wave4all/pffft/` | BSD-like |
| dr_wav, dr_mp3, dr_flac (David Reid) | audio file decoding | `third_party/dr_*.h` | public domain or MIT-0 |
| stb_truetype, stb_image_write (Sean Barrett) | fonts, screenshots | `third_party/` | public domain or MIT |
| SDL2 (Sam Lantinga and contributors) | window, audio, gamepads | system SDL2; aarch64 library to link against in `cross/` | zlib licence (`cross/LICENSE-SDL2.txt`) |
| Barlow Condensed font (Jeremy Tribby) | text | `port/daw4all/LICENSE.font-barlow.txt` | SIL Open Font License 1.1 |

daw4all began as a fork of Twill Studio 0.9.6 by liminalkid (GPL-3.0-or-later); today's
code is a rewrite. daw4all is not made by or affiliated with Ableton or Vital Audio.
