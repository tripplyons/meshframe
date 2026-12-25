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

## Blood

meshframe is compiled with [Blood](https://github.com/anomalyco/blood) 0.0.22 and
has parts of its standard library and its `image` and `xml` packages inside.
They are under the MIT license, copyright (c) 2026 Anomaly.

## Libraries in the standalone program

None of these are in this repository. The ordinary build uses the ones you
install. `scripts/build-standalone.sh` downloads them to your computer and puts
them into the program, unchanged.

| Library | Version | License | Used for |
| --- | --- | --- | --- |
| [FFmpeg](https://ffmpeg.org) | 9.1 | LGPL 2.1 or later; GPL 2 or later with x264 | Media files, resampling, `denoise` |
| [x264](https://www.videolan.org/developers/x264.html) | r3222 (`b35605a`) | GPL 2 or later | H.264 when VideoToolbox refuses; not with `--lgpl` |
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

With x264 (the default), the GPL applies to the whole program:

- Offer the source of everything in it under the GPL: meshframe, these
  libraries, and the build script.
- meshframe's own code stays under the MIT license, which allows this.

Without x264 (`--lgpl`), the GPL does not apply, but FFmpeg's license asks for
this, because it is linked statically:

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
