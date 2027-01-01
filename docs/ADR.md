# Architecture decision records — RARA
2026-12-21 | accepted product constraints; proposed technical choices pending spikes.

| ADR | Decision / alternatives | Rationale and consequence | Validation / reopen trigger |
|---|---|---|---|
| 001 | iPlug2 preferred; JUCE Starter fallback; direct SDK rejected initially | zero cost, permissive candidate; fewer built-in DSP tools | pinned dependency audit, clean Windows build and FL scan; reopen on incompatible license/build |
| 002 | C++20 modular core, host adapter separate; native build plus standalone CMake tests | isolate DSP from host/UI, avoid unnecessary services | dependency boundary check and headless render |
| 003 | immutable sample assets, background decode, bounded handoff and deferred destruction | avoid RT locks and last-reference free; more lifecycle complexity | rapid replacement, close/reset, sanitizer and allocation tests |
| 004 | YIN + confidence/manual; compare MPM | reliable mono pitch not universal recognition | labeled corpus and ambiguity gate |
| 005 | A classic/independent + B granular; equal-power mix; fixed pools | shared source, bounded complexity; phase/gain issues | render endpoints, phase/level, cap stress |
| 006 | independent pitch library candidate Signalsmith Stretch vs custom phase vocoder | avoid reinventing complex DSP; latency and licensing risk | duration/pitch/CPU/listening, actual license; no dependency until approved |
| 007 | fixed FX MVP, reorder 1.0 with final limiter fixed; preallocated processors | safe transitions, stable latency; CPU cost | bypass/reorder automation, impulse and latency tests |
| 008 | native IGraphics; optional GPU particle renderer vs WebView | no browser runtime dependency by default; native learning cost | DPI/focus/drop, multi-instance and GPU fallback spike |
| 009 | embedded versioned binary host state and .matter with bounded parsing/checksum | portable offline patches; host size risk | 60s restore after deletion, corrupt/oversize tests; escalate on host cap |
| 010 | stable parameter registry, bounded matrix, snapshots, undo non-host edits | automation compatibility; migration cost | ID manifest, routing and state migration tests |
| 011 | project-native gates via existing Harness, no new runtime | reuse evidence, avoid orchestration overhead | CTest/validator/FL evidence and independent review |
| 012 | ZIP unsigned if acceptable to Windows/owner, notices, no telemetry | zero cost, local sharing; OS warnings possible | clean machine smoke; no bypass of security controls |

## Logical boundaries
HostAdapter → ParameterRegistry / StateCodec → AudioEngine → VoicePool → EngineA / EngineB → VoiceFilter → VoiceMix → FxRack → Limiter. AssetService → Decoder / PitchAnalyzer / WaveformBuilder → immutable asset handoff. Editor → commands/parameter gestures; reads meter/particle snapshots. AudioEngine has no dependency on UI, filesystem or host-specific types. StateCodec and asset parsing outside callback. Shared contracts owned by coordinator; no concurrent edits to same files. No claim these modules exist yet.

## ADR002 build-strategy clarification (2026-12-23)
Use CMake to generate native Visual Studio/MSBuild x64 Release targets via the pinned iPlug2 CMake API. C++20 is set before iPlug2 inclusion. Separate headless DSP library and CTest remain host/UI-independent. Only VST3 / native IGraphics; deployment OFF. No template code or assets. WIL and WebView2 configure-only inputs are pinned and prepared on E: because the framework eagerly resolves them on Windows. Local prerequisites now confirmed; build/host compatibility remains a MAT-002 gate.


## MAT-010–016 technical decisions (2026-12-27)
- ADR006: owner approved phase-aligned OLA (two bounded, random-access read heads) over the measured Stretch/Linear candidate. The isolated 16-voice Stretch screening exceeded the target CPU budget; OLA passed the measured stable-tone +/- octave/duration spike, then integrated without new dependency. It is not a universal formant-preserving processor; listening and uncertain/complex samples remain validation gates.
- ADR007: 33-tap halfband interpolation/decimation at 2x/4x in CORROSION, aligned to fixed 24-sample latency in all modes including dry paths. VST3 native IAudioProcessor reports 24 samples. The chain has nine movable modules; CEILING always last, filter remains per voice. A single validated factoradic rank represents each legal permutation, block-boundary fade-to-dry transitions preserve bounded processor ownership. Actual FL delay compensation remains pending.
- ADR010: append-only parameter IDs; v7 state supports exact v1-v6 migration. Eight bounded feed-forward modulation routes; no cycles. User-only history records gestures, batch controls, trim/root changes using weak asset identity; no retention of replaced samples. Undo refuses stale host automation or asset changes, and import/restore invalidates journal. Randomize excludes sample, master, order, routes and enable states.
- ADR008: approved 27 December 1536x1024 monochrome reference implemented as original native vector three-panel interface with metallic controls, detail tabs and bounded CPU-side particle snapshots; no copied character artwork or embedded font/image. NanoVG/GL2 remains the proven native renderer; visual fallback on GPU failure is not established by pluginval, audio is independent of editor.
- ADR012: private review ZIP only until owner approval, independent review, clean-machine and real FL acceptance. No deployment, network activity or signing service introduced.

## 2026-12-30 owner-approved sample duration extension
Owner requested up to ten minutes per imported sample. Raise the shared duration bound to 600 seconds, decoded PCM to 480 MiB, source bytes to 1024 MiB and embedded state to 512 MiB. Keep mono/stereo and 22.05-96 kHz contracts, immutable assets and worker decoding. The existing v7 state layout supports these sizes without new parameter IDs. Verify exact-boundary decode, rejection above 600 seconds, portable state and native maximum-size restore. Actual FL maximum-size reopen remains an acceptance check. Existing 60-second evidence is historical.

## 2027-01-02 Grain controls and MP3 handoff
Append eleven parameter IDs to preserve host automation. State v8 stores bounded WAV cue points and reads legacy states. Detect uses offline analysis. Time multiplier changes scan duration and engages independent pitch for classic playback outside unity. Normalize granular overlap for spacing as well as density and size.
Render a snapshot on a separate worker with a private sampler and Windows Media Foundation. Render the root note for the trimmed duration times the multiplier, plus bounded release and FX tails up to 12 seconds. Replace the destination after finalization. The user chooses where to place the saved file in the DAW. No live MIDI or DAW mixer capture.
## 2027-01-02 Main editor and grain rendering
Keep sample, grains, time and transients on Main. Consolidate effects on FX and retain Mod and Chain. Preserve host parameter IDs.
Render at most 16 frames per grain tile, ending at the next event, spawn or buffer boundary. Share window weights only for identical age, length and shape. A stereo SIMD read requires both frames within trim. Use the wrapping path for mono and boundaries. Validate against single-frame rendering including release, all-off and retrigger.
The standalone normal-priority deadline gate remains open. High-priority diagnostics are separate. The host owns audio thread scheduling.