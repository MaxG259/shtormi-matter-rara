# RARA — Roadmap / Harness planning
v0.2 | 2026-12-21 | planning only. All execution NOT RUN.

| Wave | Deliverable | Packets | Gate |
|---|---|---|---|
| W0 | environment, license and pinned framework | MAT-001 | owner approves zero-cost dependencies and paths |
| W1 | walking skeleton | MAT-002 | AC01 actual FL scan/play/state |
| W2 | asset/state and classic | MAT-003–005 | AC02–04,08 core restore |
| W3 | granular + mix | MAT-006 | AC05–06 |
| W4 | basic FX + minimal UI | MAT-007–008 | AC07–09,17 MVP verification |
| W5 | extended codecs, independent pitch, modulation | MAT-009–011 | AC10–12 |
| W6 | advanced FX and reorder | MAT-012–014 | AC13–15 |
| W7 | production art direction | MAT-015 | AC16 |
| W8 | final validation and ZIP | MAT-016 | AC17–19 and full coverage |

Planning estimate 18–32+ person-weeks for expanded 1.0, not calendar promise; re-estimate after W1 and independent pitch spike. Earlier 10–18 PW applied to smaller MVP. No paid services. No parallel work on shared voice/state/parameter contracts. FX and UI may proceed independently after contracts freeze; fixture UI is not host evidence.

## Harness integration
Use existing MaxG259/engineering-harness lifecycle Spec→Grill→Design→Planning→Implementation→Verification→Review→Finish→Retrospective. Current stage Planning draft; product Grill complete, technical spikes pending. Pin actual Harness commit locally, read AGENTS.md and applicable rules; no new runtime. Local project profile outside Git; proposed E:\Project ME CODE\shtormi-matter-rara, external artifacts on approved E: path; actual checkout, FL version, CPU/RAM, MSVC and permissions TBD. No commit/push/install/implementation until separately authorized. Native build, CTest, pluginval, sanitizer where supported, FL manual matrix, license audit; exact commands after framework pin. Evidence records revision/diff fingerprint, command, environment, fixture, status, artifacts. Reuse valid evidence; independent review significant changes; no completion with mandatory failures. Optional runtime/feedback loop only if approved, no automatic dispatch. Review budget proposed two corrective rounds then escalate. Retrospective records measured observations, no autonomous Harness edits.
