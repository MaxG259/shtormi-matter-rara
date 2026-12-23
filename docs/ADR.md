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
