# Adagio · sound & software credits

See [COPYRIGHT.md](COPYRIGHT.md) for the corresponding source and artwork license.

**Piano.** [Fuchs & Möhr Felt Piano](https://www.polyphone.io/en/soundfonts/pianos/683-fuchs-mohr-felt-piano)
by **Tom Guder**. The author released the [three stereo WAV layers into the public domain](https://www.polyphone.io/en/forum/your-creations/850-acoustic-felt-piano-upright-fuchs-moehr).
[Source archive](https://drive.google.com/file/d/1XbIZgTdKoR2KxIyKM-CkEweS3HI4ieHu/view).
Each of the 88 keys uses its own piano, mezzo and forte take, recorded on a felt upright.
The grand in the artwork is an illustration, not the sampled instrument.

**Mechanical releases and pedal sounds.** Adapted from
[Salamander Grand Piano, V3+20161209](https://freepats.zenvoid.org/Piano/acoustic-grand-piano.html#SalamanderGrandPiano)
by **Alexander Holm**, under [Creative Commons Attribution 3.0 Unported](https://creativecommons.org/licenses/by/3.0/).
[Original archive](https://freepats.zenvoid.org/Piano/SalamanderGrandPiano/SalamanderGrandPianoV3+20161209_44khz16bit.tar.xz).
The 88 release sounds and four pedal recordings were shortened, filtered, faded,
gain-balanced, resampled, encoded in Vorbis and remapped. These audio elements
remain available under CC BY 3.0. No commercial sample library, film soundtrack
or stock frame is included. Credits do not imply endorsement.

**Preparation.** The piano attacks were aligned and level-balanced, with a
per-note tuning map, subsonic filtering, finite tails and stereo Vorbis encoding.
The bank is a simple, unencrypted container; the build tool and source digests
are in tools/prepare.py. See assets/Adagio.adg.csv for per-take metadata.

**Software.** AyPlug ABI 2 and the optional native controller use
[Ayaori SDK v2.2.0](https://github.com/Nyan33/ayaori-plugin-sdk/tree/v2.2.0) (GPL-3.0-only).
Embedded decoder: [stb_vorbis.c v1.25](https://github.com/nothings/stb/blob/033efa1bcb750136ac98e997d53833b758e0089b/stb_vorbis.c)
by Sean Barrett and contributors, MIT. The MIT notice follows.

Copyright (c) 2017 Sean Barrett
Permission is hereby granted, free of charge, to any person obtaining a copy of
this software and associated documentation files (the "Software"), to deal in
the Software without restriction, including without limitation the rights to
use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies
of the Software, and to permit persons to whom the Software is furnished to do
so, subject to the following conditions:
The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.
THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
