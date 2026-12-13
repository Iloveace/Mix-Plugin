# Juice

CSC475 JUCE audio effect project. The planned tool compares a mix against reference audio for loudness, dynamics, stereo balance, and frequency balance, with optional master EQ. Currently, it is a starter plugin with a “Hello World!” interface; analysis and EQ are not implemented yet.

## Shared setup

- Clone this repository and open its root folder (the one containing `CMakeLists.txt`).
- Install Git and CMake 3.22 or newer. Windows with Visual Studio 2026 requires CMake 4.2 or newer.
- The first CMake configuration downloads JUCE **8.0.12** and needs internet access. Later builds reuse it unless the build directory is removed. No separate JUCE or Projucer installation is required.
- Run the commands below from the repository root.

## macOS / CLion

1. Install Apple's command line tools from Terminal:

   ```bash
   xcode-select --install
   ```

2. Open the repository root in CLion. In **Settings → Build, Execution, Deployment**, use an **Apple Clang** toolchain and a **Debug** CMake profile. CLion's bundled CMake and Ninja can be used.
3. Let CMake configuration finish, select **Juice_Standalone**, then build and run it. The starter window should display “Hello World!”.

Alternatively, with CMake available in Terminal:

```bash
cmake -S . -B build/mac -G "Unix Makefiles" -DCMAKE_BUILD_TYPE=Debug
cmake --build build/mac --target Juice_Standalone --parallel
open build/mac/Juice_artefacts/Debug/Standalone/Juice.app
```

## Windows / VS Code

Install Visual Studio 2026's **Desktop development with C++** workload (including a Windows SDK), CMake 4.2+, Git, and VS Code's **C/C++** and **CMake Tools** extensions.

In PowerShell:

```powershell
cmake -S . -B build/windows -G "Visual Studio 18 2026" -A x64
cmake --build build/windows --config Debug --target Juice_Standalone
& ".\build\windows\Juice_artefacts\Debug\Standalone\Juice.exe"
```

Run the build command only after configuration succeeds. If the generator is unavailable, check `cmake --version` and `where.exe cmake` for an older installation taking priority.

## Plugin builds and audio

- Standalone runs without a DAW. Its audio-input-muted banner is normal feedback protection; choose audio devices through **Settings**.
- To build a DAW plugin, replace `Juice_Standalone` in the build command with `Juice_VST3`, or `Juice_AU` on macOS. AU is for macOS; there is no iOS target.
- Outputs are under `<build-directory>/Juice_artefacts/Debug/`. Plugin installation into a DAW's scan folders is manual; automatic copying is disabled.

## Shared third-party dependencies

The Git submodules live together in the repository root:

```text
CSC475Project/
  third_party/
    demucs-onnx/
    libebur128/
  Analyzer/
  StemHandler/
  Juice/
```

After cloning or pulling the dependency layout change, run from the root:

```bash
git submodule sync --recursive
git submodule update --init --recursive
```

Demucs retains its existing revision. [libebur128](https://github.com/jiixyj/libebur128)
is pinned to **v1.2.6** (`67b33abe1558160ed76ada1322329b0e9e058b02`). It builds
as a static library with position-independent code, suitable for linking into
the plugin on macOS or Linux. The root CMake target `ebur128::ebur128` supplies
the library and headers; `PeakDbTest` links it so the analyzer can include
`<ebur128.h>`. This adds the dependency without changing the peak/RMS test code
or implementing loudness measurements yet. Other targets can link the same
`ebur128::ebur128` target when needed.

Configure and build on Windows from the root:

```powershell
cmake -S . -B build/windows
cmake --build build/windows --config Debug --target ebur128 PeakDbTest
```

For the macOS setup above, the equivalent build command is:

```bash
cmake --build build/mac --target ebur128 PeakDbTest --parallel
```

Rerun CMake configuration in existing build directories after the submodule
move. Keep changes to `.gitmodules` and both submodule references together when
committing; submodules must be initialized on each teammate's computer. JUCE
continues to use its existing FetchContent setup.

## Stem separator setup

Initialize the shared Demucs source once after cloning:

```bash
git submodule update --init --recursive
```

CMake downloads checksum-pinned ONNX Runtime packages during configuration.
Windows x64 uses DirectML (ORT 1.24.4 + DirectML 1.15.4); Apple Silicon uses
ORT 1.25.1 with CoreML; Intel/universal Macs use the last official universal
SDK, ORT 1.23.2, also with CoreML. Linux x64 uses ORT 1.25.1 on CPU by default.
Downloads stay in the build directory and are reused. No Python installation
or virtual environment is needed to build or run either separator.

Both tools prefer an accelerator with `--device auto` (the default). Windows
requests the high-performance GPU, including on laptops with integrated and
discrete graphics. A backend that cannot initialize or fails inference falls
back to CPU in auto mode and logs the reason. Explicit device requests fail
visibly. A selected GPU provider can still assign unsupported operations to
CPU; use `--verbose` and `--profile PREFIX` to inspect actual placement and
timings. Startup can include model compilation, particularly with CoreML.
GPU speed and Mac operation still need hardware validation.

To build both tools without configuring JUCE, run from the repository root:

```bash
cmake -S StemHandler -B StemHandler/build -DCMAKE_BUILD_TYPE=Release
cmake --build StemHandler/build --config Release --target demucs-onnx drumsep-onnx
cmake --build StemHandler/build --target stem-models
```

The final command downloads and verifies only the requested MDX23C model
(438 MB), not the entire SuperSep model collection. This target is optional
when the model already exists. It verifies an existing model before skipping it.

Windows executables are `StemHandler/build/demucs/Release/demucs-onnx.exe` and
`StemHandler/build/Release/drumsep-onnx.exe`. With a single-configuration macOS
generator they are `StemHandler/build/demucs/demucs-onnx` and
`StemHandler/build/drumsep-onnx`. Xcode and other multi-configuration generators
add the `Release/` directory.

From **inside `StemHandler`**, examples for Windows PowerShell:

```powershell
# First split the song into drums, bass, other, vocals. -d auto is the default.
.\build\demucs\Release\demucs-onnx.exe ".\Boulder going.wav" -m ".\models\htdemucs.onnx" -o ".\outputs"

# Then split its drum stem; start with 30 seconds and a new output directory.
.\build\Release\drumsep-onnx.exe ".\outputs\Boulder going\drums.wav" -o ".\outputs\Boulder going\drum_gpu" --limit 30

# Same excerpt/settings on CPU, for comparison.
.\build\Release\drumsep-onnx.exe ".\outputs\Boulder going\drums.wav" -o ".\outputs\Boulder going\drum_cpu" --limit 30 --device cpu

# Inspect the model/backend without separating audio.
.\build\Release\drumsep-onnx.exe --inspect
```

The Mac equivalent from inside `StemHandler` is:

```bash
./build/demucs/demucs-onnx "song.wav" -m models/htdemucs.onnx -o outputs
./build/drumsep-onnx "outputs/song/drums.wav" -o "outputs/song/drum_gpu" --limit 30
./build/drumsep-onnx --inspect
```

MDX23C outputs float32 stereo WAVs at 44.1 kHz: `kick`, `snare`, `toms`,
`hi_hat`, `ride`, and `crash`. The model card lists five stems, but the pinned
graph actually has six. The adapter uses the checkpoint's 2048-point FFT,
512-sample hop, periodic Hann window, reflected center padding, and predicted
spectrogram output (not an additional mask multiplication). Chunk overlap
defaults to factor 4; `--overlap 2` reduces inference work at a possible quality
cost. Stems are streamed to disk without independent gain normalization.
Existing stems are never overwritten by the drum tool; choose a new directory
for another run. Partial drum files are kept separate until separation completes.

For actual validation, compare CPU/GPU runs on the same excerpt, listen to each
stem, check durations/levels, and exercise silence, short clips, 48/96 kHz WAVs,
and accented filenames. These end-to-end checks are left to the user. DSP-only
checks can be built and run separately:

```bash
cmake --build StemHandler/build --config Release --target stem-dsp-test demucs_dsp_test
ctest --test-dir StemHandler/build -C Release --output-on-failure
```

For an existing runtime or offline setup, add
`-DONNXRUNTIME_ROOT=/absolute/path/to/runtime` when configuring. That directory
must contain `include/` and `lib/` for the target platform. Use an SDK with the
matching GPU provider and its dependencies; for a CPU-only custom SDK add
`-DSTEM_ENABLE_GPU=OFF`. Windows DirectML SDKs also need the DirectML development
headers on the include path. A Linux CUDA SDK enables automatic CUDA selection.
The root plugin/analyzer build is separate from the standalone `StemHandler`
build, so configuring the root does not download the separator runtime.

Your existing matching `htdemucs.onnx` and `htdemucs.json` are preserved. New
checkouts still need these files; see the
[Demucs export instructions](third_party/demucs-onnx/models/README.md),
then pass the ONNX path with `-m`. The drum model comes from
[HOT-Step CPP SuperSep](https://huggingface.co/scragnog/HOT-Step-CPP-SuperSep),
revision `440487b8300dcd61453cc52ec244a38150b03456`, SHA-256
`dd94f6605e1ff42b11b6d7232117fb25ae24870613d25d8a6d083e2fd868b01d`.
Its MDX23C checkpoint is credited to aufr33 and jarredou. The publisher labels
conversion/packaging MIT and states that original weight terms apply separately.
The FFT/WAV/resampling helpers come from the MIT-licensed demucs-onnx submodule.
Project-owned session and build-tree adapters leave that submodule unmodified.
Building these tools does not yet connect separation to the plugin UI.

## Team workflow

- Edit code in `Juice/Source/`. Add new source files to `target_sources` in the root `CMakeLists.txt`.
- CMake is the shared build configuration. The `.jucer` file and Projucer exports are legacy scaffolding and do not control this build.
- Commit source and shared configuration; keep generated build output and personal IDE settings out of Git.
- Use feature branches and pull requests. Verify changes on both Windows and macOS before merging when possible.
- Pull changes and rebuild. Rerun CMake configuration when build settings or dependencies change.
