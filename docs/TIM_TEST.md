# E02 — isolated hardware timer experiment (tim branch)

## E02 v2 bench acceptance — 2026-12-16

Owner returned complete v2 result array: version=2, done=1, fatal=0, index=9, all nine status=2. All 729 commanded pulses observed as matching rises/falls on PA8, 720 inter-rise intervals, 729 gate_valid, zero gate_bad. Every gated min=max=predicted_width. No reported high PA11 sample; last_pins=57344 (0xE000) in every profile. No independent scope/clock trace supplied; debugger halted during idle after suite. Bench setup inferred from prior instructions, not separately reported. The GDB stop in LL_GPIO_ResetOutputPin with apparently nonsensical displayed arguments is not evidence of an output fault; no fault reported and the run completed, exact debug-frame explanation unverified.

| Frequency (Hz) | Requested width (us) | Pulses | Internal gate width (ticks, min=max) | PA8 period error (ticks) | PA8 width error vs predicted (ticks) | Predicted width vs request (ticks) | PA8 comparison bound (ticks) |
|---:|---:|---:|---:|---|---|---:|---:|
| 1 | 1000 | 3 | 150000 | -2…38 | -26…34 | 0 | 54 |
| 299.99 | 10 | 300 | 1500 | -12…34 | -10…32 | 0 | 54 |
| 299.99 | 1650 | 300 | 247500 | -12…34 | -10…32 | 0 | 54 |
| 100 | 333 | 100 | 49950 | -34…11 | -19…24 | 0 | 54 |
| 10 | 50000 | 12 | 7500000 | -34…33 | -29…12 | 0 | 49 |
| 5 | 65537 | 6 | 9830548 | -31…9 | -17…24 | -2 | 49 |
| 1 | 499999 | 3 | 74999850 | -3…11 | -15…17 | 0 | 49 |
| 0.5 | 999999 | 3 | 149999850 | -4…-1 | -16…5 | 0 | 49 |
| 0.05 | 999999 | 2 | 149999850 | -1…-1 | -16…5 | 0 | 49 |

At nominal 150 MHz (6.667 ns/tick), largest PA8 period deviation from programmed period 38 ticks (0.253 us), largest width deviation 34 ticks (0.227 us), largest interval bound 54 ticks (0.360 us); max observed polling gap 504 ticks (3.36 us) including post-fall diagnostic work, below 600-tick abort. Primary results subject to software observation uncertainty and same-clock reference. All internal gate width counts exact with respect to predicted width at the resolution of the modulo/gated counter and coarse DWT unwrap; not proof of zero physical-edge jitter or absolute oscillator accuracy. Eight tested requested widths exact nominally; 65537 us requested produces 9830548 ticks = 65536.986667 us (13.33 ns short). At 299.99 Hz the rounded 500017 tick period gives nominal 299.98980035 Hz, quantization error -0.00019965 Hz. No electrical/analogue pin shape, real lamp, operational load, live updates or ADC synchronization tested.

E02 isolated alternate hardware PWM candidate accepted. Owner explicitly prefers retaining existing validated pulse-generation logic absent a concrete benefit. Consequently E03 should first evaluate the existing timer/ISR edge generator with provisional 500 kSPS/channel ADC2 mixed 12.5/24.5/12.5 cycle circular acquisition; establish edge/sample association, aperture latency, processing budget and jitter vs baseline while routing dummy output or independently inhibiting equipment per test. Define test before any source change; compare hardware timer candidate only if useful. Do not merge tim into dev2 or infer approval of operational pulse generation replacement. No code or protocol changes from this result; next test implementation awaiting owner direction.

---

## Scope
Standalone **de-energized bench firmware only**, based on adc after E01C acceptance. PA11/LAMP_EN remains an ordinary push-pull GPIO commanded low from early main and checked during each profile. TIM1_CH1 is routed to PA8 (status LED, AF6); PA11 is never configured for timer output. No HMI or supply communication, ADC, DMA, application timer IRQ or strobe_main invocation. Firmware cannot guarantee pin state during reset/programming or independently protect the hardware. Keep HV isolated, discharged, verified safe and independent physical inhibition throughout; no applied stimulus for this test. The LED output is a dummy signal, not a lamp drive.

## Version history and observed failure
Version 1 bench result (2026-12-16): version=1, done=1, fatal=7, index=0; profile 1 requested 1 Hz / 1000 us, predicted 150000 clock ticks, rises=falls=1, width_min=max=0, max_poll_gap=65, last_sr=6 (CC1IF and CC2IF both latched). Remaining eight profiles pending. This directly identifies an unusable dual-TRC capture result, not a proven zero physical PWM width. Both input captures may have seen the same trigger event irrespective of configured polarity; exact internal mechanism not proven. No oscilloscope measurement supplied. Do not accept v1 timing. Version 2 below replaces the observer while retaining the generator and independent inhibition.

## Architecture — version 2
* TIM2 32-bit period master, PSC=0, nominal 150 MHz timer clock. ARR=rounded(15,000,000,000 / centihertz)-1. UG loads preloads before TIM1 trigger selection; initial CNT=ARR gives prompt first update. TIM2 update/TRGO -> TIM1 ITR1.
* TIM1 PWM2 single-pulse mode, slave trigger, CCR1=1, ARR=number of high ticks, PSC selected for a rounded-down pulse width. The output is nominally low for one counter tick, high for ARR-CCR1+1 ticks and low on update; counter stops at update until next trigger. A 16-bit width timer alone cannot provide guaranteed 1 us granularity at every long width; planner searches for a low-error divider with bounded latency. Measured vs requested values remain separate.
* Primary observer: PA8 GPIO input data register remains readable in alternate-function mode (RM0440 section 9.3.11). A function-local O2 polling loop observes actual digital pin transitions with DWT timestamps. No software edges are generated. The nominal predicted interval is compared to each observed interval within the larger of the two associated polling gaps plus eight clock ticks. Any gap above 600 cycles (4 us), less than half the shortest 10 us profile, aborts; max_interval_bound gives the largest comparison bound in clock ticks. PA11 monitored through the same port read. This is a digital pin readback, not an external scope or independent clock.
* Secondary observer: TIM1 OC1REF -> TIM3 ITR0 gated-mode counter at 150 MHz; it counts only during the internally commanded high level. Read after each observed PA8 fall (two delayed samples check that count is stable), subtract the last count modulo 65536, and unwrap using the DWT-observed width. An internally measured width within four clock ticks of predicted and a stopped count is recorded in gate_valid/min/max; other readings increment gate_bad and retain gate_last_raw/gate_last. Gate mismatch does not mask a PA8 failure, nor invalidate an otherwise passing PA8 measurement; it prevents claiming secondary high-resolution verification. If gate_bad is nonzero, investigate internal gate before relying on it. A pass with gate_bad=0 and gate_valid=falls supports internal width and physical logic timing, not absolute clock accuracy.
* Sources: STM32G431 DS12589 alternate-function table; RM0440 Rev 9 tables 267, 291 and sections 29.3.13/29.3.22, 30.4/30.6 (timer trigger routing, PWM, one-pulse, gated mode) and 9.3.11 (alternate-function GPIO IDR).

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
Expected version 2, done 1, fatal 0, index 9, every status 2 and equal rises/falls/requested_pulses. Also inspect gate_valid and gate_bad; gate_valid=falls and gate_bad=0 are the desired secondary result. If done=0, reset and run uninterrupted for longer; do not trust a paused run. A failure aborts later profiles. Send the full array including failures and note any physical observations.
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

Version 2 status codes: 0 pending, 1 running, 2 PA8 logic timing pass, 3 invalid plan, 4 timeout, 5 reserved (obsolete overcapture), 6 unexpected initial PA8 high, 7 measured PA8 interval mismatch, 8 polling gap exceeded, 9 PA11 sampled high, 10 DWT counter failed startup check. All period/width/min/max and polling bound values are nominal 150 MHz clock ticks, not microseconds. PSC/ARR/CCR fields are actual register values; predicted_width is calculated effective width. UINT32_MAX minimum indicates no interval collected. The first rise alone does not produce a period measurement. last_sr is TIM3 status at last fall; last_pins is last GPIOA IDR. gate_last is reconstructed using the PA8 interval; gate_last_raw is the modulo delta. Internal gate diagnostics only count valid measurements in gate_min/max. No absolute clock or analogue edge-shape measurement; live parameter transition, real lamp switching and ADC synchronisation are not tested.

## Divider measurements — 2026-12-16
Owner reports the divider resistors appear out of specification and intends to replace them eventually. Measured at approximately 60.5 V (chains identified by resistor designators, not assumed channel mapping):

| Chain | Node voltages high to low (V) | Individual high-side resistor drops (V) | Low-node/input ratio |
|---|---|---|---|
| R21/R23/R26/R28 | 60.51, 44.83, 31.03, 13.73, 0.177 | 15.68, 13.80, 17.30, 13.553 | 0.002925 |
| R20/R22/R25/R27 | 60.50, 44.15, 29.04, 14.79, 0.192 | 16.35, 15.11, 14.25, 14.598 | 0.003174 |

The second measured division ratio is ~8.5% higher, broadly consistent with the ~7.9% higher collector ADC code in the corrected 60.5 V test if the first chain is bus and the second collector; mapping not independently confirmed. Within each high-side chain, maximum/minimum drop ratios ~1.276 and ~1.147 respectively. These are in-circuit voltages, not individually measured resistance tolerances; probe loading and other leakage paths not ruled out. Carry forward hardware replacement and subsequent multi-point calibration/settling checks. No firmware calibration adjustment now.
