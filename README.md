# Adagio

A felt upright for [Ayaori Studio](https://github.com/Nyan33/ayaori). Start with **Low Tide** for a soft attack and a long room, or **Window Seat** to hear the hammers up close.

![Adagio's native editor, captured from the running Linux build](docs/Adagio.png)

## Downloads

The [1.0.0 release](https://github.com/Nyan33/ayaori-adagio/releases/tag/v1.0.0) includes a verified Linux x86-64 plugin ZIP and its checksum. There is no supported Windows download yet. Download only the plugin ZIP to install; the separately listed source archives are for building it yourself.

See [licensing and corresponding source](COPYRIGHT.md).

## Playing

Extract the entire **Adagio.ayplug** folder, not just its native module. Add its parent folder in Studio's plugin preferences, rescan, and choose **Adagio** in the instrument picker. Approve both the processor and matching native editor for the illustrated window. Without editor approval, use Studio's generic controls. Only install a build you trust.

- **A0–C8** (MIDI 21–108). Click towards the tip of a key to audition a harder strike. The keyboard also shows which keys are sounding during playback. Slide notes retune the active placement without retriggering it.
- **Tone** changes brightness; **Touch** changes how velocity travels through the three recorded layers. **Release** determines how quickly damped notes stop. **Action** brings forward key lifts and pedal noises.
- **Space**, **Width** and **Level** control the stereo room, stereo image and output. **Pedal** toggles on click. Drag or automate it for partial damping, full sustain or repedalling. It is an Ayaori parameter, not a raw MIDI CC64 input.
- Drag a dial up or right to increase it, hold Shift for fine adjustment, double-click to reset. Tab selects a dial, arrows adjust it, Home restores it, Escape cancels a drag and Space toggles the pedal.
- Studio's **Load factory preset** menu reads six AYP3 voices from the bundle. Keep personal presets in the adjacent user-data directory, not inside the bundle.

## Sound and image

The playable instrument is a real Fuchs & Möhr felt **upright**, recorded by Tom Guder. There are 264 independent stereo strikes (88 × 3), plus 88 release sounds and four pedal recordings adapted from Alexander Holm's Salamander Grand. See [credits and licenses](CREDITS.md). No paid sample library or film score is embedded. The illustrated concert grand is a visual motif, not a claim about the source recordings.

The processor preloads a single immutable 32 kHz stereo Vorbis bank on first instance creation. Its decoded data is shared in-process. Expect a first-load delay and roughly 315 MiB for the bank. Samples have finite natural tails rather than sustain loops. The stereo engine has 80 voice slots, velocity interpolation, per-placement pitch slides, a release model, half-pedal and repedal behavior, and an eight-line room algorithm. No audio files, plugins or network calls are required at runtime beyond the installed Ayaori host and bundle. The editor uses a static PNG from an original offline Cycles scene, not a real-time 3D view.

## Build a matching native bundle

Use a C++20 toolchain, CMake 3.20+, Python 3.11+, and the **same Qt 6 Widgets ABI as Studio**. Both host and editor must use compatible compilers: don't mix a MinGW editor with an MSVC host. The audio bank and artwork are included; no recording downloads or Blender installation are needed to build.

Linux x86-64, GCC, Ninja, Qt 6.8.x and the OpenGL development headers:

~~~sh
git clone https://github.com/Nyan33/ayaori-plugin-sdk.git sdk
git -C sdk checkout --detach 12a94ca7a45fdad83fcd5638ef783a53709d3899
cmake -G Ninja -S sdk -B sdk-build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF "-DCMAKE_INSTALL_PREFIX=$PWD/sdk-install"
cmake --build sdk-build --target install
cmake -G Ninja -S . -B build -DCMAKE_BUILD_TYPE=Release "-DCMAKE_PREFIX_PATH=$PWD/sdk-install;$QT_ROOT"
cmake --build build
ctest --test-dir build --output-on-failure
python3 tools/voices.py "$PWD/sdk-install/bin/ayplug" "$PWD/build/Adagio.ayplug" "$PWD/sdk-build/examples/Trim.ayplug"
python3 tools/pack.py build/Adagio.ayplug dist
~~~

Set QT_ROOT to your Qt kit. The packaged editor intentionally contains no build-directory RPATH: it runs in the host's Qt environment. For a test with a standalone Qt kit, export LD_LIBRARY_PATH="$QT_ROOT/lib:$LD_LIBRARY_PATH" and QT_PLUGIN_PATH="$QT_ROOT/plugins" before running CTest. Use a fresh output directory for each ZIP.

**Windows x64:** use Visual Studio 2022 and the win64_msvc2022_64 kit of Qt 6.8.3. See [.github/workflows/build.yml](.github/workflows/build.yml) for the exact PowerShell commands. For local builds, use a work disk with adequate space for the checkout, build and temporary files. With this project in its own repository, run *Actions → Adagio native preview → Run workflow* from the branch containing the workflow (GitHub requires the workflow on the default branch for manual dispatch). Pushes to develop also run the preview. The workflow tests both native packages and uploads artifacts, not tags or releases. It was prepared locally; native Windows verification is still required.

## Verification

- **adagio_audio** loads the built module through ABI 2. It exercises all keys and layers, six sample rates, timed pitch slides, dynamic and half-pedal behavior, repedalling, malformed events, reset, state recall, voice stealing and block-size invariance.
- **adagio_window** checks hashes against the independent build outputs, opens the Qt sidecar, tries every control and key, rejects a failed edit and confirms cleanup on close. It runs headlessly.
- **tools/voices.py** requires locally built, reviewed products and the SDK reference host. Each factory preset is saved and recalled in separate processes. The WAVs must match byte for byte and all six sounds must differ. Pass --write only to regenerate these fixtures.
- **tests/studio_qa.cpp** is a separate developer harness for a local Linux Studio build, not a production dependency or an ordinary CTest. It uses Studio's own window, picker, consent dialog, Piano Roll, transport and export code. Compile it using the desktop target flags and include directory, then link it instead of main.cpp and ay_smoke.cpp with the rest of that target. Invoke with absolute bundle path, independently trusted DSP and editor SHA-256 digests, and a fresh scratch directory. It only uses the explicitly pinned local bundle in a disposable profile. The stock guitar-focused smoke test expects silent keyswitches around C0 and is not a suitable piano acceptance test. Do not mark that suite as passed.
- **tools/low_tide.py** renders an original 29-second performance through the actual processor; supply the test executable, DSP and new WAV path. No backing library or external effect is used.
- **tools/prepare.py** documents bank preparation from separately supplied official archives. It checks source SHA-256 before processing and requires NumPy, SciPy and FFmpeg with libvorbis. Never rebuild a bank into a released directory. The CSV beside the bank lists all 356 takes.

Development preview. Linux Qt offscreen tests exercise software audio buffers, not physical speakers or ASIO. This is an AyPlug instrument, not a standalone piano, VST or Kontakt library.
