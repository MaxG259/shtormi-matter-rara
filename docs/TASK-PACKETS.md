# RARA — Engineering Harness task packets
Draft queue; NOT AUTHORIZED for execution. Parent SPEC v0.2, ADR.md. Each packet inherits: owner coordinator, one accountable implementer, independent reviewer for significant changes, no overlapping write scopes, no purchases or external writes, no commit/push without separate permission. Actual checkout/revision and allowed paths must be confirmed before execution. Proposed paths below are logical, not existing files. Read project AGENTS and relevant Harness coding/algorithms/verification/agent-safety rules; UI quality pass adapted to native UI (browser/modern-css not applicable unless WebView selected). Evidence: changed files, exact commands/results, acceptance IDs, revision/fingerprint, blockers, next action; no fabricated PASS. Two corrective rounds proposed then escalate.

| Packet | Dependencies | Goal / allowed logical scope | Acceptance and verification |
|---|---|---|---|
| MAT-001 | none | read-only preflight, license matrix, toolchain and framework pin; docs/profile only after permission | ADR001/012: actual versions, rights, paths, build plan; stop on cost or license uncertainty |
| MAT-002 | 001 | host adapter, build, test tone, basic editor, parameter registry | AC01: clean Release build, FL scan/MIDI/automation/state, pluginval5 |
| MAT-003 | 002 | AssetService/StateCodec feasibility, decoder bounds, embedded max sample | AC02/08: corrupt input, replacement race, 60s host reopen after source deletion; escalate cap |
| MAT-004 | 003 | PitchAnalyzer, corpus fixtures | AC03: YIN/MPM comparison, cents/confidence/manual |
| MAT-005 | 003/004 | VoicePool, classic engine, envelopes, loop | AC04: pitch/rate, MIDI offsets, voice steal, seams, allocation audit |
| MAT-006 | 005 | granular engine, paired voice mix | AC05/06: seeded render, freeze, cap, smooth mix, stress |
| MAT-007 | 005/006 | basic FX/filter, tempo contract | AC07: impulse/sine, bypass, tails, BPM, finite feedback |
| MAT-008 | 003–007 | minimal native UI and patch UX | AC08/09/17: real FL import/reopen/export, DPI/focus, MVP gate |
| MAT-009 | 003/008 | MP3/FLAC decoder adapters | AC10: valid/corrupt formats, limits, notices |
| MAT-010 | 005/008 | independent pitch isolated spike then adapter | AC11: latency/duration/pitch/listening, license; owner approval before adoption |
| MAT-011 | 006/008 | modulation registry, mono/legato/glide | AC12: bounded routing, MIDI, macros, no cycles |
| MAT-012 | 007/008 | M/S saturation and decimator | AC13: M/S reconstruction, bands, oversampling alias tests, dither/seed |
| MAT-013 | 007/008 | exciter, multiband dynamics, imager, limiter | AC14: crossover, gain, peak, mono compatibility, listening |
| MAT-014 | 011–013 | FX order, state migration, undo/randomize | AC15: reorder during audio, latency, stable IDs, restore |
| MAT-015 | 008/011/014 | production native UI, original textures, particle snapshots | AC16: DPI, multiple editors, GPU fallback, screenshots, no audio regression |
| MAT-016 | all | final gates, ZIP and instructions, license/asset manifest | AC01–19 coverage, real FL, clean machine, independent review, owner approval |

## First packet detail — MAT-001
Goal: establish feasible zero-cost baseline, no implementation. Inputs: approved product constraints, repo URL, ADR001/012, Harness profile template. Read-only inspection of repo and installed tools; do not install or create files without separate execution approval. Resolve actual Windows checkout, compiler, FL edition/version, CPU/RAM, disk E: paths, Harness commit, iPlug2 tag/commit and SDK/license chain. Compare fallback JUCE terms only if needed. Output exact build approach (native project vs CMake), dependency/notice matrix, test commands proposed, missing prerequisites, risks and permission requests. Exit when owner can approve MAT-002; no claim of successful build or host validation. Shared contracts owner coordinator. No code edits, Git mutation or paid action.

## MAT-016 import follow-up, owner-authorized 2026-12-30
Goal is to fix the owner-reported FL20.6 Browser drag/drop failure while retaining picker loading, and extend one sample per instance to 600 seconds. Scope is import entry points, shared decoder/state limits, their tests and acceptance documentation. Existing dirty private context stays local. Preserve parameter IDs, state migration, DSP features and decoder validation. Capture the actual in-wrapper drop payload before claiming its cause. Verify 600s stereo96k decode and state/patch restore, 601s rejection, compressed small-block files, latest-request-wins and source-independent restoration. Native probes are distinct from real FL acceptance. Release remains blocked by the previously open DSP deadline gate and uncompleted owner acceptance. No automatic plugin installation or Harness changes.

## MAT-016 owner follow-up 2027-01-02
Check grain envelope, signed wave spacing, grain spacing, stereo motion, key mapping and transient modes, 0.25–4x duration, legacy state and region persistence. Compare decoded MP3 lengths at 1x and 3x within one MP3 frame of the expected difference. Verify cancelled export preserves an existing destination. Real FL acceptance includes Browser drop, Playlist drag of the completed MP3 and audition against the loaded patch.