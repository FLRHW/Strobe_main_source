# E02 — isolated hardware timer experiment (tim branch)

## Scope
Standalone **de-energized bench firmware only**, based on adc after E01C acceptance. PA11/LAMP_EN remains an ordinary push-pull GPIO commanded low from early main and checked during each profile. TIM1_CH1 is routed to PA8 (status LED, AF6); PA11 is never configured for timer output. No HMI or supply communication, ADC, DMA, application timer IRQ or strobe_main invocation. Firmware cannot guarantee pin state during reset/programming or independently protect the hardware. Keep HV isolated, discharged, verified safe and independent physical inhibition throughout; no applied stimulus for this test. The LED output is a dummy signal, not a lamp drive.

## Architecture
* TIM2 32-bit period master, PSC=0, nominal 150 MHz timer clock. ARR=rounded(15,000,000,000 / centihertz)-1. UG loads preloads before TIM1 trigger selection; initial CNT=ARR gives prompt first update. TIM2 update/TRGO -> TIM1 ITR1.
* TIM1 PWM2 single-pulse mode, slave trigger, CCR1=1, ARR=number of high ticks, PSC selected for a rounded-down pulse width. The output is nominally low for one counter tick, high for ARR-CCR1+1 ticks and low on update; counter stops at update until next trigger. A 16-bit width timer alone cannot provide guaranteed 1 us granularity at every long width; planner searches for a low-error divider with bounded latency. Measured vs requested values remain separate.
* TIM1 OC1REF -> TIM3 ITR0; TIM3 free-runs at 150 MHz with separate rising/falling TRC captures. DWT coarse polling timestamps disambiguate 16-bit capture wraps, with poll-gap limit 10,000 core cycles (66.7 us). Capture period and width compare to predicted values within four ticks; overcapture, misordered edges, timeout, late polling or high PA11 input abort. These are same-clock internal reference measurements, NOT a scope measurement of the actual pin or absolute clock accuracy.
* Sources: STM32G431 DS12589 alternate-function table; RM0440 Rev 9 tables 267, 291 and sections 29.3.13/29.3.22, 30.4/30.6 (timer trigger routing, PWM, one-pulse, input capture).

## Procedure
1. Verify the target CI result linked in SESSION_STATE before flashing. Checkout tim, build unchanged standard CubeIDE Debug configuration. No HMI reflash. No HV or current excitation; retain independent inhibit. PA8/LED may pulse. If safely accessible, probe MCU-side PA8 and PA11 on the isolated low-voltage logic side; do not bridge isolation or probe energized circuitry.
2. Run without debugger halts/single stepping/live polling for **60 seconds** after reset. The slowest profile takes ~21 s; complete suite ~35 s. Then halt, and retrieve:
```gdb
p tim_test_version
p tim_test_done
p tim_test_fatal
p tim_test_index
set print elements 0
p tim_test_results
```
Expected version 1, done 1, fatal 0, index 9, every status 2 and equal rises/falls/requested_pulses. If done=0, reset and run uninterrupted for longer; do not trust a paused run. A failure aborts later profiles. Send the full array including failures and note any physical observations.
3. Optional repeat for scope: after a successful completed run, halt at idle, set `tim_test_request` to 1..9 (profile number below), continue without polling; only a finite repeat runs, then output returns low. Retrieve `tim_test_repeat_result`, done and fatal after completion. The original suite results are retained. For example profile 2 makes 300 pulses of nominal 10 us at 299.99 Hz for about one second. The LED circuit's electrical loading may distort its actual edge shape.
4. Return to a separately reviewed firmware before operation. This experiment does not change normal operational configuration or authorize energizing the lamp.

| Profile/request | Frequency (Hz) | Width requested (us) | Pulses |
|---:|---:|---:|---:|
| 1 | 1 | 1000 | 3 |
| 2 | 299.99 | 10 | 300 |
| 3 | 299.99 | 1650 | 300 |
| 4 | 100 | 333 | 100 |
| 5 | 10 | 50000 | 12 |
| 6 | 5 | 65537 | 6 |
| 7 | 1 | 499999 | 3 |
| 8 | 0.5 | 999999 | 3 |
| 9 | 0.05 | 999999 | 2 |

Version 1 status codes: 0 pending, 1 running, 2 pass, 3 invalid plan, 4 timeout, 5 overcapture, 6 unexpected edge order, 7 measured interval mismatch, 8 polling gap exceeded, 9 PA11 sampled high. All period/width/min/max values are nominal 150 MHz clock ticks, not microseconds. PSC/ARR/CCR fields are actual register values; predicted_width is calculated effective width. UINT32_MAX minimum indicates no interval collected. (A first rise alone does not produce a period measurement.) Final physical pin confirmation requires external measurement; live update/stop latency, real lamp switching and ADC synchronisation are not tested by this increment.

## Divider measurements — 2026-12-16
Owner reports the divider resistors appear out of specification and intends to replace them eventually. Measured at approximately 60.5 V (chains identified by resistor designators, not assumed channel mapping):

| Chain | Node voltages high to low (V) | Individual high-side resistor drops (V) | Low-node/input ratio |
|---|---|---|---|
| R21/R23/R26/R28 | 60.51, 44.83, 31.03, 13.73, 0.177 | 15.68, 13.80, 17.30, 13.553 | 0.002925 |
| R20/R22/R25/R27 | 60.50, 44.15, 29.04, 14.79, 0.192 | 16.35, 15.11, 14.25, 14.598 | 0.003174 |

The second measured division ratio is ~8.5% higher, broadly consistent with the ~7.9% higher collector ADC code in the corrected 60.5 V test if the first chain is bus and the second collector; mapping not independently confirmed. Within each high-side chain, maximum/minimum drop ratios ~1.276 and ~1.147 respectively. These are in-circuit voltages, not individually measured resistance tolerances; probe loading and other leakage paths not ruled out. Carry forward hardware replacement and subsequent multi-point calibration/settling checks. No firmware calibration adjustment now.
