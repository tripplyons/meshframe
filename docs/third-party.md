# Third-party material in meshframe

meshframe itself is under the [MIT license](../LICENSE). This page is about the
parts that come from others.

## Speech model for `denoise`

`native/rnnoise_model.c` holds the model "somnolent-hogwash" (`sh.rnnn`,
2018-09-01), made for speech against recording noise. It is unchanged from
[GregorR/rnnoise-models](https://github.com/GregorR/rnnoise-models) at commit
`3eee541a283fd3b8f81b85b1748e3b9ccbefa04d`. That repository has no license
file. Its README says:

> With the exception of the tools/ directory and this file, none of this work
> is creative and thus none of it is subject to copyright.

The model is for RNNoise by Jean-Marc Valin, whose network design and training
code come from [xiph/rnnoise](https://github.com/xiph/rnnoise), with this
license:

```text
Copyright (c) 2017, Mozilla
Copyright (c) 2007-2017, Jean-Marc Valin
Copyright (c) 2005-2017, Xiph.Org Foundation
Copyright (c) 2003-2004, Mark Borgerding

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions
are met:

- Redistributions of source code must retain the above copyright
notice, this list of conditions and the following disclaimer.

- Redistributions in binary form must reproduce the above copyright
notice, this list of conditions and the following disclaimer in the
documentation and/or other materials provided with the distribution.

- Neither the name of the Xiph.Org Foundation nor the names of its
contributors may be used to endorse or promote products derived from
this software without specific prior written permission.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
``AS IS'' AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
A PARTICULAR PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL THE FOUNDATION
OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
(INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
```

## HarfBuzz

`native/harfbuzz/src` and `COPYING` come from [HarfBuzz](https://github.com/harfbuzz/harfbuzz) 15.2.0, and every build
has them inside. They are the files of the
[release](https://github.com/harfbuzz/harfbuzz/releases/download/15.2.0/harfbuzz-15.2.0.tar.xz)
(SHA-256 `e2ec49090744383cdbe7df808c1cedaafba06a97be8dc4211fe546ba585f12cb`) that meshframe needs. Two methods have
another name, `embed_` and `start_embed_`; nothing else is changed. `scripts/vendor-harfbuzz.sh` does all of it.

HarfBuzz is under the "Old MIT" license, which asks to keep its notice with the source and with the program:

```text
HarfBuzz is licensed under the so-called "Old MIT" license.  Details follow.
For parts of HarfBuzz that are licensed under different licenses see individual
files names COPYING in subdirectories where applicable.

Copyright © 2010-2022  Google, Inc.
Copyright © 2015-2020  Ebrahim Byagowi
Copyright © 2019,2020  Facebook, Inc.
Copyright © 2012,2015  Mozilla Foundation
Copyright © 2011  Codethink Limited
Copyright © 2008,2010  Nokia Corporation and/or its subsidiary(-ies)
Copyright © 2009  Keith Stribley
Copyright © 2011  Martin Hosken and SIL International
Copyright © 2007  Chris Wilson
Copyright © 2005,2006,2020,2021,2022,2023  Behdad Esfahbod
Copyright © 2004,2007,2008,2009,2010,2013,2021,2022,2023  Red Hat, Inc.
Copyright © 1998-2005  David Turner and Werner Lemberg
Copyright © 2016  Igalia S.L.
Copyright © 2022  Matthias Clasen
Copyright © 2018,2021  Khaled Hosny
Copyright © 2018,2019,2020  Adobe, Inc
Copyright © 2013-2015  Alexei Podtelezhnikov

For full copyright notices consult the individual files in the package.


Permission is hereby granted, without written agreement and without
license or royalty fees, to use, copy, modify, and distribute this
software and its documentation for any purpose, provided that the
above copyright notice and the following two paragraphs appear in
all copies of this software.

IN NO EVENT SHALL THE COPYRIGHT HOLDER BE LIABLE TO ANY PARTY FOR
DIRECT, INDIRECT, SPECIAL, INCIDENTAL, OR CONSEQUENTIAL DAMAGES
ARISING OUT OF THE USE OF THIS SOFTWARE AND ITS DOCUMENTATION, EVEN
IF THE COPYRIGHT HOLDER HAS BEEN ADVISED OF THE POSSIBILITY OF SUCH
DAMAGE.

THE COPYRIGHT HOLDER SPECIFICALLY DISCLAIMS ANY WARRANTIES, INCLUDING,
BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND
FITNESS FOR A PARTICULAR PURPOSE.  THE SOFTWARE PROVIDED HEREUNDER IS
ON AN "AS IS" BASIS, AND THE COPYRIGHT HOLDER HAS NO OBLIGATION TO
PROVIDE MAINTENANCE, SUPPORT, UPDATES, ENHANCEMENTS, OR MODIFICATIONS.
```

## Unicode data

`native/unicode_tables.c` is made by `scripts/unicode-tables.py` from the
[Unicode Character Database](https://www.unicode.org/Public/17.0.0/ucd/) 17.0.0, under this license:

```text
UNICODE LICENSE V3

COPYRIGHT AND PERMISSION NOTICE

Copyright © 1991-2026 Unicode, Inc.

NOTICE TO USER: Carefully read the following legal agreement. BY
DOWNLOADING, INSTALLING, COPYING OR OTHERWISE USING DATA FILES, AND/OR
SOFTWARE, YOU UNEQUIVOCALLY ACCEPT, AND AGREE TO BE BOUND BY, ALL OF THE
TERMS AND CONDITIONS OF THIS AGREEMENT. IF YOU DO NOT AGREE, DO NOT
DOWNLOAD, INSTALL, COPY, DISTRIBUTE OR USE THE DATA FILES OR SOFTWARE.

Permission is hereby granted, free of charge, to any person obtaining a
copy of data files and any associated documentation (the "Data Files") or
software and any associated documentation (the "Software") to deal in the
Data Files or Software without restriction, including without limitation
the rights to use, copy, modify, merge, publish, distribute, and/or sell
copies of the Data Files or Software, and to permit persons to whom the
Data Files or Software are furnished to do so, provided that either (a)
this copyright and permission notice appear with all copies of the Data
Files or Software, or (b) this copyright and permission notice appear in
associated Documentation.

THE DATA FILES AND SOFTWARE ARE PROVIDED "AS IS", WITHOUT WARRANTY OF ANY
KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT OF
THIRD PARTY RIGHTS.

IN NO EVENT SHALL THE COPYRIGHT HOLDER OR HOLDERS INCLUDED IN THIS NOTICE
BE LIABLE FOR ANY CLAIM, OR ANY SPECIAL INDIRECT OR CONSEQUENTIAL DAMAGES,
OR ANY DAMAGES WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS,
WHETHER IN AN ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION,
ARISING OUT OF OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THE DATA
FILES OR SOFTWARE.

Except as contained in this notice, the name of a copyright holder shall
not be used in advertising or otherwise to promote the sale, use or other
dealings in these Data Files or Software without prior written
authorization of the copyright holder.
```

## Blood

meshframe is compiled with [Blood](https://github.com/anomalyco/blood) 0.0.29 and
has parts of its standard library and its `abi`, `color`, `image`, `shader`, `xml` and `zip` packages inside.
They are under the MIT license, copyright (c) 2026 Anomaly.

## Bloodshot

Parts of meshframe are ported from [Bloodshot](https://github.com/anomalyco/bloodshot) at commit `be5fac0`, and changed
to fit:

| Here | From |
| --- | --- |
| `src/render/flashes.blood` | `src/verify/picture/picture_qa.blood` |
| `src/session/check_loop.blood` | `src/verify/picture/seam_qa.blood` |
| `src/audio/join.blood` | `src/verify/audio/audio_sync.blood` |
| `src/render/effects/key.blood`, and its kernels in `src/render/gpu/shaders.blood` | `src/stage/effects/chroma_key.blood`, `matte_cleanup.blood`, `light_wrap.blood` and their shaders |
| `src/track/pyramid.blood`, `corners.blood`, `estimate.blood`, `klt.blood` and the first tests in `track_tests.blood` | `src/stage/tracking/pyramid.blood`, `corners.blood`, `estimate.blood`, `klt.blood` |
| `src/render/compare.blood` | `src/host/measure/measure_metrics.blood` |

The [Bloodshot effects](https://github.com/anomalyco/bloodshot/tree/48259814a9def00a0a72f287b1041cd8f30ebab5/src/stage/effects)
also informed the luminance key, secondary color correction, directional blur controls, fractal noise and turbulent displacement.
The primary grade adapts the white balance and perceptual controls in
[Bloodshot's color library](https://github.com/anomalyco/bloodshot/tree/48259814a9def00a0a72f287b1041cd8f30ebab5/src/core/color).
The audio checks in `src/audio/quality.blood` use the DC offset and noise-floor criteria from
[`audio_qa.blood`](https://github.com/anomalyco/bloodshot/blob/48259814a9def00a0a72f287b1041cd8f30ebab5/src/verify/audio/audio_qa.blood).
The [audio section reports](https://github.com/anomalyco/bloodshot/blob/48259814a9def00a0a72f287b1041cd8f30ebab5/src/verify/audio/audio_sections.blood) and
[seam plots](https://github.com/anomalyco/bloodshot/blob/48259814a9def00a0a72f287b1041cd8f30ebab5/src/verify/audio/audio_spec.blood) guided the octave-band analysis and loop waveform.
The display-code statistics follow [Bloodshot's scopes](https://github.com/anomalyco/bloodshot/blob/48259814a9def00a0a72f287b1041cd8f30ebab5/src/project/render/scopes.blood).
The image probes, alignment and tile reports draw on the
[measurement tools](https://github.com/anomalyco/bloodshot/blob/48259814a9def00a0a72f287b1041cd8f30ebab5/src/verify/measure/compare.blood) and [translation search](https://github.com/anomalyco/bloodshot/blob/48259814a9def00a0a72f287b1041cd8f30ebab5/src/verify/measure/measure_align.blood).
The [cinema stocks](https://github.com/anomalyco/bloodshot/blob/48259814a9def00a0a72f287b1041cd8f30ebab5/src/shading/grade/cinema_stocks.blood) inspired Meshframe's display-referred
film looks, lens distortion and halation.
The patch comparison in `src/render/pops.blood` adapts the method and thresholds from
[`flicker_qa.blood`](https://github.com/anomalyco/bloodshot/blob/48259814a9def00a0a72f287b1041cd8f30ebab5/src/verify/picture/flicker_qa.blood).

```text
MIT License

Copyright (c) 2026 Anomaly

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

## Libraries in the standalone program

None of these are in this repository. The ordinary build uses the ones you
install. `scripts/build-standalone.sh` downloads them to your computer and puts
them into the program, unchanged.

| Library | Version | License | Used for |
| --- | --- | --- | --- |
| [FFmpeg](https://ffmpeg.org) | 9.1 | LGPL 2.1 or later | Media files, resampling, `denoise` |
| [dav1d](https://code.videolan.org/videolan/dav1d) | 1.5.5 | BSD 2-clause | AV1 |
| [libvpx](https://github.com/webmproject/libvpx) | 1.17.0 | BSD 3-clause | Reading VP8 and VP9 with alpha, writing VP9 |
| [Opus](https://opus-codec.org) | 1.6.1 | BSD 3-clause | Sound of `.webm` exports |
| [LuaJIT](https://luajit.org) | 2.1.1795877850 | MIT | Scripts |
| [FreeType](https://freetype.org) | 2.15.0 | FreeType License or GPL 2 or later | Fonts |
| [libpng](http://www.libpng.org/pub/png/libpng.html) | 1.6.59 | libpng license | Emoji fonts |
| [Brotli](https://github.com/google/brotli) | 1.2.1 | MIT | WOFF2 fonts |

The script writes `licenses.txt` beside the program: meshframe's license, this
page, and the license of each. Whoever gets the program must get that file too.

### Giving the program to others

FFmpeg's license asks for this, because it is linked statically:

- Say that the program uses FFmpeg under the LGPL, and include that license.
- Offer the source of FFmpeg as it was built: the release and the options in the
  script.
- Give people what they need to put a changed FFmpeg into the program:
  meshframe's source, or its object files and how to link them.
- Do not forbid changing the program for one's own use, or reverse engineering it
  to debug such changes.

The other libraries only ask for their notices. FreeType's asks to be named in
the documentation:

> Portions of this software are copyright (c) 2026 The FreeType Project
> (https://freetype.org). All rights reserved.
