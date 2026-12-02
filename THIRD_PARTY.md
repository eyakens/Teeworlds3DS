# Credits and third-party notices

This is an altered, experimental Nintendo 3DS port of **Teeworlds 0.7.5**,
not an official Teeworlds release. Original game: Magnus Auvinen and the
Teeworlds contributors. See `LICENSE-teeworlds.txt` in the SD-card package,
or `upstream/teeworlds-0.7.5-src/license.txt` in the source tree.

Homebrew Launcher displays **eyakens** as the port's author/maintainer.
This metadata does not replace the original game's authorship or licenses.

Original art and game content are CC BY-SA 3.0, with the authors credited in
that license file. Fonts have their own license in `data/fonts/LICENSE`.

The Homebrew Launcher icon (`platform/3ds/assets/launcher-icon.png`) is derived
from the original `other/icons/teeworlds.ico` 48px image, composited onto an
opaque blue background for RGB565 SMDH storage. Original Teeworlds artists,
CC BY-SA 3.0; the original art notice above applies. Reproducible extraction:
`tools/make_launcher_icon.py`. This is not an official Nintendo/Teeworlds app.

This software uses the **FreeType** library. Its license notices, together
with those for zlib, libpng and bzip2, are copied into `licenses/` when the
SD-card package is built with the listed devkitPro packages installed.

The native platform code uses:

- libctru: https://github.com/devkitPro/libctru (zlib license)
- citro3d: https://github.com/devkitPro/citro3d (zlib license)
- WavPack's bundled decoder: see `licenses/wavpack.txt`
- The upstream JSON parser and MD5 implementation: license notices retained
  in the source files copied into `licenses/`.
- The upstream public-domain SHA-256 implementation in `src/base/hash_libtomcrypt.c`.

Original 3DS port code by eyakens is provided under the root MIT `LICENSE`.
This does not relicense Teeworlds, adapted upstream files, artwork or libraries;
see `LICENSE_SCOPE.md`. No ownership of the original game or its resources
is claimed.

The CIA HOME banner reuses this same original-art icon, with generated silence.
The generic bannertool banner template and its MIT notice are described in
`platform/3ds/assets/CIA_ASSETS_NOTICE.md`; the CIA SD package includes that notice
and `licenses/bannertool.txt`. Builder executables are not bundled with the game.
# DDNet entity atlas (experimental sixup)

`config/native/ddnet-entities.png` is an unmodified `data/editor/entities/DDNet.png`
from official DDNet 20.2.1 (https://ddnet.org/downloads/), DDNet developers/artists,
CC-BY-SA 3.0. The complete original notice is retained in
`config/native/LICENSE-DDNet.txt`, attribution in `DDNET-ASSET-NOTICE.txt`.
Source: https://github.com/ddnet/ddnet/tree/20.2.1 . Provenance/hashes:
`upstream/ddnet-sixup-lock.json`. This is not an official DDNet build.
