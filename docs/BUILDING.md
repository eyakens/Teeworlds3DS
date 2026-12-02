# Building Teeworlds 3DS

Use Python 3, GNU Make and a devkitPro installation with `3ds-dev`,
`3ds-freetype`, `3ds-libpng`, `3ds-bzip2` and `3ds-zlib`.
The native build does not use desktop SDL/OpenGL. Set `DEVKITPRO`,
`DEVKITARM`, and put devkitPro tools on PATH, as provided by its shell.

```sh
python3 tools/fetch_upstream.py
make -j4
make test
```

The bootstrap downloads only the pinned original 0.7.5 archive and verifies
its SHA-256 against `upstream/source-lock.json`; it does not replace the adapted
source tree. Original gamecore/protocol are retained. Generated binaries and
build intermediates are local and must not be committed.

## Standalone 3DSX

After `make`, run:

```sh
python3 tools/build_standalone_3dsx.py
```

This uses devkitPro's `3dsxtool` to embed RomFS and SMDH into one file.
Output: `build/3dsx-standalone/teeworlds-3ds-1.0.0-standalone.3dsx`.
The verifier checks that executable/relocation bytes match the same ELF's
ordinary 3DSX and that every embedded resource matches its verified manifest.
See [installation and download caveats](STANDALONE_3DSX.md).

## CIA build

Install MakeROM 0.18.4 and bannertool 1.2.3 separately. Their upstream source
and pinned tool archive hashes are recorded in `tools/cia-toolchain-lock.json`.
Do not use Nintendo SDK tools, certificates or private keys.

```sh
python3 tools/build_standalone.py --makerom /path/to/makerom --bannertool /path/to/bannertool
```

This generates the banner from the supplied original-art icon, stages verified
RomFS assets, takes the CIA version from `release.json`, checks ELF/3DSX
identity, and verifies container/code/RomFS hashes. Output:
`build/cia-standalone/teeworlds-standalone.cia`.
This does not claim that a self-built CIA has passed console or emulator tests.

The builder checks the actual packed TMD version, not just the requested
command-line options. The tested MakeROM 0.19.0 binary failed this check and
is not the release toolchain. The expected packed title version for 1.0.0 is
1024 (the previous 0.2.2 build used 34).

## Full local HBL package

```sh
python3 tools/package_clean_install.py --local-build --output dist/teeworlds-local-hbl.zip --report-output build/local-package.json --install-doc docs/READABLE_UI.md
```

The explicit `--local-build` marks the archive as not matched to an emulator
report. Official release packaging uses the separately verified binary and
does not use this flag. Never mix a `.3dsx` with older assets or native files.

## Tests and limitations

The public source package contains portable source/license/UI regression
checks. Some checks require the generated files produced by `make`.
Private hardware logs, cached public-server maps, emulator SD files and local
Windows automation fixtures are deliberately not part of the repository.
The release verification summary reports results of that separate validation
without shipping those private inputs.

The binaries are optimized (`-O2`, `CONF_RELEASE`). The local ELF retains debug
symbols for crash analysis and is not needed on the SD card.
Matching compiler/library versions matter; bit-for-bit reproduction across
different devkitPro releases is not promised.
