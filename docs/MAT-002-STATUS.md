# MAT-002 — prototype validation (2026-12-23)

Native Windows x64 Release build, CTest 1/1 and pluginval strictness 5 completed successfully after self-review. The binary is a stereo (0 inputs, 2 outputs) VST3 instrument with MIDI test tone, 16 fixed voices, stable master gain ID 0, native IGraphics editor, fixed-size checksum-protected parameter state and bounded host stream. Host state corruption/truncation/oversize and gain reset regressions are covered. No owned callback allocation/free, blocking locks or I/O in the prototype core; tests cover allocations through overridden new/delete, not all framework internals. Actual FL Studio 21 scan, playing, automation and state reopen are pending. Independent review is pending. No MAT-003 or production-release acceptance claimed.

## Verified toolchain and dependency revisions

| Input | Exact revision / version | Rights / role |
| --- | --- | --- |
| MSVC / Windows SDK | 19.44.35230 / 10.0.26100.0 | Installed native build tools |
| CMake / pluginval | 3.31.8 / 1.0.4 | Separate tools, not bundled |
| [iPlug2](https://github.com/iPlug2/iPlug2/tree/6db3275c386f9f7a0a8ccec5a9df78b24f486b25) | `6db3275c386f9f7a0a8ccec5a9df78b24f486b25` | zlib-like; native VST3 and IGraphics |
| [VST3 SDK](https://github.com/steinbergmedia/vst3sdk/tree/9fad9770f2ae8542ab1a548a68c1ad1ac690abe0) | `9fad9770f2ae8542ab1a548a68c1ad1ac690abe0` (v3.8.0_build_66) | MIT |
| SDK base | `3d2e82f8e6bff59c1d8b7a27491a29c2286b5206` | MIT |
| SDK cmake | `de6e54eeaaab35b7145f5c32c279b5e892146e04` | MIT |
| SDK pluginterfaces | `31d6eeba6daaa3e2a8bfbe3e7a90ca0b7fbfbc1c` | MIT |
| SDK public.sdk | `a3911a4615dabbfdfd9d181ee26b05c70c289a95` | MIT |
| [WIL](https://github.com/microsoft/wil/tree/f0c6a81c0c9a4b23b6801f40554b8bec425a83b4) | `f0c6a81c0c9a4b23b6801f40554b8bec425a83b4` | MIT, configure only |
| [WebView2](https://www.nuget.org/packages/Microsoft.Web.WebView2/1.0.2903.40) | `1.0.2903.40`, SHA256 `ef128016dd1e51c59178c827ed5b8aa3322c57afa8675d930f8109505542ad74` | BSD-style package, configure only |

The compiled native editor uses the pinned framework's WDL, NanoVG, NanoSVG, GLAD GL2, fontstash and STB dependencies; preserve their notices and perform final distribution audit before release. System font selection is used, not copied font files. No third-party resources are distributed by this commit. Final prototype PE x64 binary SHA256: `a5bffe7e807feeea5e1058d285b2cc5b9573e55991d42b3321a8f1d58de81e59` (901120 bytes); this is local build evidence, not a hosted binary.

## Remaining gate

Run FL Plugin Manager scan, MIDI Piano Roll note/chord and idle-silence checks, editor/instance independence, gain automation and save/reopen with automation disabled. Real host evidence and independent review are required before continuing beyond the prototype. Performance/60-second asset/quality gates are not run; do not lower product limits. No build artifacts, raw logs or personal local context belong in this repository.
