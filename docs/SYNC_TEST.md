# E03 — legacy pulse generator / ADC synchronization (sync branch)

## E03 v1 bench acceptance — 2026-12-16

Owner supplied complete GDB results and windows following the isolated test procedure. Version=1, done=1, fatal=0, index=12, every status=2. 170 pulses per mode (340 total), 680 GPIO command edges, expected counts match, no ISR overrun, scan-count failures, reported PA11 high, DMA failures or late halves. Bench conditions inferred from instructions, not independently confirmed. No external scope trace or analog stimulus reported. Exact source previously build-verified; hardware image revision inferred from version/layout.

| Frequency (Hz) | Width request (us) | ADC scans | Measured rate (Hz) | Max block cycles | Max process cycles | Trigger lead / DMA lag (max) | ADC-off width error vs requested (ticks) | ADC-on width error vs requested (ticks) | ADC-off period error vs programmed (ticks) | ADC-on period error vs programmed (ticks) | ADC-on clear/ambiguous edges | Retained windows clear/ambiguous |
|---:|---:|---:|---:|---:|---:|---|---|---|---|---|---|---|
| 1 | 1000 | 1011200 | 499999 | 16644 | 16200 | 258/1 | -11..+12 | +3..+9 | -23..0 | -6..0 | 6/0 | 6/0 |
| 200 | 10 | 168192 | 499998 | 17622 | 16857 | 261/1 | -11..+13 | -16..-2 | -23..+1 | -6..+1 | 100/28 | 7/1 |
| 200 | 2475 | 169472 | 499998 | 16724 | 16200 | 260/1 | -13..+11 | +1..+8 | -23..+1 | -6..+1 | 87/41 | 8/0 |
| 35.6 | 333 | 446208 | 499999 | 17462 | 16177 | 258/1 | -13..+11 | -18..+8 | -23..+1 | -6..0 | 42/22 | 5/3 |
| 5 | 65537 | 443392 | 499999 | 16707 | 16198 | 258/1 | -13..+10 | +1..+7 | -23..0 | -6..0 | 10/0 | 8/0 |
| 0.05 | 800000 | 10410752 | 499999 | 16565 | 15357 | 258/1 | -11..+11 | +3..+9 | -22..-22 | -6..-6 | 4/0 | 4/0 |

* 12,649,216 scans (37,947,648 individual conversions, 49,411 DMA halves) retained with no count errors. Rates 499998–499999 nominal Hz. Max total service 17622 of 76800 clock cycles (117.48 us of 512 us, 22.945%, 394.52 us unused in the worst recorded block); max stats+mirror processing 16857 cycles. This is worst observed service occupancy, not measured overall CPU usage or deadline under extra application work.
* Max ISR body 534 cycles ADC-off (3.56 us), 726 ADC-on (4.84 us), includes diagnostic metadata and window recording not present on baseline production firmware; difference not attributable solely to ADC bus contention. Max entry CNT 13/14 (37.5 MHz counter ticks). No overrun. Max period deviation from programmed ARR sum 23 cycles off vs 6 on, nominal 153.3/40 ns. Max width deviation from requested 13 cycles off vs 18 on (86.7/120 ns), consistent with retained empirical TICK_ADJ compensation. At 200 Hz/10 us, loaded timestamp width 1484–1498 ticks = 9.8933–9.9867 us; no adverse material timing effect observed, not an assertion of physical-pin/absolute-clock precision. DWT timestamps bracket GPIO command, not scope measurement. No live setting transitions or HMI interrupts yet.
* ADC-on 340 edge observations; 249 clear (73.24%), 91 conservatively ambiguous (26.76%); all recorded expected edges. 42 selected five-scan windows complete, zero lost, 38 clear/4 ambiguous. Independent postprocessing of each saved window: within each profile, (t_hi - (300*trigger_count + phase_hi)) modulo 2^32 is constant exactly across every stored edge, including the four flagged ambiguous windows; this corroborates trigger numbering, phase and DWT mapping through timer4 wrap and the 20 s profile. Does not remove GPIO write bracket (max 43 cycles, 0.287 us) or unknown ADC synchronizer/aperture latency; phase read span max 59 cycles (0.393 us). Ambiguous flag marks phase near rollover or span across trigger, not missing samples. All windows preserve surrounding scans for later classification. 42 windows × 5 × 3 = 630 retained codes; 629 zero, one bus code 1 (35.6 Hz edge 6; fourth scan), expected near zero, no transient accuracy inference.
* Existing pulse generator with E01C 500 kSPS/ch passes scoped E03 digital test. Prefer retaining original generator; alternate E02 hardware PWM remains optional if E04 load or later needs justify. E04 proposed representative combined processing/communications load, assess UART service and buffering, jitter/deadlines, edge-window processing, distinguish full-rate internal sampling vs decimated telemetry and existing protocol; maintain PA11 low/dummy route unless specifically announced/approved bench setup. Real transient/aperture characterization, live parameter updates and limits/protection remain open. No source change or merge from results; await next authorization.

---

## Scope and bench conditions
This is **standalone de-energized dummy-output firmware**, not operational main firmware. PA11/LAMP_EN is commanded low at early main startup, sampled low during the test, and held low on exit; firmware cannot guarantee reset/programming pin state. Only the PA8 status LED is pulsed, as a normal GPIO from TIM2 interrupt code. No ADC stimulus required. Independently isolate/discharge/verify HV safe and retain physical inhibition during programming and all test execution. No actual lamp pulse generation, HMI/supply communication or normal strobe application invoked.

Reference dev2 steady-state ISR logic and integer timing calculation were taken from Core/Src/strobe.c (blob a9bc7fb7da6833ff4daedf8af6d01d2672b4b616), including 37.5 MHz timer counter (PSC=3), nonpreloaded ARR, TICK_ADJ=15, original set/reset ordering, and existing 0.05–200 Hz / 10–800000 us limits plus integer duty clamp equation. No live parameter updates or force-update branch in this fixed-profile test. Initial timer overflow is generated by preloading CNT=ARR before start, not the application's forced UG ISR; instrumentation adds overhead at each GPIO command and after it, so these are comparable reference-generator experiments, not uninstrumented operational timing certification. PA8 replaces PA11. Production code in dev2 is unchanged.

## Acquisition and timing
* TIM3 PSC=0 ARR=299 sends update TRGO at nominal 500 kHz to ADC2 (RM0440 table 166), and to TIM4 via ITR2 (table 291). TIM4 external-clock mode 1 counts the same update triggers modulo 65536. ADC scan order PA4 bus, PA5 current, PA6 collector; 12-bit; 50 MHz ADC clock, sampling cycles 12.5/24.5/12.5, as in E01C. Approximate nominal scan duration 1.74 us before trigger/synchronization overhead. E03 tests the new trigger route, not assumed validated. DMA1 channel 2 circular, two halves of 256 scans, high priority; polling HT/TC and TE/OVR, no DMA IRQ. Check TIM4 trigger count against DMA position at each completed half: trigger lead from last copied frontier 256..512, incomplete scan lag 0 or 1. Fail on unexpected count/overrun/boundary.
* Full-rate optimized min/max/sum/square-sum per half; 64-bit total statistics (avoids long-run overflow), and software rolling 1024-scan mirror retained solely for the edge windows. Measure both processing and service cycles against 76800-cycle half-buffer deadline. Retain complete five-scan windows for first eight edges per loaded profile (or all if fewer). No thinning or UART transport.
* TIM2 ISR retains steady-state order from dev2, uses GPIO PA8. DWT timestamps bracket each GPIO write; period and high-width extrema are based on the timestamp just after that write, not external pin capture. Measure entry timer CNT and ISR cycles. TIM3 CNT before/after write and TIM4 count plus second TIM3 CNT observed after it. A clear bracket requires all three phase reads in one 300-tick interval, outside 12-tick rollover guards and write bracket <200 cycles; others marked ambiguous. Counts per edge/phase bins recorded for all edges. This is not yet a measured acquisition-aperture timestamp.
* Absolute trigger count extended from published DMA-copy frontier via 16-bit modulo count, with lead bound. For each selected edge, trigger_count N is the observed latest trigger count (first trigger numbered 1); base_scan=N-3, zero-based scan indexes base_scan..base_scan+4. Five raw scan triplets include preceding and following samples even when a rollover makes the observed count ambiguous. A clear bracket places the GPIO command between phase_lo and phase_hi of the reported trigger period; near-boundary events retain both candidates. Nominal sampling aperture end offsets relative to trigger, before fixed trigger synchronizer latency, are approximately 0.25 us bus, 0.99 us current, 1.49 us collector. Do not claim exact membership at aperture boundaries without measuring/calibrating trigger delay. Raw samples near zero are expected and not an analogue edge-response test.
* Profile pairs run first with ADC disabled, then continuous ADC acquisition and statistics. ADC-free run still uses the TIM3/TIM4 timing reference; loaded run includes >=20 ms warmup, then starts finite pulse train; retains two further DMA halves after final falling edge. Both use same ISR instrumentation, no normal app or comms. Compare high/period extrema relative to programmed legacy ticks (not merely requested width, because TICK_ADJ deliberately changes the programmed high time). A generous experimental comparison bound of 300 cycles (2 us) screens gross timing error; not a final product tolerance or claim of 2 us resolution. Scope measurement of PA8 is optional on isolated logic, not required for data collection. PA8 loop uses GPIO, unlike E02 hardware PWM.

## Profiles and run
Two cases per row (ADC off, ADC on), 12 results overall. Each profile starts promptly after warmup; clears dummy output on last fall. On any test error stop suite and hold PA8 and PA11 low. A full run takes roughly 50 seconds, allow **75 seconds** uninterrupted after reset.

| Profile (0-based) | Frequency Hz | Width us | Pulses per case |
|---:|---:|---:|---:|
| 0 | 1 | 1000 | 3 |
| 1 | 200 | 10 | 64 |
| 2 | 200 | 2475 | 64 |
| 3 | 35.6 | 333 | 32 |
| 4 | 5 | 65537 | 5 |
| 5 | 0.05 | 800000 | 2 |

Checkout sync, then compile/flash only after CI target pass. No HMI reflash. Run continuously, do not halt, live-watch or single-step. After 75 s halt and send:
```gdb
p sync_version
p sync_done
p sync_fatal
p sync_index
set print elements 0
p sync_results
p sync_windows
```
Expected version 1, done 1, fatal 0, index 12. status=2 and rises=falls=pulses for all 12. Odd-index cases ADC on: measured_hz close to 500000, max_block_cycles below 76800, count/lag consistent, windows_complete=window_count, windows_lost=0; even entries ADC off have zero ADC scans/windows. sync_windows contains only ADC-on observations, first eight edges/profile, unused slots zero. If done=0 reset and repeat without pauses. If failure, send array even if partially filled. No reflash of any lamp-driving firmware until separate review.

Status: 0 pending, 1 running, 2 pass, 3 invalid plan, 4 initialization/stop failure, 5 ADC overflow, 6 DMA error, 7 late/overwritten half, 8 timeout, 9 trigger-count/DMA mismatch, 10 edge timing/count/ISR error, 11 window loss, 12 PA11 sampled high, 13 rate mismatch. UINT32_MAX in min fields means no measurement. Timing units nominal 150 MHz core ticks unless marked CNT (37.5 MHz timer ticks), Hz, or us. ADC statistics cover warmup/pulse/tail, not isolated pulse energy. The measured_hz uses DWT interval between first/last completed half observations. Edge windows do not prove analogue settling or exact aperture delay. No measured energy/power, no real load, no live reconfiguration, no actual lamp drive; E04 operational load and E05 limits remain separate.
