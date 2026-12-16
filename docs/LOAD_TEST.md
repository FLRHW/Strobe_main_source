# E04 — representative combined acquisition, pulse and UART workload (load branch)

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
Expected version=1, done=1, fatal=0, index=5, all status=2. If failure send the full partial arrays. Optional load_test_windows only if alignment issues need diagnosis; not required initially. If done=0 rerun uninterrupted for longer. Prints in nominal 150 MHz ticks, Hz, raw ADC codes, bytes and frames.

Readout: load_test_results same E03 timing/ADC result fields. max_block_cycles now includes extra workload and windows; max_process_cycles is stats/mirror only. load_work_results includes per-profile UART baud, decimation, synthetic RX rate, pulse interior count and raw sums, queue peak/overflow, wave_samples and wave_samples_drop, offered/queued/dropped/sent arrays indexed [legacy, pulse, waveform], TX bytes total and active phase, elapsed/drain ticks, TX DMA completion IRQs/err, RX parser counts, schedule misses, max_comm_cycles and max_load_cycles. Sent means internal UART shift completed (TC), not a receiver acknowledgement. Expected measured pulse counts equal requested, no empty pulses, queue overflow/order errors, all high-priority no loss, sent=queued, offered=queued+dropped. Profile 3 only: dropped[2]>0, wave_samples_drop>0; other profiles zero. RX positive accepted, errors/gaps zero. If a nominally feasible profile drops or has a late half, that is a measured limitation, not a reason to hide results.

Status 0 pending, 1 running, 2 pass, 3 plan, 4 initialization/stop, 5 ADC overflow, 6 ADC DMA error, 7 late half, 8 timeout, 9 trigger/DMA mismatch, 10 edge timing/count/ISR, 11 window loss, 12 PA11 high, 13 rate, 14 workload/queue/pulse/counted drops/scheduling, 15 UART/DMA/drain, 16 synthetic RX parse/sequence. Real lamp operation, live timing edits, analogue transient calibration, actual UART wiring and RX DMA, HMI/GUI bandwidth, and future enforcement remain separate.
