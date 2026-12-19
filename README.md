# multidumper

Splits a chiptune into one WAV file per voice: one file per sound channel,
each with only that channel audible.

Supported input:

- Every Game_Music_Emu format: AY, GBS, GYM, HES, KSS, NSF, NSFE, SAP, SPC,
  SFM, VGM and VGZ.
- PlayStation SPU logs (`.spu`), in both the old fixed-entry format and the
  newer event format.
- Any of these gzip-compressed, even more than once (`song.vgm.gz`).

SPC and SFM render at the SNES's native 32 kHz; everything else at 44.1 kHz.

## Download

The desktop app for macOS 15 or later, signed and notarized:

- [Apple Silicon](https://assets.losno.co/multidumper/2.0.0/multidumper-2.0.0-macos-arm64.zip)
- [Intel](https://assets.losno.co/multidumper/2.0.0/multidumper-2.0.0-macos-x86_64.zip)

Other platforms build from source, below.

## Layout

| Path | What |
|---|---|
| `include/multidumper/multidumper.hpp` | Public API of **libmultidumper** |
| `lib/` | The library: loading and gunzipping, format detection, the GME and SPU renderers, WAV output, parallel rendering |
| `cli/` | The `multidumper` command-line tool, a thin front end over the library |
| `include/multidumper/multidumper.h`, `lib/c_api.cpp` | A C API over the library, built as the shared library **multidumper-native**, for other languages |
| `gui/` | The desktop app: .NET bindings over the C API (`Multidumper.Native`) and an Avalonia UI (`Multidumper.Gui`) |
| `third_party/` | Vendored Game_Music_Emu and Highly Experimental (SPU); see `third_party/README.md` |

## Building

Requires CMake 3.24+ and a C++20 compiler (Clang 16+, GCC 12+, MSVC 2022).
zlib comes from the system when one is installed; otherwise it's downloaded,
along with nlohmann/json and CLI11.

```bash
cmake --preset default
cmake --build --preset default
```

The binary is `build/release/multidumper`. Other presets: `debug`, and `asan`
(AddressSanitizer + UndefinedBehaviorSanitizer; not on Windows).

## Desktop app

Needs the .NET 11 SDK and CMake. From the repository root:

```bash
dotnet run --project gui/Multidumper.Gui -c Release
```

The build runs CMake's release preset first to make `multidumper-native`, and
copies it next to the app. Pass `-p:BuildMultidumperNative=false` to skip
that, and `-p:MultidumperNativeDir=<folder>` to use a library built
elsewhere. Open a song with **Open…**, by dropping it on the window, or as
the first command-line argument.

### macOS app

`gui/macos/make-app.sh` builds `multidumper.app`, self-contained so it
needs no .NET install, for one architecture (`--arch arm64` or `x86_64`,
default this Mac's), into `build/macos/` with a zip beside it. It needs
macOS 15 or later. Finder offers it under Open With for the formats it
reads.

```bash
gui/macos/make-app.sh --sign "Developer ID Application: …" --notarize <notarytool profile>
```

Without `--sign` the app is signed ad hoc and only runs on the Mac that
built it. CI builds it that way for both architectures.

## Command line

```
multidumper <file> [track] [--json] [--split voices|samples] [--no-fx] [-o DIR] [-j N]
            [--progress human|machine|none]
```

- Without `track` or `--json`, prints the number of tracks.
- `track` is zero-based. Each voice is written as `<song> - <voice>.wav`
  (SPU logs: `<song> - ch #N.wav`) next to the song, or into `-o DIR`.
- `--split samples` (or `--instruments`, its 1.x name) writes one file per
  SPC/SFM sample instead: every note played with that sample, whichever voice
  plays it, as `<song> - Sample XX.wav` (XX is the sample's SRCN in hex). A
  quick first pass finds the samples the track uses, so there's no file for
  unused ones.
- `--json` prints `subsongCount`, `containerinfo`, `songs`, `channels` and
  `canSplitSamples`.
- `--no-fx` turns off SPC echo. SPU logs always render with reverb off.
- `-j N` caps how many voices render at once (default: one per CPU core).
- `--progress machine` prints `voice|position_ms|total_ms` lines on stdout,
  for front ends.

Errors go to stderr (as `{"error": ...}` with `--json`), with exit code 1.

## Library

Link `multidumper::multidumper` from CMake (`add_subdirectory` this repo).

```cpp
#include <multidumper/multidumper.hpp>

auto song = multidumper::Song::open("song.nsf");
const multidumper::SongInfo& info = song.info(); // tracks, voices, system, sample rate

multidumper::DumpOptions options;
options.track = 2;
options.split = multidumper::Split::samples; // SPC/SFM; see info.can_split_samples
options.on_start = [](const std::vector<std::string>& lanes) { /* one output file per lane, in order */ };
options.on_progress = [](const multidumper::ProgressEvent& e) { /* e.lane, e.position_ms, e.finished, e.file */ };
options.stop = stop_source.get_token(); // optional; dump() then throws multidumper::Cancelled
std::vector<std::filesystem::path> files = multidumper::dump(song, options);
```

`on_progress` runs on worker threads, but never on two at once. Every failure
is a `multidumper::Error`. When `dump()` fails or is cancelled, it deletes the
files it didn't finish.

### Other languages

`include/multidumper/multidumper.h` is a small C API with no exceptions:
open a song, read its information as JSON, and dump it with start and
progress callbacks and a cancellation flag. `gui/Multidumper.Native` shows
how to call it from .NET.

## Changes from 1.x

- Cross-platform CMake build replacing the Visual Studio 2017 / Windows XP
  project. The dead Bitbucket submodules, foobar2000's `pfc` and the vendored
  zlib are gone.
- Split into a library and a CLI, with a C API for other languages.
- The Windows Forms GUI is replaced by a cross-platform Avalonia app that
  links the library instead of running the CLI.
- `--instruments` is now `--split samples`, reimplemented in the vendored SNES
  DSP since the Game_Music_Emu fork it used is gone. It writes only the
  samples the track uses (named by hex SRCN) instead of 256 files.
- `--nofx` is now `--no-fx`, and now uses `gme_disable_echo`.
- Old-format SPU logs with a tick rate other than 44,100 now render at their
  full length (1.x treated ticks as samples).
- Truncated or malformed input now fails with an error rather than reading
  out of bounds. Voices above 31 are muted correctly. Unwritable output is
  reported instead of crashing.
