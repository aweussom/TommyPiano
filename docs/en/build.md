# Build, test and package

[Resonant Grand](../../README.md) · **English** · [Русский](../ru/build.md)

## Toolchain

Run commands at the repository root. The core requires a C++20 compiler, CMake 3.20+, Ninja and Python 3 with NumPy. The Windows builds use MinGW-w64 with `g++` and `windres`. The Python interpreter selected by CMake must be able to import NumPy. To select a specific interpreter, pass `-DPython3_EXECUTABLE=<path>` at configuration time.

If NumPy is missing, create a local environment in PowerShell.

```powershell
New-Item -ItemType Directory -Force .tmp, .cache | Out-Null
$env:TEMP = $env:TMP = $env:TMPDIR = "$PWD\.tmp"
$env:PIP_CACHE_DIR = "$PWD\.cache\pip"
python -B -m venv .venv
.\.venv\Scripts\Activate.ps1
python -B -m pip install -r requirements.txt
```

## Core and Studio

```powershell
.\build.ps1
.\build.ps1 -Detailed
.\build.ps1 -Studio
```

The first two commands build the console application and run CTest in `build` and `build-hd` respectively. The Studio command uses HD, runs the application self-test and copies `Resonant Grand.exe` to the project root. Add `-Portable` to disable host-specific instruction selection or `-SkipTests` to skip checks.

For a direct CMake build of the console application and tests, use

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build --parallel 4
ctest --test-dir build --output-on-failure
```

The `grand_model` target runs [solve.py](../../model/solve.py) on [scale.csv](../../model/scale.csv). It writes `generated/instrument.inc` inside the build directory. Configure with `-DGRAND_DETAILED=ON` to generate `generated/instrument_hd.inc`. Changes to the solver or scale trigger regeneration. The compiled instrument needs no Python installation. See the [physical model](physics.md) for the numerical differences.

## Acoustic checks

```sh
python -B tests/check_cavity.py
python -B tests/mobility.py build/generated/instrument.inc
cmake --build build --target acoustics workshop_demo
```

The Python checks cover the board–air interface and bridge mobility. From inside the build directory, run `acoustics pedal.csv > notes.csv` to measure individual strikes and damper behaviour. Run `workshop_demo` there to write `workshop_ABC.wav` with three hammer profiles and a shared gain. In PowerShell, prefix local executable names with `.\`.

## Windows x64 plug-ins

```powershell
python -B plugins/build.py win studio
python -B tests/check_win64.py
& .\build-plugins\test.exe
```

Use MinGW-w64 with GCC 12+ and `objdump` from GNU Binutils. The [Win64 check](../../tests/check_win64.py) inspects Studio and both plug-ins for aligned AVX moves that assume more than 16 bytes of stack alignment. The build limits the width of aggregate copies while retaining AVX2 arithmetic in the audio engine.

The release build targets AVX2 and FMA. It produces VST3 and CLAP in `release/v12/Windows`, the standalone executable in `build-plugins/studio` and the artwork `build-plugins/plate.png` for macOS. Run `.\build-plugins\test.exe --gui` in an interactive session to test editor embedding. See [Windows installation](../../plugins/Windows.txt).

Plug-in parameter IDs 0–23 cover the main controls, 24–65 the curves and 66–77 the mechanical adjustments. Keep these indices stable when editing the [parameter table](../../plugins/common/engine.hpp). The [test host](../../plugins/win/test.cpp) exercises save and restore, MIDI timing and stereo output.

## Cross-build macOS on Windows

Build `win` first to generate the artwork. Extract the [toolchains](../../THIRD_PARTY.md) into the paths below. Keep the Zig `lib` directory and license alongside `zig.exe`.

```text
.cache/sdk/ziglang/zig.exe
.cache/sdk/apple-codesign-0.29.0-x86_64-pc-windows-msvc/rcodesign.exe
```

```powershell
python -B plugins/build.py mac
python -B -m plugins.package
python -B -m plugins.verify
```

The targets are `app`, `vst`, `clap` and `au`. To compile and package one target, append its name to the first two commands. The verification command checks all four bundles. Packaging combines arm64 and x86_64 slices for macOS 13+ and signs the bundles ad hoc. Verification checks entry points, resources and hashes. The packages have no Developer ID signature or notarization. Test loading and playback on macOS using the [installation guide](../../plugins/macOS.txt), `Check.command` and a DAW.

## GitHub Actions

[Release Resonant Grand](../../.github/workflows/release.yml) runs on pushes to `main`, pushes of version tags such as `v12.0.0` and manual runs from the Actions tab. The first push to `main` is enough to create a release. GitHub Actions must be enabled and the repository must allow the publishing job to write contents with `GITHUB_TOKEN`. No personal token or Apple certificate is needed.

1. Windows builds Studio, VST3, CLAP and the four macOS bundles. It runs the engine, acoustic, Studio and plug-in checks, verifies the packages and saves both ZIPs and `SHA256SUMS.txt` as the `distributions` artifact for 14 days.
2. macOS checks the hashes, both architectures, property lists and ad hoc signatures on the unpacked files. Audio and MIDI playback on a Mac still need a separate test.
3. Only the publishing job has write access. It checks both ZIPs again and creates a release with [English and Russian notes](../../.github/release.md). Change this template to edit the description. Links use the selected tag and exact source commit.

The first release takes its version from `CMakeLists.txt`. A new commit with the same version gets a distinct tag such as `v12.0.0-build.0123456789ab`. Existing releases stay intact. The current head of `main` becomes **Latest**. A superseded main build or a manual run on another branch produces the artifact only. A pushed version tag must match the source version. Publishing an older tagged revision leaves **Latest** unchanged.

To check the release logic locally without publishing, run the following from the root with Python 3.11 or newer. The last command requires the output of `plugins.archive`.

```powershell
python -B .github/scripts/release.py check
python -B -m unittest discover -s .github/scripts -p "test_*.py"
python -B .github/scripts/release.py stage
```

## Packaging and repository hygiene

Once both platforms are built, run `python -B -m plugins.archive`. It creates and verifies two local ZIP files with bilingual instructions and license notices, then writes `release/v12/SHA256SUMS.txt`.

Keep generated tables, binaries, private recordings, working renders, caches and credentials out of Git. Review [the ignore rules](../../.gitignore) and run `git diff --cached --check` before committing. Keep the two language editions of each guide in sync.
