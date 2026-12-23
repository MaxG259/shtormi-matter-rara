# MAT-008 — functional MVP candidate

2026-12-23. This checkpoint includes MAT-003 through MAT-008 plus the owner-approved early MP3 support. It is not a release or independent review result. The public design work is separate from the temporary functional editor.

## Available
- Bounded WAV/AIFF/MP3 import, one immutable sample per instance, waveform and trim, background decoding, latest-request-wins and preservation after invalid import.
- Root note detection with uncertain/manual status and persistent override. Classic sampler, velocity, pitch bend, ADSR and loop crossfade. Maximum 16 voices; granular synthesis capped at 256 shared grains, A/B equal-power mix.
- Per-voice LP/HP/BP filter and fixed tremolo, chorus, delay, reverb chain. Independent enable and mix, BPM-rate sync for tremolo/delay. No tempo supplied means 120 BPM. Delay is capped at eight seconds, effect tail capped at 30 seconds; host reports a conservative 33-second tail including release. Full tone-quality/latency/performance review pending.
- Embedded versioned host state and atomic portable `.matter` patches. Version 4 preserves FX params and manual root; v1/v2/v3 migrations tested. Native editor has Sampler/FX pages, trim buttons, scale control and keyboard navigation. Production visual design is not implemented.
- MP3 uses the OS-provided Windows Media Foundation codec, not a separately shipped decoder; Windows editions without Media Foundation are unverified. FLAC remains planned. No additional third-party dependency introduced.

## Automated evidence
| Gate | Result |
| --- | --- |
| Windows x64 Release | PASS |
| CTest | PASS 6/6 (core, asset, pitch, sampler, FX/patch, native MP3) |
| pluginval | strictness 5 PASS (native editor/automation/state/processing, no loaded asset) |
| Git diff --check | PASS |
| 60s / 96 kHz stereo .matter | Actual file write, read, samples, trim and manual root roundtrip PASS in headless tests |
| Pitch corpus | 50 labeled synthetic tones, worst 3.174 cents; 20/20 synthetic ambiguous cases rejected as uncertain |
| Short stress | 300 blocks x 128 / 48 kHz at max density with FX bypass: p99 337 us, max 409.6 us (one diagnostic run; prior timings varied) |

Tests also exercise malformed input, source deletion, delayed imports, immutable descriptor and deferred reclamation, MIDI offset/steal/panic, deterministic grains, freeze and reverse, dry null, filter frequency response, tempo, delay timing/feedback, chorus/reverb and bounded tails. Full rack stress confirmed bounded finite output and no instrumented scalar owned new/free for the tested scenarios. The diagnostic timings do not establish the ten-minute performance target.

Built candidate binary SHA256: `55e2581d47458bb6fd7edfa5d9734e4821b866d471f613362767c7cfac5a0e90` (1,120,768 bytes). Binary is not included in the repository. Toolchain and dependency revisions are documented in [MAT-002 status](MAT-002-STATUS.md).

## Open gates
MAT-002 basic host scan/MIDI/automation/reopen was owner-confirmed in FL Studio 20.6. Combined MAT-008 actual FL acceptance remains pending: load audio, play and compare Classic/Granular, mix and effects, verify multiple instances and automation, test focus/resize/100–200% DPI, save/reopen FLP and `.matter` with 60-second audio after renaming its original source. Check 30-minute real host session, ten-minute documented workload, sound quality and independent review. No blanket AC01–19 PASS is claimed.

Next packets include FLAC, independent pitch, advanced modulation and effects, state/reorder work and production UI. See the [SPEC](SHTORMI-MATTER-SPEC.md) and [TASK-PACKETS](TASK-PACKETS.md). Windows MF references: [native supported media formats](https://learn.microsoft.com/en-us/windows/win32/medfound/supported-media-formats-in-media-foundation), [source reader](https://learn.microsoft.com/en-us/windows/win32/medfound/processing-media-data-with-the-source-reader).
