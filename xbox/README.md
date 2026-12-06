# UFC3MONS on Xbox One (Dev Mode)

Three separate UWP games, each its own `.appx` with its own tile:

| Game | Package | Put your game files in |
|---|---|---|
| UFC Undisputed 3 | `UFC3_<ver>_x64.appx` | `D:\DevelopmentFiles\UFC3` |
| UFC Undisputed 3 Reborn | `UFC3Reborn_<ver>_x64.appx` | `D:\DevelopmentFiles\UFC3Reborn` |
| UFC Undisputed Forever | `UFCForever_<ver>_x64.appx` | `D:\DevelopmentFiles\UFCForever` |

The packages hold only the program and its tiles (well under 1 MB each).
The game files stay in `D:\DevelopmentFiles`, so they never take up app
storage, and reinstalling an app never touches them. No game files are
included: use your own copy.

## What works now, and what doesn't yet

**Works now:** each game starts and sets the console timer to 1 ms. It then
checks the CPU and the memory limit, finds its game files in
`D:\DevelopmentFiles`, and shows what it found on the TV. It also writes the
same report to `LocalState\ufc_boot.txt`, which Device Portal can open.

**Not yet:** playing. The UFC3MONS game core draws with Vulkan, which the
Xbox doesn't have; the Xbox only has Direct3D 12. The core also needs code
generated from your own game copy, which this repository leaves out. The
shell is ready for it. A core built as a library with the two functions in
`shell/ufc_core.h` and linked with `-DUFC_CORE_LIB=...` is started
automatically once the files are found. The NBA JAM port in
`ganley100/openjam-uwp-cg` already runs ReXGlue on Direct3D 12 as a UWP game
(`xbox/rexglue/patches`), and is the place to start from.

**Forever is a PS3 mod.** The game core is a recompilation of the Xbox 360
game, so it cannot run the PS3 program (`EBOOT.BIN`). The Forever app finds
the PS3 layout and says so. To play it later, it will need the 360
`default.xex` in the same folder, with the mod's files in a form the 360 game
reads. Whether Forever's files work with the 360 game hasn't been checked.

## Install

1. Get the build: GitHub Actions, workflow **Xbox UWP games**, artifact
   `ufc3mons-xbox-appx`.
2. Open Device Portal (`http://<xbox-ip>:11443`) > **Home** > **Add**:
   - Install `Microsoft.VCLibs.x64.14.00.appx` once, if it isn't installed.
   - Then install each game's `.appx`. Developer Mode accepts the
     self-signed `CN=UFC3MONS` signature. If it asks for the certificate,
     `UFC3MONS.cer` is in the same artifact.
3. In Dev Home, highlight each game, press **View** > **View details** and set
   **App type** to **Game**. That gives it about 5 GB of memory instead of 1 GB.
4. In Device Portal > **File explorer** > `DevelopmentFiles`, make the
   folders `UFC3`, `UFC3Reborn` and `UFCForever` and upload your files:
   - `UFC3`: the extracted Xbox 360 game (with `default.xex`), or its `.iso`.
   - `UFC3Reborn`: the Reborn mod folder (with `default.xex`).
   - `UFCForever`: the Forever mod folder.
5. Start the game. If you copied the files while it was open, press **A** to
   look again.

### Getting default.xex without uploading the ISO again

Building the game core needs only `default.xex` (the game's program, tens of
MB), not the whole ISO. With the ISO in `D:\DevelopmentFiles\UFC3`, open
UFC Undisputed 3 and press **X**. The app reads the ISO on the console and
writes `D:\DevelopmentFiles\UFC3\xex\default.xex`. Download that one file
from Device Portal > File explorer. The ISO stays on the Xbox, and the game
reads its data from there.

Keep `default.xex` private: don't commit it to this public repository or
attach it to issues.

The games also look in `E:\DevelopmentFiles\<folder>` and `E:\<folder>` (a
USB drive) and in their own LocalState, in that order, after `D:`.

## Built for the Xbox One S

The figures below came from the OpenJam session, which runs a ReXGlue recomp
on this console. They are also in `shell/xbox_one_s.h`.

| | |
|---|---|
| CPU | AMD Jaguar, 8 cores at 1.75 GHz (2 x 4). Games get about 4 busy threads (measured ~3.6 cores). |
| ISA | SSE4.2, AVX (128-bit), F16C, BMI1, MOVBE, AES, POPCNT, LZCNT. **No AVX2, FMA or BMI2** (they crash). |
| Compiler | clang-cl `-march=btver2` (`cmake/jaguar.cmake`); the build fails if AVX2/FMA appear |
| GPU | 12 GCN CUs at 914 MHz, ~1.4 TFLOPS; Direct3D 12 only (no Vulkan) |
| Memory | 8 GB DDR3 + 32 MB ESRAM; about 5 GB for a package set to Game, about 1 GB as App |
| Screen | 1920x1080 CoreWindow |

What the shell already does for the console:
- Sets the timer to 1 ms. The default ~15.6 ms ruins `Sleep(1)` and frame pacing.
- Presents with sync interval 1, because unpaced presents get dropped.
- Redraws the status screen only when it changes, and writes the log once
  per scan, because both cost real time on the One S.

## Build

On GitHub this runs on every push that touches `xbox/`. Locally, from a
`vcvarsall x64 uwp` prompt with LLVM installed:

```
cmake -S xbox -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=clang-cl
cmake --build build
pwsh xbox/package.ps1 -BuildDir build -Out out/appx
```

`tools/make_tiles.py` redraws the tiles in `titles/` (plain original art).
