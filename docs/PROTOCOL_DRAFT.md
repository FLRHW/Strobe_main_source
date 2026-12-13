# Inter-board protocol — fixed-layout Draft B (FROZEN 2026-12-13)

## 2026-12-13 — FROZEN: Draft B inter-board interface; owner hardware acceptance 13/13 PASS

**Decision:** Freeze the active Draft B wire contract for HMI development, effective 2026-12-13. This is scoped interface acceptance, not production/system safety certification. This record supersedes all earlier pending-freeze, pending reset, startup overflow, pull-up modification and transient recovery acceptance notes. Owner reported all 13 checklist results PASS:
1. Additional 10 kΩ fitted from U81 INB to SL3.
2. R98 unpopulated.
3. Main-board ST-LINK programming including Connect under reset.
4. Width, frequency and supply requests behave as expected.
5. Capacitance changes acknowledged correctly.
6. Communication functional across representative operating settings.
7. HMI-only restart: main uptime continues increasing, non-default capacitance retained.
8. Main-only restart: HMI uptime continues increasing, retained HMI capacitance accepted by main.
9. Both boards restart: nominal 400 µF restored (current behavior; future persistence requirement unchanged).
10. No startup RX ring overflow.
11. Invalid B/I counter stable after startup.
12. Automatic recovery from occasional UART noise.
13. BUS and IPEAK remain visible during naturally observed brief UART noise.

Owner previously confirmed R62 unpopulated. R701 10k retained per intended modification; exact fitted values/measurement trace not independently inspected. Physical cause of UART NE and previous unexpected reset/disconnect behavior not established by these tests. Exact flashed commit IDs not explicitly supplied by owner; accepted firmware baselines inferred from agreed build/reflash sequence and repo history, not read back from targets. Hardware results are owner-reported; not lab instrumentation or exhaustive qualification.

**Baseline:** main firmware source 4d0e7f79ff52d06ceb260c3d72bb75c60951b55e, CI https://github.com/FLRHW/Strobe_main_source/actions/runs/49094929916 (FLASH 20952/65536 B, static SRAM 3600/32768 B); HMI firmware source 55622babb7562e9f6c13123f2639d7b267054f4b, CI https://github.com/FLRHW/Strobe_HMI_source/actions/runs/49102703300 (FLASH 54912/63488 B, static SRAM 20504/32768 B, calibration page protected). HMI host-test gate 7e77ab8e330e1599e036067725ac348aa4ad5a5e, CI https://github.com/FLRHW/Strobe_HMI_source/actions/runs/49104242888 PASS all five groups and full ARM build, zero warnings. Shared wire header blob ec9f8e6e09822db8bf38ccfa4ef6d2dbcbfe982e verified identical. Subsequent changes only docs/host test infrastructure, no embedded source changes. No generated binaries. No new reflash required for freeze.

**Frozen scope:** canonical main docs/PROTOCOL_DRAFT.md (historical filename retained), numbered sections 1–8 and this freeze record: 115200 8N1; COBS zero delimiter; CRC16/CCITT-FALSE; 12-byte header; maximum 128 wire bytes; SETTINGS 0x35 (18 payload, 34 wire, nominal 10 Hz); TELEMETRY 0x36 (110 payload, 126 wire, nominal 20 Hz); DIAG 0x33 (40 payload, 56 wire, nominal 1 Hz both ways). Field offsets, widths, units, bounds, masks/provenance, two acquisition groups, session/request correlation, capacitance fields, freshness/recovery semantics frozen. Actual rates may jitter, no per-pulse completeness guarantee. Reserved CONTROL 0x34 remains inactive, no arm/clear/reset action or production authority approved. Do not reinterpret fields, silently change layout or add fallback legacy parsing. Incompatible extensions use new explicitly coordinated format ID after review, update docs/golden vectors/host integration and repeat relevant paired tests. Compatible internal improvements permitted with regression tests. Freeze does not preclude future reviewed extensions.

**Next:** HMI Stage 4A (H21/H22/H23/H24 plus H39 requested/configured acknowledgement and H56 cap UI as appropriate): raw telemetry-derived display with true valid/SIM/EST/overrange/sample age distinctions, strict session/request/result/tuple correlation, separate configured versus actual output, no false safety indication. Existing CAP ACK only matching accepted cap; current HMI1 format preserved. Then 4B USB streaming/diagnostics, 4C font/resource optimization as measured, 4D history/graphs/statistics, 4E persistence/presets. Capacitance persistent across full power cycles remains explicit future requirement independent of ordinary setpoints; current fallback 400 µF. Main storage/reconciliation and safe restored-config policy later. Main safe startup, deliberate arm/disarm, link-loss pulse inhibit with monitoring retained, independent hardware inhibit, protections, physical timer/acquisition validation, S26 disconnect behavior and U81 push-pull NRST contention review remain outstanding. No automatic re-enable on reconnect planned. Do not mistake link or ACK for safety. Do not intentionally reproduce noise on energized equipment; any further physical reset/disconnect work only with HV isolated/discharged verified safe and independent inhibit.

M02 interface freeze complete; M03 scoped functional link accepted; M04 minimum host integration complete (interactive simulator/real UART hardware not included); M05 intermediate functional acceptance as reported, not full physical timing/protection regression. No firmware changes or additional tests run in this documentation-only freeze.

---

## 2026-12-13 — interface hardware acceptance and future persistent capacitance requirement

Owner reports PASS for width/frequency/supply requests, capacitance acknowledgement, both boards restarting to nominal 400 uF (current draft B behavior), and communication across representative settings. Independent HMI-only and main-only reset initially unverified. Attempted HMI-only restart subsequently resulted in 400 uF and MAIN uptime reset to 0; display uses accepted main sender uptime, not HMI uptime. Consistent with both boards restarting (assuming prior capacitance differed from 400 uF); not conclusive evidence of an independent HMI reset failure. Reset method, prior value, exact flashed revisions and independent power/reset isolation unconfirmed. Both independent reset scenarios remain hardware-unverified; host conformance scenarios passed. No requirement to disconnect energized equipment; any further reset tests only with HV isolated/discharged verified safe and independent inhibit.

Owner adds explicit FUTURE REQUIREMENT: user-configured discharge-bank capacitance shall persist across reboots/power cycles, including a complete system power cycle. This supersedes the temporary both-reset nominal 400 uF behavior as the eventual acceptance criterion, but not current firmware behavior. Scope: capacitance independently of ordinary width/frequency/supply setpoints; no automatic restoration/arming of physical output or other operating presets implied. Main must obtain correct restored configuration for its energy/power estimates, with a defined valid/unknown/fallback policy and reconciliation on one-sided resets or conflicting records. Nonvolatile storage ownership (main/HMI/both), write endurance, validation, interrupted-write behavior, migration and reset synchronization to be designed in persistence increment; no automatic claim that restored value is physically verified or suitable for protection. Existing two capacitance fields and transaction semantics appear sufficient; no packet expansion needed solely for persistence. Plan with HMI Stage 4E/H56 and main M12/M09 as applicable; retain current 1–60000 uF range and 400 uF nominal fallback until separately reviewed. No firmware implementation or new testing in this update. Wire layout freeze may be scoped independently of this deferred behavior; independent-reset hardware verification and physical NE/root cause remain explicitly outstanding; no production safety acceptance implied.

---

## 2026-12-13 — reconciled candidate contract (not yet frozen)

Active wire layouts and IDs unchanged from draft B. Main deployed candidate source 4d0e7f79ff52d06ceb260c3d72bb75c60951b55e, HMI recovery source 55622babb7562e9f6c13123f2639d7b267054f4b. Numbered sections below reconcile actual HMI soft-loss behavior, main transport behavior, configuration/transaction acknowledgements, diagnostic counters, reset behavior and unsupported functionality. They supersede historical proposals and notes. HMI retains raw 110-byte snapshot but current HMI1 is clipped integer view; strict whole-tuple ACK and full provenance UI are Stage 4 work. Host-only integration gate passed at HMI 7e77ab8e330e1599e036067725ac348aa4ad5a5e, CI https://github.com/FLRHW/Strobe_HMI_source/actions/runs/49104242888. Host simulator uses pinned main pure logic and actual shared codec and HMI helpers, not the peripheral runtime. Hardware acceptance remains separate. No firmware source change, no safety certification.


## 2026-12-13 — Draft B capacitance firmware integrated (offline acceptance only)

Exact tested sources: main 4d0e7f79ff52d06ceb260c3d72bb75c60951b55e, HMI 69c8655b2850a57d1b3e372968c7c2fb6bd54c6a. Both dev2-check/capacitance candidates passed native regression and pinned ARM compile/link/size, then fast-forwarded to dev2 using the prior head as lease. Main CI https://github.com/FLRHW/Strobe_main_source/actions/runs/49094929916 : FLASH 20,952/65,536 B (31.97%, 44,584 free, +988 vs A); SRAM 3,600/32,768 B (10.99%, +16). HMI CI https://github.com/FLRHW/Strobe_HMI_source/actions/runs/49094998971 : FLASH 53,508/63,488 B (84.28%, 9,980 free, +764); SRAM 20,344/32,768 B (62.08%, +8). HMI calibration page no ELF load overlap. Static RAM not peak stack. Shared codec, hardware transport and shared wire-test blob hashes identical between repos. No font cuts or generated binaries.

Owner range 1–60000 uF, integer, 400 uF nominal default. Exactly two capacitance fields, SETTINGS format 0x35 18 B payload/34 B wire, TELEMETRY format 0x36 110 B payload/126 B wire, offset 108 configured uF; DIAG unchanged. Main validates transaction, calculates mJ/mW with checked 64-bit intermediates, invalidates stale estimates after accepted cap change, rejects invalid voltage ordering or unrepresentable power; cap-only change does not restage physical timer. Bit6 capacitance available, bit7 main has accepted an HMI configuration (may be default, NOT physical confirmation). No added protection or output changes. HMI SET CAP REQ opens integer keypad, lock applies, CAP MAIN/ACK reflects available main value and matching accepted setting. HMI-only reset adopts first main config before TX unless already edited; both reset returns to 400 uF; main-only reset gets HMI's retained runtime request. No NVM capacitance persistence yet; future implementation needs review. Raw mJ/mW kept in snapshot, existing display whole J/W resolution and legacy HMI1 clipped integer values retained, display overrange for POWER/ENERGY. UI rendering, timing, acquisition and reset behavior not bench tested. Native tests cover range ends/invalid values, lock, duplicate transaction, wire golden vector, arithmetic at extremes and power overflow. Full host simulator still pending. Do not mix protocol A/B or legacy boards. No energized testing; HV isolated/discharged verified safe, independent physical inhibit, unresolved S26/startup/link loss. Next M04 and joint isolated acceptance before interface freeze; retain existing safety review requirements. No new safety claims.

---

## 2026-12-13 — owner requirement: main-owned capacitance (historical design decision)

Owner clarified that the main board must know the configured physical discharge-bank capacitance for its own energy/power estimates and possible future refined protection. This supersedes the earlier H56 HMI-only calculation/no-TX plan. Incorporate into both firmware candidates and protocol conformance tests BEFORE paired bench acceptance and interface freeze. Draft A was the previous built wire contract; draft B supersedes it.

Proposed compact extension: u16 capacitance in uF, 1 uF resolution; nonzero representable values are not an approved physical range. Owner-approved initial configuration range 1–60000 uF inclusive; not a validated protection range. New incompatible SETTINGS and TELEMETRY format IDs (proposed 0x35/0x36), no parallel compatibility parser. SETTINGS append requested_capacitance_uF at offset 16, payload 18, wire 34 B. TELEMETRY reuse reserved offset 108 for configured_capacitance_uF, payload remains 110, wire remains 126 B. Owner explicitly declined a separate per-sample capacitance field on 2026-12-13 because capacitance changes are infrequent. DIAGNOSTICS unchanged; maximum wire buffer remains 128 B. Main TX 2576 B/s (22.36%), HMI 396 B/s (3.44%). Proposed state-valid bit6 configured capacitance available, bit7 accepted HMI configuration rather than local nominal fallback (not physical verification).

Main owns accepted configuration and energy/power estimates; HMI requests and displays acknowledged value. Validate transaction atomically, invalid leaves prior setting unchanged, duplicate heartbeat idempotent, no timer restaging solely for capacitance change. Capacitance is an infrequently changed configuration parameter, not per-sample telemetry. On accepted change, invalidate existing energy/power estimates until a new coherent acquisition using the new configuration is available; preserve historical values without retroactive recalculation. HMI may mark configuration changes in history locally; no per-sample capacitance field. Nominal 400 uF fallback initially for legacy estimates, explicitly identified, not confirmed physical capacitance or protection authority. Define reviewed reset/reconnect and persistence policy; no unrelated operating setpoint restoration or output changes. User value is a configuration assumption, not a measurement; future protection requires separately reviewed hardware-specific bounds, verification, safe invalid/unknown configuration handling and independent safeguards. No new protection/output changes authorized here.

Next: revise layouts/vectors and both firmware models, main estimate handling, HMI configuration/ACK and staged UI, boundary/invalid/duplicate/reset and estimate invalidation tests, exact native and ARM compile/link/size checks, then host and isolated joint bench conformance. Documentation-only decision; draft A CI does not validate draft B.

---
2026-12-13. Draft B byte-level contract implemented and offline tested, NOT frozen or hardware validated. Supersedes illustrative packet size in INTERFACE_PLAN.md. Review before coding. Intermediate main retains existing real output/control and genuine measurements; additional fields may be simulated, never used by physical control/protection. No new arm/disarm semantics enabled in this increment. Existing main automatic-start/link-loss limitations and S26 remain open.

## 1. Transport
USART1, 115200 baud, 8N1, full duplex, no flow control. Main telemetry nominal 50 ms (20 Hz), HMI settings 100 ms (10 Hz), diagnostics 1000 ms both directions. No negotiation, legacy autodetection or new-mode probes to legacy hardware. Explicit paired firmware migration with HV isolated/discharged and verified safe, independent inhibit. U81 ISO6741DWR rated 50 Mbps; actual link still needs test. All integers unsigned little-endian; offsets zero-based, no native C structs on wire. Reserved bits/bytes transmit zero. Receivers reject inconsistent measurement masks including reserved bits 13..15 and invalid capacitance flags as specified below. Other reserved fields do not confer capabilities or authority. CRC detects corruption, not authentication or safety.

Decoded frame: 12-byte common header, fixed payload, 2-byte CRC. COBS encode entire decoded frame (standard Consistent Overhead Byte Stuffing, zero-free encoding); append 0x00 delimiter. No extra sync, escaping, length-dependent allocation or CRC table required. CRC-16/CCITT-FALSE (poly 0x1021, init 0xFFFF, refin=false, refout=false, xorout=0); CRC over header+payload before COBS, appended low byte then high. ASCII 123456789 -> 0x29B1. Encoded maximum 128 bytes including delimiter (largest decoded frame below 254 bytes, COBS adds exactly one overhead byte plus delimiter). Empty delimiter ignored; malformed COBS, oversize, bad CRC, wrong type/direction/length discarded entirely; resume at next delimiter. Discard partial frame on explicit RX loss or >25 ms inter-byte gap, resynchronise at delimiter. Never parse partial requests or invoke application from IRQ. RX DMA/queue bounded, immutable completed TX buffer until DMA/UART finished; no blocking recovery or dynamic allocation. Track errors separately. Use wrap-safe scheduling and drop missed TX opportunities instead of bursts.

| Header offset | Type | Field |
|---:|---|---|
| 0 | u8 | Message format ID (below; new ID for incompatible layout) |
| 1 | u8 | Payload length in bytes (exact for known ID) |
| 2 | u16 | Sender packet sequence, shared across its message types, increments per actually transmitted frame, wraps |
| 4 | u32 | Sender uptime_ms, wraps ~49.7 days |
| 8 | u32 | Sender boot token, nonzero if reliably generated; 0 means unknown |

Boot token is a correlation aid, not authentication. Both STM32G431K8 MCUs have hardware RNG (ST DS12589, https://www.st.com/resource/en/datasheet/stm32g431k8.pdf). Use one fresh nonzero 32-bit RNG token per boot, bounded initialization/read with error checks; implemented in both boards; targeted reset testing on hardware pending. No flash writes solely for tokens. If RNG fails use token 0, mark identity unverified and allow diagnostic/telemetry reception only; do not transmit or accept settings transactions with either token zero. Do not silently fabricate tokens or alter already configured physical output on RNG failure; existing legacy safety limitations remain open. On receiver reset or observed boot-token change establish a new sequence baseline. Same-token backwards uptime/sequence is rejected until timeout/rebaseline; a rapid reboot with same/unknown token may be indistinguishable. Main transport loss clears its sequence baseline and settings freshness; HMI soft transport loss preserves its baseline and last accepted snapshot within the original freshness deadline, pauses settings and diagnostic TX until new telemetry, and resynchronises at a delimiter. HMI timeout clears its sequence baseline; observed peer token change immediately invalidates previous snapshot even during recovery. Uptime forward progression tested modulo 2^32; do not treat normal rollover as reset. With unknown/repeated token cannot guarantee detection of every rapid reboot; this is explicitly not sufficient for future arm authority. Validate actual token source and reset semantics before freeze; no future active control until robust session/authority design separately validated. CRC/seq do not prevent replay. Sequence delta modulo 65536: 1 normal, 0 duplicate, 2..32767 observed gaps delta-1, >=32768 out-of-order/ambiguous discard and count; rebaseline after observed token change or endpoint timeout, and on main transport loss (not HMI soft transport loss); no missing-packet count across a rebaseline. First valid frame establishes baseline. Track observed gaps, not physical missed pulses. No retry queue; periodic latest snapshots.

## 2. Message IDs and sizes
| ID | Direction | Payload B | Decoded B | Wire B incl delimiter | Rate |
|---|---|---:|---:|---:|---|
| 0x35 SETTINGS | HMI -> main | 18 | 32 | 34 | 10 Hz |
| 0x36 TELEMETRY | main -> HMI | 110 | 124 | 126 | 20 Hz |
| 0x33 DIAGNOSTICS | both | 40 | 54 | 56 | 1 Hz each |
| 0x34 CONTROL_RESERVED | neither in current build | 12 | 26 | 28 | never transmitted |

No standalone protocol version field or negotiation; type IDs identify exact layouts. Unknown types ignored and counted. Maximum 128 wire bytes; receiver accepts only listed active lengths. Reserved control layout described solely for forward planning, not an executable operation.

## 3. SETTINGS payload (18 bytes)
All following offsets are payload-relative (add 12 for decoded frame).
| Offset | Type | Field |
|---:|---|---|
| 0 | u32 | request_id (1..0xFFFFFFFF, 0 reserved; allocated on first eligible send attempt or changed four-field tuple, skip 0) |
| 4 | u32 | target_main_boot_token (echo observed nonzero token) |
| 8 | u32 | requested_width_us (10..800000) |
| 12 | u16 | requested_frequency_cHz (5..20000) |
| 14 | u16 | requested_supply_V (400..1000) |
| 16 | u16 | requested_capacitance_uF (1..60000) |

Defaults 20 us/100 cHz/600 V/400 uF; current bounds and inherited output behaviour retained. Capacitance is user-supplied configuration, not measured or a validated protection range. Both boards resetting restores nominal 400 uF; HMI-only reset adopts available main capacitance from first accepted telemetry unless already edited, and main-only reset gets retained HMI runtime request after new telemetry. No NVM capacitance storage yet. HMI sends requests only after observing compatible main telemetry; repeat unchanged tuple/ID as heartbeat; no automatic preset restore. On observed main reboot re-establish exchange, not auto-arm. Main validates all fields and complete packet before changing any setting, reject out-of-range tuple atomically rather than legacy per-field clipping (implemented for malformed requests; legal HMI requests unaffected). Require nonzero local and peer boot tokens and exact target token match. On duplicate request ID within same peer session, same tuple idempotent, different tuple invalid. No repeated forced timer update just for heartbeat; confirm legacy physical timing regression. Request_id serial order modulo 2^32, zero skipped; stale IDs rejected; on confirmed new peer session reset request tracking. New tuple accepted and configured at appropriate existing timer update boundary; separate pending vs configured, no implied physical measurement. Rejected request leaves prior settings unchanged. Main may drop wrong target or zero-token settings silently; capacitance-only changes need not restage physical timers. Legacy automatic startup/output continuation are not solved by this protocol.

## 4. TELEMETRY payload (110 bytes)
| Offset | Type | Field |
|---:|---|---|
| 0 | u32 | acknowledged_hmi_boot_token (0 unknown/no peer) |
| 4 | u32 | result_request_id (0 no result) |
| 8 | u32 | configured_request_id (0 not attributable to current HMI session) |
| 12 | u32 | configured_width_us |
| 16 | u16 | configured_frequency_cHz |
| 18 | u16 | accepted_supply_demand_V (not actual output voltage) |
| 20 | u8 | request_result |
| 21 | u8 | limitation_flags |
| 22 | u8 | output_state |
| 23 | u8 | state_valid_flags |
| 24 | u16 | fault_flags |
| 26 | u16 | measurement_valid_mask |
| 28 | u16 | measurement_simulated_mask |
| 30 | u16 | measurement_estimated_mask |
| 32 | u32 | pulse_group_generation |
| 36 | u32 | pulse_group_timestamp_ms |
| 40 | u32 | supply_group_generation |
| 44 | u32 | supply_group_timestamp_ms |
| 48 | u32 | pulse_counter |
| 52 | u32[13] | measurement values, order below |
| 104 | u32 | simulated_generation |
| 108 | u16 | configured_capacitance_uF (1..60000) |

### Measurement values (13 u32 fields)
| Bit/index | Payload offset | Name | Unit per count | Group | Current real availability |
|---:|---:|---|---|---|---|
| 0 | 52 | BUS pre-pulse | mV | pulse | Existing ADC-derived V |
| 1 | 56 | POWER discharge estimate | mW | pulse | Existing estimated W |
| 2 | 60 | IPEAK sampled maximum | mA | pulse | Existing ADC-derived A |
| 3 | 64 | ENERGY discharge estimate | mJ | pulse | Existing estimated J |
| 4 | 68 | BRES post-pulse | mV | pulse | Existing ADC-derived V |
| 5 | 72 | VCOL on-pulse sampled max | mV | pulse | Existing ADC-derived V |
| 6 | 76 | VCOL off-pulse sampled max | mV | pulse | tracked internally; validate before real |
| 7 | 80 | Supply input voltage | mV | supply | future |
| 8 | 84 | Supply input current | mA | supply | future |
| 9 | 88 | Supply output voltage | mV | supply | future |
| 10 | 92 | Supply output current | mA | supply | future |
| 11 | 96 | Actual measured pulse width | us | pulse | future |
| 12 | 100 | Actual measured repetition frequency | cHz | pulse | future |

All unsigned nonnegative; 32-bit max 4294967295 counts. mV/mA/mW/mJ permit later finer acquisition without layout changes; intermediate existing integer V/A/W/J multiplied by 1000 using checked arithmetic; no claim of finer accuracy/resolution. POWER/ENERGY retain estimated provenance; draft B calculates mJ/mW using configured capacitance, integer ADC-derived V and configured frequency, with 64-bit intermediate arithmetic and invalid masks on overflow. Actual timing not timer demand; supply actual not BUS or demand substitute. Do not silently saturate values to display limits; invalid on conversion overflow, distinguish display overrange. Unknown values zero on wire but validity bit clear. Bits13..15 reserved. Valid bit means sample available and representable, not calibrated accuracy. Simulated and estimated masks subset of valid, may overlap; never mark dummy as real. Genuine measured or estimated fields separate from synthetic; existing real fields cannot be overwritten by dummy. HMI labels SIM/EST, USB/history preserves masks; dummy excluded from real statistics and lifetime totals. Invalid mask inconsistency rejects telemetry. Actual output/fault/ack fields not simulated in operational intermediate build.

Pulse/supply group generation increments once per new coherent genuine group acquisition, not every packet; timestamp is sender uptime at acquisition completion (wrap-safe). Unavailable group has no valid genuine bits; generation/timestamp ignored. All valid genuine fields in a group must correspond to same snapshot; future independently measured field that cannot meet grouping requires explicit semantics review. Pulse derived estimates share generation; repeated snapshots not new pulses. Simulated_generation increments on new synthetic snapshot; synthetic data uses frame uptime for scenario/history time, not real group acquisition timestamp. Zero generation is legitimate after wrap; valid mask decides presence. Pulse counter is count of completed main drive pulses since boot, NOT confirmed optical flashes; valid flag required, wrap modulo 2^32, never add simulated counts to real lifetime. Intermediate may leave new counter unavailable until reliably implemented. HMI telemetry stale at 1000 ms without accepted TELEMETRY; main settings-link stale at 1000 ms without valid SETTINGS (including unchanged heartbeat); DIAGNOSTICS never refresh these application timers. Separate transport reception and acquisition age. Main settings-link timeout is reported only in intermediate build; no new physical shutdown behavior implied. HMI soft transport loss retains the last accepted snapshot only up to its original 1000 ms deadline; RX RECOVERING while resynchronising, pause new SETTINGS/DIAG TX until accepted telemetry. Explicit invalid bits replace prior valid values immediately; peer token change clears old snapshot. CRC/frame failures discarded and counted without refreshing freshness. Do not assert strict current ACK while recovering, stale, or until fresh telemetry matches the current transaction. Main retains last request-ID/tuple ordering and last reported configuration/result on loss/timeout; no dedicated live settings-link flag. Fresh telemetry reporting a matching result confirms the request was processed, not that the HMI-to-main path is currently healthy. Pulse sample may legitimately remain unchanged at 0.05 Hz; do not apply 1s link timeout to pulse acquisition. Show sample age; supply acquisition freshness threshold and optional per-field age limits to be agreed with acquisition implementation; no stale data treated as new. Graph history stores timestamped genuine/synthetic separately, gap on link loss, no repeated pulse samples counted in statistics.

### Request result enum
0 NONE, 1 PENDING (validated, not yet configured), 2 CONFIGURED, 3 CONFIGURED_LIMITED, 4 REJECTED_RANGE, 5 REJECTED_SESSION, 6 REJECTED_ID, 7 REJECTED_STATE, 8 UNSUPPORTED. Other values unknown, do not infer success. result_request_id identifies latest processed request; configured_request_id identifies tuple currently configured, may differ if pending/rejected. Configured tuple valid flags independent of result. Strict whole-tuple ACK (Stage 4A reference consumer, not yet implemented in HMI) requires fresh non-recovering telemetry from observed nonzero main token, nonzero local HMI token matching offset 0, both result and configured IDs matching current request, CONFIGURED or CONFIGURED_LIMITED, corresponding validity flags, expected configuration and consistent limitation flags. For limited width show requested versus configured width and reason; no equality requirement for limited field. Existing CAP ACK merely means fresh reported configured capacitance matches HMI value and bit7 set, not whole-tuple ACK. Neither ACK proves measured output or continuing bidirectional communication; unknown token cannot establish strict session correlation. Width limiting reason bit0 existing width limit, bit1 frequency limitation reserved for future validated implementation, bit2 supply limitation reserved; bits3..7 reserved. HMI original request retained; no actual pulse measurement inferred from configured result.

### State fields
output_state: 0 UNKNOWN, 1 OUTPUT_DISABLED (main reports software-disabled), 2 OUTPUT_ENABLED (pulse generator enabled, not instantaneous drive level), 3 FAULT_INHIBITED. These are software-reported states, never proof of electrical safety. Intermediate reports only state it can substantiate; unsupported state UNKNOWN.
state_valid_flags: bit0 configured width valid; bit1 configured freq valid; bit2 accepted supply demand valid; bit3 output state valid; bit4 fault monitoring/report valid; bit5 pulse counter valid; bit6 configured capacitance available; bit7 HMI configuration accepted (not physical verification). If state/fault not valid, state UNKNOWN/fault flags zero, not no-fault indication. fault_flags provisional assignments: bit0 collector overvoltage, bit1 overcurrent, bit2 bus overvoltage, bit3 bus undervoltage, bit4 supply fault, bit5 link-loss inhibit, bit6 internal fault, bits7..15 reserved. Fault bit only asserted by actual implemented monitoring; no simulated hardware fault in intermediate. Fault-valid means supported reporting, not coverage of every possible fault; capability/production validation needed. No arm, disarm or clear-fault actions implemented by this draft.

## 5. DIAGNOSTICS payload (40 bytes, both directions)
| Offset | Type | Field |
|---:|---|---|
| 0 | u8 | firmware_major |
| 1 | u8 | firmware_minor |
| 2 | u8 | firmware_patch |
| 3 | u8 | build_flags: bit0 development dummy capability present, bit1 host simulator, bit2 reset cause valid; others reserved |
| 4 | u16 | capabilities |
| 6 | u16 | reset_cause bitmask |
| 8 | u32 | accepted valid RX frame count |
| 12 | u32 | CRC failures |
| 16 | u32 | COBS/framing/oversize errors |
| 20 | u32 | length/type/direction errors |
| 24 | u32 | UART/DMA/queue loss events |
| 28 | u32 | observed sequence gaps |
| 32 | u32 | duplicates/out-of-order frames |
| 36 | u32 | link timeout transitions |

All counters since local boot, unsigned wrap; count categories once per rejected frame where applicable; transport loss events not an exact lost-packet count: full queue increments per discarded byte; UART flag groups and DMA transfer errors also contribute. Multiple losses may coalesce into one HMI RX error notification; individual hardware flags may overlap. Valid RX includes accepted transport frames (including DIAG), not necessarily application-accepted requests. Sequence gaps count observed missing sequence positions, excluding rebaselines. Known type with wrong direction/length count length/type; CRC valid and known layout then application rejection not a framing error. Capabilities bits: 0 explicit arm/disarm implemented, 1 fault reset implemented, 2 adjustable physical supply control implemented, 3 actual output state reporting implemented, 4 actual fault reporting implemented, 5 real completed-drive-pulse counter implemented; 6..15 reserved. Set only for implemented and validated functionality, not dummy values; HMI UI also requires fresh valid status. HMI sender capabilities zero initially (main-oriented bits), local version shown directly. reset_cause bits0 power/brownout, 1 external reset pin, 2 software reset, 3 independent watchdog, 4 window watchdog, 5 low-power reset; multiple possible, reserved remaining; validity flag needed. Diagnostics optional for display; does not authorize operation or prove safety.

## 6. CONTROL_RESERVED payload (12 bytes)
Reserved ID 0x34, never transmitted or dispatched in intermediate firmware. Proposed fields offset0 u32 target main boot token, 4 u32 transaction ID, 8 u8 opcode (all values currently unassigned), 9..11 reserved zero. Reject/ignore without side effect. Do not implement actual control actions until main-owned preconditions, authority, replay/session and ack semantics independently specified and validated; allocate new ID if layout changes. No dynamic TLV or waveform parser. Optical/temperature/waveform extensions deferred; new ID only when needed.

## 7. Bandwidth and resources
At 115200 8N1 = 11520 B/s/direction. Main TX 126*20+56=2576 B/s =22.36%, 126-byte packet 10.94 ms; HMI TX 34*10+56=396 B/s =3.44%. At 50 Hz main TX 6356 B/s =55.17%. Both directions independent, not added against one capacity. Keep 20 Hz initially. Static buffers sized from max frame, e.g. 128-byte decoded/encoded staging and bounded RX circular DMA; exact RAM/flash only after measured builds. No parallel legacy stack in new mode. HMI display up to 10 Hz, graph/history 2–5 Hz, USB up to telemetry rate; avoid full redraw each frame. Firmware memory baseline HMI 50752/63488 app flash and 19352/32768 SRAM; main draft B app flash 20952/65536 B, SRAM 3600/32768 B; latest HMI recovery app flash 54912/63488 B, SRAM 20504/32768 B. Proposed font reduction separate.

## 8. Conformance and freeze
Freeze acceptance completed as documented in the authoritative record above. Retain group semantics, units, result/flags, boot token source/fallback and stale policy. Golden vectors in portable test source (CRC check above plus full COBS frame vector implemented), cross-codec tests both directions, known lengths, min/max and overflow, malformed/zero/truncated/extra/corrupt frames, unknown type, loss/resync, duplicate/wrap/reboot/timeout, invalid mask, unsupported control, no side effects on rejected requests, genuine vs dummy separation, legacy physical control/measurement regression. Host simulator first; ARM exact compile/link/size both repos with zero generated binary commits/uploads; isolated bench before freeze. No claim of physical output safety or compatibility before verification.

### Preliminary golden SETTINGS vector
Offline generated example using original defaults; sender token 0x12345678, target token 0x87654321, sequence 1, uptime 100 ms, request ID 1. Capacitance 400 uF; CRC 0xD78A. Decoded 32 B:

```text
35 12 01 00 64 00 00 00 78 56 34 12 01 00 00 00 21 43 65 87 14 00 00 00 64 00 58 02 90 01 8A D7
```

COBS wire 34 B including delimiter:

```text
04 35 12 01 02 64 01 01 06 78 56 34 12 01 01 01 06 21 43 65 87 14 01 01 02 64 07 58 02 90 01 8A D7 00
```

Generated using short JS CRC/COBS routines, CRC check string verified; shared native golden vector test passed. Do not transmit vectors to live legacy hardware.

## Previous draft A implementation status (historical)
The paired code now implements fixed framing and field storage as documented, subject to bench validation. See SESSION_STATE for exact revisions, CI, memory and limitations. Main target uses original -O0; HMI -Og. Diagnostics HMI TX only after accepted compatible telemetry. Main TX nominal rates deferred during pulse/post-pulse acquisition, so regular cadence not guaranteed. Main result fields report software configuration, not measured output; invalid output/fault/count fields zero, capabilities zero, reset cause unavailable, version 2.0.0 draft placeholder. Nonzero boot tokens required for settings, hardware RNG bounded and not yet tested on target. Frame validation rejects reserved high measurement mask bits in this draft. Valid in-range tuple idempotency tested in pure request model; wrong target token silently drops (no side effect), not a new output action. Main sample generation/timestamp available on completed existing pulse measurements; supply group not yet genuine, seven new dummy fields separate, no data/control crossover. Real per-field freshness, output state/counters/fault semantics and production features still pending. No active CONTROL implementation, no legacy transport fallback. Shared codec and hardware transport byte-identical, native golden/fuzz/roundtrip tests passed; host simulator and physical integration pending. No new physical safety behaviour or assurance. Do not use these builds in an operating legacy pair.


## 2026-12-13 — capacitance candidate implementation (pending CI)
Owner sets initial permitted configuration range 1–60000 uF inclusive. Draft B candidate implements two fields only: SETTINGS ID 0x35, length 18; TELEMETRY ID 0x36, length 110, offset 108 configured capacitance. Default 400 uF, bit6 value available, bit7 accepted from HMI (not independent confirmation of physical capacitance or explicit user verification). Main uses mJ/mW estimates with 64-bit intermediates, power invalid on overflow, no new protection or output-control feature. Capacitance change invalidates prior estimates; pulse-start capacitance must match configured value when calculating. Cap-only changes do not restage pulse timer. Volatile configuration only for this increment; persistence remains later. Candidate not yet CI/bench validated; original dev2 remains authoritative until successful paired verification. No generated binaries or hardware change.
