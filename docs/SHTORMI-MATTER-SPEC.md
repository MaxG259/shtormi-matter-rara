# SHTORMI MATTER RARA v1.0 — SPEC
v0.2 | 2026-12-21 | Product scope approved; engineering validation pending. Supersedes v0.1. All acceptance tests NOT RUN.

## Product contract
Personal offline Windows x64 VST3 instrument for FL Studio; zero additional monetary budget; ZIP distribution to friends, no commercial service, activation, telemetry or network. One user sample per instance. Original visual design: dystopian industrial metal, restrained wear, monochrome technical typography, generative particle field inspired by BLAME! and TouchDesigner, no copied assets. Repo MaxG259/shtormi-matter-rara. No implementation authorized by this document.

## Release boundaries
Prototype: MIDI tone, host state and automation, build and scan. MVP: classic sampler, granular, mix, root detection, basic envelopes/filter, four FX, portable state, minimal usable UI. RARA 1.0: all requirements below. No Mac, cloud, multisample library, recording, arbitrary third-party FX hosting or commercial licensing service. Pitch Independent preserves duration approximately, not a promise of perfect formants or artifact-free arbitrary transposition.

## Requirements / acceptance matrix
| ID | Stage | Observable acceptance | Evidence |
|---|---|---|---|
| AC01 | Prototype | VST3 instrument scans, MIDI Piano Roll plays stereo test tone, silence idle, parameter automation and state roundtrip | actual FL, validator |
| AC02 | MVP | WAV/AIFF import picker and drag/drop, waveform, progress, trim; invalid file retains prior asset; latest request wins | decoder fixtures, race tests, FL |
| AC03 | MVP | root MIDI and cents estimated for stable mono tones; uncertain/manual status for ambiguous input; manual override persists | labeled corpus, UI |
| AC04 | MVP | Classic pitch ratio includes source/host rate; 16 voices, velocity, pitch bend, trim, loop crossfade, ADSR, bounded stealing, all notes off | render and MIDI tests |
| AC05 | MVP | Granular position, size, density, spray, pitch, speed, reverse, freeze, spread, random, shape; bounded grain pool, freeze holds scan not audio | seeded renders, stress/listening |
| AC06 | MVP | simultaneous A/B with equal-power mix, smooth endpoints, inactive engine policy, no invalid state on switch | renders, FL automation |
| AC07 | MVP | filter LP/HP/BP, tremolo, chorus, delay, reverb with bypass/mix, tempo sync for rhythmic FX, tails | impulse, frequency, BPM tests |
| AC08 | MVP | self-contained host state and .matter patch restore after source deletion, independent instances, corrupt state safe, stable parameter IDs | roundtrip, FL reopen/export |
| AC09 | MVP | minimal waveform UI, keyboard focus, resize, 100–200% DPI, editor closure does not affect audio | FL screenshots and manual scenarios |
| AC10 | 1.0 | MP3/FLAC plus WAV/AIFF, mono/stereo, up to 10 minutes (600 seconds) subject to explicit memory limits | codec fixtures and license audit |
| AC11 | 1.0 | Pitch Independent maintains one-shot duration within proposed 2% for supported ±12 semitones, pitch error ≤5 cents on stable tones; mix with granular | render, latency and listening |
| AC12 | 1.0 | mono/legato, glide, two ADSR, two LFO, velocity, mod wheel, four macros and bounded modulation matrix | routing and MIDI tests |
| AC13 | 1.0 | CORROSION independent M/S drive, tone, mix, bands, gain compensation, off/2x/4x oversampling; DECAY bit depth, rate, jitter, dither, filter | mono/stereo, alias, null, stress tests |
| AC14 | 1.0 | RADIANCE harmonic exciter, PRESSURE multiband dynamics, EXPANSION stereo width/mono bass, CEILING limiter; gain matching and meters | impulse, gain, crossover, peak tests, listening |
| AC15 | 1.0 | reorder ten processing modules with CEILING fixed last; bypass, smooth transitions, latency policy, undo/redo and bounded randomize | routing, automation, restore tests |
| AC16 | 1.0 | original industrial UI, audio-reactive particle field, scalable controls, no GPU dependency for audio | screenshots, editor stress, GPU fallback |
| AC17 | All | no owned callback allocations/free, locks or I/O; bounded voices/grains/queues, finite output, no stuck notes | instrumentation, review, sanitizer, timing |
| AC18 | 1.0 | clean Windows install via ZIP, FL scan/play/save/reopen/export, no network, licenses and asset rights, instructions | actual clean machine, manifest, owner acceptance |
| AC19 | 1.0 | first playable pitched sound median ≤30s; owner and optional friends complete sample→chord→texture→save | timed sessions; no invented research |

## Contracts and limits
Source rate 22.05–96kHz initially; host 44.1/48/96kHz. Mono/stereo; reject empty, corrupt, nonfinite or unsupported. Owner-approved 2026-12-30 limit 600 seconds. Decoded cap 480 MiB (600s stereo 96kHz float ≈439.5 MiB), source cap 1024 MiB (including 64-bit float WAV), state cap 512 MiB subject to FL acceptance; no silent truncation. If host cannot restore the maximum sample, escalate rather than silently reduce the approved duration. Decode off RT; immutable assets and deferred reclamation. Root confidence/manual override; A4=440, numeric MIDI authoritative (FL octave labels may differ). Classic ratio sourceRate/hostRate × 2^((note-root-fine/100+tune/100)/12). Granular 10–250ms, 1–80 grains/s, initial global cap 256; deterministic seeded randomness, cap policy and gain normalization. 16 voices max across paired engines, mono mode one voice. Parameter IDs immutable; file import not automatable; structural edits at safe boundaries; smooth continuous changes; no promise of sample-exact host automation without evidence. Tempo fallback 120 BPM. FX defaults safe, limiter last, latency reported to host and aligned for dry/wet. Undo/redo for user edits, not host automation; randomize bounded and excludes asset/volume by default.

## Quality gates
Reference hardware/FL version TBD. 48k/128 frames = 2.667ms; initial p99 ≤0.667ms, p99.9 ≤1.333ms for documented MVP workload, no deadline miss in 10min standalone run; full 1.0 workload benchmark separately before freezing limits. Test 64/128/256/512/1024 and variable blocks, 44.1/48/96kHz. Zero owned RT allocations/free, blocking locks or file I/O. 50 labeled mono samples goal ≥95% within 25 cents; synthetic stable tones ≤5 cents; 20 ambiguous samples goal ≥90% uncertain/manual; report false confidence. 30min real FL session, 100 load/unload cycles, pluginval strictness 5 minimum, aim 10 with explicit exceptions. Audio tests: bypass null, finite output, aliasing, loop seams, latency, tails, gain-matched listening. UI warm open <1s and typical import p95 <2s provisional. No claims of commercial-ready sound without listening. All targets provisional until measured; changes require owner decision. No paid dependencies, no unlicensed assets.
