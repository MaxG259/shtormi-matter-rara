<p align="center"><img src="docs/assets/rara-header.svg" alt="SHTORMI MATTER RARA — instrument platform" width="100%"></p>

<p align="center"><strong>SAMPLE. FRACTURE. RESHAPE.</strong></p>
<p align="center">Windows x64 · VST3 instrument · C++20 · iPlug2 · Offline</p>

---

**RARA** is an experimental instrument for transforming a single sample into playable textures, rhythms and cinematic sound. The long-term idea is to put classic sampling and granular synthesis into one tactile, industrial interface. No cloud. No telemetry. No account.

> **Status: 1.0 review candidate, not an accepted release.** WAV/AIFF/MP3/FLAC, Classic, Pitch Independent (phase-aligned OLA), Granular, modulation, ten-module FX chain, portable state and native editor with phosphor reticles are implemented. Independent source review and correction are recorded in MAT-016. The long performance gate failed. Host acceptance and listening remain open.

## Signal architecture

```text
                  +-- A / CLASSIC + INDEPENDENT --+
Sample asset ---> |                               +--> MIX --> FX --> OUT
                  +-- B / GRANULAR ---------------+

  16 voices  /  immutable assets  /  bounded real-time processing
```

The classic and granular paths now share a single immutable sample asset, 16 voices and a bounded pool of 256 grains. Independent Pitch uses bounded phase-aligned OLA with the same sample and voice pool. It preserves one-shot duration in synthetic tests; quality on complex material must be judged by listening. The DSP core remains separate from the VST3 adapter and native editor.

## Build status

| Gate | State |
| --- | --- |
| Windows x64 Release build | PASS |
| Headless CTest | See current MAT-016 local evidence (10 suites plus standalone performance) |
| pluginval strictness 5 and 10 | PASS (native editor, processing, state, automation; no loaded sample) |
| FL Studio combined sample / FX / state acceptance | PENDING (MAT-002 basic tone accepted by owner) |
| Independent review | Initial source review and targeted corrections complete, release blocked |
| 600 s per workload at 48 kHz / 128 | FAIL with 1 MVP, 0 Full and 0 Mixed deadline misses |
| Classic / independent / granular / modulation / advanced FX | IMPLEMENTED; real host acceptance pending |

See [MAT-016 review candidate](docs/MAT-016-STATUS.md) for current evidence and limitations; [MAT-008 validation](docs/MAT-008-STATUS.md) is the prior baseline; [MAT-002 validation](docs/MAT-002-STATUS.md) records the foundation. The tests are not a substitute for real DAW acceptance or finished-product performance gates.

## Build locally

Windows x64, Visual Studio 2022 Build Tools (MSVC 19.44), Windows SDK 10.0.26100.0, CMake 3.31.8. No third-party template assets are required. Obtain the exact dependency revisions documented in [MAT-002 validation](docs/MAT-002-STATUS.md) and stage the SDK sources in the framework's `Dependencies/IPlug/VST3_SDK` directory. WIL and WebView2 are configure-time dependencies of the pinned framework; the native editor does not use a WebView runtime. Do not run its unpinned automatic SDK downloader.

Use a separate build directory on a drive with enough free space. Extract the pinned WebView2 NuGet package into `$build/_deps/webview2` before configure; set `$framework`, `$wil`, `$build` to your verified directories. For example, in PowerShell:

```powershell
cmake -S . -B $build -G "Visual Studio 17 2022" -A x64 `
  "-DIPLUG2_DIR=$framework" "-DFETCHCONTENT_SOURCE_DIR_WIL=$wil" `
  -DFETCHCONTENT_FULLY_DISCONNECTED=ON -DIPLUG2_CXX_STANDARD=20 `
  -DIPLUG_DEPLOY_PLUGINS=OFF -DIGRAPHICS_BACKEND=NANOVG `
  -DIGRAPHICS_RENDERER=GL2 -DIGRAPHICS_ACCESSKIT=OFF
cmake --build $build --config Release
ctest --test-dir $build -C Release --output-on-failure
pluginval --strictness-level 5 --validate "$build/out/RARA.vst3"
```

The built VST3 bundle is under `$build/out/RARA.vst3`. Automatic installation is disabled. The procedural header is the default. For private regression builds, optionally configure with `-DRARA_HERO_PNG=<absolute-path-to-owner-approved-1536x1024.png>`. The entire PNG is embedded, with the top section shown in the editor. Keep private assets outside the repository. Install only after reviewing the bundle; the user chooses the DAW scan path. For DSP-only work, configure with `-DRARA_BUILD_VST3=OFF` and build the available test targets.

## Roadmap / material states

- **01 — FOUNDATION:** toolchain, native plugin shell and host contract.
- **02 — ASSET:** portable host state, sample import, waveform and pitch analysis.
- **03 — ENGINES:** classic and granular playback, envelopes and equal-power A/B.
- **04 — PROCESSING:** filtering, four basic effects, CORROSION, DECAY, RADIANCE, PRESSURE, EXPANSION and CEILING; fixed 24-sample algorithmic latency and nine reorderable modules.
- **05 — INTERFACE:** original industrial controls, scalable native graphics and final verification.

[Specification](docs/SHTORMI-MATTER-SPEC.md) · [Architecture decisions](docs/ADR.md) · [Roadmap](docs/SHTORMI-MATTER-ROADMAP.md) · [Task packets](docs/TASK-PACKETS.md)

## Rights

The project has not yet declared a distribution license. Framework and SDK licenses remain their respective upstream licenses; no third-party template artwork, font files, samples or proprietary plugin binaries are included. See the dependency links in the validation note. No redistribution or production-readiness claim before final review.

---

<p align="center"><sub>DESIGNED FOR SOUND, NOT FOR THE CLOUD. / SHTORMI MATTER</sub></p>
