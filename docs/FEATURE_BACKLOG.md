# Feature backlog — Strobe main firmware
2026-12-12. Proposed M identifiers from reviewed main dev source and companion HMI S01–S26 backlog. No new implementation claims.
| ID | Feature | Scope / status |
|---|---|---|
| M01 | Build/source hygiene | Independent ARM compile/link/size, native tests, remove tracked generated files separately; first |
| M02 | Joint interface contract | Versioned requirements and freeze gate; first |
| M03 | UART transport/codec | Bounded framing, CRC, recovery, DMA ownership, counters, session/version |
| M04 | Host simulator and vectors | Deterministic scenarios, cross-repo conformance before flash |
| M05 | Intermediate operational main build | Retain existing physical output and genuine measurements; additional dummy telemetry only, explicit per-field provenance; regression and isolated joint acceptance |
| M06 | Startup and ADC | ADC1 mismatch, scan coherence, bounded waits; S11 |
| M07 | Pulse generation | Review timer/PWM routing, atomic updates, phase/overflow; S04/S26 |
| M08 | Main control state | Safe startup, explicit arm/disarm, link-loss shutdown, independent safeguards; S08 |
| M09 | Parameter transactions | Full validation, accepted/configured values and ACK/limits; S07 |
| M10 | Fault/protection | Collector/overcurrent/overvoltage, latch/clear preconditions, independent protections; S03/S09 |
| M11 | Real measurement validity | Calibration, timestamp, event vs periodic, uncertainty; S16/S25 |
| M12 | Energy/power estimate | Fixed-point precision, effective capacitance, BUS/BRES, estimate labels; S25/H56 |
| M13 | Supply integration | Actual supply control/feedback, voltage/current/power, hardware dependent; S01/S02 |
| M14 | Event/timing statistics | Actual timing, confirmed flash/misfire counts and cumulative energy only with adequate sensing; S12/S13 |
| M15 | Off-pulse collector data | Validate/expose; S14 |
| M16 | Main diagnostics | Firmware/reset cause/counters, watchdog after safe reset review; S10/S18 |
| M17 | External trigger | Hardware/routing dependent; S05 |
| M18 | Waveforms | Optional bulk extension, bandwidth/buffering; S15 |
| M19 | Optical/temperature | Sensor dependent; S06/S19 |
| M20 | Final production integration | Remove dummy sources, validate real acquisition/control, joint integration |
| M21 | Disconnect fault investigation | S26 open, independent inhibit; no energized disconnect |
First milestone M01–M05, with prerequisite fixes reviewed as needed. Define M08/M09 contract early; retain existing physical functionality in intermediate build, not an output-disabled replacement. Host simulator for simulated fault/control states. Real unsupported capabilities remain unavailable, no invented safety state. Remaining main production work after HMI development. No output safety certification implied.
