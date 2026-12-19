# Vendored libraries

Both libraries were copied from Cog (`Frameworks/`) at commit
`70db3599dc2cbe57acb9881a6529309a961cd74c` (2026-12-17). The old Bitbucket
submodules (`losnoco/Game_Music_Emu`, `losnoco/File_Extractor`,
`losnoco/Highly_Experimental`) no longer exist.

| Directory | Source in Cog | Notes |
|---|---|---|
| `gme/gme`, `gme/higan` | `Frameworks/GME/gme`, `Frameworks/GME/higan` | Game_Music_Emu 0.6.4 with the higan SPC core. LGPL 2.1 (`gme/license.txt`); the higan parts are GPL 2 (`gme/license.gpl2.txt`). Cog's `CMakeLists.txt`, `libgme.pc.in` and `gme_types.h.in` were left out; `gme_types.h` is rewritten to enable every format, including VGM/VGZ and GYM, which Cog turns off. |
| `highly_experimental` | `Frameworks/HighlyExperimental/HighlyExperimental/Core` | Only the PlayStation SPU emulation (`spu.*`, `spucore.*`, `emuconfig.h`) and `Readme.txt`. |

## Local changes

Every change is marked `multidumper:` in the source.

- `gme/higan/dsp/SPC_DSP.{h,cpp}`: per-sample soloing. Each voice records the
  source number (SRCN) it was keyed on with. `solo_sample()` silences voices
  playing any other sample, both dry and in the echo. `samples_used()`
  reports which samples have been keyed on, and `attribute_sounding_voices()`
  covers notes already playing in a loaded SPC/SFM state.

The build files are in `third_party/CMakeLists.txt`.
