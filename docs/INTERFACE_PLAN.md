# Inter-board interface programme — draft, not frozen

2026-12-12. Owner authorises coordinated interface redesign to minimise main-board reflashes. Owner explicitly requires the intermediate main firmware to RETAIN existing physical output control and real measurements; dummy data is only for additional fields needed by HMI development. This supersedes the earlier proposal to make the intermediate main build output-disabled. No new wire format or runtime behaviour is implemented here.

## Strategy
1. Review both backlogs and agree the complete extensible v1 contract: fields, units, quality, capabilities, state/transaction semantics, framing and golden vectors.
2. Establish independent main ARM compile/link/size gate and source hygiene; implement matching codecs on both boards and host-side interoperability tests.
3. Intermediate main build: migrate the interface while retaining existing physical output control and existing genuine measurement functions. Use synthetic values only for additional, not-yet-implemented telemetry fields. Verify regression and protocol compatibility in isolated low-voltage tests before considering normal operation. Freeze the interface after joint acceptance. Any safety-relevant behavioural changes require explicit review and separate validation; do not silently alter pulse timing/control under the guise of protocol migration.
4. Continue HMI-only development against the frozen interface and intermediate main firmware. Use a PC simulator for repeatable edge/error scenarios; an optional output-disabled bench simulator is a separate tool, not a substitute for the operational intermediate build.
5. Complete main production firmware: implement remaining real acquisition, control/protection and diagnostics, remove dummy sources, final joint validation. Aim one planned intermediate main flash and one final main flash, not a guarantee.

## Contract candidates — not assigned wire IDs
| Family | Required semantics |
|---|---|
| Identification | Protocol major/minor, firmware build identity, role, session/reset identity, capabilities; explicit development/production identity |
| Heartbeat | Sender sequence, uptime, transport freshness distinct from acquisition freshness, diagnostic counters |
| Settings request | Width us, frequency centihertz, supply V; current ranges initially unchanged; transaction ID, atomic validation, rejection reason |
| Acknowledgement | Echo request ID, accepted/configured values, limitation reason; measured actual values separate; unsupported supply feedback invalid |
| Measurements | Per-field availability/quality/provenance (REAL, SIMULATED, UNAVAILABLE; estimates explicitly distinguished), acquisition age/time and generation/event ID; BUS before pulse, BRES after, IPEAK, VCOL on/off, energy/power estimate, documented units/scaling |
| Optional fields | Effective capacitance, actual supply voltage/current/power, measured timing, event counts, confirmed flash/misfire, optical/temperature where supported |
| State/fault | Real main-owned state/availability, faults/latches, reset cause, counters; unknown distinct from off; software-reported status not proof of electrical safety |
| Control | Separate settings and future arm/disarm/fault reset; define transaction/session/duplicate/retry semantics; unsupported commands explicitly rejected; real control/protection features require separate validated implementation |
| Bulk extension | Optional waveform/event detail mechanism, not continuous acquisition in initial version |

Retain physical UART initially. Current 9600 8N1 allows 960 bytes/s/direction; a 96-byte frame at 5 Hz uses 50% before other traffic. Evaluate higher baud against link integrity. Bounded binary frames, explicit LE fixed-width encoding, version/type/length, CRC16/32, delimiter/escaping or robust sync+length, safe DMA ownership and bounded resync; no native struct transmission. Exact baud, format, IDs, CRC, maximum lengths, cadence, scaling, timeout and sequence semantics TBD. No probing legacy main with arbitrary new frames; explicit coordinated migration with HV isolated.

## Mixed genuine and development telemetry
Existing real acquisition remains source of existing measurements. Added synthetic fields use separate data source, explicit per-field provenance and development capability flags. Never overwrite genuine values, present dummy values as measured, feed dummy data into physical control/protection or falsely acknowledge a hardware action. Unsupported actual control state/fault status remains unavailable; synthetic fault scenarios tested with separate host simulator. HMI visibly labels simulated fields and USB/history retain provenance; exclude dummy values from real statistics/lifetime counters and safety decisions. Production build removes dummy sources. Host simulator exercises normal/ramp, bounds, missing/stale, unit thresholds, malformed frames, reset/reconnect, rejected requests, repeated event IDs and optional capabilities without reflashing. No runtime route from simulation scenarios to physical actuation. Existing physical output retention is not a safety certification: S26 and automatic-start/link-loss issues remain open, test with HV isolated/discharged and verified safe, independent inhibit as appropriate; no energized cable disconnect.

## Freeze gate
Versioned spec, shared golden vectors, native tests, host interoperability, both exact ARM builds/link/size, no generated binaries committed/uploaded, isolated joint UART regression including current physical control signal behaviour and genuine measurements under safe bench conditions. Verify mixed provenance end-to-end and unavailable capabilities. Record exact commits and owner results before freeze. Main owns physical control/protection; HMI lock is edit prevention only. No automatic setpoint restoration or new USB write/arm capability without separate review.
