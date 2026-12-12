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

## Approved compact protocol direction and hardware UART review (2026-12-12)

Owner accepts the compact protocol proposals: four fixed message families (settings request, telemetry, diagnostics, reserved future control), no automatic version negotiation or multi-version compatibility stack; use format/type identifier changed for incompatible layouts, explicit coordinated firmware pairing. Firmware version and limited (proposed 16-bit) optional control capability bits in slow diagnostics, no complex discovery. Retain packet sequence, timestamps, measurement generation/event counter, validity and per-field provenance, requested/accepted/configured settings and request ID, output status, fault flags and pulse counter. Unknown actual controls/status unavailable; synthetic fields never feed real control/protection. Include existing six measurements plus provision for off-pulse collector peak, actual supply input/output voltage/current and actual measured width/frequency; derive BUS-BRES, statistics and power from appropriate genuine inputs where semantics permit, defer optical/temperature/waveform data and reserve IDs rather than implementing speculative parsers. No dummy overwrite of genuine values. Exact field widths/units, format IDs, framing/CRC parameters, reset/session semantics, transaction state and full packet sizes still to be specified; earlier 65-byte telemetry budget illustrative, not a frozen layout. Proposed CRC16, 115200 baud 8N1, 20 Hz telemetry, 10 Hz request/heartbeat, 1 Hz diagnostics; consider higher rates only with demonstrated need, measured CPU/RAM and link reliability. Separate sample generation from packet cadence; display up to 10 Hz, history/graph 2–5 Hz as initial proposals, USB up to telemetry rate. No live protocol change yet.

Owner notes 20 cm flat cable and isolation. Read-only schematic/BOM review: Strobe_main hardware main 6e4a8249ee9d539d80dabb26309ed2f584312691, dev2 1eb8e7560326436cefbc5d237468b9c14c9573ed, Optical_isolation.kicad_sch; main BOM identifies U81 TI ISO6741DWR (capacitive 3/1 digital isolator, not phototransistor optocoupler); UART LV_TX->HV_RX via R91/R90 0R, HV_TX->LV_RX via R96/R97 0R, separate SH3/SH0 and SL3/GND domains, C82/C83 100n local decoupling; U80 ISO1541 is SWD, not UART. HMI hardware main 3300193d58462528d8591c5fdaa23342084b84a2 HMI.kicad_sch J701, main Block Diagram.kicad_sch J2. HMI cable UART TX pin7 and RX pin9, GND pin5; main corresponding J2 pins7/9 connect LV side. Verify fitted parts/revisions and actual cable orientation/continuity if different. TI product https://www.ti.com/product/ISO6741/part-details/ISO6741DWR specifies 50 Mbps max, typical 11 ns propagation delay, default high variant (not F). 115200 bit 8.68 us, 434x below isolator rated signaling rate; 115200 reasonable initial design target, not whole-link qualification. Fast edges, cable return/EMI, supply/reset behaviour, receive DMA/overrun and CRC/sequence error counts still require bench validation. Do not bridge isolation with grounded scope probes or energized cable disconnection; test with HV isolated/discharged verified safe, independent inhibit. No hardware changes.

Intermediate main retains existing physical output and genuine measurement functionality as explicitly required; production features later. Exact target build/size and native tests both boards before runtime integration, no generated binaries/artifacts. HMI baseline 50,752/63,488 B app flash, 19,352/32,768 B SRAM; font reduction potential ~7,360 B before mapping overhead, not measured. Main build baseline still pending. This is a documentation-only decision record; next draft exact field table/frame contract and offline conformance/host test design, then build infrastructure. No reflash needed.
