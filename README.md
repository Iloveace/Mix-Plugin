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

## Team workflow

- Edit code in `Juice/Source/`. Add new source files to `target_sources` in the root `CMakeLists.txt`.
- CMake is the shared build configuration. The `.jucer` file and Projucer exports are legacy scaffolding and do not control this build.
- Commit source and shared configuration; keep generated build output and personal IDE settings out of Git.
- Use feature branches and pull requests. Verify changes on both Windows and macOS before merging when possible.
- Pull changes and rebuild. Rerun CMake configuration when build settings or dependencies change.
