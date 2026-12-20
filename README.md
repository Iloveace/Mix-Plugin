# Juice

Juice is a JUCE-based audio analysis plugin for CSC 475 at the University of Victoria. It helps users compare their own audio with a reference recording through stem separation, loudness measurements, frequency analysis, and dynamic range comparisons.

**Team:** Austin Goertz, Ace Mayeux, and Cade McBeth.

- Load a reference file and record audio from a DAW track or microphone.
- Separate vocals, bass, drums, and other instruments, then separate six drum parts.
- Compare sample/true peak, RMS, integrated and momentary loudness, and relative stem levels.
- View frequency spectra, instrument-specific frequency bands, and dynamic range measurements.
- Run separation and analysis in the background with progress reporting and cancellation.

## Try the plugin

After building with the instructions below:

1. Open the standalone app or the complete VST3 bundle in a DAW.
2. On Input, choose **Load Reference...** and wait for its waveform.
3. Click **Record** and play your source audio from the DAW track or microphone, then stop recording.
4. On Loudness, keep **Recording** selected and click **Analyze** to analyze both sources. The Input page's **Analyze reference** button can also start reference separation on its own.
5. Wait for **Ready**. Start with short excerpts: CPU fallback and model startup can make long files slow. You can cancel during separation.
6. Choose Loudness, Frequency, or Dynamics and select a reference stem to compare with your recording. Keep the comparison source set to **Recording** for this workflow.
7. Inspect the measurements and graphs. Loudness also offers an anchor selector and a time slider for momentary loudness.

Alternatively, **Load user mix...** on Loudness separates an imported mix for matching-stem comparisons. Choose **Analyzed user mix** on Loudness or Frequency after analysis completes. Dynamics uses the recorded-audio comparison.

A new reference clears its old analysis. Results survive closing and reopening the editor within the same plugin instance, but are not saved across DAW sessions. Use comparable excerpts; the plugin does not automatically align musical events. The plugin provides analysis and guidance, rather than automatic EQ, compression, or loudness matching.

## Shared setup

- Clone this repository and open its root folder (the one containing `CMakeLists.txt`).
- Initialize the required submodules **before configuring CMake**:

  ```bash
  git submodule update --init --recursive
  ```

- Install Git and CMake 3.22 or newer. Windows with Visual Studio 2026 requires CMake 4.2 or newer.
- First-time setup needs internet access: configuration downloads JUCE **8.0.12**, the ARA SDK, and ONNX Runtime; building prepares the separation models. Later builds reuse cached downloads. No separate JUCE or Projucer installation is required.
- Run the commands below from the repository root.

## macOS / CLion

1. Install Apple's command line tools from Terminal:

   ```bash
   xcode-select --install
   ```

2. Open the repository root in CLion. In **Settings → Build, Execution, Deployment**, use an **Apple Clang** toolchain and a **Debug** CMake profile. CLion's bundled CMake and Ninja can be used.
3. Let CMake configuration finish, select **Juice_Standalone**, then build and run it. The plugin opens on the Input page, with Loudness, Frequency, and Dynamics tabs available.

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
- Outputs are under `<build-directory>/Juice_artefacts/Debug/`. Completed plugin bundles are copied to the system plugin folder by default. Add `-DJUICE_COPY_PLUGIN_AFTER_BUILD=OFF` when configuring to keep them only in the build directory.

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

If submodule locations change after pulling, run from the root:

```bash
git submodule sync --recursive
git submodule update --init --recursive
```

[libebur128](https://github.com/jiixyj/libebur128)
is pinned to **v1.2.6** (`67b33abe1558160ed76ada1322329b0e9e058b02`). It builds
as a static library with position-independent code, suitable for linking into
the plugin on macOS or Linux. The root CMake target `ebur128::ebur128` supplies
the library and headers to `JuiceAnalyzer`. ProWav uses it for integrated,
momentary, and short-term loudness, loudness range, and true peak. `TrackTests`
checks the analyzer and stem-comparison calculations with synthetic audio.

Configure and build on Windows from the root:

```powershell
cmake -S . -B build/windows
cmake --build build/windows --config Debug --target TrackTests
ctest --test-dir build/windows -C Debug --output-on-failure
```

For the macOS setup above, the equivalent build command is:

```bash
cmake --build build/mac --target TrackTests --parallel
ctest --test-dir build/mac --output-on-failure
```

Submodules must be initialized on each teammate's computer. JUCE uses CMake's
FetchContent setup separately from these submodules.

## Stem separator setup

### Shared stem access from tabs

The processor owns `TrackAnalysis` and `StemAudioCache`. Get a snapshot with
`processor.getTrackAnalysis().get(TrackAnalysis::Source::reference)` (or `mix`).
Once `snapshot.track` is non-null, `snapshot.track->getStem(Track::Stem::vocals)`
returns the shared stem's measurements, file path, and sample rate. Keep the
snapshot/shared pointer alive while using references into it.

For samples, call `processor.getStemAudioCache().load(snapshot.track, stem)`
**from a background worker**, as Frequency does. The returned shared, read-only
`Audio` holds `samples`, `sampleRate`, and the owning Track. Concurrent tabs reuse
the same buffer. The cache retains at most 256 MiB; buffers actively held by tabs
can exceed that budget and stay valid after eviction. Oversized buffers are not
retained once readers release them. No disk loading belongs in the audio callback
or UI thread. The private full-mix snapshot WAV lives as long as its Track/readers.

Frequency's stem selector supports reference-only spectra and matching analyzed
user-mix stems. Load/analyze the user mix on Loudness first. The Recording mode
compares the recorded audio as-is with any selected reference stem, keeping its
curve visible while the new reference stem loads. File loading, rate conversion, and FFT work run in the
background; changed selections/sources cancel obsolete results. Both audio
channels contribute to the spectrum. Full-mix and individual drum-part selections
use their matching instrument-specific frequency bands.

Loudness supports both the recorded audio workflow and imported user-mix stems.
Choose Recording to compare the recorded audio as-is with a reference stem, or
Analyzed user mix to compare matching separated stems. Dynamics retains the
recording comparison and uses ProWav's short-term loudness and loudness range.

Completed plugin bundles are copied to the system plugin folder after their
resources are bundled. For builds that should stay in the build directory, configure
with `-DJUICE_COPY_PLUGIN_AFTER_BUILD=OFF`.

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
The root plugin build now includes the separator targets and downloads the native
runtime automatically. The standalone `StemHandler` build is still available.

The integrated plugin build reuses matching local `htdemucs.onnx` and
`htdemucs.json` files or downloads verified copies automatically. For standalone
separator builds, supply these files yourself; see the
[Demucs export instructions](third_party/demucs-onnx/models/README.md),
then pass the ONNX path with `-m`. The drum model comes from
[HOT-Step CPP SuperSep](https://huggingface.co/scragnog/HOT-Step-CPP-SuperSep),
revision `440487b8300dcd61453cc52ec244a38150b03456`, SHA-256
`dd94f6605e1ff42b11b6d7232117fb25ae24870613d25d8a6d083e2fd868b01d`.
Its MDX23C checkpoint is credited to aufr33 and jarredou. The publisher labels
conversion/packaging MIT and states that original weight terms apply separately.
The FFT/WAV/resampling helpers come from the MIT-licensed demucs-onnx submodule.
Project-owned session and build-tree adapters leave that submodule unmodified.
The integrated root build connects both tools to the Input/Loudness analysis workflow.

## Team workflow

- Edit code in `Juice/Source/`. Add new source files to `target_sources` in the root `CMakeLists.txt`.
- CMake is the shared build configuration. The `.jucer` file and Projucer exports are legacy scaffolding and do not control this build.
- Commit source and shared configuration; keep generated build output and personal IDE settings out of Git.
- Use feature branches and pull requests. Verify changes on both Windows and macOS before merging when possible.
- Pull changes and rebuild. Rerun CMake configuration when build settings or dependencies change.


## Packaged separation and Track comparisons

The root CMake build now builds both separator executables and bundles their
runtime libraries and verified model files with each plugin/app. No developer
drive paths are used at runtime. First builds need internet access for JUCE,
the ARA SDK, ONNX Runtime and models. Model downloads are pinned to immutable
revisions and SHA-256 hashes. Matching files already in `StemHandler/models`
are reused; otherwise the build downloads them into `<build>/models`.

Build on Windows (Visual Studio 2026, x64):

```powershell
cmake -S . -B build/windows-integrated -G "Visual Studio 18 2026" -A x64
cmake --build build/windows-integrated --config Release --target Juice_Standalone Juice_VST3 TrackTests --parallel 4
ctest --test-dir build/windows-integrated -C Release --output-on-failure
cpack --config build/windows-integrated/CPackConfig.cmake -C Release -B build/packages
```

Build on macOS with the default Makefiles generator (Xcode command-line tools):

```bash
cmake -S . -B build/mac-integrated -DCMAKE_BUILD_TYPE=Release
cmake --build build/mac-integrated --target Juice_Standalone Juice_VST3 Juice_AU TrackTests --parallel 4
ctest --test-dir build/mac-integrated --output-on-failure
cpack --config build/mac-integrated/CPackConfig.cmake -C Release -B build/packages
```

For a universal Mac build, set `-DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"`.
The existing runtime selection uses the universal SDK for that build.

The archive contains VST3 (plus AU on Mac) and Standalone folders. Install the
complete `Juice.vst3` bundle in the DAW's VST3 folder; on Mac, install the complete
`Juice.component` in the Components folder. Windows standalone users keep the
executable and its adjacent `MixPluginResources` folder together. Mac app/plugin
bundles and Windows VST3 bundles contain resources in
`Contents/Resources/MixPluginResources`. Plugin builds copy completed bundles
to the system plugin folder unless `JUICE_COPY_PLUGIN_AFTER_BUILD` is `OFF`.
Use Release for distribution.

`MixPluginResources/tools` holds the platform-native helpers and runtime libraries;
`models` holds both ONNX models and the Demucs JSON sidecar. Tool libraries on
Mac are resolved relative to the helper executable. The build ad-hoc signs the
assembled Mac bundles for local development. Public Mac distribution still needs
Developer ID signing/notarization; that requires the team's credentials and must
be validated on a Mac. Model provenance is included in the resources' licenses
directory; review the original weight terms before redistribution.

Stems are written to a fresh UUID subfolder under the user's application-data
`Juice/stems` directory (on Mac: `~/Library/Application Support/Juice/stems`).
These are retained for inspection/reuse. No files are written into the installed
plugin. Resource lookup is relative to the loaded plugin module, not the DAW
working directory. TrackAnalysis constructs Track on a dedicated background worker,
never on the UI/audio thread. Selecting another reference invalidates old results;
cancelling a run kills its active helper and frees the worker for the next request.

### Using Track

`Analyzer/Track.h` contains the API and is available through the
`JuiceAnalyzer` CMake target, linked to the plugin. Track's declarations and member
variables are in `Track.h`; its constructor and function implementations are in `Track.cpp`.

```cpp
Track reference{referenceWav}; // Runs both separators, then analyzes all stems.
using Stem = Track::Stem;

double vocalVsBass{reference.getRelativeLoudnessDb(Stem::vocals, Stem::bass)};
double vocalVsMix{reference.getStemToMixRatioDb(Stem::vocals)};
double vocalShare{reference.getEnergyShare(Stem::vocals)};
auto ranked{reference.getLoudnessRanking()};
auto rankedDrums{reference.getLoudnessRanking(true)};
auto delta{userTrack.getStemDeltas(reference)};
auto drumDelta{userTrack.getStemDeltas(reference, true)};
```

- Ratios and anchor-relative differences use RMS dBFS subtraction. Positive means
  the first source is louder by RMS. `getRatioDb(a, b)` also accepts any two
  analyzed ProWavs. Silent/empty inputs have no finite ratio and throw.
- Energy share uses channel-averaged linear mean-square power. The four main
  stems sum to 100%; drum parts use a separate six-part total. It is a share of
  summed stem power, not measured mix power. Silence has 0% share unless the
  whole group is silent, in which case the percentage is undefined and throws.
- Ranking sorts integrated LUFS descending, preserves deterministic order for
  ties, and puts negative-infinity (below-gate/silent) measurements last.
- Per-stem deltas are signed RMS level differences: this Track minus reference.
  Each result includes its stem/name and an optional `rmsDb`; no value means one
  or both stems are silent. This is not automatic loudness matching.
- Empty ProWavs can be detected with `isAnalyzed()`. RMS retains its real dB
  value instead of JUCE's display floor, so quiet signals compare correctly.
- ProWav declarations are in `ProWav.h` and implementations in `ProWav.cpp`.
  `getTruePeakDbTP()` returns the maximum true peak across channels.
  `getMomentaryLoudness()` returns a const reference to timestamped 400 ms LUFS
  readings, updated every 100 ms and at the file end. Timestamps mark window
  ends; clips shorter than 400 ms have an empty history. Silent windows return
  negative infinity. Integrated LUFS and true peak use the same analyzer state.
- A Track requires stems of matching duration (1 ms tolerance for resampling).
  Callers must also ensure they cover the same starting point/time window;
  equal durations alone cannot establish alignment. Across different songs,
  choose comparable sections before interpreting the deltas.
- `Track{mixWav, stemDirectory}` reuses existing stems without rerunning models.
  The directory must contain vocals/bass/other/drums.wav and a `drum_stems`
  subfolder with crash/hi_hat/kick/ride/snare/toms.wav. This also supports
  already-separated user material and deterministic tests.
- Track itself uses the helpers' WAV input support. The plugin's TrackAnalysis
  service snapshots imported mono/stereo files into temporary float32 WAVs, so
  file formats supported by the existing chooser work without manual conversion.
  Temporary input snapshots are removed after the job; separated stems are retained.

`TrackTests` checks synthetic audio measurements, ratios, shares, ranking,
deltas, and empty/silent/mismatched inputs. Run `TrackTests --resources` to check
packaged models and helper-library loading. `TrackTests --separate` performs a
one-second end-to-end model test and retains generated stems in the user-data
folder; this is intentionally not part of the fast CTest suite.


`TrackTests --service` tests the same background service used by the plugin,
including real model inference, temporary WAV export, cancellation and recovery.
It is an opt-in integration test, since inference can take minutes.
