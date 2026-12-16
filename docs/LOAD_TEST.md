# E04 — representative combined acquisition, pulse and UART workload (load branch)

## E04B v2 hardware acceptance — 2026-12-16

Owner returned full GDB results (Pasted text(5).txt), version 2, done=1, fatal=0, index=5 and status=2 on all profiles. E04B exact tested source/workflow 90a75383d1523623548aa2fd73e01533d0a9c94f, same E04 scope. PA11 commanded low, PA8 dummy output only, UART pins unmuxed, bench deenergized configuration inferred from procedure, not independently confirmed.

| Profile | E04 block max cycles | E04B block max cycles | E04B deadline % | E04B slack us | E04B stats/mirror cycles | E04B load cycles | E04B comm cycles |
|---:|---:|---:|---:|---:|---:|---:|---:|
| 0 | 32876 | 15040 | 19.58 | 411.73 | 14727 | 1025 | 25474 |
| 1 | 67394 | 27828 | 36.23 | 326.48 | 13884 | 14942 | 25572 |
| 2 | 69712 | 30212 | 39.34 | 310.59 | 13884 | 17468 | 25464 |
| 3 | 70728 | 30810 | 40.12 | 306.60 | 14109 | 17909 | 25472 |
| 4 | 54866 | 25311 | 32.96 | 343.26 | 13171 | 12386 | 25472 |

All nominal rates 499999–500000 scans/s, 7948288 scans (23844864 conversions), no acquisition error flags, max DMA lag 1, max trigger lead 305 vs v1 343. No predicted/observed deadline failures. Worst block cycle reduction 56.44%, 471.52us → 205.40us, 40.48us → 306.60us remaining; complete pass well below 60–70% goal. Separate max workload reduced 54891 → 17909 cycles (67.37%), comm 47726 → 25572 (46.42%), stats/mirror 17318 → 14727 (14.96%). Service duration is not average CPU load or a guaranteed worst-case bound; separate comm maximum not additive as a measured coincident maximum.

| ID | Scans | Period min–max ticks | Width min–max ticks | ISR max ticks | Phase clear / ambiguous | Interior samples/pulse | Windows complete |
|---:|---:|---:|---:|---:|---:|---:|---:|
| 0 | 1008384 | 750002–750012 | 1498–1521 | 840 | 537 / 263 | 2–3 | 8 |
| 1 | 1509632 | 750003–750012 | 371260–371269 | 863 | 798 / 402 | 1234–1235 | 8 |
| 2 | 1509632 | 750001–750016 | 371257–371271 | 847 | 794 / 406 | 1234–1235 | 8 |
| 3 | 1509632 | 750002–750012 | 371259–371269 | 849 | 805 / 395 | 1234–1235 | 8 |
| 4 | 2411008 | 300000002–300000009 | 120000011–120000018 | 843 | 0 / 6 | 399997 | 6 |

2203/2203 pulses counted, 4406 edges, 38 windows completed / 0 lost. Zero empty pulses, ISR overrun, scan count bad, edge order/queue overflow. Max ISR 863 ticks (~5.75us), same as E04; max absolute requested width error 21 ticks (140ns), not vs corrected ARR. Max period error vs programmed 8 ticks (~53.3ns). 2934 clear phase and 1472 ambiguous; last profile 6/6 ambiguous vs 0/6 in E04 due differing relative phases observed, not a count error; interior sample count identical. Raw readings near zero; no dynamic pulse or actual aperture/physical edge validation.

| ID | UART baud | Requested waveform scans/s | Generated / dropped | Retained scans/s incl drain | Active TX utilisation | Wave queue peak | RX frames |
|---:|---:|---:|---:|---:|---:|---:|---:|
| 0 | 115200 | 0 | 0 / 0 | 0 | 22.96% | 0 | 24 |
| 1 | 115200 | 500 | 1510 / 0 | 500.11 | 92.29% | 1 | 35 |
| 2 | 1000000 | 10000 | 30188 / 0 | 9998.10 | 85.41% | 2 | 306 |
| 3 | 1000000 | 20000 | 60376 / 25096 | 11684.50 | 98.43% | 8 | 306 |
| 4 | 1000000 | 10000 | 48216 / 0 | 9998.91 | 81.30% | 2 | 488 |

All offered=queued+dropped and sent=queued; high queue peak 2, zero ordinary or pulse frame losses, all 1803 enabled pulse records sent internally. TX IRQ counts 44/260/2052/2370/3117 equal sent totals. Zero TX, injected RX parser/gap/schedule errors. Profile 3 intentionally overloaded: 1569 waveform frames and 25096 waveform scans dropped (41.57% vs v1 42.42%), retained ~11685/s vs v1 ~11513/s. Utilisation from tx_bytes_active/elapsed and nominal baud/10; retained sample rate includes drained queued frames. Physical UART/HMI receiver and RX DMA not tested.

**Decision:** accept E04B scoped hardware feasibility, retain original validated pulse-generation logic and 500k ADC baseline, no further micro-optimization needed currently. Recommend moving towards E05: design production telemetry grouping (per-pulse metrics, slow state/status, decimated continuous three-channel waveform and optional full-rate triggered capture), stage real-link testing separately from dynamic analog validation and live parameter/limit enforcement. Continuous 10k scans/s means 100us spacing and cannot resolve a 10us pulse; triggered capture needs a bounded window/rate and explicit timing metadata. Actual calibrated in-pulse measurement, peak accuracy, timing aperture, divider replacement/calibration and hardware protections still open. No firmware changes, no merge or change to dev2/adc/tim/sync/HMI/GUI; await owner authorization.

---

## E04B v2 processing optimization — 2026-12-16

Owner authorised E04B after E04 v1 scoped bench acceptance. Experimental `load` branch only; E04 v1 baseline retained at 85bda0dcf1bbdbba2bb96b6b0fe514189a3276ac. Tested E04B revision 90a75383d1523623548aa2fd73e01533d0a9c94f, main.c commit 544d23e128699138d0f16100d6a8c0312589b582. All five profiles, sample rate/ADC/TIM2/TIM3/TIM4 configuration, pulse generation ISR and edge metadata, guard boundaries, mirror retention, window capture, synthetic RX schedule, UART baud/framing/envelope, priority queues, overload policy, and GDB result layouts retained. PA11 commanded low, PA8 dummy, UART pins analog and no external serial traffic. No normal application or control dispatch. Same isolated/discharged nonenergized bench setup; no stimulus. Reset/programming pin state and hardware protections are not verified.

Changes: partition the delayed half into consecutive edge-bounded spans, accumulate pulse metrics only for active spans, select waveform indices directly (no check at every scan), and accumulate current and current×collector into uint32_t per span, widen to uint64_t once per span (256 × 4095² fits uint32_t). Preserve sample order, first/last/min/peak fields and packet offer order across boundaries; timestamps and overload loss counts may differ with CPU timing. Copy full-rate statistics/mirror via an aligned contiguous half pointer rather than a mask on every scan; skip completed window work; locally optimize flush/window/schedule helpers. Optional algebraic CRC-CCITT-FALSE byte step removes eight bit iterations; enabled ONLY in experimental main.c by SW_E04_FAST_CRC, default codec path unchanged; identical polynomial, initial value, bytes, wire format. No deliberate removal of full-rate scan statistics or mirror (needed for delayed association and windows). No moving of UART work into timing ISR, and no timer calculation changes.

Offline PASS: native E04B exhaustive 16,777,216 CRC state/byte comparisons against bitwise reference; both default and fast shared wire regression (golden frame, corruption, parser/sequence, fuzz); full-scale and multi-span arithmetic including 64-bit totals; native replay extracts actual work_block and compares E04 original per-scan loop on 185 cases (five wave steps × 37 edge offsets), across blocks/mirror wrap/queue rollover, checking waveform indices/values and record order, pulse fields and raw sums. Other existing native regressions pass. CI pinned GNU ARM 14.3.1 -O0/no LTO (selected local routines O2), compile/link PASS zero compiler/linker warnings, FLASH 22128/65536 B vs E04 22156, static SRAM 20884/32768 B unchanged (not peak stack). CI https://github.com/FLRHW/Strobe_main_source/actions/runs/49909477980 job 153818440034.

**Hardware pending:** version=2, same 30-second uninterrupted test and result symbols. E04 v1 worst max_block_cycles 70728/76800 (92.09% deadline); v1 feasible 1M baud/10k waveform 69712/76800 (90.77%). E04B goal 60–70% or better, i.e. 46080–53760 cycles, not a hard pass threshold. Compare max_block_cycles, max_process_cycles, max_load_cycles, separately timed max_comm_cycles, all 5 profiles, actual pulse counts/width/period, window completion, sample coverage and UART counts. No cap or protocol change, no merge. E05 actual analogue transients, physical link and production integration remain pending.

---

## E04 v1 bench acceptance — 2026-12-16

Owner supplied two runs; the second, complete GDB attachment (Pasted text(4).txt), includes both load_test_results and load_work_results. Results below use that same run throughout. Version 1, done=1, fatal=0, index=5, all five status=2. First run's acquisition/timing data also all pass. Bench isolation and no stimulus inferred from the procedure, not separately confirmed; PA11 was commanded low, dummy PA8 only, UART pins analog. No actual receiver or external pulse-edge/aperture verification.

| Profile | Scans | Block max cycles | Block max us / budget % | Slack us | Stats/mirror max cycles | Load max cycles | Comm max cycles | Interior samples/pulse min–max |
|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 0 | 1008384 | 32876 | 219.17 / 42.81 | 292.83 | 17318 | 16812 | 47300 | 2–3 |
| 1 | 1509632 | 67394 | 449.29 / 87.75 | 62.71 | 16482 | 51561 | 47654 | 1234–1235 |
| 2 | 1509632 | 69712 | 464.75 / 90.77 | 47.25 | 16699 | 53877 | 47301 | 1234–1235 |
| 3 | 1509888 | 70728 | 471.52 / 92.09 | 40.48 | 16673 | 54891 | 47726 | 1234–1235 |
| 4 | 2411008 | 54866 | 365.77 / 71.44 | 146.23 | 16346 | 38859 | 47301 | 399997 |

All measured rates 500000 scans/s, 7948544 scans (23845632 conversions). 2203/2203 pulses measured, 0 empty, 4406 commanded edges, zero reported ISR overruns, scan count errors, edge queue overflows/order errors, and all 38 selected windows complete, 0 lost. Peak edge queue length 2; min/maximum widths vs requested clock-equivalent targets: 1503–1525 vs 1500 ticks (10 us), 371260–371271 vs 371250 ticks (2475 us), 120000012–120000017 vs 120000000 (800000 us). Maximum absolute error vs requested width 25 ticks (0.1667 us), not vs corrected programmed ARR. Periods 750001–750015 ticks vs programmed 750008 at 200 Hz, 300000003–300000008 vs 300000008 at 0.5 Hz. Max ISR body 863 ticks (5.75 us). 2926/4406 edges clear phase and 1480 flagged ambiguous; conservative interior sample counts intentionally omit edge-adjacent conversions. All sums/peaks raw uncalibrated, near-zero data; no dynamic analogue validation or calibrated energy/power claim.

| Profile | Baud | Requested scans/s | Wave generated / dropped | Retained scans/s* | Active TX bytes/s | Active line utilisation | Wave queue peak | RX frames | TX drain ms |
|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 0 | 115200 | 0 | 0 / 0 | 0 | 2644.59 | 22.96% | 0 | 24 | 0.001 |
| 1 | 115200 | 500 | 1510 / 0 | 500.09 | 10631.73 | 92.29% | 1 | 35 | 29.551 |
| 2 | 1000000 | 10000 | 30188 / 0 | 9997.83 | 85410.79 | 85.41% | 3 | 306 | 2.989 |
| 3 | 1000000 | 20000 | 60386 / 25618 | 11512.66 | 97036.40 | 97.04% | 8 | 306 | 11.977 |
| 4 | 1000000 | 10000 | 48216 / 0 | 9998.74 | 81293.48 | 81.29% | 2 | 488 | 3.424 |

* Retained waveform samples (generated minus dropped) / acquisition elapsed time; includes tail frames drained after acquisition; active TX utilisation instead uses tx_bytes_active / acquisition elapsed time / (baud/10). No real receiver confirmation. Profile 3 dropped 1602 waveform frames / 25618 scans (42.42% of generated samples), as intended. For every profile offered=queued+dropped, sent=queued; zero legacy or pulse loss, all 1803 enabled pulse stream records drained (profile 0 pulse stream disabled). High queue peak 2 throughout. TX completion counts 44/260/2052/2338/3117 exactly equal sent totals. Zero TX errors, synthetic RX errors/gaps, schedule misses. All feasible profiles retained every waveform sample. Internal UART TX 8N1 only; synthetic RX parser, not electrical or RX DMA test. Point-decimated data lack antialias filtering.

**Decision:** accept E04 v1 as scoped hardware feasibility, not production acceptance. 500 kscans/s with original pulse generation, per-pulse metrics and 10 kscans/s internal waveform TX at 1 Mbaud is demonstrated, but profile 2 consumed 90.77% of 512 us block deadline; worst overload 92.09%. Separately observed comm max 47726 cycles (318.17 us) is not additive as a measured coincident worst-case block time. Recommend E04B optimization before integration or E05: preserve validated timer and ADC configuration; target improved worst-case block deadline headroom without losing counts/windows/priority traffic. Investigate duplicate full-rate passes, edge classification by contiguous scan spans rather than per-scan checks, precomputed decimation selection, bounded packing/communications scheduling and safe 32-bit block accumulation widened at reduction (256*4095^2 fits uint32_t). Re-run identical profiles and verify arithmetic against reference; no optimization implemented yet. Future work includes actual UART/HMI/GUI throughput and link integrity, dynamic analog calibration and pulse measurement with real current, live updates and independently validated protective limits. No production source, protocol, or other branch changes; await owner authorization.

---

## Scope / required bench conditions
Standalone de-energized experiment; independently isolate/discharge/verify HV safe and retain independent inhibition. **PA11/LAMP_EN is commanded low throughout application execution and checked during the run.** Only PA8 status LED is pulsed from the original steady-state TIM2 ISR ordering (as in E03); no normal strobe application, HMI or supply control. Reset/programming pin state cannot be guaranteed. No stimulus or new wiring. USART1 TX peripheral and DMA operate internally, but PB6/PB7 remain GPIO analog (not UART AF); PA2/PA3 also remain analog and USART2 is not configured. Therefore no test packet reaches HMI or supply; this is not a physical link test. HMI may show stale/disconnected telemetry. No HMI firmware or production protocol change.

## What is exercised
* E03 retained legacy timer math, 37.5 MHz timer counter and empirical width correction; TIM3 500 kSPS/ch ADC2 triggers, TIM4 trigger count, 12.5/24.5/12.5 acquisition, two 256-scan DMA halves, full-rate min/max/sum/square sums, rolling 1024-scan mirror, selected edge windows. Same 76800-cycle (512 us) block deadline, no overrun/TE/late/phase count errors permitted.
* Every edge's extended trigger count enters a bounded 16-entry single-producer/single-consumer queue. The preceding DMA half is classified one half behind published frontier so edge metadata is available. For a rise count N, include from zero-based scan N+1, and for a fall count M exclude from M-2; this deliberately omits uncertain boundary samples and normally leaves interior scans even for 10 us. Compute peak I code, first/last/min bus code, peak collector code, sample count, and 64-bit totals of current code and current×collector raw-code product. Workload only: no voltage/current calibration, physical energy/power, or protection decisions. Near-edge windows still retained from E03; no claim of actual aperture or pulse-derived physical measurements. Partial frame flush on exit.
* UART1 8N1, actual peripheral TX DMA1 channel 3 (low priority, IRQ priority 2; ADC high DMA priority and TIM2 IRQ priority 0). Both DMA TC and USART TC required before reusing active immutable staging buffer. GPIO pins unmuxed; internal serial shift time, DMA bus traffic and IRQs measured, not external electrical throughput or receiver performance. RX workload is **software-fed** valid SETTINGS/DIAG frames via actual existing COBS/CRC parser, sequence and settings checks, no application dispatch, not real UART RX DMA. Existing wire codec isolated in O2 region; local load/communications processing O2; normal legacy timing ISR remains O0; no production codec edits.
* Existing telemetry load simulated using a 126-byte zero-validity TELEMETRY at 20 Hz plus 56-byte DIAG at 1 Hz. For test-only stream sizing, eight-byte metadata + 16 three-channel samples (6 bytes each) per padded 110-byte payload and eight-byte metadata + 6 raw 16-byte pulse records per padded payload. Reuse existing COBS/CRC packet envelope (126 bytes); experimental contents never sent onto external pins, not an approved new wire format. Uniform point decimation (no anti-alias filter), not production waveform fidelity. 8-entry high priority queue (legacy/pulse) and 8-entry waveform queue; drop-new on full, count drops and dropped waveform samples. All high-priority frames must be preserved; only profile 3 deliberately requires waveform drops. No blocking during sampling; drain queued frames after acquisition stops, timeout 0.5 s. CPU service time includes full stats + mirror + load loop and window work; comm_service measured separately, DMA late errors enforce deadlines.

## Profiles (all ADC on)
Nominal offered bytes/s in steady state, excluding partial startup/tail frames. UART capacity is 8N1 baud/10.

| ID | Pulse frequency | Width us | Pulses | Baud | Wave scans/s | Pulse records | Synthetic SETTINGS rate | Nominal offered B/s |
|---:|---:|---:|---:|---:|---:|---|---:|---:|
| 0 | 200 Hz | 10 | 400 | 115200 | 0 | not transmitted | 10 Hz | 2576 |
| 1 | 200 Hz | 2475 | 600 | 115200 | 500 | yes | 10 Hz | 10713.5 |
| 2 | 200 Hz | 2475 | 600 | 1000000 | 10000 | yes | 100 Hz | 85526 |
| 3 | 200 Hz | 2475 | 600 | 1000000 | 20000 | yes | 100 Hz | 164276 (intentional overload) |
| 4 | 0.5 Hz | 800000 | 3 | 1000000 | 10000 | yes | 100 Hz | ~81337 |

At 115200 byte capacity 11520/s, profile 1 intentionally close to saturation but nominally feasible. At 1 Mbaud capacity 100000/s, profile 3 exceeds it; only waveform loss allowed. Higher baud is a candidate peripheral test only, not approved physical link speed. Actual host/HMI/GUI end-to-end throughput not tested. Pulse and wave batching rates are not final protocol decisions.

## Procedure
Check target CI successful before flashing. Checkout load, build normal CubeIDE Debug, no HMI flash or wiring changes. No HV/current excitation. Run without halts/single stepping/live watch for **30 seconds** from reset (expected ~16 s plus queue drain). Halt and retrieve:
```gdb
p load_test_version
p load_test_done
p load_test_fatal
p load_test_index
set print elements 0
p load_test_results
p load_work_results
```
Expected version=2, done=1, fatal=0, index=5, all status=2. If failure send the full partial arrays. Optional load_test_windows only if alignment issues need diagnosis; not required initially. If done=0 rerun uninterrupted for longer. Prints in nominal 150 MHz ticks, Hz, raw ADC codes, bytes and frames.

Readout: load_test_results same E03 timing/ADC result fields. max_block_cycles now includes extra workload and windows; max_process_cycles is stats/mirror only. load_work_results includes per-profile UART baud, decimation, synthetic RX rate, pulse interior count and raw sums, queue peak/overflow, wave_samples and wave_samples_drop, offered/queued/dropped/sent arrays indexed [legacy, pulse, waveform], TX bytes total and active phase, elapsed/drain ticks, TX DMA completion IRQs/err, RX parser counts, schedule misses, max_comm_cycles and max_load_cycles. Sent means internal UART shift completed (TC), not a receiver acknowledgement. Expected measured pulse counts equal requested, no empty pulses, queue overflow/order errors, all high-priority no loss, sent=queued, offered=queued+dropped. Profile 3 only: dropped[2]>0, wave_samples_drop>0; other profiles zero. RX positive accepted, errors/gaps zero. If a nominally feasible profile drops or has a late half, that is a measured limitation, not a reason to hide results.

Status 0 pending, 1 running, 2 pass, 3 plan, 4 initialization/stop, 5 ADC overflow, 6 ADC DMA error, 7 late half, 8 timeout, 9 trigger/DMA mismatch, 10 edge timing/count/ISR, 11 window loss, 12 PA11 high, 13 rate, 14 workload/queue/pulse/counted drops/scheduling, 15 UART/DMA/drain, 16 synthetic RX parse/sequence. Real lamp operation, live timing edits, analogue transient calibration, actual UART wiring and RX DMA, HMI/GUI bandwidth, and future enforcement remain separate.
