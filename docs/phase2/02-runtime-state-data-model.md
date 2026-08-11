# Runtime State and Data Model

## Purpose

This document defines the implementation-ready authoritative Runtime State model for the STM32F407 Master Weather Gateway.

It defines state domains, designated writers, fixed capacities, measurement representation, LoRa-node registration and communication state, wired-sensor state, coherent snapshots, synchronization, counters, overload behavior, diagnostics, and resource bounds.

Runtime State contains current application state only. It is not a historical log, command queue, protocol packet store, HTTP workspace, or persistent configuration store.

## Confirmed Architecture Inputs

- Master MCU is STM32F407VGT6 with 192 KiB SRAM including CCM RAM.
- The Runtime State Module is passive and creates no task.
- Exactly five application-owned tasks exist.
- Each authoritative state domain has one designated writer.
- Readers obtain coherent snapshots before longer processing.
- Shared-state protection is never held during JSON formatting, TCP transmission, Flash operations, LoRa transmission, RS-485 waits, or other blocking work.
- Master indoor ambient measurements originate from the onboard SHT31.
- Wired measurements originate through RS-485 and remain distinct from the onboard master measurement.
- Remote measurements originate from heterogeneous LoRa nodes.
- All measurement records are validated before current-state acceptance; only due Master SHT31 records are additionally eligible for Master-local historical logging.
- Unsupported fields are omitted from public JSON.
- Supported/installed but currently invalid fields are represented as JSON `null`.
- Numeric zero is a valid measurement.
- Slave measurement timestamps are preserved and are not replaced by gateway reception time.
- Monotonic FreeRTOS time is used for reception age, acquisition age, online/offline state, and deadlines.
- RTC calendar time is used only for retained human-readable measurement time and related time context.
- No per-node or per-sensor dynamic allocation is permitted.
- At each independent Master history deadline, Sensor task snapshots latest coherent SHT31 Runtime State, releases the mutex, and creates one immutable event. Storage persists that event and never reconstructs it from later state. Remote history never enters Master storage.

## Responsibilities and Ownership

The Runtime State Module provides:

- statically allocated authoritative state storage
- bounded designated-writer update functions
- bounded coherent snapshot functions
- fixed-capacity registry lookup and allocation
- generation and diagnostic counters
- no independent execution, retries, timing loop, persistence, or hardware access

### State-Domain Inventory

| Domain | Contents | Designated writer | Typical readers |
|---|---|---|---|
| Master measurement | Latest accepted onboard SHT31 values, validity, timestamp, acquisition time, generation | Sensor + RS-485 Task | Network / HTTP, Storage event producer, Supervisor diagnostics |
| Wired sensors | Fixed registry, capabilities, latest accepted measurements, validity, acquisition/reception time, communication state | Sensor + RS-485 Task | Network / HTTP, Supervisor |
| LoRa nodes | Fixed registry, capabilities, latest accepted measurements, packet metadata, communication state, fixed-cadence status, counters | LoRa Task | Network / HTTP, Supervisor, Storage + OTA workflow |
| Time context | RTC validity, last observed/corrected calendar context, discontinuity state | System Supervisor Task | Sensor + RS-485, LoRa, Network / HTTP, Storage |
| Supervision and fault summary | Readiness, degraded/fatal state, task progress summary, watchdog-inhibit reason, reset-pending state | System Supervisor Task | Network / HTTP, local diagnostics |
| PE1 indication | Requested indication mode and current logical indication state | System Supervisor Task | Local diagnostics, Network / HTTP |
| Isolated outputs | Requested/applied state, operation state, fault/confirmation state, generation | Sensor + RS-485 Task | Network / HTTP, Supervisor, local diagnostics |
| Protected RS-485 sensor power | Requested/applied power state, transition state, fault state, generation | Sensor + RS-485 Task | Network / HTTP, Supervisor, local diagnostics |

No reader or request-ingress task directly modifies another task's state domain. Cross-domain changes are requested asynchronously through the owning-task command path defined in `01-freertos-runtime-design.md`.

The time-context writer assignment is a Phase 2 decision: System Supervisor owns the application-visible RTC-derived context because it owns local maintenance requests, controlled system state, and readiness reporting. Exact RTC hardware access and correction workflow remain coordinated with `06-storage-logging-time.md`.

## Fixed Capacities

Version 1 product capacity is confirmed as four LoRa nodes and four wired RS-485 sensors. Both registries remain fixed-size and statically allocated.

| Capacity | Version 1 provisional bound | Reason | Status |
|---|---:|---|---|
| LoRa nodes | 4 | Confirmed Version 1 product capacity | Confirmed |
| Wired RS-485 sensors | 4 | Confirmed Version 1 product capacity | Confirmed |
| Weather fields per source | 18 optional numeric fields | Matches the complete current Version 1 slave-field list | Confirmed |
| Master weather fields | 2 numeric fields | Onboard SHT31 temperature and humidity | Confirmed |
| Isolated outputs | 4 | Fixed board hardware | Confirmed |
| Full-system public snapshot | 1 master + 4 LoRa + 4 wired sources plus summary metadata | One bounded snapshot workspace | Confirmed direction; public wired representation owned by `05` |
| Concurrent snapshot builders | 1 Network-owned full snapshot workspace plus bounded small diagnostic snapshots | Network task serializes its own response construction; other readers use scoped snapshots | Confirmed direction; final workspace count reviewed in `05` |

Capacity exhaustion shall never allocate additional entries dynamically. It shall reject registration/admission, increment diagnostics, preserve existing entries, and continue processing already registered sources.

Changing LoRa/wired capacity requires Runtime State RAM, HTTP workspace, transaction capacity, and communication-timing recalculation. It does not change Master SHT31 history rate or retention.

## Supported Weather Fields

The Version 1 optional field set is assigned stable internal field indices independent of JSON text order:

| Index | JSON key | Meaning / unit | FLOAT32 acceptance and normalization | Origin/status |
|---:|---|---|---|---|
| 0 | `Bat` | Battery level / percent | finite `0..100`; zero valid; no Gateway voltage conversion | Node supplied; confirmed |
| 1 | `RSSI` | Uplink RSSI / dBm | finite driver-provided dBm; physical range validated against SX1262 driver/datasheet; no percent/class conversion | Gateway SX1262 RX metadata; confirmed meaning |
| 2 | `Temp` | Temperature / °C | finite canonical value; product range/raw conversion owned by sensor profile | Local/node sensor; unit confirmed |
| 3 | `Hum` | Relative humidity / %RH | finite canonical value; product range/raw conversion owned by sensor profile | Local/node sensor; unit confirmed |
| 4 | `Prs` | Pressure / hPa | finite canonical value; product range/raw conversion owned by sensor profile | Node sensor; unit confirmed |
| 5 | `ALS` | Ambient light / lux | finite canonical value; product range/raw conversion owned by sensor profile | Node sensor; unit confirmed |
| 6 | `PM05` | Particulate concentration / µg/m³ | finite canonical value; product range/raw conversion owned by sensor profile | Node sensor; unit confirmed |
| 7 | `PM10` | Particulate concentration / µg/m³ | finite canonical value; product range/raw conversion owned by sensor profile | Node sensor; unit confirmed |
| 8 | `PM25` | Particulate concentration / µg/m³ | finite canonical value; product range/raw conversion owned by sensor profile | Node sensor; unit confirmed |
| 9 | `PM40` | Particulate concentration / µg/m³ | finite canonical value; product range/raw conversion owned by sensor profile | Node sensor; unit confirmed |
| 10 | `PM100` | Particulate concentration / µg/m³ | finite canonical value; product range/raw conversion owned by sensor profile | Node sensor; unit confirmed |
| 11 | `WS` | Wind speed / m/s | finite canonical value; product range/raw conversion owned by sensor profile | Node sensor; unit confirmed |
| 12 | `WD` | Wind direction / degrees clockwise from North | finite `0 <= WD < 360`; exactly 360 normalizes to 0; 0=N, 90=E, 180=S, 270=W | Node sensor; confirmed |
| 13 | `DT` | Detected precipitation type / enum | finite integral `0=None`, `1=Rain`, `2=Snow`, `3=Hail`; unknown/fractional invalid | Node driver; canonical enum confirmed; raw RK400 translation profile-specific |
| 14 | `Rain` | Rain rate / mm/h | finite and non-negative; product maximum open; no accumulation | Node sensor; confirmed |
| 15 | `accR` | Rain-rate accuracy error / percent | finite `1..100`; zero invalid; unchanged, not calculated/derived/converted | Node sensor; confirmed |
| 16 | `CldAmbTemp` | Cloud-sensor ambient temperature / °C | finite canonical value; product range/raw conversion owned by profile | Node sensor; unit confirmed |
| 17 | `CldObjTemp` | Cloud-sensor object temperature / °C | finite canonical value; product range/raw conversion owned by profile | Node sensor; unit confirmed |

Internal indices are stable within the Version 1 runtime schema. Protocol field codes and persistent schema versions must map explicitly to these indices and shall not depend on C structure layout.

`AccRain` is not an alias. `accR` means only `Rain-rate accuracy error (%)`; Gateway stores it unchanged and never derives or converts it from `Rain`.

Stable invalid reasons shared with LoRa and wired banks are: `0` unspecified, `1` sensor timeout, `2` integrity failure, `3` out of range, `4` not ready/warming, `5` sensor fault, and `6` calibration unavailable. Valid fields require reason zero; invalid supported fields require an allowed reason.

For every source, unsupported capability bits are clear and JSON omits the key. Supported-invalid fields remain present in the coherent source state with explicit reason and serialize as `null`. Numeric zero remains valid except where the field contract excludes it, such as `accR`.

LoRa state stores `AuthoritativeNodeCapabilityMask` separately. Registration and packet masks (`PacketNodeCapabilityMask`, `PacketNodePresentMask`, `PacketNodeValidMask`) must clear RSSI. `GATEWAY_AUGMENTED_FIELD_MASK = RSSI_BIT`; accepted masks are `AcceptedSourceCapabilityMask`, `AcceptedSourcePresentMask`, and `AcceptedSourceValidMask`. Accepted capability is authoritative node capability OR RSSI bit. Slave RSSI bits/records are protocol conflicts. Wired sources clear RSSI unless reviewed otherwise.

## Measurement Representation

### Numeric Storage

Accepted numeric weather values are stored as IEEE-754 32-bit floating-point values in Runtime State.

Reasons:

- STM32F407 supports single-precision floating-point operations.
- The existing data model contains fractional and integral measurements.
- One common bounded representation simplifies heterogeneous field storage.
- Protocol and persistent records remain free to use fixed-point encoding when defined by their owning documents.

Conversion from protocol/sensor representation to runtime `float32` occurs only after field-level format, finite-value, and range validation.

NaN and infinity are never used as the authoritative validity indicator. Validity is represented explicitly by masks/status.

### Field State

Each measurement source contains:

- `capability_mask`: field is physically supported/installed for this source
- `valid_mask`: latest accepted record reports a currently valid value
- `present_mask`: field was present in the latest accepted record
- `values[18]`: latest accepted numeric storage
- source measurement timestamp and timestamp-valid state
- gateway monotonic reception/acquisition tick
- state generation value

For Version 1, capability and installed state are represented by one `capability_mask` unless a later sensor protocol needs separate physical-installed and administratively-enabled concepts. Such separation can be added without changing validity semantics.

### Public Semantics

| Capability | Current validity | Public behavior |
|---|---|---|
| Unsupported/not installed | Not applicable | Field omitted |
| Supported/installed | Valid | Numeric value emitted, including zero |
| Supported/installed | Invalid/unavailable | Field emitted as `null` |

The `values[]` element for an invalid field is not authoritative and shall not be serialized. Code must test capability and validity before reading a value for public use.

### Accepted-Record Update Rules

- A structurally invalid record performs no authoritative measurement update. For Master SHT31 it also creates no local historical event.
- A structurally valid record may contain individually invalid supported fields.
- On accepted records, source timestamp, reception/acquisition tick, packet metadata, and all individually valid fields are updated coherently.
- A supported field explicitly reported invalid has its valid bit cleared and remains `null` until a later accepted record reports it valid.
- A normal complete source record must represent every supported capability; a missing supported field rejects the record.
- A field known to be unsupported remains omitted.
- Numeric zero is stored and remains valid when it passes field validation.
- Previous valid data shall not be published as though it were the current value after the latest accepted record explicitly reports that installed field invalid.

One source timestamp describes the complete committed field set. Explicit-invalid fields clear prior validity under the new timestamp; stale values never inherit a newer source timestamp.

## Timestamp and Age Representation

Each measurement source stores two distinct time concepts:

- source measurement calendar timestamp plus validity/status
- gateway monotonic reception or acquisition tick

For LoRa nodes, the source calendar timestamp is preserved from the packet. It is not replaced with gateway reception time.

For onboard Master SHT31 measurements, calendar timestamp is captured from the Master RTC-derived time context at acquisition.

For wired measurements, the source timestamp comes from the wired node's synchronized RTC and is preserved. Gateway separately stores its monotonic acquisition tick and never replaces source UTC with gateway acquisition time. Wired measurement acceptance stops whenever node time is unconfirmed/invalid and resumes only after successful Master-authoritative synchronization.

All age, offline, timeout, retry, and health calculations use wrap-safe 32-bit monotonic-tick arithmetic defined by document `01`.

## LoRa Node Registry and Communication State

### Identity

`NodeN` is stored as a fixed-size identity field with 1..15 visible characters plus terminator.

Allowed characters are `A-Z`, `a-z`, `0-9`, `_`, and `-`. Comparison is case-sensitive and byte-exact. Wire storage is fixed 16 bytes with zero fill after the visible identity. Runtime lookup compares validated length plus bytes; display strings are not used as dynamic keys. `NodeN` cannot be modified over air.

Empty, malformed, non-terminated, oversized, or non-normalized identities are rejected before registry access.

### Registry Entry

Each LoRa entry contains at least:

- occupancy and enabled state
- fixed `NodeN`
- capability mask
- latest measurement state
- latest source `DateTime` and validity
- latest structurally valid packet reception tick
- registration reception tick
- online/offline state
- fixed normal reporting-period diagnostic, which must equal 10 seconds when represented
- time-sync state: unsynchronized, sync in progress, confirmed, or fault
- last successful synchronization Master UTC and monotonic tick
- last observed signed drift from Master
- next required 24-hour resynchronization monotonic deadline
- RTC fault and backup-battery-loss indications
- active time-sync transaction reference/state
- synchronization failure and retry counters
- normal Measurement Report permitted flag
- provisional/confirmed capability-authority state
- latest accepted packet sequence/duplicate metadata when protocol supplies it
- accepted packet count
- rejected packet count associated with an identifiable registered source
- CRC/integrity error count associated with an identifiable source when possible
- duplicate/out-of-order count
- timeout and command-failure counters
- known local history interval/status for the LoRa node, when confirmed by configuration query/result
- state generation

Errors that cannot be attributed safely to a valid `NodeN` are counted in LoRa-global diagnostics, not assigned to an arbitrary node.

### Automatic Registration

When LoRa Task receives a structurally valid Registration/Capability Report, or eligible startup Time Sync Request, from an unknown valid `NodeN`:

1. Search the fixed registry for an existing matching identity.
2. If none exists, reserve one free entry under the LoRa-domain mutex.
3. Initialize the entire entry deterministically.
4. Set provisional registration and reserve short address 1..4.
5. Store startup registration capability as authoritative when supplied by Registration/Capability Report.
6. Complete Registration Assignment/Confirmation.
7. Complete Master-authoritative time synchronization.
8. Permit Measurement Reports only after registration/address and time confirmation.

No human approval is required. The first later accepted Measurement Report updates latest current state only.

If no registry slot is available, startup admission is rejected, existing entries remain unchanged, and capacity diagnostics increment. An unknown/unregistered/unconfirmed Measurement Report is rejected and cannot bypass registration.

### Duplicate Identity

A packet matching an existing normalized `NodeN` updates that existing entry and never creates a duplicate.

Two physical devices using the same `NodeN` cannot be distinguished reliably by the Version 1 identity model. Conflicting behavior, capabilities, sequence patterns, or radio metadata shall increment an identity-conflict diagnostic. The gateway shall not create a second entry with the same `NodeN`. Resolution requires physical/service correction of one node identity.

### Online and Offline State

Normal LoRa Measurement Report cadence is fixed at exactly 10 seconds and is not configurable.

`LoRaOfflineTimeout = 100 seconds`

Online/offline evaluation uses the gateway reception tick of the latest structurally valid accepted packet and wrap-safe monotonic elapsed time.

- First accepted packet immediately marks the node online.
- A structurally invalid packet does not refresh reception time or online state.
- An accepted packet with one or more invalid optional measurements refreshes communication state and may mark the node online.
- On timeout, online becomes false while last accepted public measurement and slave `DateTime` remain unchanged.
- Going offline does not clear all valid fields or create a public Status object.
- The first later structurally valid packet marks the node online immediately and refreshes reception time.
- Return from offline generates no reporting-period query. The first structurally valid accepted packet marks the node online immediately.

### LoRa Time and Capability Authority

Master RTC is the authoritative UTC source. A node begins unsynchronized after boot and may not publish an accepted normal Measurement Report until the four-message synchronization exchange reaches confirmed terminal success.

Resynchronization is required at boot, every 24 hours, after RTC fault, after backup-battery-loss indication, and when observed drift exceeds two seconds. Successful confirmation requires returned slave UTC within plus or minus one second of the Master-verified value.

Synchronization deadlines and retries use monotonic time. Failure leaves measurement publication prohibited while bounded diagnostics and retries continue.

Registration/Capability Report establishes authoritative capability. Time Sync Request may create only provisional identity/session state, not capability. After confirmation, Measurement Reports must conform to authoritative capability. Capability changes are accepted only through a valid Registration/Capability Report; unexpected changes are rejected or marked pending conflict and never silently rewrite schema.

## Wired-Sensor Registry and State

The wired registry is a fixed array of four entries owned by Sensor + RS-485 Task.

Each entry contains:

- occupancy and enabled state
- fixed internal wired-sensor identity/address
- capability mask
- latest accepted measurement state
- source measurement timestamp from the synchronized wired-node RTC and validity
- latest successful acquisition tick
- latest poll/attempt tick
- communication availability state
- timebase-required and time-synchronized state
- last time assignment/confirmation UTC and monotonic tick
- next required resynchronization deadline
- RTC fault and loss-of-power/time-invalid state
- measurement-publication-permitted flag
- known node-local history interval and configuration-confirmation status
- accepted, rejected, timeout, and CRC/integrity counters
- state generation

Exact identity/address encoding, discovery versus configured registration, online/offline rules, polling, and public representation belong to `04-rs485-and-local-sensors.md` and `05-network-http-security.md`.

A silent wired sensor does not block other entries or make the Sensor + RS-485 Task unhealthy while bounded timeout/recovery processing continues.

## Master Measurement State

The master state contains:

- fixed `MasterN` identity copied from validated configuration
- configured Master-local history interval, minimum 300 seconds, and next due monotonic deadline
- SHT31 capability for `Temp` and `Hum`
- explicit validity bits
- latest accepted float values
- gateway RTC-derived measurement timestamp and validity
- monotonic acquisition tick
- accepted, rejected, CRC/data-integrity, consecutive-failure, and dropped-event counters
- state generation

Master state never substitutes for missing LoRa or wired measurements. Invalid SHT31 values clear their current validity according to the accepted local acquisition record and are represented publicly as `null` when the capability remains installed.

## Control and Supervision State

### Isolated Outputs

The four-output state contains fixed per-output records:

- requested logical state
- applied/observed logical state where feedback exists
- transition/pending state
- last operation result
- monotonic change tick
- operation/generation counter

Output state is not weather measurement data and is exposed only through authorized engineering/local diagnostics as defined later.

### Protected RS-485 Sensor Power

The power-domain state contains:

- requested power state
- applied/observed power state where available
- transition state
- fault/status state
- monotonic transition tick
- operation/generation counter

Startup remains in the board-approved safe state until Sensor + RS-485 Task assumes ownership and reports readiness.

### Supervision and PE1

Supervisor state contains bounded readiness, degraded/fatal/reset-pending state, task-progress summaries, watchdog eligibility/inhibit reason, fault summary, reset cause, and PE1 logical indication state.

Detailed task-health slots and deadlines are back-annotated from all owning subsystem documents into `01` before Phase 2 exit.

## Synchronization and Snapshot Mechanism

### Selected Version 1 Mechanism

Version 1 uses statically allocated FreeRTOS mutexes protecting a small number of state domains, combined with bounded copy-out snapshots.

No seqlock, lock-free multiword scheme, central State Manager task, or dynamic reader object is used.

### Protection Domains

| Mutex | Protected state | Writer |
|---|---|---|
| Sensor-domain mutex | Master measurement, wired registry/state, isolated outputs, protected sensor power | Sensor + RS-485 Task |
| LoRa-domain mutex | LoRa registry, measurements, communication state, interval state, per-node counters | LoRa Task |
| Supervisor-domain mutex | Time context, readiness/health/fault summary, PE1 state | System Supervisor Task |

Global diagnostics that are written from ISR context use bounded atomic/critical updates or driver-owned counters and are copied into diagnostics snapshots by their owning task; ISR context never takes a mutex.

### Update Rules

- The designated writer performs validation and prepares temporary update data before locking.
- Under the mutex, it copies only related fixed-size fields, updates masks/counters, increments generation, and unlocks.
- Driver I/O, packet parsing, CRC calculation, formatting, allocation, and waits occur outside the mutex.
- One source-entry update is the normal maximum protected unit.
- Bulk registry clearing or initialization occurs only during controlled startup before concurrent readers, or is split into bounded entry updates.

### Snapshot Rules

- Master snapshot copies the master record under Sensor-domain mutex.
- One wired-sensor snapshot copies one entry under Sensor-domain mutex.
- One LoRa-node snapshot copies one entry under LoRa-domain mutex.
- Supervisor snapshot copies the bounded supervisor/time/PE1 record under Supervisor-domain mutex.
- Control snapshot copies isolated output and power state under Sensor-domain mutex.
- A public full-system snapshot is assembled in Network-owned workspace by taking domain snapshots sequentially, never by holding multiple domain mutexes simultaneously.

A full-system snapshot is coherent within each domain snapshot but is not an instantaneous global transaction across independent producers. It carries per-domain/source generation values so diagnostics can identify concurrent change. This is sufficient because the public current-weather response represents latest independently sampled sources, not one simultaneous physical sample.

### Lock Ordering and Nesting

Runtime State APIs shall acquire at most one state-domain mutex at a time. Nested acquisition of state-domain mutexes is prohibited; therefore no cross-domain lock order is required.

An owning task shall not call another blocking task interface while holding a state mutex.

### Snapshot Admission Failure

Snapshot acquisition uses a short bounded mutex wait rather than indefinite blocking.

If acquisition cannot complete within its approved bound:

- the caller releases any local resources
- increments snapshot-timeout diagnostics
- retries only according to its bounded service policy
- Network / HTTP returns busy/service-unavailable behavior rather than serializing partial data
- supervision does not treat one isolated snapshot timeout as immediate task failure, but repeated failures affect diagnostics/health

Exact mutex wait ticks are finalized after task timing inputs, without changing this architecture.

## Historical Event Boundary

Only Master SHT31 has a Master historical-event boundary. Its independent absolute history scheduler emits exactly one immutable event at each configured deadline using the latest coherent SHT31 state, acquisition age, and deadline context; no exact-deadline acquisition is required.

Every history deadline emits a record even when SHT31 or RTC is invalid: fields and UTC carry explicit validity/reason while monotonic deadline/acquisition context is retained.

The producer submits it to the dedicated bounded Storage event path after releasing the state-domain mutex.

LoRa and wired accepted measurements update only their latest Runtime State entries. Their entries may retain the confirmed node-local history interval/status for Engineering configuration display, but contain no history pages, records, iterator state, export operation, or retrieval buffer.

If event admission fails:

- current accepted state remains valid
- the Master-local and global dropped-history counters increment
- no fabricated replacement event is created
- diagnostics expose loss
- health impact follows the overload policy finalized in `06-storage-logging-time.md`

## Counter and Generation Policy

### Diagnostic Counters

Operational counters use unsigned 32-bit saturating behavior unless a protocol requires modular sequence comparison.

- At maximum value, the counter remains saturated.
- A separate diagnostic need not count beyond saturation.
- Counter saturation itself is observable in diagnostics when relevant.
- Saturating counters avoid ambiguous decreases in long-running diagnostic displays.

### Protocol Sequence Values

Protocol sequence and transaction identifiers use the modular comparison rules defined by their protocol owner. They are not treated as saturating diagnostic counters.

### State Generations

Each source/domain generation is an unsigned 32-bit modular value incremented after each coherent committed update.

Generation equality detects no observed change between snapshots. Ordering across wrap uses modular comparison only where required; consumers shall not interpret a lower numeric value as automatically older.

### Required Counters

The bounded model includes, as applicable:

- accepted reception/acquisition count
- structurally rejected count
- field-validation failure count
- CRC/integrity error count
- duplicate/out-of-order count
- command/transaction timeout count
- capacity-rejection count
- identity-conflict count
- dropped Master-local historical-event count
- snapshot-timeout count
- driver overrun/exhaustion count
- state generation

## Capacity and RAM Budget

The following is a conservative design budget, not a compiler ABI claim. Final `sizeof` values require implementation static assertions and map-file review.

| State allocation | Count | Budget per item | Total budget |
|---|---:|---:|---:|
| LoRa node entries | 4 | 288 bytes | 1,152 bytes |
| Wired-sensor entries | 4 | 256 bytes | 1,024 bytes |
| Master measurement | 1 | 128 bytes | 128 bytes |
| Supervisor/time/PE1 state | 1 | 512 bytes | 512 bytes |
| Four outputs and power state | 1 | 256 bytes | 256 bytes |
| Runtime global diagnostics | 1 | 256 bytes | 256 bytes |
| Three mutex control blocks/storage allowance | 3 | 128 bytes | 384 bytes |
| Network-owned full snapshot workspace | 1 | 2,816 bytes | 2,816 bytes |
| Small scoped diagnostic snapshots | 2 | 512 bytes | 1,024 bytes |
| Alignment/version-growth allowance | 1 | 1,024 bytes | 1,024 bytes |
| **Provisional Runtime State + snapshot budget** |  |  | **8,576 bytes** |

The authoritative state itself, including mutex and diagnostic allowance, is budgeted at 3,712 bytes. Snapshot workspaces and growth margin bring the provisional total to 8,576 bytes (8.375 KiB).

The earlier original 8-LoRa + 8-wired model required 12,032 bytes. After adding confirmed time/capability metadata, the current 4 + 4 model still saves 3,456 bytes (3.375 KiB), approximately 28.7 percent of that earlier budget.

The confirmed STM32F407VGT6 preliminary SRAM budget accommodates this 8,576-byte Runtime State/snapshot allowance. Document `05` uses the full 2,816-byte snapshot and staged per-source JSON serialization; final approval still requires generated CycloneTCP resources, compiled structure sizes, linker placement, and map-file measurement.

Increasing LoRa/wired capacity requires recalculating Runtime State, HTTP response/workspace, protocol transactions, and communication timing, but not Master SHT31 history rate or Master log retention.

## Timing and Blocking Behavior

- Runtime updates and snapshots are fixed-size O(1) for one source.
- Registry lookup is bounded O(4) linear search; no hash table or dynamic index is required.
- A full snapshot performs bounded O(4 + 4) entry copies using separate short lock acquisitions.
- Mutex hold time includes only fixed memory copy/update and generation/counter operations.
- Snapshot callers use bounded admission waits.
- Online/offline evaluation is performed by LoRa Task using monotonic time and bounded registry scans.
- No Runtime State API sleeps, performs I/O, formats text, writes Flash, or waits for a protocol result.

## Validation and Error Handling

- All identities, masks, lengths, timestamps, numeric encodings, finite values, and field ranges are validated before authoritative update.
- A capability mask may contain only Version 1 known field bits; unknown protocol fields are handled according to version-extension rules in `03`/`04` and never index beyond arrays.
- Valid mask shall be a subset of Present mask, and Present mask shall be a subset of Capability mask.
- Every valid bit shall also be present; every present bit shall be a supported capability.
- Field-record count shall equal the population count of Present mask.
- Every valid field shall use its required encoding and value length.
- A present mask shall not cause out-of-range access.
- Malformed registry identities are rejected.
- Capacity exhaustion preserves existing state.
- Snapshot failure never returns partially initialized output as valid.
- All snapshot structures are initialized to explicit invalid/unavailable state before filling.

## Timeout, Reset, and Recovery Behavior

- Runtime State is initialized deterministically at each application startup.
- Current measurements are unavailable until accepted acquisition/packets arrive.
- Registry persistence behavior, if any, is a cached configuration concern owned by `06`; unchecked cached data never becomes valid current measurement.
- Gateway reset clears monotonic ages and current RAM state; nodes re-register automatically from valid packets.
- LoRa nodes returning after offline immediately become online on an accepted structurally valid packet.
- A stuck snapshot mutex is treated as an internal runtime failure: bounded callers fail, diagnostics increase, and repeated inability to make progress may inhibit watchdog servicing.
- No recovery path deletes/recreates a task or dynamically replaces Runtime State storage.

## Diagnostics and Health Reporting

Runtime State diagnostics expose bounded current information, including:

- registry occupancy and capacity rejections
- per-source capability and validity masks
- source timestamp validity
- last reception/acquisition age
- online/offline state and fixed-cadence conflict diagnostics
- accepted/rejected/integrity/duplicate/timeout counters
- dropped Master-local historical events
- snapshot timeouts
- state generations
- identity conflicts
- counter saturation where relevant

Diagnostics use snapshots and do not become a second authoritative state store.

Task health is based on the owning task continuing to process updates, deadlines, invalid input, capacity conditions, and recovery within approved bounds. Absence of external data alone does not make an owner task unhealthy.

## Cross-Task Interaction Contracts

| Interaction | Requester | Actual owner | Request/admission | Execution/result | Timeout/overload/reset |
|---|---|---|---|---|---|
| Public snapshot | Network / HTTP | State-domain writer remains owner; Runtime State supplies copy | Bounded snapshot attempt | Network owns local snapshot only | Busy/unavailable on bounded lock timeout; no partial response |
| Engineering diagnostics | Network / HTTP or Supervisor local service | State-domain writer remains owner | Bounded scoped snapshots | Requester formats copied state | Repeated snapshot failures diagnosed |
| Hardware/state command | Network / HTTP or Supervisor local service | LoRa, Sensor + RS-485, Storage, or Supervisor by domain | Bounded asynchronous command path | Executing task owns operation terminal state | Busy/rejected on no capacity; reset cancels volatile operation state |
| Master SHT31 history event | Sensor + RS-485 | Storage + OTA Runtime | Dedicated bounded admission only when local interval is due | Storage owns persistence result | Admission failure counted; policy finalized in `06` |
| RTC correction | Network / HTTP or Supervisor local service | Supervisor owns time context; Storage owns persistent configuration write if required | Validated asynchronous request | Supervisor applies runtime context; Storage reports persistence separately | No unconfirmed persistent result presented as stored |

## Resource Requirements and CubeMX Impact

| Resource | Requirement | Status | Owner/dependency |
|---|---|---|---|
| Runtime State storage | Fixed arrays and records; no dynamic nodes | Confirmed | This document |
| LoRa capacity | 4 entries | Confirmed | Product decision and `03` |
| Wired capacity | 4 entries | Confirmed | Product decision and `04` |
| Field capacity | 18 optional fields represented by masks and float array | Confirmed | Phase 1 and this document |
| State mutexes | Three statically allocated mutexes | Confirmed | This document; back-annotate `01` |
| Full snapshot | One Network-owned bounded workspace, provisional 2,816 bytes | Confirmed direction; exact layout open | `05` response sizing |
| Scoped snapshots | Fixed caller-owned records | Confirmed | This document |
| Historical-event storage | Master SHT31 only; eight 64-byte entries provisional | Confirmed provisional | `06` |
| Monotonic timing | 32-bit wrap-safe tick at 1000 Hz | Confirmed | `01`; audit-approved implementation decision |
| RTC context | Passive access plus Supervisor-owned visible context | Confirmed ownership; details open | `06` |
| DMA/GPIO/peripherals | Runtime State uses none directly | Not applicable | Driver owners |
| Persistent storage | Runtime State is RAM-only; optional registry/config cache is separate | Confirmed | `06` |
| Preliminary RAM | 8,576-byte Runtime State/snapshot budget; 3,456-byte saving versus original 8 + 8 | Confirmed provisional calculation | Recalculate with final structures and `05` |
| CubeMX impact | Three static mutexes and RAM budget only; no peripheral allocation | Deferred implementation choice | Future approved CubeMX Resource Baseline |

## Verification and Failure-Injection Requirements

- Concurrent LoRa writer and HTTP snapshot reader never observe mixed timestamp/value/validity generations.
- Concurrent Sensor writer and HTTP snapshot reader observe coherent master and wired-source records.
- Full-system snapshot never holds more than one state-domain mutex.
- No snapshot lock is held during JSON formatting, TCP, Flash, LoRa, or RS-485 work.
- Snapshot timeout returns no partially valid snapshot.
- Structurally invalid packet/acquisition updates neither current state nor historical path.
- Individually invalid supported field becomes `null` while valid peer fields update.
- Unsupported field remains omitted.
- Normal complete records enforce `PresentMask == CapabilityMask` and `ValidMask` as a subset, with record-count and encoding/length checks.
- Numeric zero remains valid.
- Missing optional field follows capability-aware protocol policy without accidental stale-value restoration.
- Startup Registration/Capability Report or eligible Time Sync Request creates provisional registration; assignment and time confirmation are required before first Measurement Report publishes.
- Duplicate `NodeN` does not allocate a second entry.
- Fifth LoRa node is rejected deterministically with capacity diagnostics.
- Fifth wired sensor is rejected deterministically with capacity diagnostics.
- Offline transition occurs at fixed 100 seconds using gateway monotonic reception time.
- Structurally invalid packets do not refresh online state.
- Return-from-offline packet marks online immediately and triggers no reporting-period query.
- Unsynchronized/unconfirmed node Measurement Report is rejected and counted.
- Boot, 24-hour, RTC-fault, backup-battery-loss, and drift-over-two-second conditions require synchronization.
- Time confirmation permits measurement only when returned UTC is within plus or minus one second.
- Provisional capability becomes authoritative only through Registration/Capability Report.
- Unexpected measurement capability change cannot silently rewrite confirmed schema.
- Tick rollover preserves age and offline calculations.
- Saturating counters never wrap to a misleading low value.
- Modular generation comparison works across wrap.
- Master SHT31 history event is created from accepted due record data and is not reconstructed from later current state.
- Remote accepted measurements create no Master historical event or export state.
- Historical-event admission failure preserves current state and increments loss diagnostics.
- Simultaneous LoRa, RS-485, HTTP, diagnostics, and Supervisor activity remains bounded without deadlock.
- Static assertions and map-file checks confirm structure sizes remain within the approved RAM budget.

## Decision Status

### Confirmed Decisions

- Runtime State remains one passive logical module with multiple designated-writer domains.
- Version 1 uses three statically allocated per-domain mutexes and bounded copy-out snapshots.
- State-domain mutexes are never nested.
- Full-system current-weather snapshots are coherent per source/domain, not a fabricated globally simultaneous sample.
- Runtime State uses fixed arrays with confirmed capacities of four LoRa nodes and four wired sensors.
- Eighteen optional weather fields use stable internal indices, explicit masks, and float32 values.
- Canonical weather units, Bat/RSSI/WD/Rain/accR contracts, and DT enum `0=None, 1=Rain, 2=Snow, 3=Hail` are confirmed; only product ranges/raw normalization and RK400 translation remain profile-specific.
- Capability, presence, and validity are represented separately.
- Normal complete records require `PresentMask == CapabilityMask`; `ValidMask` is a subset.
- Master RTC is authoritative UTC; LoRa and wired measurement publication requires confirmed synchronization.
- LoRa capability authority is established and changed only through Registration/Capability Report; Measurement Reports never create or rewrite it.
- Unsupported fields are omitted, supported invalid fields are `null`, and zero remains valid.
- Source calendar timestamp and gateway monotonic reception/acquisition time remain separate.
- System Supervisor is the designated writer of application-visible RTC-derived time context.
- LoRa automatic registration begins from a structurally valid Registration/Capability Report or eligible startup Time Sync Request, followed by assignment confirmation and time confirmation before measurement.
- Registry capacity exhaustion rejects the new source without disturbing existing state.
- LoRa online/offline state uses fixed 100-second timeout and gateway monotonic reception time.
- Diagnostic counters saturate; protocol sequences and state generations use explicit modular behavior.
- Accepted Master SHT31 historical events are immutable producer records submitted after state protection is released.

### Open Decisions

- Confirm product-specific valid ranges/raw normalization for canonical-unit fields, exact RK400-13 raw-to-canonical DT translation, and Rain product maximum.
- Confirm exact compiled structure sizes and linker placement within STM32F407VGT6 SRAM after generated CycloneTCP resources and map-file data are available.

These are owned cross-document dependencies, not unowned architecture decisions. The synchronization mechanism and logical state ownership are resolved and shall be back-annotated into `01-freertos-runtime-design.md` during final consistency review.

### Deferred Implementation Choices

- C type and member names.
- Whether masks use a 32-bit or 64-bit storage type; 32 bits are sufficient for 18 Version 1 fields.
- Exact mutex wait duration after timing analysis.
- Internal copy helper organization.
- Diagnostic presentation formatting.
- Optional split of capability and administratively enabled masks if a later protocol requires it.

## Back-Annotation Required

Before Phase 2 exit, update `01-freertos-runtime-design.md` with:

- three static Runtime State mutexes
- no nested state-domain locking
- bounded per-source snapshot behavior
- confirmed four-node/four-sensor capacities and resulting RAM input
- Master-local historical-event queue payload/rate inputs from `06`
- final snapshot workspace input after `05`

## Resource-Feasibility Status

Runtime State and snapshot storage is provisionally budgeted at 8,576 bytes for four LoRa nodes and four wired sensors, including synchronization/capability metadata. This remains 3,456 bytes below the earlier original 8 + 8 budget.

The bounded design is feasible within the confirmed STM32F407VGT6 preliminary budget. Final fit is not claimed until generated CycloneTCP resources, compiled structures, task stacks, heap/pools, and linker/map placement are measured.

No Runtime State architecture contradiction or unbounded allocation requirement has been identified.

## Out of Scope

- Production source code
- C structure packing or ABI as a persistent/wire format
- LoRa packet encoding
- RS-485 protocol encoding
- HTTP endpoint and JSON document details
- Historical-log record format and partition layout
- Exact RTC hardware configuration
- CubeMX pin, DMA, clock, or NVIC assignment
