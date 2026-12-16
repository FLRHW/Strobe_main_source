# E01 — ADC acquisition experiment (adc branch)

## Status and scope
Standalone experimental target; **not operational strobe firmware**. Source based on dev2 f52eba3973e358d49e65d5c58d2dadf4cefc13d3. No HMI or protocol change. The experiment does not call strobe_main, start its communication service, or enable its timer interrupts. PA11 is initialized as a low GPIO and held low in the idle loop; TIM2 is repurposed solely as an ADC trigger. No proof of physical output safety is claimed. Keep the HV independently inhibited, isolated and discharged/verified safe, including during programming and reset. Never connect grounded instruments across the isolation barrier. Do not connect a test source to a driven analogue output; use an approved isolated low-voltage fixture. Lamp-on tests are a separate future experiment, not part of E01.

## Procedure
1. Check out adc, build Debug using the usual STM32CubeIDE project or pinned build script. Confirm the source revision and a successful build before programming. Do not program dev2 or a different branch by accident. Keep the existing HMI unchanged; it will not receive telemetry from this build.
2. Program main, start/run without halting, single-stepping, semihosting or live watch polling. The first test suite starts automatically after reset. Breakpoints during acquisition invalidate timing results. After roughly 20 s of uninterrupted execution, halt and inspect adc_test_done, adc_test_fatal, adc_test_index and adc_test_results in the debugger. If done is 0, resume without using that run as a valid measurement and rerun from reset. A full run on an unloaded board is expected to take about 14 s, plus initialization/failure timeout overhead.
3. Read the complete adc_test_results array. In GDB: p adc_test_done; p adc_test_fatal; p adc_test_index; p adc_test_results. Repeat from reset with the same stable safe inputs for repeatability. Record input conditions, source revision, optimization, and result array. A discharged-board/no-stimulus run verifies digital throughput only, not analogue accuracy.
4. Reflash the previously accepted operational firmware before any separate operating-condition testing, retaining independent inhibit during transition.

## Configuration
150 MHz core/TIM2, nominal 50 MHz ADC2, 12-bit, one hardware-triggered three-rank scan (PA4 bus, PA5 current, PA6 collector) per update. ADC2 uses circular DMA1 channel 2, 1536 halfwords (3072 bytes), 256 complete scans per half. Poll HT/TC flags without DMA interrupts; count a completed half only if both flags are not simultaneously pending, order is correct, and a new boundary has not arrived during processing. Check ADC OVR and DMA TE continuously. Stop after 1024 accepted half-buffers = 262144 scans per profile, or on failure. No continuous raw storage or streaming.

Profiles 0–4: DMA-only, 100/250/400/500/600 kSPS per channel, 12.5 ADC cycles sampling.
Profiles 5–9: same rates with per-channel integer min/max/sum computed for every sample.
Profile 10: stats, 500 kSPS, 6.5 cycles.
Profile 11: stats, 250 kSPS, 24.5 cycles.
Profile 12: stats, 100 kSPS, 47.5 cycles.
ADC sampling times are in sample_cycles_x2 (25 = 12.5). Actual input settling still depends on the modified analogue front end.

## Results
status: 0 pending, 1 running, 2 pass, 3 ADC OVR, 4 DMA TE, 5 late/ambiguous DMA boundary, 6 no boundary within 200 ms, 7 observed rate differs from requested by more than 1%, 8 init/stop error. Pass means a completed digital test only; not verified analogue bandwidth or safety. adc_test_fatal: 0 no fatal setup/stop error, 1 DWT cycle counter unavailable, 2 calibration timeout, 3 ADC stop failed. Index identifies current case; 13 means all cases attempted. A failed high-rate case does not invalidate successful lower-rate cases. A fatal stop failure prevents subsequent profiles. DMA-only or failed case statistics are zero (not valid measurements).

rate_hz is the requested rate; measured_hz is DWT-estimated from accepted block-boundary intervals, not an external calibrated rate. blocks and scans count accepted halves and scans. max_interval_cycles is the worst observed block interval; max_process_cycles is the max observed in-block processing time (excludes flag handling). Convert cycles to microseconds by dividing by 150. A half-buffer deadline is 256/rate seconds. Mean ADC code = sum/scans for a passed stats profile. Min/max range indicates variation but does not prove absolute accuracy, ENOB, settling or absence of aliasing. The test detects boundary overlap conservatively, does not independently count every timer trigger, and must be run without debugger halts.

## Follow-up
- Compare raw ADC statistics for stable known inputs at different sample times; use safe low-voltage fixture for settling/crosstalk. Actual modified analogue cutoff is unknown; schematic nominal values are not authoritative.
- Compare -O0 with optimized builds later; this initial experiment keeps existing project optimization. Add scope timing marker and/or independent trigger/sample counter in a follow-up if needed.
- Keep uniform full-rate DMA as initial baseline; compare cheap fixed-ratio and deadband reduction on bus/trend data after preserving full-rate peaks/edge-associated samples, validity, and event timing. Downsampling after conversion cannot reduce ADC/DMA traffic and value-dependent filtering has CPU cost; quantify before choosing. No thinning of data required for validated energy/peak calculations unless error bounds are demonstrated.
- Later separate branches: tim (dummy logic hardware pulse generation), sync (variable-width/period edge correlation), load (processing/UART stress), lim (offline energy/power logic). Limiting behavior remains undecided; at minimum discuss inhibiting future pulses after an observed violation, not claiming current-pulse protection. HMI inputs for maximum discharge energy and average power plus main-side acknowledgement/limiting status are future protocol requirements; actual/effective width distinct from requested width. Acquisition accuracy takes precedence over UART throughput.


## 2026-12-16 — First hardware results (owner GDB output)

Owner reported adc_test_fatal=0, adc_test_index=13; all 13 profiles attempted. adc_test_done not included in pasted output. All successful cases: 1024 blocks, 262144 scans; profile 9 failed on first block (zero accepted blocks). Local build optimization and analogue stimulus conditions not explicitly confirmed; intended baseline Debug -O0. ADC codes close to zero suggest near-zero inputs, not a calibrated accuracy/settling test.

| Profile | Status | Requested Hz | Sample cycles x2 | Stats | Measured Hz | Max process cycles | Max interval cycles | Min | Max | Sum |
|---:|---:|---:|---:|---:|---:|---:|---:|---|---|---|
| 0 | 2 | 100000 | 25 | 0 | 100000 | 23 | 384131 | 0,0,0 | 0,0,0 | 0,0,0 |
| 1 | 2 | 250000 | 25 | 0 | 249999 | 23 | 153797 | 0,0,0 | 0,0,0 | 0,0,0 |
| 2 | 2 | 400000 | 25 | 0 | 400000 | 28 | 96173 | 0,0,0 | 0,0,0 | 0,0,0 |
| 3 | 2 | 500000 | 25 | 0 | 499999 | 23 | 76859 | 0,0,0 | 0,0,0 | 0,0,0 |
| 4 | 2 | 600000 | 25 | 0 | 599999 | 28 | 64085 | 0,0,0 | 0,0,0 | 0,0,0 |
| 5 | 2 | 100000 | 25 | 1 | 100000 | 66158 | 384157 | 0,0,0 | 1,2,3 | 1905,5,7 |
| 6 | 2 | 250000 | 25 | 1 | 250000 | 66153 | 153669 | 0,0,0 | 2,2,6 | 1975,4,11 |
| 7 | 2 | 400000 | 25 | 1 | 399999 | 66158 | 96045 | 0,0,0 | 2,1,2 | 4365,1,14 |
| 8 | 2 | 500000 | 25 | 1 | 500000 | 66163 | 76893 | 0,0,0 | 4,1,1 | 8698,7,23 |
| 9 | 5 | 600000 | 25 | 1 | 0 | 66158 | 0 | 0,0,0 | 0,0,0 | 0,0,0 |
| 10 | 2 | 500000 | 13 | 1 | 500000 | 66163 | 76893 | 0,0,0 | 3,4,1 | 5678,6,36 |
| 11 | 2 | 250000 | 49 | 1 | 250000 | 66158 | 153669 | 0,0,0 | 4,1,3 | 3695,1,24 |
| 12 | 2 | 100000 | 95 | 1 | 100000 | 66153 | 384157 | 0,0,0 | 3,1,1 | 1900,1,1 |

12/13 pass; DMA-only 600 kSPS/channel passes; full statistics 500 kSPS/channel passes. Profile 9 status 5 is consistent with 66158 processing cycles > 64000 cycle half-buffer budget. At 500 kSPS full stats consumes ~86.2% of block deadline; at 400 kSPS ~68.9%; 250 kSPS ~43.1%. This is worst observed processing time fraction, not total CPU utilization (polling and other tasks excluded). No OVR/TE reported. Digital throughput milestone only: internal DWT rate is not an independent trigger count or external timing reference. No conclusion about absolute accuracy, high-amplitude input settling, dynamic response, pulse correlation, or operational firmware load. Next proposed step: repeat with confirmed compiler settings and optimized acquisition processing (e.g. -O2 for hot path), then safe known low-voltage nonzero/differing inputs and longer run; preserve 12.5-cycle sampling baseline. Do not infer safe operation at HV from these results. No source/protocol changes made for this record.


## 2026-12-16 — E01B processing comparison (current adc firmware, version 2)

Owner confirmed E01A HV supply off/discharged throughout, standard CubeIDE Debug without changing optimization (git pull/build/flash). E01A data above retained. E01B source commit 20a9bf088834181defaf37a2dd26ef6817cd0f48. This section supersedes the original E01A profile list, expected index and run time for the current branch. Same isolated/discharged HV, independently inhibited output and no operational application/HMI/protocol changes.

Build using standard Debug, no project compiler changes. Function-local GCC optimize("O0") and optimize("O2") plus noinline provide controlled comparisons in the same image. Reference kernel moved into a function; measured time now includes dispatch/call overhead, so E01A exact cycle counts need not match. Mode 3 uses explicit per-channel local accumulators and removes the inner channel loop. Mode 4 processes bus only on every fourth scan (fixed phase), while current and collector remain full-rate. All three ADC conversions and DMA transfers still occur for every scan. Mode 4 is an efficiency experiment, not a validated policy for critical bus samples, peaks, or energy. No adaptive deadband yet.

| Profiles | Requested Hz | stats modes |
|---|---:|---|
| 0–4 | 500000 | 0,1,2,3,4 |
| 5–9 | 600000 | 0,1,2,3,4 |
| 10–12 | 625000 | 0,3,4 |
| 13–15 | 652173 | 0,3,4 |

Mode 0 DMA only; 1 reference O0; 2 same reference O2; 3 unrolled O2; 4 unrolled O2 bus/4. All 12.5 ADC cycles; 256 scans per half, 4096 accepted halves per successful profile (1,048,576 scans). 32-bit sums bounded by 4095 * 1048576 = 4293918720 < UINT32_MAX. 652173 Hz corresponds to 230 timer ticks, nominal 652173.913 Hz. Near theoretical limit, failure is informative. Same DWT/OVR/TE/boundary checks as E01A; no independent trigger count. Timing excludes polling and other application tasks. Near-zero hardware readings do not bound worst-case processing under varying real signals.

Before enabling acquisition, software selfcheck fills both DMA halves with deterministic differing values including 0 and 4095, compares cumulative min/max/sum for each processing kernel with independent full-rate or bus/4 reference. DMA disabled during check. This tests software arithmetic, not analogue performance or hardware timing. adc_test_selfcheck=1 pass, 2 fail; fatal=4 if failed (other fatal/status codes unchanged). adc_test_version=2 identifies E01B.

Run uninterrupted at least 45 seconds from Resume, then suspend. GDB:
```
p adc_test_version
p adc_test_done
p adc_test_fatal
p adc_test_selfcheck
p adc_test_index
p adc_test_results
```
Expected version=2, done=1, fatal=0, selfcheck=1, index=16. If done=0, restart and allow longer without halting; do not interpret interrupted timing. Individual rate/processing failures acceptable. For passed statistics profiles, bus_samples is scans in modes 1–3, scans/4 in mode 4. Bus mean = sum[0]/bus_samples; current/collector mean = sum[1 or 2]/scans. Mode 0 and failed cases have zero stats and bus_samples. Compare max_process_cycles against half-buffer budget = 256 * 150000000 / rate_hz; at 500k=76800, 600k=64000, 625k=61440, 652173≈58880 cycles. Goal provisional <=50% of deadline at 500–600 kSPS/channel for tested kernels, not a system guarantee. E01C analogue settling and subsequent timing/load tests remain separate.

E01B CI verification: exact source commit 20a9bf088834181defaf37a2dd26ef6817cd0f48 passed native regressions and pinned ARM compile/link, zero warnings, FLASH 17320/65536 B, static SRAM 7448/32768 B. Run https://github.com/FLRHW/Strobe_main_source/actions/runs/49864213946. Subsequent changes documentation only. Hardware results and runtime selfcheck pending; ready for isolated bench procedure, not operational/HV-on testing.


## 2026-12-16 — E01B hardware results (owner GDB output)

Version-2 result array has all 16 entries terminal: 15 pass, one expected reference O0 deadline failure. Individual outputs of version/done/fatal/selfcheck/index were not included in the paste; execution of profiles implies the software selfcheck gate was passed, but explicit scalar values not recorded. E01B bench conditions presumed same as instructed (HV off/discharged, unchanged Debug); owner explicitly confirmed these for E01A only.

| Profile | Rate Hz | Mode | Status | Measured Hz | Max process cycles | Max interval cycles | Max ADC codes | Sum | Bus samples |
|---:|---:|---:|---:|---:|---:|---:|---|---|---:|
| 0 | 500000 | 0 | 2 | 500000 | 64 | 76894 | 0,0,0 | 0,0,0 | 0 |
| 1 | 500000 | 1 | 2 | 499999 | 64441 | 76941 | 3,5,6 | 27315,27,57 | 1048576 |
| 2 | 500000 | 2 | 2 | 500000 | 20097 | 76896 | 4,4,6 | 15280,11,41 | 1048576 |
| 3 | 500000 | 3 | 2 | 499999 | 7684 | 76902 | 3,4,4 | 22110,11,53 | 1048576 |
| 4 | 500000 | 4 | 2 | 499999 | 7221 | 76905 | 3,4,6 | 5629,21,54 | 262144 |
| 5 | 600000 | 0 | 2 | 600000 | 59 | 64118 | 0,0,0 | 0,0,0 | 0 |
| 6 | 600000 | 1 | 5 | 0 | 64454 | 0 | 0,0,0 | 0,0,0 | 0 |
| 7 | 600000 | 2 | 2 | 600000 | 20092 | 64134 | 4,4,7 | 22056,15,80 | 1048576 |
| 8 | 600000 | 3 | 2 | 600000 | 7704 | 64149 | 3,4,6 | 23821,17,94 | 1048576 |
| 9 | 600000 | 4 | 2 | 600000 | 7218 | 64139 | 2,3,3 | 4713,12,35 | 262144 |
| 10 | 625000 | 0 | 2 | 625000 | 64 | 61598 | 0,0,0 | 0,0,0 | 0 |
| 11 | 625000 | 3 | 2 | 625000 | 7702 | 61633 | 4,4,7 | 15247,13,40 | 1048576 |
| 12 | 625000 | 4 | 2 | 625000 | 7224 | 61617 | 2,4,6 | 4096,12,47 | 262144 |
| 13 | 652173 | 0 | 2 | 652174 | 59 | 59078 | 0,0,0 | 0,0,0 | 0 |
| 14 | 652173 | 3 | 2 | 652174 | 7712 | 58957 | 4,4,6 | 18720,25,91 | 1048576 |
| 15 | 652173 | 4 | 2 | 652173 | 7219 | 58932 | 2,4,6 | 5496,9,117 | 262144 |

All profiles 12.5 acquisition cycles, all min codes 0; all successful profiles 4096 blocks/1048576 scans; profile 6 zero accepted blocks/scans. No reported ADC OVR or DMA TE. At 500 kSPS, reference O2 3.21x faster than reference O0; unrolled O2 8.39x faster than reference O0 (7684 cycles/256 scans). At 600 kSPS unrolled full stats 7704/64000 = 12.04% of block budget, bus/4 7218/64000 = 11.28%; bus/4 saves only 486 cycles (~6.3% of kernel or 0.76 percentage points of block budget). At 652.17 kSPS full stats 7712/58880 = 13.10%. Provisional 50% processing target exceeded for tested near-zero inputs; not total CPU utilization, not worst-case dynamic input or integrated firmware load. Polling consumes remaining time in this experiment; interrupt/block-driven processing to be validated. No need to discard bus samples for this statistics kernel; retention/telemetry decimation remains useful, and critical samples/peaks must be preserved. Nominal 50 MHz ADC, 12.5 sample + 12.5 conversion cycles x3 = 1.5 us scan, theoretical 666.7 kSPS before overhead; 652.17 kSPS has only ~33 ns nominal margin. Recommend 500–600 kSPS candidate pending E01C safe nonzero/differing input settling and dynamic timing validation; do not select final rate yet. E01C fixture/access and modified analogue component values to be established before testing. No HV-on testing or source/protocol changes authorized by results.


## 2026-12-16 — E01C analogue settling experiment (version 3)

Owner reports analogue test points inconvenient; bus and collector can be stimulated together, current channel remains near zero without separate high-current stimulus. Available supply approximately 400–800 V with less stable extremes. Owner requested firmware only, lamp enable held low, hardware protections handled independently by owner. This is a standalone measurement image, not a protective controller; no operational application, UART protocol or lamp pulses. PA11 latch reset low and configured push-pull output in main USER CODE Init before clock configuration, repeated in generated GPIO init and experiment, no alternate function. TIM2 only TRGO, TIM2/TIM6 application IRQs disabled, no strobe_main. Pin state during reset/boot before main or hardware faults cannot be guaranteed by firmware. Verify output on de-energized bench before use; independent inhibition required.

Source commit 2aa9ba6a77d2920e108cef724ee7f8abd2766964. Standard Debug, no compiler setting changes. Current version supersedes E01A/B procedure; their results retained above. All rates per channel, channels in bus/current/collector order. Sampling cycles are represented x2 in GDB.

| Test ID | Hz | Acquisition cycles (bus/current/collector) |
|---:|---:|---|
| 0 | 50000 | 247.5/247.5/247.5 (reference) |
| 1 | 50000 | 2.5/2.5/2.5 |
| 2 | 50000 | 6.5/6.5/6.5 |
| 3 | 50000 | 12.5/12.5/12.5 |
| 4 | 50000 | 24.5/24.5/24.5 |
| 5 | 50000 | 47.5/47.5/47.5 |
| 6 | 50000 | 92.5/92.5/92.5 |
| 7 | 100000 | 12.5/12.5/12.5 |
| 8 | 250000 | 12.5/12.5/12.5 |
| 9 | 400000 | 12.5/12.5/12.5 |
| 10 | 500000 | 12.5/12.5/12.5 |
| 11 | 600000 | 12.5/12.5/12.5 |
| 12 | 652173 | 12.5/12.5/12.5 |
| 13 | 500000 | 24.5/12.5/12.5 |
| 14 | 500000 | 12.5/24.5/12.5 |
| 15 | 500000 | 12.5/12.5/24.5 |

Two rounds, 31 entries each: ref, test, ref, test, ..., ref. Round 1 IDs 1–15 ascending, round 2 descending. 62 total entries, 32 references and 30 experimental entries. Discard >=20 ms after each restart, then retain >=250 ms rounded up to full 256-scan halves. Nominal total ~17 s. Wait 30 s before suspending; no live polling or breakpoints. At fixed stimulus, compare each test against mean of bracketing references; report reference drift and repeatability, not absolute calibration. Long acquisition is a comparison reference, not proven truth. Ripple and rapid drift can confound results. No downsampling. Unrolled O2 kernel adds per-block uint32 sums/square sums (full-scale square sum 4292870400 < UINT32_MAX), widens squares to uint64 per profile. Mean and population SD calculated after stopping ADC, in milli ADC codes (0.001 code reporting resolution, not accuracy). Deterministic startup selfcheck uses full-scale constant, alternating 0/4095, constant 1234, both halves; verifies extrema, sums, squared sums, SD. Existing status/fatal meanings unchanged. Failed profiles retain timing/count metadata but zero statistics. High-rate extra arithmetic may fail deadline, informative.

GDB after run:
```
p adc_test_version
p adc_test_done
p adc_test_fatal
p adc_test_selfcheck
p adc_test_index
p adc_test_results
```
Expected 3,1,0,1,62. If result array truncated, set print elements 0 then print again. Output includes status, round, test_id, rate_hz, sample_cycles_x2[3], scans, measured_hz, max_process_cycles, min/max/mean_milli/sd_milli[3]. Start with de-energized baseline; subsequent fixed nonzero stimulus runs only under owner's independently verified bench protections. Record actual stimulus and conditions for each result set. No current gain/dynamic accuracy claim from near-zero current. No dev2, HMI or protocol changes.

## E01C implementation and CI — 2026-12-16

Source 2aa9ba6a77d2920e108cef724ee7f8abd2766964 on adc. Owner requested lamp enable held low, hardware protections independently handled; analogue access inconvenient, bus/collector stimulus available, current near zero. PA11 GPIO low early in main before clock config, no timer output mux or normal application. Reset/boot pin state not guaranteed by firmware. E01C version 3, 62 results, two reversed-order rounds of 15 tests each interleaved with 50 kSPS 247.5-cycle reference; >=20 ms warmup and >=250 ms acquisition per entry. Full-rate mean/SD/extrema; startup arithmetic selfcheck. See current E01C procedure in docs/ADC_TEST.md. CI https://github.com/FLRHW/Strobe_main_source/actions/runs/49875049631 passed native regressions and ARM build, zero warnings, FLASH 18308/65536, static SRAM 11688/32768. Hardware verification pending; de-energized baseline first, owner handles independent protection. No dev2/HMI/protocol changes.

---


## 2026-12-16 — E01C zero-voltage baseline results

Owner reports no voltage applied. GDB done=1, fatal=0, selfcheck=1, index=62; version print failed due to apparent concatenated command adc_test_resultsp, but result structure/count match E01C v3. All 62 entries status=2, all min codes zero, all max_process_cycles=11705. No reported OVR/TE/late/timeout/rate failure. 2,555,392 retained scans (7,666,176 ADC samples). Physical lamp-enable measurement not reported. All data below in bus/current/collector order; mean and SD in milli ADC counts, max in raw codes.

| Test ID | Scans per entry | Measured Hz R1/R2 | Mean R1 | Mean R2 | SD R1 | SD R2 | Max R1 | Max R2 |
|---:|---:|---|---|---|---|---|---|---|
| 1 | 12544 | 50000/50000 | 8,2,12 | 5,1,7 | 91,47,110 | 70,36,83 | 1,1,1 | 1,1,1 |
| 2 | 12544 | 49999/49999 | 4,0,0 | 9,0,0 | 61,0,8 | 94,0,8 | 1,0,1 | 1,0,1 |
| 3 | 12544 | 49999/49999 | 5,0,0 | 10,0,0 | 70,0,0 | 99,0,0 | 1,0,0 | 1,0,0 |
| 4 | 12544 | 49999/49999 | 8,0,0 | 4,0,0 | 86,0,0 | 61,0,0 | 1,0,0 | 1,0,0 |
| 5 | 12544 | 49999/49999 | 4,0,0 | 6,0,0 | 63,0,0 | 80,0,53 | 1,0,0 | 1,0,6 |
| 6 | 12544 | 50000/50000 | 10,0,0 | 12,0,0 | 98,0,0 | 110,0,12 | 1,0,0 | 1,0,1 |
| 7 | 25088 | 99999/99999 | 8,0,0 | 6,0,0 | 86,0,6 | 78,0,0 | 1,0,1 | 1,0,0 |
| 8 | 62720 | 249999/249999 | 6,0,0 | 18,0,0 | 78,0,0 | 134,3,5 | 2,0,0 | 2,1,1 |
| 9 | 100096 | 399998/399998 | 15,0,0 | 24,0,0 | 122,12,16 | 153,0,7 | 3,4,5 | 1,0,1 |
| 10 | 125184 | 499998/499998 | 11,0,0 | 18,0,0 | 102,5,15 | 131,0,8 | 2,2,5 | 1,0,2 |
| 11 | 150016 | 599998/599998 | 21,0,0 | 16,0,0 | 144,7,10 | 127,0,6 | 1,2,3 | 3,0,2 |
| 12 | 163072 | 652172/652172 | 23,0,0 | 20,0,0 | 149,0,4 | 140,2,7 | 1,0,1 | 2,1,2 |
| 13 | 125184 | 499998/499998 | 23,0,0 | 9,0,0 | 148,4,6 | 95,2,4 | 1,1,1 | 2,1,1 |
| 14 | 125184 | 499998/499998 | 13,0,0 | 18,0,0 | 111,2,6 | 131,0,14 | 1,1,1 | 2,0,5 |
| 15 | 125184 | 499998/499998 | 8,0,0 | 24,0,0 | 88,0,0 | 152,2,8 | 1,0,0 | 3,1,2 |

Reference ID 0: 12544 scans each, measured 50000 Hz, 16 per round, chronological bus means R1 [6,2,4,3,3,6,10,6,6,6,8,10,8,5,3,6], R2 [5,7,9,9,10,12,10,6,8,9,9,6,6,6,3,5]. All current/collector reference means round to zero. Reference bus SD R1 [77,47,64,50,51,80,101,77,77,77,88,101,89,67,58,77], R2 [67,83,94,94,100,106,98,78,88,95,93,76,74,73,55,73]. Reference bus max=1 all. Occasional reference collector max 6 and current max 1. Reference bus mean average 0.006625 counts, range 0.002–0.012. Highest observed max across entire run bus/current/collector=3/4/6. At shortest acquisition (2.5 cycles) small repeatable positive current/collector mean (0.0015/0.0095 counts averaged), not meaningful settling evidence at zero. At 12.5 cycles bus mean averaged over rounds 0.0075/0.007/0.012/0.0195/0.0145/0.0185/0.0215 at 50/100/250/400/500/600/652.17 kSPS. Zero floor clips negative excursions; reported SD is not unbiased noise estimate. No settling, gain, dynamic response or protection validation from zero stimulus.

11705 cycles = 78.03 us, 15.24%/18.29%/19.88% of half-buffer budget at 500/600/652.17 kSPS. E01B 600k full-rate min/max/sum 7704 cycles; square sums increase observed cost by 52%, still well within deadline. Not total CPU load or worst-case. Baseline accepted; no firmware changes needed. Nonzero stimulus data pending under owner's independently verified protections; record actual applied voltage, keep same image and settings. No claim that physical PA11 state was measured.


## 2026-12-16 — E01C nonzero bus stimulus results

Owner reports initial 603.8 V drifting toward 602.9 V over 30 s. Circuit clarification: collector tied to lamp and floating except divider, expected near zero, as is current (no separate current stimulus). All 62 entries status=2; done=1, fatal=0, selfcheck=1, index=62. GDB version symbol not found, result layout matches E01C v3. 2,555,392 retained scans, 7,666,176 conversions, 11705 max processing cycles for every profile. No reported OVR/TE/late/timeout/rate failure. No physical lamp-enable measurement reported.

All table values in ADC counts, not milli counts. Bus delta is test mean minus arithmetic mean of immediately preceding/following reference means in same round. Current and collector means are raw (not subtracted); reference current/collector means all round to zero.

| ID | Bus delta R1 | Bus delta R2 | Current mean R1/R2 | Collector mean R1/R2 | Bus SD R1/R2 | Current SD R1/R2 | Current max R1/R2 | Collector max R1/R2 |
|---:|---:|---:|---|---|---|---|---|---|
| 1 | -1.7185 | -1.7385 | .628/.738 | .003/.010 | 1.164/1.114 | .497/.482 | 2/2 | 1/1 |
| 2 | -.7085 | -.2620 | .002/.002 | 0/0 | 1.431/1.217 | .048/.038 | 1/1 | 2/0 |
| 3 | -.4910 | -.2545 | 0/0 | 0/0 | 1.160/1.169 | 0/0 | 0/0 | 0/0 |
| 4 | .3710 | -.1175 | 0/0 | 0/0 | 1.066/1.219 | 0/0 | 0/0 | 0/0 |
| 5 | -.1935 | -.1225 | 0/0 | 0/0 | 1.188/1.160 | 0/0 | 0/0 | 0/0 |
| 6 | .1290 | 0 | 0/0 | 0/0 | 1.648/1.186 | 0/0 | 0/0 | 0/0 |
| 7 | -.5890 | -.6035 | 0/0 | 0/0 | 1.161/1.191 | .010/.008 | 1/1 | 7/1 |
| 8 | -.2225 | -.1165 | .001/.001 | 0/0 | 1.190/1.304 | .024/.028 | 1/1 | 0/2 |
| 9 | .4070 | -.3365 | .006/.005 | 0/0 | 1.325/1.170 | .079/.069 | 5/1 | 0/2 |
| 10 | -.1695 | .0320 | .013/.011 | 0/0 | 1.179/1.264 | .113/.105 | 2/1 | 2/2 |
| 11 | .0995 | .0985 | .028/.031 | 0/0 | 1.316/1.187 | .164/.174 | 4/2 | 2/5 |
| 12 | -.0395 | .1810 | .056/.049 | 0/0 | 1.247/1.120 | .230/.216 | 4/2 | 2/7 |
| 13 | .2005 | .0515 | .017/.023 | 0/0 | 1.291/1.231 | .128/.150 | 3/1 | 2/1 |
| 14 | -.4265 | .1780 | .004/.006 | 0/0 | 1.468/1.139 | .063/.078 | 2/5 | 1/6 |
| 15 | -.1075 | -.4380 | .010/.023 | 0/0 | 1.429/1.188 | .098/.149 | 2/1 | 0/1 |

Reference bus means in chronological order, R1 [2328.991,2328.706,2328.493,2327.909,2327.401,2327.264,2328.496,2327.936,2327.675,2327.849,2327.566,2327.729,2327.566,2327.861,2328.898,2329.487]; R2 [2329.771,2329.873,2329.671,2329.676,2329.396,2329.579,2329.223,2328.644,2328.749,2329.020,2329.540,2329.715,2328.770,2329.285,2328.719,2329.728]. Range 2327.264–2329.873, mean 2328.72456. Reference variation is nonmonotonic despite reported overall supply drift; interpolation is approximate and sub-count differences should not be overinterpreted. Approx 0.259 V/count inferred from stimulus, not calibrated. Overall raw min/max bus 2322/2340, current 0/5, collector 0/7. Bus SD about 1.1–1.65 counts, includes supply variation and ADC/AFE noise. Zero-clipped current/collector SD not unbiased noise estimates.

At 50k, 2.5 cycles yields repeatable bus deficit -1.7285 counts and current mean .683 counts (zero stimulus baseline .0015), consistent with incomplete settling and possible inter-channel coupling. 6.5 cycles greatly improves, 12.5 cycles bus delta -.37275, current mean rounds to zero. At 12.5 cycles, bus delta at 500/600/652.17k averages -.06875/+.099/+.07075 counts; no significant rate-dependent bus degradation resolved. Current mean at 50/100/250/400/500/600/652.17k = 0/0/.001/.0055/.012/.0295/.0525 counts; reproducible rate dependence, consistent with coupling/recovery but mechanism not isolated. Collector mean rounds to zero except 2.5-cycle test; rare peaks not proof of coupling. At 500k, extending bus/current/collector individually gives mean current .020/.005/.0165 vs .012 baseline. Current extension reduces average positive reading ~58%, but rare peaks persist (max 5), not proof of worst-case improvement.

Provisional operating candidate 500 kSPS/ch, bus/current/collector acquisition 12.5/24.5/12.5 cycles. Nominal 87 ADC cycles/scan = 1.74 us at 50 MHz, 2 us period, 260 ns nominal slack; 600k cannot fit this mixed timing. Baseline all 12.5 at 600k remains alternate if future validation supports it. No final accuracy or protection claim; current gain/dynamic and collector nonzero settling untested, actual transient response and ADC/edge timing remain to validate. No additional energized static test required at present; next proposed E02 hardware timing with HV off/discharged, independent inhibition. No source/HMI/dev2/protocol changes.


## 2026-12-16 — E01C both voltage channels stimulated at 60.5 V

Owner clarified that the earlier nominal 60 V run had a disconnected collector line and was bus-only; zero collector reading in that run is not evidence of a fault. Corrected run: 60.5 V applied to both bus and collector, no current stimulus. GDB done=1, fatal=0, selfcheck=1, index=62; version symbol not found (layout/count match E01C v3; version symbol retention should be fixed in future diagnostic images). All 62 status=2, 2,555,392 retained scans, 7,666,176 conversions, 11705 max processing cycles every entry. No reported acquisition faults. Physical lamp-enable measurement not reported.

All quantities below are ADC counts. Delta is test mean minus average of its immediately bracketing reference means in same round. SD columns average the two reported population SDs, not pooled SD. Current reference means all zero.

| ID | Bus delta R1/R2 | Collector delta R1/R2 | Current mean R1/R2 | Bus SD avg | Collector SD avg | Current max R1/R2 |
|---:|---|---|---|---:|---:|---|
| 1 | -.2415/-.1820 | -.2500/-.3590 | .002/.002 | .5075 | .4465 | 1/1 |
| 2 | .0575/-.1390 | .0465/-.1055 | 0/0 | .482 | .470 | 5/0 |
| 3 | .0715/-.1260 | .0840/-.1040 | 0/0 | .483 | .4525 | 0/0 |
| 4 | .0635/-.1305 | .2080/.0005 | 0/0 | .488 | .4695 | 0/0 |
| 5 | .1030/-.1155 | .1595/-.0590 | 0/0 | .4895 | .4525 | 0/0 |
| 6 | .0535/.1000 | -.0005/.0200 | 0/0 | .471 | .451 | 1/0 |
| 7 | .1225/-.0430 | .1840/-.0390 | 0/0 | .479 | .465 | 0/0 |
| 8 | -.0660/-.1375 | -.0390/-.0715 | 0/0 | .5015 | .442 | 0/0 |
| 9 | .0670/.0560 | .1155/.0045 | 0/0 | .473 | .463 | 0/0 |
| 10 | -.1045/.1630 | -.0030/.1315 | 0/0 | .486 | .470 | 1/1 |
| 11 | .1470/.1630 | .2660/.2430 | 0/0 | .479 | .507 | 0/1 |
| 12 | .1210/.1435 | .0890/.1870 | 0/0 | .478 | .4805 | 1/4 |
| 13 | .0630/.1395 | .1365/-.0105 | 0/0 | .484 | .462 | 0/3 |
| 14 | .0075/-.0085 | .0130/-.0160 | 0/0 | .504 | .4395 | 0/2 |
| 15 | .0330/.0190 | -.0360/.0425 | 0/0 | .4915 | .4455 | 0/4 |

32 references mean bus/current/collector 219.78903125/0/237.1274375; reference mean ranges 219.630–219.925 / 0 / 236.922–237.375. Reference SD ranges .465–.508 / 0 / .433–.500. Overall raw min 215/0/228, max 223/5/243. Reference collector/bus code ratio 1.07889 at this stimulus, may reflect different AFE gains/offsets; not a calibration result. Apparent bus scaling at 60.5 V ~.2753 V/count vs ~.259 at 603 V, investigate offset/gain separately; applied voltage uncertainty and actual analogue transfer function not established. No conversion factor changes.

At 2.5 cycles both voltage channels have repeatable negative delta (avg -.21175 bus, -.3045 collector). At 12.5 cycles avg -.02725/-.010 at 50k. At 500/600/652.17k all 12.5 cycles, avg bus delta .02925/.155/.13225, collector .06425/.2545/.138; small rate-dependent positive differences at higher rates, not sufficient to isolate mechanism from reference variation. At 500k mixed 12.5/24.5/12.5 (ID14), both rounds show near-zero relative voltage deltas: bus .0075/-.0085, collector .013/-.016. Current means round to zero at all except 2.5-cycle test (.002 both rounds); rare positive peaks remain, zero clipping and milli-count rounding limit conclusions. At this stimulus no strong current coupling resolved. Earlier ~603 V bus-only test is more discriminating for current crosstalk.

Retain provisional 500 kSPS/ch 12.5/24.5/12.5 acquisition cycles; 1.74 us nominal scan, 260 ns slack. This is supported by static measurements at both voltage channels, not proof of absolute accuracy, worst-case error or dynamic settling. Collector high-voltage gain/settling and nonzero current gain remain unvalidated. No more static acquisition sweep required before E02 (de-energized hardware timing); no source, HMI, dev2 or protocol changes.
