# LoRa Application Protocol

> Audit-approved Version 1 decisions: use the configurable factory RF profile and physical pairing/factory-reset workflow in `08-approved-implementation-decisions.md`. Version 1 has no cryptographic LoRa security. Older automatic-registration wording in this document describes the packet admission mechanics after pairing and shall not bypass physical pairing or rewrite a configured logical Node ID.

## Purpose

This document defines the new Version 1 LoRa application protocol shared by the STM32F407 Master Weather Gateway and new slave-node firmware.

No deployed or legacy packet compatibility is required. The protocol is versioned, bounded, integrity checked, statically bufferable, and supports up to four heterogeneous slave nodes.

The application protocol is independent of SX1262 register transactions and E22-900M22S driver implementation.

## Confirmed Architecture Inputs

- Master MCU is factory-fitted STM32F407VET6; slave target MCU is STM32L071CB and its internal implementation belongs to a separate project.
- Radio module is E22-900M22S using the SX1262 radio architecture.
- The radio is controlled directly through SPI and is not a transparent UART modem.
- LoRa Task exclusively owns E22/SX1262 device state, chip-select/control sequencing, radio-driver state, FIFO access, DIO/IRQ processing, BUSY handling, and radio reset/reinitialization. Physical SPI2 HAL/DMA transactions use the passive Shared SPI2 Bus Module shared with W25Q32.
- DIO/EXTI ISR work is minimal and signals task context only.
- Driver/radio payload remains in bounded driver-owned storage; task notifications are not payload storage.
- Maximum registered LoRa nodes is four.
- The gateway and slave protocol are a clean Version 1 design.
- `NodeN` is factory-configurable through each slave node's local serial configuration interface.
- `NodeN` is not changed over air in Version 1.
- After physical pairing admits the immutable hardware UID and assigns logical Node ID 1..4, registration/capability confirmation is automatic from a structurally valid startup Registration/Capability Report. Measurement Reports cannot bypass pairing or registration/address confirmation. Nodes send sequence/uptime; Gateway RTC UTC at reception is authoritative.
- Normal Measurement Report cadence is fixed at exactly 10 seconds and is not configurable.
- Offline timeout is fixed at 100 seconds.
- Invalid packets update neither Runtime State nor any node-local configuration result. Master does not log remote measurements.
- Numeric zero is valid; unsupported and supported-invalid fields remain distinct.
- LoRa Task owns transport ACK/retry/deadline behavior and transport outcomes.
- Storage + OTA Runtime owns overall OTA workflow progression.

## Layering and Ownership

| Layer | Owner | Responsibilities |
|---|---|---|
| E22/SX1262 driver | LoRa Task | Device/radio state, chip-select/control sequencing, BUSY deadlines, DIO IRQ status, FIFO access, radio mode, reset/reinitialization; bounded transfers through Shared SPI2 Bus Module |
| Radio transport | LoRa Task | RX/TX scheduling, packet buffers, transport transactions, ACK/retry/deadline, duplicate suppression |
| Version 1 application protocol | LoRa Task | Header/payload validation, message dispatch, field decoding, command transport results |
| Current state publication | LoRa Task | LoRa-domain latest Runtime State update only; no Master historical persistence |
| Overall OTA workflow | Storage + OTA Runtime | Image/session choice, workflow progression, chunk requests, cancellation, terminal workflow state |

No SPI register detail appears in application protocol fields. No task other than LoRa directly accesses E22/SX1262 device or driver state. The passive Shared SPI2 Bus Module accesses only SPI2 HAL/DMA transaction state and owns no radio state.

## E22/SX1262 Runtime Driver Boundary

### Receive Path

1. A DIO condition asserts the configured EXTI source.
2. ISR records bounded pending/error indication and signals LoRa Task.
3. LoRa Task wakes and waits for BUSY inactive using a monotonic bounded deadline.
4. LoRa Task reads and clears SX1262 IRQ status through bounded SPI transactions.
5. For RX completion, LoRa Task obtains payload length/status and copies the complete candidate packet from radio FIFO into a free bounded driver packet buffer.
6. Only after the complete candidate is available does application packet validation begin.
7. LoRa Task drains/rechecks radio IRQ/FIFO state before blocking again, preventing lost work when DIO signals coalesce.

### Transmit Path

1. LoRa Task admits one bounded transport operation.
2. It builds the complete application packet in driver-owned TX storage.
3. It performs bounded SPI FIFO load and radio-start transactions.
4. TX-complete, timeout, CRC/error, and radio-fault conditions are processed in task context after DIO notification.
5. The transport state machine reports completion or bounded failure to its requester.

### Driver Recovery

- Every BUSY wait and SPI transaction has a monotonic deadline.
- A transient SPI/radio-command failure permits one immediate driver-level retry when the command is safe to repeat.
- Repeated failure aborts the active transport operation, increments diagnostics, resets/reinitializes the radio, and restores receive mode.
- BUSY stuck active causes bounded reset/reinitialization; it never creates an infinite wait.
- Radio recovery never recreates LoRa Task.
- Driver-buffer exhaustion rejects new TX admission or drops an unread candidate RX packet according to the bounded RX-overrun policy, increments diagnostics, and restores receive operation.
- Stale or repeated DIO indications do not by themselves accept a packet; packet identity and radio IRQ/FIFO state govern acceptance.

Exact SPI instance, baud prescaler, optional DMA use, DIO/EXTI assignment, BUSY/NRST pins, and numeric IRQ priorities remain future CubeMX Resource Baseline inputs.

## Byte Order and Primitive Types

- All multibyte integers are little-endian.
- Unsigned integers use their stated fixed width.
- Signed values use two's-complement representation.
- Runtime float values are not transmitted directly by C structure layout.
- Version 1 measurement values use IEEE-754 binary32 little-endian encoding when the field encoding is `FLOAT32`.
- Receivers reject non-finite float values.
- Packets are packed byte streams and never cast directly to an unpacked C structure.

## Packet Size

- Maximum complete application packet: 238 bytes.
- Fixed Version 1 header: 56 bytes.
- Packet CRC-16/Modbus: 2 bytes.
- Maximum payload: 180 bytes.
- Minimum packet: 58 bytes.

The 238-byte encoded bound leaves implementation margin below the SX1262 LoRa payload limit. Driver RX/TX buffers remain fixed at 240 bytes.

## Version 1 Packet Envelope

| Offset | Size | Field | Rule |
|---:|---:|---|---|
| 0 | 2 | Magic | `0x57 0x47` (`WG`) |
| 2 | 1 | Protocol version | `0x01` |
| 3 | 1 | Header length | `56` |
| 4 | 1 | Message type | Defined Version 1 type |
| 5 | 1 | Flags | Only defined bits may be set |
| 6 | 2 | Total packet length | Header + payload + CRC; 58..238 |
| 8 | 1 | Source role | Gateway or slave |
| 9 | 1 | Destination role | Gateway, slave, or bounded broadcast where allowed |
| 10 | 2 | Source short address | Gateway `0`; node `1..4`; unassigned node `0xFFFF` |
| 12 | 2 | Destination short address | Gateway `0`; node `1..4`; broadcast `0xFFFF` only for approved classes |
| 14 | 1 | `NodeN` length | Slave-associated packets: 1..15; gateway-global packet: 0 |
| 15 | 1 | Reserved | Must be zero |
| 16 | 4 | Packet sequence | Per-source-session monotonically incremented unsigned sequence |
| 20 | 4 | Transaction ID | Zero for uncorrelated reports; nonzero for command/OTA transactions |
| 24 | 8 | DateTime seconds | Unsigned Unix epoch seconds UTC |
| 32 | 2 | DateTime milliseconds | 0..999 |
| 34 | 2 | Payload length | 0..180; must equal total length minus 58 |
| 36 | 4 | Source boot session | Random/nonzero startup session value or persistent boot generation |
| 40 | 16 | `NodeN` storage | ASCII bytes then zero fill; max 15 visible characters |
| 56 | N | Payload | Message-specific bounded payload |
| 56+N | 2 | CRC-16/Modbus | Header and payload, excluding CRC field; low byte first |

### Roles

| Value | Role |
|---:|---|
| 0 | Gateway |
| 1 | Slave node |
| 255 | Broadcast destination only where explicitly permitted |

### Flags

| Bit | Name | Meaning |
|---:|---|---|
| 0 | ACK requested | Receiver shall return transport ACK/NACK when message class permits |
| 1 | Response | Packet is a response correlated by Transaction ID |
| 2 | Terminal | Packet reports terminal command/transport result |
| 3 | Retry | Sender retransmitted the same logical transaction packet |
| 4 | Time invalid | Sender cannot provide valid DateTime; prohibited for measurement report |
| 5..7 | Reserved | Must be zero in Version 1 |

Unknown protocol version, header length, flags, roles, or reserved values are rejected rather than interpreted as Version 1.

SX1262 LoRa PHY payload CRC shall also be enabled. PHY CRC and application CRC are complementary accidental-corruption checks.

CRC-16/Modbus parameters are fixed:

- width: 16 bits
- reflected polynomial representation: `0xA001`
- initial value: `0xFFFF`
- input and output reflected
- final XOR: none
- low-order CRC byte transmitted first
- coverage: complete application header and payload, excluding the CRC field

Using CRC-16/Modbus does not make this application protocol a Modbus protocol.

## Identity and Addressing

`NodeN` is the stable product identity. Short address is a gateway-session routing optimization and never replaces identity validation.

- Slave-origin packets always contain valid `NodeN`.
- Gateway commands targeting a node contain that target's `NodeN` and short address.
- Before assignment/reassignment, a slave may use source address `0xFFFF`.
- Gateway matches normalized `NodeN` first and verifies short address when assigned.
- A registration/configuration response may assign current short address 1 through 4.
- Gateway reset may assign addresses again; slave accepts a valid response addressed to its `NodeN`.
- `NodeN` is 1..15 characters from `A-Z`, `a-z`, `0-9`, `_`, and `-`.
- Comparison is case-sensitive and byte-exact.
- Empty, oversized, invalid-character, padding-invalid, or duplicate conflicting identities are rejected/diagnosed.
- No over-air message changes `NodeN`.

## Message Types

| Value | Message | Direction | ACK/result behavior |
|---:|---|---|---|
| `0x01` | Measurement Report | Slave -> Gateway | Normally unacknowledged |
| `0x02` | Registration/Capability Report | Slave -> Gateway | ACK requested |
| `0x03` | Registration Assignment | Gateway -> Slave | Response/terminal |
| `0x04` | Registration Confirmation | Slave -> Gateway | Response/terminal |
| `0x10` | Configuration Query | Gateway -> Slave | ACK then terminal response |
| `0x11` | Configuration Response | Slave -> Gateway | Terminal response |
| `0x12` | Configuration Change | Gateway -> Slave | ACK then terminal result |
| `0x13` | Command ACK/NACK | Either | Admission/transport response, not necessarily terminal |
| `0x14` | Command Result | Either | Terminal result |
| `0x20` | Diagnostics Query | Gateway -> Slave | ACK then terminal response |
| `0x21` | Diagnostics Response | Slave -> Gateway | Terminal response |
| `0x22` | Slave Time Sync Request | Slave -> Gateway | Starts bounded sync transaction |
| `0x23` | Master Time Sync Response | Gateway -> Slave | Correlated authoritative UTC response |
| `0x24` | Slave Time Sync Confirm | Slave -> Gateway | Reports adjusted slave RTC |
| `0x25` | Master Time Sync Result | Gateway -> Slave | Terminal success/failure |
| `0x30` | OTA Session Start | Gateway -> Slave | Transport ACK/result |
| `0x31` | OTA Data Chunk | Gateway -> Slave | Transport ACK/NACK |
| `0x32` | OTA Session Control | Gateway -> Slave | Terminal transport result |
| `0x33` | OTA Transport Result | Slave -> Gateway | Response/terminal as applicable |
| `0x7F` | Protocol Error | Either | Terminal only when correlated safely |

Unrecognized message types are rejected and counted. They do not update Runtime State.

## Measurement Report

### Payload Prefix

| Offset | Size | Field |
|---:|---:|---|
| 0 | 4 | Capability mask |
| 4 | 4 | Present mask |
| 8 | 4 | Valid mask |
| 12 | variable | Field records in ascending field-ID order |

Masks use bits 0..17 defined by `02-runtime-state-data-model.md`; bits 18..31 must be zero.

Registration establishes `AuthoritativeNodeCapabilityMask`, which excludes RSSI. Packet fields are `PacketNodeCapabilityMask`, `PacketNodePresentMask`, and `PacketNodeValidMask`; all must clear RSSI and packet capability must match authoritative node capability. Any RSSI bit/record is rejected. After acceptance, LoRa Task applies `GATEWAY_AUGMENTED_FIELD_MASK = RSSI_BIT` to produce `AcceptedSourceCapabilityMask`, `AcceptedSourcePresentMask`, and `AcceptedSourceValidMask`.

- `PresentMask` must equal `CapabilityMask`; `ValidMask` must be a subset of `PresentMask`.
- Every valid bit must also be present; every present bit must be a supported capability.
- Field-record count must equal the population count of `PresentMask`.
- Every valid field must use its defined encoding and value length.
- Present mask identifies fields explicitly described by this report.
- Every present bit has exactly one field record.
- No field record may appear twice.
- Field records are strictly ascending by field ID.
- Unsupported fields are capability bit zero and have no field record.
- Supported field explicitly reported invalid has capability, present, and field record present, but valid bit zero.
- A supported field may not be omitted. Measurement failure is a present record with valid bit zero and an explicit invalid reason.

### Field Record

| Offset | Size | Field |
|---:|---:|---|
| 0 | 1 | Field ID (0..17) |
| 1 | 1 | Encoding |
| 2 | 1 | Value length |
| 3 | 1 | Status/reserved; Version 1 zero for valid value, reason code allowed for invalid |
| 4 | Value length | Encoded value; zero length permitted only for invalid field |

Version 1 encoding `0x01` is `FLOAT32`, length four. Invalid field may use zero length or include a source diagnostic value only if its encoding/range remains valid; Runtime State ignores numeric storage when valid bit is zero.

The slave can supply at most 17 fields because RSSI is Gateway-derived. Fully populated payload is `12 + 17 x 8 = 148 bytes`; complete packet is `56 + 148 + 2 = 206 bytes`. General maxima remain 180-byte payload, 238-byte packet, and 240-byte buffers.

### Measurement Acceptance

A Measurement Report requires:

- slave source role and gateway destination
- valid `NodeN`
- valid nonzero source boot session
- valid DateTime; `Time invalid` flag is prohibited
- nonzero packet sequence according to source-session policy
- valid CRC-16/Modbus and complete field validation

Structurally valid reports with individually invalid optional fields are accepted. They refresh communication state, update valid peer fields, and set explicitly invalid installed fields to invalid. They never create a Master historical event.

Gateway augmentation occurs in the same coherent accepted-source generation. RSSI is supported/present and valid when finite/plausible driver dBm is available; otherwise it is supported/present/invalid. The slave never transmits a dummy RSSI record.

Reports with invalid mandatory timestamp, identity, masks, lengths, duplicate field records, unsupported encodings, non-finite values, or out-of-range fields are rejected according to validation scope. Field-range rules are documented with sensor definitions in `04` and node firmware design.

## Registration and Capability

Registration of a previously unknown hardware UID requires the physical USER-button pairing window. The first message is Registration/Capability Report. No Time Sync message may create identity or pairing state.

Registration/Capability Report payload:

| Offset | Size | Field |
|---:|---:|---|
| 0 | 4 | Capability mask |
| 4 | 4 | Read-only reporting-period constant; must equal 10 seconds |
| 8 | 2 | Node product type |
| 10 | 2 | Hardware revision |
| 12 | 2 | Firmware major |
| 14 | 2 | Firmware minor |
| 16 | 2 | Firmware patch |
| 18 | 2 | Reserved, zero |

On the first structurally valid Registration/Capability Report from an unknown hardware UID during the pairing window:

- gateway validates `NodeN`, boot session, protocol structure, capacity, and identity conflict
- gateway creates a provisional registry entry and reserves a free runtime short address 1 through 4
- any represented reporting-period constant is validated as exactly 10 seconds
- capability from Registration/Capability Report becomes authoritative; Time Sync Request alone leaves capability pending
- gateway performs Registration Assignment/Confirmation
- only after pairing and registration/address are confirmed may a Measurement Report be transmitted/accepted; Gateway timestamps it at reception
- first accepted Measurement Report updates latest current state only

Attempted fifth registration is rejected with capacity diagnostics. Existing four nodes continue normally. Gateway may return a correlated NACK when the received class requests acknowledgment; unacknowledged measurements are silently rejected at transport level but counted diagnostically.

Registration/Capability Report refreshes capability/version metadata and validates the fixed 10-second reporting-period constant. It never changes `NodeN`.

Measurement Reports never create or rewrite authoritative capability. Registration/Capability Report establishes authoritative capability during normal startup and is the only message allowed to change it later. A provisional capability may be stored only from a structurally valid startup registration message. Unexpected Measurement Report capability changes are rejected/diagnosed.

### Registration Assignment Exchange

An unassigned slave transmits with short address `0xFFFF`. After validating `NodeN` and reserving one of addresses 1 through 4, the gateway sends Registration Assignment containing:

| Offset | Size | Field |
|---:|---:|---|
| 0 | 4 | Matching slave boot session |
| 4 | 2 | Assigned short address, 1..4 |
| 6 | 2 | Reserved, zero |
| 8 | 4 | Gateway registration generation |

The slave accepts only an assignment matching its exact `NodeN` and current boot session. It returns Registration Confirmation with the same boot session, assigned address, and registration generation.

Gateway marks the address confirmed only after valid confirmation. Before confirmation, permitted registration/time-sync routing continues by `NodeN` with unassigned address where required. Fifth-node admission is rejected without affecting existing nodes.

Version 1 performs no Sensor-Node calendar-time synchronization. Normal Measurement Reports require pairing and registration/address confirmation and carry source sequence/uptime.

A Measurement Report from an unknown, unregistered, address-unconfirmed, or time-unconfirmed node is rejected and counted. Where protocol-safe, gateway may return a bounded registration-required error; it never uses that Measurement Report to bypass startup.

Duplicate `NodeN` maps to the existing entry. Conflicting boot sessions, capabilities, short addresses, or radio behavior increment identity-conflict diagnostics and do not allocate a second entry.

## Configuration Protocol

### Configuration TLV

Configuration Query/Response/Change payloads contain bounded TLVs:

| Field | Size |
|---|---:|
| Parameter ID | 2 |
| Encoding | 1 |
| Length | 1 |
| Value | 0..16 |

Maximum eight configuration TLVs per packet. TLVs are ascending by Parameter ID with no duplicates.

Version 1 Parameter ID `0x0002` is the slave-local history interval in seconds, encoded unsigned 32-bit little-endian.

`NodeN` modification is not a recognized over-air Parameter ID and is rejected as unsupported.

### Local History Interval

- Valid values are integer seconds from 300 through 86,400; default is 300 seconds.
- The local history interval is independent of sensor acquisition and fixed LoRa reporting cadence.
- Configuration Query returns the currently applied node-local value and confirmation status.
- Configuration Change ACK reports admission only.
- Terminal success requires the slave to persist the interval in its own W25Q32, read back/verify it, apply it, and return the actual applied value.
- Gateway caches only the confirmed configuration value for Engineering display; it never retrieves or stores the resulting history.

Version 1 defines no LoRa history query, history metadata, history page, data-chunk, iterator, or export-session message class.

## ACK, Result, and Error Payloads

### Command ACK/NACK

| Offset | Size | Field |
|---:|---:|---|
| 0 | 1 | Acknowledged message type |
| 1 | 1 | Admission status |
| 2 | 2 | Reason code |
| 4 | 4 | Accepted operation/transaction echo |

ACK means the receiver admitted or rejected the transport command. It does not prove persistent write or long operation completion.

### Command Result

| Offset | Size | Field |
|---:|---:|---|
| 0 | 1 | Original message type |
| 1 | 1 | Terminal status |
| 2 | 2 | Reason code |
| 4 | 4 | Transaction echo |
| 8 | 2 | Result data length |
| 10 | N | Bounded result data |

Result data must keep payload at or below 180 bytes.

### Stable Numeric Wire Values

Admission status: `0` Accepted, `1` Pending, `2` Busy, `3` Rejected, `4` Duplicate accepted/prior result applies.

Terminal status: `0` Success, `1` Failed, `2` Cancelled, `3` Timed out, `4` Interrupted.

General reason codes:

| Value | Meaning |
|---:|---|
| 0 | None |
| 1 | Malformed framing/payload |
| 2 | Unsupported protocol version |
| 3 | Unsupported message/parameter |
| 4 | Integrity failure |
| 5 | Invalid identity |
| 6 | Address mismatch |
| 7 | Invalid range/encoding |
| 8 | State/precondition conflict |
| 9 | Capacity exhausted |
| 10 | Persistence/write verification failure |
| 11 | Deadline/response timeout |
| 12 | Radio/transport failure |
| 13 | RTC/time invalid |
| 14 | Time outside acceptance tolerance |
| 15 | Target mismatch |
| 16 | Hardware compatibility mismatch |
| 17 | Image/record size invalid |
| 18 | Duplicate-content conflict |
| 19 | Stale session/sequence/transaction |
| 20 | Internal failure |

Configuration encoding values: `1` U8, `2` U16 little-endian, `3` U32 little-endian, `4` I32 little-endian, `5` IEEE-754 FLOAT32 little-endian, `6` bounded byte string.

Invalid-field reason values: `0` unspecified, `1` sensor timeout, `2` sensor integrity failure, `3` out of range, `4` not ready/warming, `5` sensor fault, `6` calibration invalid/unavailable.

OTA transport status values: `0` accepted, `1` duplicate accepted, `2` busy, `3` wrong session, `4` unexpected offset/index, `5` chunk CRC failure, `6` storage failure, `7` cancelled, `8` transfer complete, `9` transport failed.

Time-sync status values: `0` success, `1` retry required, `2` RTC apply failure, `3` outside +/-1 second, `4` RTC fault active, `5` backup-battery-loss active, `6` Master time invalid, `7` timeout.

Protocol-error reason values: `1` bad length, `2` bad magic/version/header, `3` bad flags/reserved, `4` bad CRC, `5` bad identity/address, `6` stale/duplicate conflict, `7` malformed payload, `8` unsupported type/encoding, `9` state conflict, `10` capacity exhausted.

RTC/time flags: bit 0 `RTC_VALID`, bit 1 `RTC_FAULT`, bit 2 `BACKUP_BATTERY_LOSS`, bit 3 `TIME_SYNC_REQUIRED`; bits 4..15 reserved zero.

## Sequence, Duplicate, and Out-of-Order Policy

Each source creates a nonzero `Source boot session` at startup and starts Packet Sequence at one. Sequence increments per newly generated packet.

Duplicate logical identity uses source boot session, packet sequence, transaction ID, message type, and logical request content. Retry flag may change on retransmission. CRC is recalculated over the actual retransmitted header and payload; CRC byte equality is not part of duplicate identity.

Gateway stores latest session plus a 32-packet receive window per registered node.

- Same session and already-seen sequence: duplicate; no current-state update. Required ACK/result may be retransmitted from bounded transaction cache.
- Same session and sequence older than receive window: stale; reject/count.
- Same session and unseen sequence newer than latest: process after validation and advance window.
- Same session and unseen out-of-order sequence inside window: transport-valid but stale for current measurement; count and do not update current state.
- New source boot session for the same `NodeN` after legitimate reboot is normal. After identity/precondition validation, gateway accepts the new session and resets the receive window.
- Later packets from the prior session are stale and rejected.
- Interleaved active traffic from two boot sessions for one `NodeN` is an identity/device conflict.
- A normal sequential reboot is not automatically diagnosed as duplicate identity.

This prevents old measurements from replacing newer current state.

## Transaction Table and Retry Policy

The gateway supports at most one active non-OTA command transaction per registered node: four total fixed transaction slots.

Each slot stores bounded transaction ID, target identity/address, message type, packet sequence, attempt count, deadline, request checksum/reference, and terminal transport state. No dynamic allocation is used.

Default command transport policy:

- initial transmission plus two retries: maximum three attempts
- retry only when operation is idempotent or duplicate handling is defined
- retransmit identical logical request with Retry flag and same transaction ID
- ACK deadline is derived from configured radio airtime and turnaround, with a provisional lower bound of 2 seconds and reviewed upper bound of 10 seconds
- exact deadline is finalized after radio modulation parameters are defined
- terminal-result deadline is message-specific and monotonic
- stale ACK/result with unknown or completed transaction ID is ignored and counted
- queue/transaction-table full returns busy to requester
- gateway reset cancels volatile transactions; nodes handle later duplicates idempotently

Configuration Change duplicate handling returns the previously recorded terminal result when transaction identity and request content match; mismatched content with reused transaction ID is rejected.

## Superseded Design History: Sensor-Node Time Synchronization

The `0x22..0x25` calendar-time synchronization protocol below is not implemented in Version 1. Sensor Nodes send sample sequence and uptime; Gateway applies its own RTC UTC reception timestamp. These message values remain reserved and shall be rejected as unsupported in Version 1.

Master RTC is the authoritative UTC source. Each LoRa slave maintains one of four conceptual states: unsynchronized, synchronization in progress, confirmed, or fault.

Normal Measurement Report transmission and acceptance are prohibited until the complete four-message exchange succeeds and the slave receives terminal Master success.

### `0x22` Slave Time Sync Request

Header Transaction ID is nonzero and identifies the complete exchange.

| Offset | Size | Field |
|---:|---:|---|
| 0 | 2 | RTC/time flags |
| 2 | 2 | Reserved, zero |
| 4 | 8 | Slave current UTC seconds, zero when invalid |
| 12 | 2 | Slave current UTC milliseconds, 0..999 |
| 14 | 2 | Reserved, zero |
| 16 | 4 | Slave request-send monotonic timestamp, node-local units |

### `0x23` Master Time Sync Response

| Offset | Size | Field |
|---:|---:|---|
| 0 | 8 | Master UTC at request receive |
| 8 | 2 | Request-receive milliseconds |
| 10 | 2 | Reserved, zero |
| 12 | 4 | Master request-receive monotonic reference |
| 16 | 8 | Master UTC at response transmit preparation |
| 24 | 2 | Response-transmit milliseconds |
| 26 | 2 | Reserved, zero |
| 28 | 4 | Master response-transmit monotonic reference |
| 32 | 4 | Echoed slave request-send monotonic timestamp |

The slave records its local response-receive monotonic timestamp and uses the bounded four-timestamp exchange to estimate/bound transport delay before adjusting its RTC.

### `0x24` Slave Time Sync Confirm

| Offset | Size | Field |
|---:|---:|---|
| 0 | 8 | Adjusted slave UTC seconds |
| 8 | 2 | Adjusted milliseconds |
| 10 | 2 | RTC/time flags after adjustment |
| 12 | 4 | Echoed slave request-send monotonic timestamp |
| 16 | 4 | Slave response-receive monotonic timestamp |
| 20 | 4 | Slave confirm-send monotonic timestamp |

### `0x25` Master Time Sync Result

| Offset | Size | Field |
|---:|---:|---|
| 0 | 1 | Time-sync status numeric value |
| 1 | 1 | General reason code |
| 2 | 2 | RTC/time flags observed |
| 4 | 4 | Signed verified drift milliseconds |
| 8 | 8 | Master verification UTC seconds |
| 16 | 2 | Master verification milliseconds |
| 18 | 2 | Reserved, zero |

### State and Retry Rules

1. Slave boots unsynchronized and sends Time Sync Request.
2. Master validates identity/session/transaction and returns authoritative UTC references.
3. Slave estimates bounded delay, adjusts RTC, and sends Time Sync Confirm.
4. Master verifies returned time against authoritative UTC and measured exchange timing.
5. Master sends terminal Time Sync Result.
6. Slave enters confirmed state only after terminal success.

Successful returned slave time must be within plus or minus one second. Observed drift greater than two seconds later forces resynchronization.

Synchronization is required at every slave boot, every 24 hours, after RTC fault, after backup-battery-loss indication, and after drift exceeds two seconds.

Failure leaves the node unable to send normal Measurement Reports. Sensor initialization, bounded diagnostics, and bounded sync retries remain permitted. Retry uses monotonic deadlines with initial plus two attempts per exchange, followed by bounded exponential backoff capped provisionally at 15 minutes. Exact exchange deadlines, delay compensation, and backoff tuning remain open until RF airtime is measured.

An unsynchronized/unconfirmed Measurement Report is rejected and counted even if its packet CRC and timestamp fields are otherwise valid. No timestamp is fabricated or retroactively invented.

RTC calendar time is never used for transaction deadlines or retry scheduling.

## Diagnostics Protocol

Diagnostics Query uses a 32-bit requested-block mask. Diagnostics Response contains bounded TLVs for requested supported blocks only.

Version 1 may report:

- node uptime/session
- firmware/hardware version
- fixed 10-second reporting-period conflict status and local-history interval confirmation
- capability mask
- radio counters
- accepted/rejected/CRC/duplicate counts
- sensor validity summary
- local storage/configuration status
- last reset cause

Diagnostics is on demand and does not create background polling. Responses never include credentials or secret material.

## OTA Transport Protocol

Storage + OTA Runtime owns image selection and overall workflow. LoRa Task owns only bounded transport actions and outcomes.

Only one slave OTA transport session is active gateway-wide in Version 1. This avoids radio bandwidth contention and bounds buffers/transaction state.

### OTA Session Start Payload

| Offset | Size | Field |
|---:|---:|---|
| 0 | 4 | OTA session ID |
| 4 | 4 | Image size bytes |
| 8 | 4 | Image CRC/integrity summary |
| 12 | 2 | Target product |
| 14 | 2 | Hardware compatibility |
| 16 | 2 | Firmware major |
| 18 | 2 | Firmware minor |
| 20 | 2 | Firmware patch |
| 22 | 2 | Chunk data size, Version 1 `160` |

Manifest details and authenticity policy belong to `07`.

### OTA Data Chunk Payload

| Offset | Size | Field |
|---:|---:|---|
| 0 | 4 | OTA session ID |
| 4 | 4 | Image byte offset |
| 8 | 2 | Chunk data length, 1..160 |
| 10 | 2 | Chunk index modulo 65536 |
| 12 | 2 | Chunk CRC-16/Modbus over data |
| 14 | 2 | Reserved, zero |
| 16 | N | Chunk data |

Maximum payload is 176 bytes for 160 data bytes; complete packet is 234 bytes.

### OTA Transport Behavior

- Slave validates session, expected offset/index, length, and chunk CRC-16/Modbus before admitting data to its storage path.
- Duplicate chunk with identical session/offset/content returns the prior transport ACK without writing duplicate image bytes.
- Mismatched duplicate is rejected.
- Gateway LoRa Task sends one chunk at a time and reports ACK, timeout, retry exhaustion, cancellation, or radio error to Storage + OTA Runtime.
- Default chunk retry policy is initial plus three retries because OTA is explicitly initiated maintenance traffic; exact deadline derives from airtime.
- Session Control supports cancel and transfer-complete validation request.
- Cancellation stops new chunks and returns terminal transport result; partial image handling belongs to `07` and remains unusable until complete validation.
- Gateway reset cancels active volatile transport state. Overall recovery/restart policy belongs to Storage + OTA Runtime.
- Weather measurement receive opportunities must be preserved between OTA transmissions; exact fairness schedule is finalized with radio airtime configuration.
- LoRa Task never selects firmware, decides compatibility/install policy, writes node Flash, or advances overall OTA workflow independently.

## Validation Order

Candidate packet processing occurs only in LoRa Task context after complete FIFO read:

1. Radio RX completion/status and candidate length.
2. Packet minimum/maximum length and fixed framing.
3. Magic, protocol version, header length, total length, payload length.
4. Message type, roles, addresses, flags, reserved fields.
5. CRC-16/Modbus.
6. `NodeN` length, characters, padding, and source/destination identity consistency.
7. Source boot session, packet sequence, duplicate/out-of-order policy.
8. DateTime requirement and milliseconds range.
9. Message-specific payload structure, masks, TLVs, encodings, lengths, and ranges.
10. Transaction identity and current-state/precondition validation.
11. Registry capacity/admission.

No Runtime State is updated before all applicable acceptance checks pass.

CRC-16/Modbus detects accidental corruption only. Version 1 intentionally provides no LoRa application-message authentication or encryption. This is an accepted security limitation; reserved flags/version extensions preserve a future path without describing CRC as authentication.

## Timing and Blocking Behavior

- DIO ISR performs bounded signal-only work.
- LoRa Task uses bounded BUSY and SPI deadlines.
- Packet parsing is bounded by a 238-byte encoded packet held in a 240-byte driver buffer and at most 18 measurement fields or eight configuration TLVs.
- Node registry lookup is bounded to four entries.
- Command transactions are bounded to four slots.
- One OTA transport session and one outstanding OTA chunk are permitted.
- Radio waits occur through event/deadline state machines, not long uninterruptible blocking.
- Offline scans cover four entries and use wrap-safe monotonic time.
- No radio operation holds Runtime State mutex or blocks Storage/Network task context.

## Capacity and Resource Budget

| Resource | Count | Size each | Budget |
|---|---:|---:|---:|
| Driver RX packet buffers | 2 | 240 bytes | 480 bytes |
| Driver TX packet buffer | 1 | 240 bytes | 240 bytes |
| Parse/build workspace | 1 | 240 bytes | 240 bytes |
| Command transaction slots | 4 | 64 bytes | 256 bytes |
| Duplicate/session windows | Included in four Runtime State entries | 12 bytes incremental | 48 bytes |
| OTA transport state | 1 | 128 bytes | 128 bytes |
| Radio driver/IRQ/status state allowance | 1 | 256 bytes | 256 bytes |
| Alignment/growth margin | 1 | 400 bytes | 400 bytes |
| **Provisional LoRa protocol/driver RAM** |  |  | **2,048 bytes** |

OTA image/chunk source buffers are owned by `06`/`07` and are not duplicated here. No Master remote-history queue or page buffer exists. SPI DMA buffers, if later justified, shall reuse explicitly owned driver buffers where alignment permits.

At a 160-byte OTA data payload, the complete application packet is 234 bytes, giving 68.4 percent application-image efficiency before LoRa PHY overhead and retransmission. Exact airtime/throughput cannot be calculated until frequency, spreading factor, bandwidth, coding rate, preamble, and regulatory duty constraints are confirmed.

## Cross-Task Interaction Contracts

| Interaction | Requester | Actual owner | Admission | Execution/result | Timeout/overload/reset |
|---|---|---|---|---|---|
| Engineering node command | Network / HTTP or Supervisor UART service | LoRa Task | Fixed command queue + free node transaction slot | LoRa owns transport state/result; requester polls operation status | Busy/rejected if no slot; monotonic timeout; reset cancels volatile transaction |
| Local History Interval Query/Change | Explicit Engineering ingress | LoRa Task transport; slave owns persistent apply | One transaction per target | ACK then verified terminal applied value | Retry exhaustion retains prior confirmed history value |
| Slave OTA chunk | Storage + OTA Runtime | LoRa Task transport | One active OTA session/chunk | LoRa reports bounded transport result only | Retry/cancel/reset result returned; Storage owns workflow decision |
| Runtime state update | LoRa Task | LoRa Task designated writer | Validated packet and registry capacity | Coherent entry update under LoRa mutex | No update on invalid/duplicate/stale/capacity rejection |

## Diagnostics and Health Reporting

LoRa diagnostics include:

- DIO/EXTI signal and coalescing counts
- radio IRQ/status counts
- SPI timeout/error counts
- BUSY timeout/stuck counts
- radio reset/reinitialization counts
- RX FIFO/packet-buffer exhaustion
- RX candidate length/framing/version/CRC failures
- registry capacity and identity conflicts
- duplicate/out-of-order/stale packets
- command ACK/result timeouts and retries
- transaction-table busy rejections
- OTA chunk retries/cancellations/failures
- per-node online/offline, fixed-cadence conflict, local-history configuration, and packet counters

LoRa Task health means it continues to process radio events, deadlines, commands, offline scans, and bounded recovery. No online slave is required for the task to remain healthy.

## Resource Requirements and CubeMX Impact

| Resource | Requirement | Status | Owner/dependency |
|---|---|---|---|
| Radio | E22-900M22S/SX1262 direct SPI | Confirmed | Product decision |
| SPI instance/pins | Schematic-confirmed shared SPI2: PB10 SCK, PC2 MISO, PC3 MOSI; PE5 active-low LoRa CS; physical bus shared with W25Q32 | Confirmed schematic topology; prescaler/DMA timing open | CubeMX baseline |
| Shared SPI2 arbitration | Passive module and one static priority-inheritance mutex serialize bounded W25Q32/SX1262 transactions | Confirmed | `01` and CubeMX baseline |
| SPI DMA | Not required architecturally; use only if measured benefit/conflict permits | Deferred implementation choice | CubeMX baseline |
| DIO/EXTI | At least required SX1262 IRQ indication input | Confirmed requirement; assignment open | Hardware/CubeMX baseline |
| BUSY/NRST/control GPIO | LoRa-owned bounded status/reset controls | Confirmed requirement; pins/polarity open | Hardware/CubeMX baseline |
| ISR classification | DIO/EXTI kernel-aware if it notifies LoRa Task | Confirmed policy; numeric priority open | `01` and CubeMX baseline |
| Packet buffers | Two RX + one TX, each 240 bytes | Confirmed provisional | This document |
| Transaction slots | Four non-OTA slots, one per node | Confirmed | This document |
| OTA transport | One session, one outstanding 160-byte chunk | Confirmed | This document and `07` |
| Runtime State capacity | Four LoRa entries | Confirmed | `02` |
| LoRa RAM | 2,048-byte provisional protocol/driver budget | Confirmed provisional | Recalculate after driver implementation |
| RTOS objects | LoRa command/OTA paths and DIO notification | Logical topology and preliminary finite capacity selected; compiled size/timing/high-water open | `01` |
| Timers | Task monotonic deadlines; no software timer required | Confirmed | `01` |
| Radio throughput | Depends on modulation/regulatory settings | Open | Hardware/regulatory/radio configuration |

## Verification and Failure-Injection Requirements

- Register nodes 1 through 4 and update each independently.
- Reject/diagnose attempted fifth node without disturbing existing entries.
- Duplicate `NodeN` never creates a second registry entry.
- DIO burst/coalescing drains all pending radio conditions without duplicate packet acceptance.
- SPI transaction timeout follows bounded retry/reinitialization.
- BUSY stuck active cannot block LoRa Task indefinitely.
- Radio reset/reinitialization restores receive processing without task recreation.
- FIFO or packet-buffer exhaustion increments diagnostics and follows bounded recovery.
- Malformed length/header/flags/reserved fields are rejected.
- Inconsistent TotalPacketLength, HeaderLength, PayloadLength, or actual received byte count is rejected; Version 1 requires `PayloadLength = TotalPacketLength - 58`.
- CRC-16/Modbus failure updates no Runtime State.
- Duplicate packet does not update current state and returns cached ACK when required.
- Out-of-order packet inside receive window does not regress current state.
- New boot session resets duplicate window safely.
- Unsupported field remains omitted; explicitly invalid supported field becomes null; zero remains valid.
- Normal Measurement Reports follow fixed 10-second cadence; any represented non-10-second period is a protocol conflict.
- Offline transition occurs at fixed 100 seconds using wrap-safe reception age.
- Return from offline generates no reporting-period confirmation query.
- Returning node becomes online immediately and triggers no reporting-period query.
- Reserved `0x22..0x25` messages are rejected as unsupported in Version 1 and cannot create pairing/registration state.
- Gateway reception UTC is attached to accepted reports; node sample sequence/uptime is retained as source metadata.
- Unpaired or registration-unconfirmed Measurement Report is rejected and counted.
- Registration assignment remains unconfirmed until matching `0x04` confirmation.
- New legitimate boot session resets receive window; old-session packets become stale; interleaving sessions raises identity conflict.
- Confirmed capability cannot be silently changed by Measurement Report.
- Configuration persistence failure returns terminal failure and does not update gateway confirmed cache.
- Local history interval below 300 seconds is rejected; terminal success requires verified slave W25Q32 persistence.
- Local history interval above 86,400 seconds is rejected.
- No reporting-interval query/change Parameter ID or command exists.
- Normal Measurement Reports require `PresentMask == CapabilityMask`; missing supported fields are rejected.
- Explicit-invalid supported fields clear prior validity and cannot inherit the new timestamp as stale valid data.
- Unknown LoRa history-query/export message types are rejected and no remote-history session or buffer is created.
- Configuration retry exhaustion frees transaction slot and reports failure.
- Transaction-table exhaustion returns busy without allocation.
- OTA chunk duplicate is idempotent; mismatched duplicate is rejected.
- OTA interruption/retry exhaustion reports transport failure while Storage retains workflow ownership.
- Gateway reset cancels volatile transport state without claiming OTA completion.
- No-slave-online condition still permits LoRa Task meaningful progress and watchdog eligibility.
- Maximum general 238-byte packet and fully populated 206-byte/148-byte node Measurement Report parse within fixed 240-byte buffers.
- Packet fuzzing never indexes outside fixed masks, TLV limits, or buffers.
- Bat accepts 0 and 100 and rejects values outside 0..100.
- Slave packets with RSSI bit/record are rejected; accepted Runtime/Public masks are augmented from SX1262 status, and non-finite/impossible RSSI is never published.
- WD 360 normalizes to 0; other out-of-range values are invalid.
- DT accepts only integral `0=None`, `1=Rain`, `2=Snow`, `3=Hail`; unknown raw codes become explicit-invalid and JSON null never means None.
- Rain rejects negative values; `accR` accepts 1..100, rejects zero/>100, and is never accumulated or derived from Rain.

## Decision Status

### Confirmed Decisions

- Version 1 is a new protocol with no legacy compatibility requirement.
- E22-900M22S/SX1262 device and radio state are controlled by the LoRa Task; physical SPI2 HAL/DMA transactions are serialized by the passive Shared SPI2 Bus Module.
- Maximum complete application packet is 238 bytes with 56-byte fixed header, maximum 180-byte payload, and CRC-16/Modbus.
- Minimum application packet is 58 bytes; fixed driver buffers remain 240 bytes.
- Stable `NodeN` is 1..15 restricted ASCII characters and is never changed over air.
- Four runtime short addresses support four registered nodes; `NodeN` remains authoritative identity.
- Registration Assignment/Confirmation binds address to exact `NodeN` and current boot session.
- Source boot session plus packet sequence provides bounded duplicate/out-of-order handling.
- Measurement payload uses capability/present/valid masks and ascending bounded field records.
- Normal Measurement Reports require `PresentMask == CapabilityMask` and `ValidMask` as a subset.
- Registration/Capability Report is authoritative for confirmed capability changes.
- Maximum 17-field node-supplied Measurement Report payload is 148 bytes and complete packet is 206 bytes.
- Four fixed non-OTA transaction slots permit one active command per node.
- Cross-task operations remain asynchronous.
- Normal reporting cadence is fixed at exactly 10 seconds; LoRa offline timeout is fixed at 100 seconds.
- Configuration ACK is distinct from terminal applied result.
- One slave OTA transport session is active at a time with one outstanding 160-byte chunk.
- OTA chunk payload is 176 bytes and complete packet is 234 bytes using chunk CRC-16/Modbus.
- Time-sync message values are `0x22` request, `0x23` response, `0x24` confirm, and `0x25` terminal result.
- Master UTC is authoritative; successful synchronization is within plus or minus one second and drift over two seconds forces resynchronization.
- Normal Measurement Reports require confirmed pairing/registration; node calendar-time synchronization is not required.
- STM32L071CB slave persistent configuration uses external W25Q32 with power-loss-safe verified writes.
- Numeric admission, terminal, reason, encoding, field-invalid, OTA, time-sync, protocol-error, and RTC flag values are defined in this document.
- Storage + OTA Runtime owns OTA workflow; LoRa owns transport only.
- LoRa nodes own their local history; Master configures the interval but defines no history-retrieval protocol.
- Canonical units and DT enum `0=None, 1=Rain, 2=Snow, 3=Hail` are confirmed; product ranges/raw mappings remain profile-specific.
- SX1262 PHY CRC and application CRC-16/Modbus provide accidental-corruption detection only, not authentication or encryption.
- LoRa protocol/driver RAM is provisionally budgeted at 2,048 bytes.
- Slave target MCU is STM32L071CB; internal bootloader/application layout belongs to the separate slave firmware project.
- Master-side slave-image staging permits a 128-KiB BIN envelope in each of two staging slots.

### Open Decisions

- Factory radio parameters are confirmed as 923.2 MHz, BW125, SF7, CR4/5, preamble 8, explicit header, payload CRC, normal IQ, private sync word, and 14 dBm conducted TX power. They remain persistently configurable within validated Thailand band/EIRP limits; measured airtime and deadline margins require hardware verification.
- Product-specific valid ranges/raw normalization, Rain maximum, and final RK400-13 raw DT translation.
- Exact slave product-type and hardware-compatibility code registry, coordinated with `07`.
- Exact SPI/GPIO/EXTI/DMA/NVIC allocation in the future CubeMX Resource Baseline.

### Deferred Implementation Choices

- C enum/type/function names.
- Whether source boot session is random or a persistent boot generation, provided non-reuse risk is bounded and tested.
- SPI polling versus interrupt/DMA completion for short radio transactions.
- Exact radio driver internal state enum.
- Exact ACK deadline formula constants after measured airtime.
- Diagnostic TLV ordering for optional blocks.
- Per-field fixed-point encodings added only through a reviewed protocol-version/encoding extension.

## Back-Annotation Required

Update `01-freertos-runtime-design.md` during final consistency review with:

- exact LoRa command/OTA RTOS object inventory after dependent capacities are known
- DIO notification and driver-owned two-RX/one-TX buffer mapping
- four command transaction slots and one OTA transport session
- LoRa timing/relative-priority input after modulation settings are selected
- LoRa health-progress definition and 2,048-byte RAM input

Coordinate `02` with confirmed `NodeN`, four-node capacity, receive-window metadata, fixed cadence, and fixed offline timeout.

Coordinate `07` with 160-byte OTA chunks, one active transport session, CRC distinction, and transport result boundary.

## Resource-Feasibility Status

The fixed 2,048-byte LoRa protocol/driver allowance plus four-node Runtime State fits the preliminary STM32F407VET6 budget. Final RAM/timing approval still requires generated CycloneTCP resources, measured task stacks, radio airtime, and final queue timing.

No LoRa protocol compatibility blocker remains.

## Out of Scope

- Production source code
- SX1262 register-level command implementation
- CubeMX SPI/GPIO/EXTI/DMA/NVIC assignment
- Exact RF modulation and regulatory configuration
- Firmware authenticity policy
- Overall OTA image/install workflow
- Persistent record/partition layout
- HTTP endpoint and operation-status representation
