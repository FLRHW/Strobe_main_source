# E05A — typed telemetry and bounded full-rate capture (tele branch)

## E05A hardware acceptance — 2026-12-16

Owner returned complete GDB attachment Pasted text(6).txt. Version=3, done=1, fatal=0, index=5, all five status=2. Same isolated test scope; PA11 commanded low, PA8 dummy, UART GPIO analog and software-fed RX, no stimulus inferred from procedure (not independently confirmed). Exact tested source/workflow f81b358a2a57569f7dea8d555acaeedba2ef73ed.

| ID | Scans | Measured scans/s | Max block cycles | Deadline % | Slack us | Max stats/mirror cycles | Max load cycles | Max comm cycles |
|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 0 | 1008384 | 499999 | 26840 | 34.95 | 333.07 | 14797 | 13676 | 25638 |
| 1 | 1008384 | 500000 | 46710 | 60.82 | 200.60 | 14797 | 33546 | 25621 |
| 2 | 1509632 | 499999 | 47408 | 61.73 | 195.95 | 14178 | 34340 | 25622 |
| 3 | 1509632 | 499999 | 47240 | 61.51 | 197.07 | 14177 | 34076 | 25621 |
| 4 | 2411008 | 499994 | 35277 | 45.93 | 276.82 | 13242 | 22113 | 25621 |

7,447,040 three-channel scans (22,341,120 conversions), no late/ADC/DMA/count/ISR/edge-queue errors, maximum trigger lead 313, DMA lag 1. Worst block 47,408/76,800 cycles (316.05 us, 61.73%) vs E04B 30,810/76,800 (40.12%); profiles/work differ (typed packets, decode+validate check, 128-scan capture), not a direct optimization regression. Headroom 195.95 us; separate comm max 25,638 cycles not additive as a measured coincident workload or guaranteed bound.

| ID | Period min–max ticks | Width min–max ticks | ISR max ticks | Clear / ambiguous edges | Interior samples/pulse | Windows complete |
|---:|---:|---:|---:|---:|---:|---:|
| 0 | 750002–750011 | 1490–1516 | 840 | 531 / 269 | 1–3 | 8 |
| 1 | 750003–750013 | 1489–1515 | 847 | 516 / 284 | 1–3 | 8 |
| 2 | 750000–750016 | 371248–371264 | 874 | 783 / 417 | 1234–1235 | 8 |
| 3 | 750000–750016 | 371248–371264 | 874 | 785 / 415 | 1234–1235 | 8 |
| 4 | 300000002–300000008 | 120000002–120000010 | 874 | 6 / 0 | 399997 | 6 |

All 2003/2003 pulses counted (4006 edges), 2621 clear / 1385 ambiguous, zero empty pulse records. All 38 original five-scan edge diagnostics complete, no windows lost. Maximum absolute measured requested width error 16 cycles (106.7 ns), period error relative programmed 8 cycles (53.3 ns), max ISR 874 cycles (5.83 us). These are command timing relative to MCU clock, not scope measurements. Minimum interior coverage 1 scan for shortest 10 us pulse vs 2 in E04B: conservative guard and relative phase mean the short-pulse peak can substantially miss the true analog peak, no calibrated measurement/protection validation. Retained sample values near zero. Snapshot anchors 10295 and 10300, separation five trigger intervals (nominal 10 us), consistent but not exact edge/aperture measurement.

| ID | Capture pairs | Edges | Captured scan triplets | Capture frames | Generated wave scans | Dropped wave scans | Retained wave scans/s* | Active TX utilisation |
|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 88.08% |
| 1 | 4 | 8 | 1024 | 72 | 20163 | 0 | 9996.60 | 89.70% |
| 2 | 6 | 12 | 1536 | 108 | 30188 | 0 | 9998.08 | 89.69% |
| 3 | 6 | 12 | 1536 | 108 | 60376 | 27112 | 11016.47 | 97.04% |
| 4 | 3 | 6 | 768 | 54 | 48216 | 0 | 9998.56 | 78.77% |

*Includes final drain, denominator acquisition elapsed. Active TX utilisation uses completed active bytes only / acquisition time / (baud/10). All 19/19 capture pairs, 38 edge captures, 4864 scan triplets (overlapping windows possible), 342 capture frames complete/sent internally; no skipped, bad, or lost capture. Capture queue peak 8 in enabled profiles (paced/full not loss); high queue peak 3; feasible wave peak 4. All offered=queued+dropped and sent=queued, zero TX/RX parser/gaps/schedule/packet errors, TX IRQ completion counts 178/1511/2260/2452/3173 equal transmitted frames. All 2003 pulse records generated and no pulse/legacy loss. Profile 3 exclusively intentional waveform drops 1695 frames / 27112 scans (44.91%), ~11016 scans/s retained; profiles 0/1/2/4 all zero drops. Long-pulse drain 83.1 ms due to capture pacing; under 0.5s bound. New typed packet self-decode verifies actual encoded buffers but no remote UART receive or real analog energy/power.

**Decision:** scoped E05A acceptance. Proceed (pending owner authorization) to E05B physical Main-to-HMI link on matched experimental branches, first deenergized with PA11 commanded low/no supply command/normal application; test actual RX DMA (prefer bounded circular/ring stream vs per-byte DMA re-arm at 1 Mbaud), frame decode and capture reassembly, sequence/gap handling and no losses on feasible profiles at 115200 and 1 Mbaud. Deliberate bandwidth-overload profile should drop only continuous waveform at source; physical errors distinguished from source drops. Check pin mux, receiver throughput, HMI buffer/CPU/flash limits separately before production UI/USB forwarding; actual voltage/current calibration, pulse accuracy and protective/live setting behavior remain unvalidated. No source changes/merge or production changes made at this acceptance.

---

## Experiment boundary

New experimental branch `tele` from accepted E04B `load` 341c9298322f3f3391489b10aeafebcdc522f652. No changes to load/dev2/adc/tim/sync, production HMI, GUI, physical link or production settings/control. Exact build revision f81b358a2a57569f7dea8d555acaeedba2ef73ed; main source 24ef112455a57e5cd834f890cb3a98fa56394c63. **PA11/LAMP_EN commanded low and checked throughout run; PA8 status LED only is pulsed.** Independently isolate/discharge/verify HV and retain independent hardware inhibition; no HV/current stimulus and no new wiring. Reset/programming pin state not guaranteed. USART1 TX uses peripheral/DMA/TC but PB6/PB7 GPIO remain analog, PA2/PA3 analog; no electrical data transmitted to HMI/supply. Software-fed RX as E04B, no control dispatch. No real analog transient, receiver or hardware-protection validation.

Retain original TIM2 ISR, ADC configuration, 500,000 complete three-rank scans/s, TIM3 trigger and TIM4 trigger counter, E04B delayed block classification, full-rate statistics/mirror and five-scan edge diagnostics. Separate higher-resolution capture buffers and paced UART scheduling added. Existing STATUS/TELEMETRY and DIAG packet shapes and rates unchanged (20 Hz/1 Hz), validity bits clear. No calibrated pulse energy/power or protection calculation here. Experimental types enabled only in test main by SW_E05_TYPES; default codec still rejects these new types. Production pairing and final protocol freeze later.

## Candidate protocol contract

Common envelope identical to existing: 12-byte header (type u8, payload length u8, sequence u16, uptime ms u32, boot/session token u32), little endian payload, CRC16 CCITT-FALSE, COBS and zero delimiter. Wire lengths include framing and delimiter; max size 126 B under this experiment. Session/test run and 32-bit scan indices identify samples; the 32-bit scan index at 500 kHz wraps in ~2.386 hours, future production receiver must unwrap per session, maintain configuration/timing epoch and detect dropped frame/sample gaps. Capture IDs and pulse IDs are session/profile-local here; production must keep monotonic IDs within boot session. No on-wire negotiation or production change yet.

All scan triplets are u16 BUS, I, COL in ADC2 rank order, raw 0–4095, not simultaneously acquired; channel conversion skew remains. Scan index spacing is 2 us nominal; only sampled points, not filtered waveform or actual aperture time.

| Type | Payload size | Wire size | Content |
|---|---:|---:|---|
| 0x36 | 110 | 126 | Existing ordinary telemetry |
| 0x33 | 40 | 56 | Existing diagnostics |
| 0x37 | 100 | 116 | Up to three pulse records, partial frame zero padded |
| 0x38 | 104 | 120 | Up to 16 continuous waveform scans, zero padded |
| 0x39 | 110 | 126 | Up to 15 capture scans per chunk, zero padded |

### 0x37 pulse summary payload

Header offset 0: count u8 (1–3); offsets 1–3 reserved zero. Three 32-byte records from offset 4; unused records zero. Records describe conservative interior scan spans, no conversion at uncertain edge samples.

| Record offset | Type | Field |
|---:|---|---|
| 0 | u32 | pulse ID (1-based) |
| 4 | u32 | first interior scan index |
| 8 | u32 | interior scan count |
| 12 | u16 | raw peak current code |
| 14 | u16 | raw first bus code |
| 16 | u16 | raw last bus code |
| 18 | u16 | raw minimum bus code |
| 20 | u16 | raw peak collector code |
| 22 | u16 | flags bit 0 interior sample present (1), other bits reserved zero |
| 24 | u64 | raw sum I_code × COL_code over interior scans |

The u64 product is a test diagnostic, **not lamp energy**. Actual energy depends on appropriate calibrated lamp voltage difference, current, sample spacing, offset and boundary calibration. It may be replaced or supplemented by verified calibrated quantities before contract freeze. Raw first/last interior bus codes are not validated pre/post-pulse residual voltage. Partial batch flush after 40 ms so a low pulse rate doesn't postpone all measurements until three pulses arrive.

### 0x38 continuous waveform payload

Offset 0 start scan index u32; 4 stride in scans u16 (nonzero); 6 count u8 (1–16); 7 reserved zero; 8 + 6k triplets, zero pad. Time index = start + k×stride (2 us times stride). Point selection, not anti-alias filtering. 10,000 scans/s = 50-scan stride = 100 us; cannot resolve 10 us lamp pulses. Optional slow stream batching flush 40 ms. Low priority drop-new with explicit gaps; no dropped ordinary/per-pulse records in acceptance test.

### 0x39 full-rate capture chunk payload

| Offset | Type | Field |
|---:|---|---|
| 0 | u32 | capture ID (one edge window) |
| 4 | u32 | associated pulse ID |
| 8 | u32 | anchor = TIM4 observed extended trigger count at GPIO command bracket |
| 12 | u16 | chunk offset from first sample in window |
| 14 | u8 | sample count (1–15, exactly min(15,128-offset)) |
| 15 | u8 | edge kind, 1 rise / 0 fall |
| 16 | u16 | pre count = 32 |
| 18 | u16 | total count = 128 |
| 20 | u16 triplets | raw data, 15 slots, unused zero |

Window comprises contiguous scan indices anchor−32 through anchor+95 inclusive, 128 scans at nominal 500 kscans/s (256 us of sampled interval). The anchor is observed trigger count, not precise edge phase or ADC aperture. Timing relative to actual GPIO command is uncertain at rank/aperture scale; the old five-scan diagnostics still expose phase information for selected edges. Rise/fall windows may overlap for short pulses; long pulse interior is NOT stored in triggered mode, only two edge windows. IDs, pulse IDs/anchor/offset and exact chunk count enable reassembly and detection of missing chunks. Nine 126-byte frames per edge window, 18 per pair. A selected rise reserves two slots; copy from completed safe mirror window after one-half delay, no waiting in ISR. Falling edge copy into reserved slot. Validate capture bounds and counts; no partial capture on admission. Capture queue bounded to eight frames; paced at most one capture frame start per 10 ms, ordinary/pulse priority above ready capture, ready capture priority above ordinary waveform; no unbounded blocking. If both slots unavailable, skip selected pair and count; acceptance requires none skipped, including overload (system already constrained to selected finite test burst). Reasonable sustained capture budget at 2 selected pulses/s = 4536 B/s; only waveform intentional-drop profile may lose frames. Each new offered frame encoded, decoded and validated on target before enqueuing; self-loop check is deliberately additional test load and not an actual receiver acknowledgment. No higher-speed link proof.

## Profiles (ADC on, pulse stream on)

Legacy 2576 B/s nominal. At 200 Hz three pulse records per 116 B frame = 7733 B/s. 10k continuous stream = 75000 B/s. 2 capture pairs/s = 4536 B/s. UART 8N1 raw byte rate baud/10. Partial batches/start/end vary slightly.

| ID | Frequency | Width us | Pulses | Baud | Wave scans/s | Capture selection max/s | Expected pairs | Offered B/s nominal |
|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 0 | 200 Hz | 10 | 400 | 115200 | 0 | 0 | 0 | 10309 |
| 1 | 200 Hz | 10 | 400 | 1000000 | 10000 | 2 | 4 | 89845 |
| 2 | 200 Hz | 2475 | 600 | 1000000 | 10000 | 2 | 6 | 89845 |
| 3 | 200 Hz | 2475 | 600 | 1000000 | 20000 | 2 | 6 | 164845 deliberate overload |
| 4 | 0.5 Hz | 800000 | 3 | 1000000 | 10000 | 2 (pulse frequency limits) | 3 | 78768 |

115200 profile deliberately sends pulse summaries only, no continuous waveform. 1M profiles test only internal peripheral. No need for physical link, HMI flash, lamp voltage or current stimulus in E05A. Prior E04B is retained for direct performance comparison; E05A profiles and workloads differ (explicitly includes the self-decode checks, capture and larger pulse records).

## Offline verification

Native tests: existing regressions plus E04B CRC exhaustive equivalence and actual-work-loop synthetic replay (capture hook stubbed; additionally checks per-pulse first index and raw-product delta), E05 frame layouts/golden field offsets and CRC corruption checks, mirror wrap and invalid bounds, capture chunk reassembly and invalid metadata. CI https://github.com/FLRHW/Strobe_main_source/actions/runs/49912054464 job 153827634467 PASS, pinned ARM GCC 14.3.1 -O0/no LTO local optimized routines, zero compiler/linker warnings. Flash 24516/65536 B; static SRAM 25444/32768 B (7324 B remaining before runtime stack, not measured peak stack). Scope intentionally finite.

## Procedure

Checkout `tele` in Main source, build normally in CubeIDE Debug; E04B branch `load` retained unchanged. Same isolated nonenergized bench setup. Run uninterrupted for 30 seconds after reset, halt and return:

```gdb
p load_test_version
p load_test_done
p load_test_fatal
p load_test_index
set print elements 0
p load_test_results
p load_work_results
p tele_example_anchor
```

Expected version=3, done=1, fatal=0, index=5, all status=2. Work arrays offered/queued/dropped/sent have 4 entries [ordinary legacy, pulse, continuous waveform, capture]. Each profile all pulses counted, pulse_records==pulses, no empty; all window diagnostics complete. capture_pairs expected 0,4,6,6,3, capture_edges twice pairs, capture_samples 128×edges, capture_chunks 9×edges, sent[3]==capture_chunks. Packet_bad, capture_bad, capture_skipped, dropped[0/1/3], TX/RX/queue errors and schedule_missed zero; intentional profile 3 only waveform drops. Existing E04 status codes retained, 17 capture scheduling/bounds/count errors. No hardware pass until GDB results returned; timing headroom compare to E04B and assess impact of new load. Optional `p tele_example` shows the first selected pair on profile 1 (not all captures; 2×128×3 raw codes). Test-only debug snapshot not a production buffer. E05B physical UART/HMI test and E05C dynamic analog/calibration remain pending, including actual limits and live timing updates.
