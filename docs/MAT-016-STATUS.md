# MAT-016 — private 1.0 review candidate

## Optics and DSP follow-up from 4928b9f

Release x64, CTest 10/10, pluginval 5/10, 100 native load cycles and maximum embedded state restore passed. The native editor uses graduated sights, reticle buttons and a smaller translucent owner mark. Actual FL Studio, physical DPI and listening remain open.

The oversampler now exploits zero insertion and decimation, retaining the complete 33-tap impulse response and all nonlinear calls in order. A scalar convolution test checks both phases, wrap and reset. Fixed storage for modulation and grains reduces hot-path copying. Stereo double outputs matched byte-for-byte against the previous source over 2,500 blocks per workload in a separate MSVC /O2 comparison. No changes to the voice limit, grain cap, sample rate, workload or pass criteria.

| 225,000 blocks each, 48 kHz / 128 | p99 µs | p99.9 µs | max µs | misses | status |
| --- | ---: | ---: | ---: | ---: | --- |
| MVP | 342.2 | 547.4 | 3608.1 | 1 | FAIL |
| Full | 461.5 | 713.4 | 1862.9 | 0 | PASS |
| Mixed | 568.7 | 859.2 | 1160.0 | 0 | PASS |

All counted allocations and frees were zero. Processor IDs around MVP block 46547 changed from 4 to 5. The interval included 2.17 million thread cycles versus 0.86 million median. A diagnostic run restricted to CPU 6 still missed one deadline (2880 µs, 1.36 million cycles). One unrestricted AboveNormal run passed (762.8 µs max). These observations support scheduling interference but cannot identify a specific driver or prove that priority alone fixes it. Both experiments affected only the child benchmark. The normal-priority gate remains failed. The plugin leaves DAW scheduling to the host. A time-correlated scheduling and DPC trace is needed to attribute rare stalls.

## Prior evidence

### 2026-12-29 regression candidate

Based on 16ce66a. Independent source review and correction covered the sampler, modulation routing, input validation, native editor and tests. Release x64, CTest 10/10, pluginval strictness 5 and 10, and 100 native load/unload cycles passed. The private candidate uses the owner-supplied artwork. Public source builds retain a procedural header by default. The private artwork and binary are excluded from Git.

The editor opened at 1200×800. The native test host loaded a generated 440 Hz WAV through file drop, displayed MIDI 69 and captured all five views. Content scale requests were accepted, with the logical size unchanged. A separate 60-second 96 kHz stereo WAV produced a 46,081,068-byte host state. A second native instance restored it byte-for-byte with the source offline and rejected a corrupted copy without mutation. Physical DPI, keyboard-only use, a 30-minute FL Studio session, subjective listening and clean-machine acceptance remain open. Direct IAudioProcessor reports 24 samples while pluginval initially displays 0. Check FL PDC with an impulse.

Performance remains **FAIL**. Same 48 kHz, 128 frames, 16 voices, 256 grain cap and 225,000 measured blocks per profile. No counted allocations or frees. All missed deadlines count.

| Workload | p99 µs | p99.9 µs | max µs | misses |
| --- | ---: | ---: | ---: | ---: |
| MVP | 347.1 | 542.1 | 6380.9 | 1 |
| Full, shared LFO | 516.7 | 819.7 | 4567.9 | 1 |
| Full, velocity/Env 2/CC1/LFO | 912.8 | 1479.3 | 65382.8 | 78 |

The first two late blocks consumed 1.89× and 1.35× median thread cycles respectively. Their wall times are consistent with interruptions to execution. Identifying a specific scheduler, driver or hardware cause requires correlated tracing. Thread cycle counts do not measure uninterrupted wall time. Neither short measurements nor lower percentiles waive the zero-miss criterion.

## Historical checkpoint of 2026-12-27

2026-12-27. Base 048f553b808b0f191d8ddd5fcbdf8196ef103820, branch SHTORMI-VST. **Implementation candidate only, not a released or accepted product.** No Git commit/push or installation. Final Windows x64 VST3: 1314816 bytes, SHA256 723DC38464DD534CC7A892E48D12763D0E404266EE52ED474C62064DB84087B1. Evidence is in the local review packet; no VST3 binary is in Git.

## Implemented since MAT-008
- MAT-009: FLAC on Windows Media Foundation, WAV/AIFF/MP3 retained. 16/24-bit FLAC bit-exact decoded PCM, 60s bounded and 61s rejected, nonzero STREAMINFO PCM digest checked, corrupt/truncated regressions. Real 32-bit and other uncommon FLAC bit depths, decoder-less Windows N and broad compressed corpus not established.
- MAT-010: Owner-approved original phase-aligned dual-head OLA. Classic remains default; independent note duration and +12 synthetic pitch tested; no claim of perfect formants, artifacts-free transients or arbitrary polyphonic material. Stretch/Linear candidates are not linked.
- MAT-011: Poly/mono/legato, last-held-note fallback, glide, two ADSR, two LFO, CC1, velocity, four macros, eight bounded feed-forward routes. Stable parameter IDs and voice cap.
- MAT-012/013: CORROSION M/S drive/tone/mix and low/high crossover/drive, gain compensation, 0/2x/4x; DECAY rate/bits/jitter/dither/filter; RADIANCE, three-band PRESSURE, EXPANSION, sample-peak CEILING and meters. Original DSP; not an emulation of proprietary products. All new effects default disabled.
- MAT-014: nine movable post-voice modules (9! valid ranks) plus CEILING fixed last; voice filter stays per voice. Fade-through-dry reorder, fixed 24-sample dry/wet oversampling latency. v7 state supports v1-v6. Bounded UI gesture/batch/trim/root undo/redo; stale host edits and replaced assets invalidate the journal; no history retention of old audio. Randomize excludes master, asset, route assignment, order and enables.
- MAT-015: native 1200x800 editor from owner's 27 Dec monochrome three-panel reference; actual user-owned original SHTORMI logo (lossless PNG conversion of WebP, embedded image resource), original geometric/particle header, metallic knobs, main/FX A/FX B/MOD/CHAIN, no decorative central circle. CPU-side bounded meter/particle snapshot. No embedded reference raster or third-party fonts.
- MAT-016: private review bundle, reproducibility evidence and notices. No production release or actual latest-FL acceptance claimed.

## Verified controls / gates
| Gate | Result |
|---|---|
| MSVC x64 Release | PASS |
| CTest | PASS 10/10 |
| pluginval v1.0.4 strictness 5 and 10 | PASS, no loaded asset |
| Direct VST3 SDK probe | PASS: processor latency=24 after setup, 258 host params, view 1200x800, embedded PNG 99898 bytes |
| Native load/init/setup/terminate/unload | PASS 100 cycles, isolated test host |
| Source pitch | 50 labeled synthetic stable tones, 20 ambiguous; OLA +12 duration/accuracy also tested |
| Order test | all 362880 legal movable permutations, reorder while rendering, Ceiling remains last |
| Performance at 48k / 128, 16 voices, capped grains | FAIL long stress; see exact numbers below |
| Actual FL 20.6, latest build / UI screenshots, timed usability and clean machine | NOT RUN / BLOCKED for final acceptance |
| Independent review, owner release authorization | PENDING |

### Performance — not a green release gate
Standalone accelerated 600 audio seconds each (225,000 blocks), instrumented scalar/array/aligned owned new/delete counts zero; no change to voice/grain caps. MVP p99 **649.2 us**, p99.9 **1298.3 us**, max **22172.3 us**, **14 deadline misses** (86.05 s wall). Full worst-case (OLA, 16 voices, four basic and six advanced FX, 4x oversampling, eight global mod routes) p99 **909 us**, p99.9 **1661.8 us**, max **10606.9 us**, **9 misses** (124.69 s wall). Both return exit 8. This does not meet the no-deadline-miss gate. Full p99 additionally exceeds the provisional MVP target. Short final diagnostic had zero misses but cannot replace long evidence. OS contention vs DSP causation not established; rerun controlled timing and profile. ASan component not found; no install. No 30-minute real DAW performance evidence.

The direct processor API reports fixed 24 samples after setup; pluginval's displayed initial latency is 0. Real FL PDC must be verified; do not silently change wrapper offsets. Headless impulse tests use the documented latency. Screenshot capture of the test-owned offscreen editor was unavailable; view open and size are not visual parity, DPI, keyboard-focus or GPU fallback proof.

See the specification and local REVIEW-HANDOFF. Do not ship until mandatory host/quality gates or explicit owner-reviewed exceptions are resolved.
