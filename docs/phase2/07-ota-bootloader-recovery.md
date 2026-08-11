# OTA, Bootloader, and Recovery

> Audit-approved Version 1 simplification: `08-approved-implementation-decisions.md` supersedes the trial-boot/application-confirmation workflow described later in this document. A verified installation is accepted immediately and Main Application sends no post-install confirmation. Persistent install intent selects Slot A or Slot B independently of upload. The existing frozen bootloader and Qt implementation must be checked for this contract addition before either project is modified. Older trial-state text below is retained temporarily as design history and is not an implementation requirement.

## Purpose

Define Master OTA, the Master-side slave OTA interface, permanent bootloader behavior, manifests, boot requests, installation results, interrupted-install recovery, boot-loop prevention, and physical-UART recovery.

## Confirmed Architecture and Security Inputs

- The fitted Master reports device ID `0x413`, 512 KiB internal Flash, and 192 KiB SRAM including CCM RAM. The project part label remains STM32F407VGT6 pending BOM/marking correction.
- Permanent Master bootloader is `0x08000000..0x0800FFFF` (64 KiB).
- Master application begins at `0x08010000` and has a maximum 448-KiB image region through `0x0807FFFF`.
- Master W25Q32 has two 960-KiB Master slots and two 192-KiB slave-image staging slots.
- Slave target MCU is STM32L071CB, but slave firmware, bootloader, linker layout, vector relocation, and internal-Flash implementation belong to a separate future project.
- Master-side slave staging envelope is 128 KiB per image, exclusive of the 4-KiB manifest reserve.
- Storage + OTA Runtime owns application OTA workflow and W25Q32 staging; LoRa owns radio transport outcomes only.
- During application runtime, W25Q32 and E22/SX1262 share SPI2 through the passive Shared SPI2 Bus Module; Storage owns W25Q32 device/workflow state, LoRa owns radio device/transport state, and the module owns only SPI2 HAL/DMA transaction serialization.
- Application writes boot requests; permanent bootloader writes installation-result records.
- Bootloader exclusively owns the physical UART during recovery; physical access requires no credentials.
- Version 1 provides CRC integrity only, with no firmware signature or cryptographic source authenticity.

## Master Internal-Flash Layout

| Region | Start | End inclusive | Size | Erase sectors |
|---|---:|---:|---:|---|
| Permanent bootloader | `0x08000000` | `0x0800FFFF` | 64 KiB | STM32F407 sectors 0–3: 16 KiB each |
| Master application | `0x08010000` | `0x0807FFFF` | 448 KiB | STM32F407 sectors 4–7: 64+128+128+128 KiB |

- Master application linker `FLASH` origin is `0x08010000`, length 448 KiB.
- Application vector table is linked at `0x08010000`; startup configures vector relocation to that address before application interrupts are enabled.
- Manifest load address is a compiled fixed target value of `0x08010000` and is not encoded in private-test manifest Version 1.
- Declared image size must be `1..0x00070000` bytes and end at or before `0x08080000`.
- Bootloader erases/programs only sectors 4–7. It never erases sectors 0–3 during normal OTA or recovery installation.
- Application Flash-writing interfaces reject any internal address below `0x08010000`; normal application has no bootloader-update function.
- Production protection should use STM32 option-byte write protection for bootloader sectors where compatible with manufacturing/service policy. Protection configuration is verified during commissioning.
- Bootloader update is outside Version 1 normal OTA scope.

The 64-KiB bootloader reservation is the approved sector-aligned budget for the minimal W25Q32/CRC/internal-Flash/UART recovery bootloader that excludes FreeRTOS, CycloneTCP, HTTP, and normal LoRa application services. The current image must retain explicit growth margin and compiled map-file proof remains mandatory.

The bootloader runs single-threaded while the application is absent and therefore owns SPI2 directly during boot/recovery W25Q32 access. It initializes both active-low chip selects high, asserts only W25Q32 CS for its transactions, never selects SX1262, and releases the bus between bounded commands and W25Q32 internal-busy polling intervals.

## Firmware Manifest and Compatibility Contract

Each slot contains a 4-KiB manifest erase-sector reservation followed by raw BIN data. Private-test Version 1 stores only the compact 48-byte manifest defined in document `06` at the beginning of that sector and leaves the remaining 4,048 bytes erased.

| Manifest field | Size |
|---|---:|
| Magic | 4 |
| Manifest format version and encoded length | 4 |
| Firmware major/minor/patch | 6 |
| Reserved zero | 2 |
| Binary image size | 4 |
| Whole-image CRC-32 | 4 |
| Build identity | 16 |
| Manifest CRC-32 | 4 |
| Mutable slot state | 4 |

The encoded manifest is exactly 48 bytes and all unused bytes in its reserved 4-KiB sector remain erased. Filename is traceability metadata only. Version 1 is a private test for identical Master gateway hardware, so product/MCU/hardware IDs and load-address fields are omitted. The bootloader's compiled target and fixed application address `0x08010000` are authoritative. Multi-product or production compatibility requires a new reviewed manifest version.

CRC uses `CRC-32/ISO-HDLC`: polynomial `0x04C11DB7` (`0xEDB88320` reflected), init/final XOR `0xFFFFFFFF`, RefIn/RefOut true, check `123456789` = `0xCBF43926`, stored little-endian. It detects accidental corruption only and does not authenticate origin. Slot mutable state is a separate word outside immutable manifest CRC coverage.

## External Slot Limits

Document `06` owns the exact physical map:

- Master Slot A: `0x040000`, length `0x0F0000`.
- Master Slot B: `0x130000`, length `0x0F0000`.
- Slave staging Slot A: `0x220000`, length `0x030000`.
- Slave staging Slot B: `0x250000`, length `0x030000`.

Master slot admission permits at most 448 KiB after the 4-KiB manifest reserve. The existing 960-KiB physical slot allocation remains unchanged for partition compatibility and its unused tail remains reserved. Slave staging admission permits at most 128 KiB after its 4-KiB manifest reserve.

## Slot States and Upload

States are EMPTY, WRITING, VALID, and INVALID.

1. Erase only the selected slot.
2. Persist WRITING before accepting image bytes.
3. Stream validated manifest metadata and the complete BIN in bounded chunks; the storage owner encodes the compact manifest.
   Runtime HTTP staging uses exactly two static 256-byte buffers transferred Network-to-Storage by buffer index, valid length, stream offset, and operation ID. Ownership is exclusive and no complete image or unbounded raw pointer crosses tasks.
4. Verify received size, target, hardware, protocol compatibility, load address, manifest CRC, and whole-image CRC-32.
5. Read back programmed content.
6. Commit VALID only after every check succeeds.

WRITING is never installable and is interpreted as INVALID after reset. Any upload/transfer/validation/Flash error produces INVALID. Version 1 has no resume, partial repair, or dynamic slot resizing.

## Boot Request and Controlled Reset

All boot request, result, descriptor, trial, workflow, and manifest parsing uses the exact little-endian envelope/payload offsets, lengths, CRC ranges, state words, A/B addresses, and rejection rules defined by the `Exact Persistent Binary Codec` in `06`; bootloader uses explicit decode helpers and never casts Flash bytes to native structures.

The exact metadata map is: Boot Request A/B `0x000000..0x001FFF`; Installation Result A/B `0x002000..0x003FFF`; Installed Application Descriptor A/B `0x004000..0x005FFF`; Trial Boot/Application Confirmation A/B `0x006000..0x007FFF`; OTA Workflow Metadata A/B `0x008000..0x009FFF`; growth/recovery reserve `0x00A000..0x00FFFF`. Each A/B copy owns one 4-KiB sector and no record update erases another record type.

Redundant A/B boot-request records contain magic, format, request sequence, request code, selected slot, target/version summary, and CRC-32.

Requests are NORMAL_BOOT, ENTER_RECOVERY, INSTALL_AUTO, INSTALL_SLOT_A, and INSTALL_SLOT_B.

The application validates authenticated admission, writes and reads back the newer request, returns the bounded accepted/restarting response when practical, then asks Supervisor for controlled reset. Network and Storage do not reset the MCU directly. Bootloader copies an accepted non-normal request into RAM and consumes it with a newer NORMAL_BOOT record before destructive action when practical.

## Master Application Validity

Before jumping, bootloader selects the newest committed Installed Application Descriptor A/B from `0x004000..0x005FFF` and verifies:

- vector-table address is exactly `0x08010000`
- initial stack pointer lies in an allowed STM32F407VGT6 SRAM region and satisfies alignment requirements
- reset vector has Thumb bit set and points within `0x08010000..0x0807FFFF`
- descriptor magic/version/generation/commit/CRC and target/hardware compatibility
- declared image size is within 448 KiB and address arithmetic cannot overflow
- CRC of internal Flash over the exact descriptor image size matches the descriptor CRC

The descriptor also contains source request generation, semantic version, build identity, load address, source external slot, installation state, and reserved extension. Validation never requires the original external slot to remain unchanged. Basic vector plausibility alone does not prove validity. If no valid descriptor exists, only an explicitly implemented safe legacy/recovery path may proceed; size or CRC metadata is never invented.

## Installation Result Ownership

Redundant A/B latest-only records contain magic/version/result sequence/source request sequence/requested action/selected slot/intended version/result/detail/CRC.

Only bootloader writes IN_PROGRESS, SUCCESS, SUCCESS_RECOVERED, INSTALL_INTERRUPTED, INVALID_REQUEST, INVALID_SLOT, TARGET_MISMATCH, HARDWARE_MISMATCH, LOAD_ADDRESS_ERROR, IMAGE_SIZE_ERROR, IMAGE_CRC_ERROR, INTERNAL_FLASH_PROGRAM_ERROR, and INTERNAL_FLASH_VERIFY_ERROR. Application reads/displays the latest result only.

## Master Installation Flow

1. Revalidate requested/AUTO slot and manifest.
2. Reject invalid request/slot before internal erase and write a terminal result.
3. Write/read-back IN_PROGRESS with source request and intended image identity.
4. Consume the one-time boot request.
5. Erase only application sectors 4–7 required by the declared image span; ensure stale bytes cannot be treated as part of the image.
6. Program from external slot into `0x08010000` using bounded chunks.
7. Read back and compute CRC over exactly the declared image size.
8. Validate application vectors and compatibility metadata.
9. Write/read-back the new Installed Application Descriptor.
10. Write `TRIAL_BOOT_PENDING`, increment persistent trial-attempt state, and start the application.

## Superseded Design History: Trial Boot and Health Confirmation

This section is retained only to explain the earlier rollback design. It is superseded for Version 1 by the immediate-acceptance and explicit install-intent decisions in `08-approved-implementation-decisions.md`; it shall not be implemented as an application-confirmation handshake.

Stable state values are `0=NONE`, `1=INSTALL_IN_PROGRESS`, `2=TRIAL_BOOT_PENDING`, `3=TRIAL_BOOT_CONFIRMED`, `4=TRIAL_BOOT_FAILED`, and `5=KNOWN_GOOD`. Trial-attempt limit is confirmed as 2; confirmation deadline remains open pending measurement.

Bootloader preserves/protects the current known-good external slot before candidate installation. After all five tasks progress, Supervisor authorizes; Storage durably writes/verifies TRIAL_BOOT_CONFIRMED and reports success; Supervisor automatically resets. No reset occurs on persistence failure. Bootloader validates confirmation/descriptor/image, promotes KNOWN_GOOD power-loss safely, transfers protected-slot role, releases only the former slot, and boots normally. Network cannot confirm, promote, or reset.

Reset before confirmation increments/evaluates persistent attempts. Up to two trial boots are allowed. Exhaustion reinstalls the preserved known-good slot when valid; otherwise bootloader enters stable serial recovery. No reset loop is permitted.

Forced A/B selection overrides semantic-version ordering only; it never bypasses validation.

## Interrupted Installation and Fallback

If newest result is IN_PROGRESS after reset:

1. Identify the intended slot/image from the result.
2. Validate intended manifest/image.
3. Compare internal Flash using the Installed Application Descriptor exact size and CRC.
4. Exact match may write SUCCESS_RECOVERED for installation integrity only, then reconstructs/commits TRIAL_BOOT_PENDING when the image is not already KNOWN_GOOD; it never promotes or bypasses trial health confirmation.
5. No match with intended slot valid reinstalls from the beginning.
6. Invalid intended slot with another compatible VALID slot uses normal AUTO fallback.
7. No valid slot with an independently valid internal application writes INSTALL_INTERRUPTED and preserves/starts it.
8. Neither valid enters stable serial recovery.

No partial internal-Flash resume exists. Interrupted internal programming does not invalidate a still-complete external VALID slot.

## Boot Decision and Loop Prevention

1. Validate all persistent request/result/descriptor/trial/workflow records.
2. Consume explicit ENTER_RECOVERY and enter recovery.
3. Process install request or interrupted installation.
4. Validate Installed Application Descriptor and exact internal image.
5. Evaluate trial/KNOWN_GOOD state before any jump.
6. Resume pending trial, reconstruct missing pending state, rollback after attempt exhaustion, or boot KNOWN_GOOD normally.
7. If no safe application/rollback exists, remain in stable serial recovery.

Power loss after descriptor commit but before TRIAL_BOOT_PENDING is detected by descriptor/image match without KNOWN_GOOD state. Bootloader commits/reconstructs pending state, evaluates/increments the two-attempt counter, and starts only as a trial image. No generic vector/CRC-valid path may jump to an unconfirmed candidate.

## Trial Slot-Lock Invariant

OTA Workflow Metadata persistently identifies candidate slot, rollback known-good slot, request/descriptor generations, trial state, attempt count, and lock flags. While trial is pending, both candidate and rollback Master slots are locked against erase, upload, replacement, invalidation, and AUTO reuse; no new Master upload is admitted. Slave staging may proceed only when Storage fairness/health permits and cannot alter Master locks. Storage exposes lock reason/state; Network returns busy/conflict.

The current external slot matching internal KNOWN_GOOD remains protected permanently until successful promotion transfers that role. Candidate upload is admitted only to the other slot. During trial both lock. Failed trial reinstalls/validates rollback, marks it KNOWN_GOOD/protected, invalidates candidate, and prevents reset loops. AUTO never selects the protected known-good slot for reuse.

| Persistent state | Protected slot(s) | Permitted next action |
|---|---|---|
| No known-good | any remaining valid image retained | install safely or stable recovery |
| KNOWN_GOOD | current known-good | upload candidate only to other slot |
| Candidate uploaded / INSTALL_IN_PROGRESS / TRIAL_BOOT_PENDING | known-good + candidate | install/recover/trial only; no Master upload |
| TRIAL_BOOT_CONFIRMED awaiting reset | known-good + candidate | controlled reset and promotion only |
| TRIAL_BOOT_FAILED / rollback install | rollback + failed candidate retained | reinstall/verify rollback; invalidate candidate |
| Rollback KNOWN_GOOD | rollback | normal boot; other slot may later become candidate |
| Stable recovery | all remaining valid slots retained | serial recovery; no reset loop |

Sequence-based one-time consumption prevents request replay. Terminal result is written before start where required. Invalid requested slots fall through preserve/fallback/recovery rather than rebooting repeatedly. Boot-attempt/reset-reason counters may prevent repeated automatic launch of an application that immediately resets before declaring healthy; exact threshold is deferred to implementation timing review.

Persistent records use NOR-safe words `ERASED=0xFFFFFFFF`, `WRITING=0xFFFFFFFE`, `COMMITTED=0xFFFFFFFC`, `INVALID=0xFFFFFFF8`, with only `1 -> 0` transitions. Payload CRC covers payload only; header CRC covers immutable header only; commit words are excluded. No immutable CRC-covered byte changes after CRC programming.

## Master-Side Slave OTA Contract

Only one gateway-wide slave OTA session and one outstanding 160-byte LoRa chunk exist.

1. Authenticated engineer selects a slave staging slot and target node.
2. Storage validates manifest, 128-KiB maximum envelope, slave product/MCU/hardware/protocol compatibility, and whole-image CRC.
3. Storage owns workflow and reads image chunks; LoRa transports Session Start, one 160-byte chunk at a time, acknowledgments, and terminal messages.
4. Slave reports external staging admission, chunk offset/result, complete-image validation, and VALID state.
5. Master sends explicit install request only after complete validation.
6. Slave persists its own boot request, resets, installs according to its separate project, and returns terminal installation status after reboot/rejoin.
7. Node re-registers, confirms assigned address, and completes time synchronization before normal measurement acceptance.

Gateway reset or retry exhaustion cancels the volatile transfer; restart begins at offset zero. LoRa Task reports transport outcomes only and never owns the OTA state machine.

### Slave Project Inputs Required

The separate STM32L071CB project must return:

- final slave target/product and hardware compatibility codes
- manifest/protocol version compatibility
- required slave bootloader version
- actual maximum BIN size, not exceeding the Master 128-KiB staging envelope unless this design is revised
- slave application load address and vector policy
- node-side slot/install-result semantics
- reboot/rejoin and terminal-result behavior
- node-side serial/local recovery behavior
- an exact local W25Q32 partition proving configuration, dual OTA staging, metadata, circular local history, and reserve fit together

The Master repository does not confirm slave bootloader reservation, internal application address, internal maximum application size, linker script, or vector relocation.

The LoRa slave and future RS-485-node projects each own their local history implementation. Their W25Q32 partition maps must accommodate local configuration, compact integrity-checked history records, OTA staging where applicable, metadata, and reserve. They shall preserve the transport-independent reader/iterator, CSV formatter, and abstract byte-stream contract defined in document `06`; future USB CDC binding remains outside current Version 1 and introduces no Master runtime resource.

## Serial Recovery

Recovery entry occurs through ENTER_RECOVERY, bounded local startup command/window, or automatic no-valid-application/no-valid-slot state.

Permanent bootloader UART recovery supports device/layout/status display, slot summary, selected-slot erase, reviewed metadata plus complete BIN upload, bootloader-owned manifest creation, validation, VALID/INVALID transition, installation, internal verification, application-start attempt, and reset.

It does not support authentication, resume, chunk repair, arbitrary memory editing, dynamic partitions, bootloader overwrite, or full application diagnostics. Every command still receives framing, bounds, target, state, and integrity validation. Application debug is inactive while bootloader owns UART.

### Serial Recovery Protocol Version 1

The Master bootloader and Qt SerialBootloader application use this protocol as their shared Version 1 wire contract. Protocol changes that alter framing, field meaning, command behavior, or persistent effects require a protocol-version change and coordinated host/bootloader update.

USART6 uses PC6 TX and PC7 RX at 115,200 bit/s, 8 data bits, no parity, 1 stop bit, and no hardware flow control. Bootloader RX uses circular DMA plus UART interrupts; TX uses DMA. The protocol is binary and never depends on line endings, terminal text, filenames, or locale.

The protocol provides corruption detection and transfer coordination, not authentication or confidentiality. Physical access remains the recovery authorization boundary. Firmware acceptance still depends on the manifest, target compatibility, bounds, and whole-image CRC requirements in this document.

### Recovery Entry and Session Establishment

On every reset the bootloader first establishes board-safe GPIO levels, initializes minimum clock/GPIO state, and validates persistent boot state. It enters serial recovery when any of these conditions is true:

- a valid one-time `ENTER_RECOVERY` request was consumed
- no independently valid internal application and no valid rollback/install source exist
- the host sends at least three `0x00` delimiter bytes followed by a valid `HELLO` frame during the bounded startup recovery window

The startup recovery window is 30,000 ms from completion of minimum USART6 initialization. A valid `HELLO` received during the window enters recovery and returns `HELLO` success. Noise, malformed frames, or unsupported versions do not extend the window. When persistent state already requires stable recovery, the window has no expiry and the bootloader remains available until reset or a validated application-start command succeeds.

`HELLO` is the only request accepted with session ID zero and sequence zero. A successful response assigns a nonzero 32-bit session ID. The host echoes that ID in every later frame. A new successful `HELLO` abandons any volatile prior session, clears the parser and duplicate-response cache, and starts request sequence at one. Session IDs prevent delayed bytes from a previous connection from acting in the current session; they are not secrets or security tokens and do not require RNG.

### Frame Encoding

Each decoded frame has this exact little-endian layout:

| Offset | Size | Field | Rule |
|---:|---:|---|---|
| 0 | 4 | Magic | ASCII `SBL1`, bytes `53 42 4C 31` |
| 4 | 1 | Protocol major | `1` |
| 5 | 1 | Protocol minor | `0` for this contract |
| 6 | 1 | Message type | `0=request`, `1=response`, `2=event` |
| 7 | 1 | Flags | zero in Version 1 |
| 8 | 2 | Command | command ID below |
| 10 | 2 | Status | zero in requests/events; response status below |
| 12 | 4 | Session ID | zero only for initial `HELLO` request |
| 16 | 4 | Sequence | zero for `HELLO`; then strictly increasing per request |
| 20 | 2 | Payload length | `0..268` bytes |
| 22 | 2 | Header length | exactly `24` |
| 24 | N | Payload | command-specific codec |
| `24+N` | 2 | Frame CRC | CRC-16/Modbus over decoded bytes `[0,24+N)`, low byte first |

The complete decoded frame is at most 294 bytes. It is encoded with Consistent Overhead Byte Stuffing (COBS) and terminated by one `0x00` delimiter byte. The delimiter is not part of the decoded frame or CRC. Empty delimiters are ignored. COBS guarantees that `0x00` appears only as a frame boundary and allows deterministic resynchronization after corruption or connection at an arbitrary byte position. Frame CRC uses the same CRC-16/Modbus contract as document `03`: polynomial `0x8005`, reflected representation `0xA001`, init `0xFFFF`, RefIn/RefOut true, final XOR `0x0000`, and check value `0x4B37` for ASCII `123456789`.

The receiver rejects a frame before command dispatch if COBS decoding fails, decoded length is outside `26..294`, magic/header/version/flags/type is invalid, payload length does not equal decoded length minus 26, or frame CRC fails. The parser uses fixed storage; no frame-controlled allocation is allowed. At least a 1,024-byte circular RX DMA ring and one 300-byte decoded-frame workspace are reserved provisionally, with exact measured sizing back-annotated after implementation.

### Request, Response, and Retry Rules

The host allows exactly one request to be outstanding. The bootloader returns one response with the same command, session ID, and sequence. Events do not complete a request and use sequence zero.

After `HELLO`, the first request sequence is one and every new request increments by one modulo `2^32`, skipping zero. The bootloader caches the complete response to the most recently accepted request. If that exact session/sequence/command request is repeated because an ACK was lost, the bootloader re-sends the cached response without repeating its side effect. A different request using the previous sequence returns `SEQUENCE_ERROR`. Older or future sequences are rejected with the next expected sequence in the error payload.

Normal requests receive a terminal response within 500 ms. A long operation first returns `ACCEPTED`, then emits `PROGRESS` at least once per second, and finally emits `COMPLETE`; while it is active, unrelated mutating commands return `BUSY`. The host declares communication lost after 3 seconds without a response or progress event. Host retry is limited to three transmissions of the identical request frame. Erase, full-slot verification, internal installation, and internal verification each have an overall host deadline of 180 seconds; expiration causes the host to reconnect and query state rather than assume failure or success.

An upload session has a 5-second inter-frame inactivity timeout. Timeout or explicit abort ends the volatile operation. A slot whose manifest reached `WRITING` is changed to `INVALID` when safely possible; a partially received pre-`WRITING` manifest remains non-installable because its state word remains erased. Version 1 never resumes an upload after timeout, abort, disconnect, or reset.

### Command IDs

| ID | Name | Direction | Persistent/destructive effect |
|---:|---|---|---|
| `0x0001` | `HELLO` | Host -> bootloader | Starts/replaces volatile session only |
| `0x0002` | `GET_DEVICE_INFO` | Host -> bootloader | None |
| `0x0003` | `GET_SLOT_INFO` | Host -> bootloader | None |
| `0x0004` | `GET_BOOT_STATE` | Host -> bootloader | None |
| `0x0010` | `UPLOAD_BEGIN` | Host -> bootloader | Erases selected external slot after validation |
| `0x0011` | `UPLOAD_DATA` | Host -> bootloader | Programs manifest or BIN bytes in selected external slot |
| `0x0012` | `UPLOAD_FINISH` | Host -> bootloader | Verifies slot and may commit `VALID` |
| `0x0013` | `UPLOAD_ABORT` | Host -> bootloader | Ends upload and may commit `INVALID` |
| `0x0020` | `ERASE_SLOT` | Host -> bootloader | Erases selected unprotected external slot |
| `0x0021` | `VALIDATE_SLOT` | Host -> bootloader | Read-only full manifest/BIN validation |
| `0x0030` | `INSTALL_SLOT` | Host -> bootloader | Installs selected valid slot into application sectors 5..11 |
| `0x0031` | `START_APPLICATION` | Host -> bootloader | Starts only a fully validated permitted application |
| `0x0032` | `RESET_DEVICE` | Host -> bootloader | Controlled MCU reset |
| `0x8001` | `PROGRESS` | Bootloader -> host event | None |
| `0x8002` | `COMPLETE` | Bootloader -> host event | Reports terminal result of accepted long operation |

Unknown commands return `UNSUPPORTED_COMMAND`. Version 1 has no generic read-memory, write-memory, erase-address, execute-address, option-byte, bootloader-update, filesystem, shell, or debug-register command.

### Response Status Values

| Value | Name | Meaning |
|---:|---|---|
| `0x0000` | `OK` | Request completed successfully |
| `0x0001` | `ACCEPTED` | Long operation started; wait for `COMPLETE` |
| `0x0002` | `BUSY` | Incompatible operation is active |
| `0x0010` | `BAD_FRAME` | Decoded fields or lengths are invalid |
| `0x0011` | `BAD_CRC` | Frame or supplied object CRC is invalid |
| `0x0012` | `UNSUPPORTED_VERSION` | Protocol major/minor is unsupported |
| `0x0013` | `UNSUPPORTED_COMMAND` | Command is not implemented in this protocol version |
| `0x0014` | `SESSION_ERROR` | Session ID is zero, stale, or unknown |
| `0x0015` | `SEQUENCE_ERROR` | Request sequence is not the expected or cached duplicate sequence |
| `0x0020` | `INVALID_ARGUMENT` | Payload field, enum, reserved byte, or exact length is invalid |
| `0x0021` | `INVALID_STATE` | Command is not permitted in the current boot/upload/trial state |
| `0x0022` | `PROTECTED_SLOT` | Operation targets the protected known-good or trial-locked slot |
| `0x0023` | `BOUNDS_ERROR` | Offset, size, addition, or destination range is invalid |
| `0x0024` | `TARGET_MISMATCH` | Product or MCU target is incompatible |
| `0x0025` | `HARDWARE_MISMATCH` | Hardware compatibility check failed |
| `0x0026` | `BOOTLOADER_VERSION_ERROR` | Required bootloader version is unsupported |
| `0x0027` | `MANIFEST_ERROR` | Manifest codec, reserved fields, lengths, or CRC is invalid |
| `0x0028` | `IMAGE_CRC_ERROR` | Whole-image CRC verification failed |
| `0x0030` | `FLASH_TIMEOUT` | External or internal Flash remained busy beyond its bound |
| `0x0031` | `FLASH_PROGRAM_ERROR` | Program or read-back comparison failed |
| `0x0032` | `FLASH_ERASE_ERROR` | Erase or erased-state verification failed |
| `0x0033` | `INTERNAL_VERIFY_ERROR` | Installed descriptor, vector, or internal image verification failed |
| `0x0034` | `NO_VALID_APPLICATION` | No permitted application can be started |
| `0x0035` | `ABORTED` | Operation was explicitly aborted or timed out |
| `0x00FF` | `INTERNAL_ERROR` | Bounded unexpected bootloader failure |

Error responses may append a fixed command-specific diagnostic payload, but status values are stable and sufficient for host decisions. Diagnostic text is never part of the wire protocol.

### Common Payload Types

Slot IDs are `0=A` and `1=B`; other values are rejected. The only Version 1 upload stream ID is `1=image`; raw manifest streaming is prohibited. Operation types are `1=erase`, `2=upload`, `3=slot_validate`, `4=install`, and `5=internal_validate`. All reserved bytes are transmitted as zero and rejected when nonzero.

`HELLO` request payload is exactly 8 bytes: host protocol minor `0:2`, host maximum decoded frame `2:2` (must be at least 294), host capability flags `4:4` (zero in Version 1). Success payload is 20 bytes: bootloader protocol minor `0:2`, maximum decoded frame `2:2`, assigned session ID `4:4`, bootloader semantic version `8:6`, capability flags `14:2`, maximum data bytes `16:2` (=256), reserved `18:2`.

`GET_DEVICE_INFO` success returns fixed numeric fields: product ID, MCU ID, hardware compatibility value/mask, bootloader semantic version, internal bootloader/application start/end addresses, W25Q32 JEDEC ID and capacity, reset cause, and supported protocol/capability flags. Exact payload size and offsets shall be compile-time asserted in the shared host/bootloader protocol codec; no strings or native C structures are transmitted.

`GET_SLOT_INFO` request is 4 bytes: slot `0:1`, reserved `1:3`. Success reports slot state, manifest validity, compatibility result, image size/CRC/version/build identity, protection/lock flags, and last validation status. `GET_BOOT_STATE` reports selected installed descriptor generation, internal-image validation state, trial state/attempts, candidate and known-good slots, active long operation, and latest installation-result summary.

### Upload Begin and Slot Erase

`UPLOAD_BEGIN` request is exactly 36 bytes. It carries the reviewed metadata from which the bootloader constructs the canonical 48-byte manifest:

| Offset | Size | Field |
|---:|---:|---|
| 0 | 1 | Slot ID |
| 1 | 3 | Reserved zero |
| 4 | 4 | Image size, `1..0x00070000` |
| 8 | 4 | Expected whole-image CRC |
| 12 | 6 | Semantic version as three `uint16` values |
| 18 | 2 | Reserved zero |
| 20 | 16 | Build identity |

Before erase the bootloader rejects protected/locked slots, impossible sizes, malformed metadata, overflow, unsupported state transitions, an unverified W25Q32 identity/capacity, or any physical range outside the selected 960-KiB Master slot. After validation it returns `ACCEPTED`, assigns a nonzero operation ID, erases only the selected slot, verifies erased state, constructs/programs/read-back verifies the manifest with state `WRITING`, and emits `COMPLETE`. The `COMPLETE` payload gives operation ID, operation type, terminal status, selected slot, and next image offset zero.

`ERASE_SLOT` has slot plus three reserved-zero bytes and follows the same protection, range, progress, timeout, and completion rules. Erase never changes the other slot or any metadata/configuration partition.

### Image Transfer

The host never sends raw manifest bytes. `UPLOAD_DATA` carries at most 256 image bytes:

| Offset | Size | Field |
|---:|---:|---|
| 0 | 4 | Operation ID |
| 4 | 1 | Stream ID, exactly `1=image` |
| 5 | 1 | Reserved zero |
| 6 | 2 | Data length, `1..256` |
| 8 | 4 | Stream-relative offset |
| 12 | N | Data bytes |

Payload length must equal `12+N`. Data is accepted only at the exact next image offset `0..image_size-1`. The bootloader rejects any addition overflow, range crossing, wrong stream ID, wrong operation ID, wrong offset, or unexpected data length before programming. It maps image offset zero to selected slot base plus `0x1000`, splits writes internally at W25Q32 256-byte page boundaries, issues Write Enable for every page program, waits with bounded polling, reads every programmed chunk back, compares it byte-for-byte, and updates the running software CRC.

Each successful `UPLOAD_DATA` response contains operation ID `0:4`, accepted stream `4:1`, reserved `5:3`, and next expected offset `8:4`. Because the bootloader caches the last response, retransmission after a lost ACK does not program the same page again. A mismatched duplicate is rejected and the upload is aborted as invalid.

The host must not send a second data frame before receiving the first frame's response. Version 1 deliberately uses stop-and-wait rather than pipelining to bound memory and simplify duplicate handling. At 115,200 bit/s this is acceptable for recovery, while actual maximum 448-KiB transfer time shall be measured and back-annotated.

### Upload Finish, Abort, and Validation

`UPLOAD_FINISH` request is exactly 12 bytes: operation ID `0:4`, final image size `4:4`, and final image CRC `8:4`. It is accepted only after the exact image length has been received. The bootloader returns `ACCEPTED`, reads the compact manifest and complete image from W25Q32, recomputes CRC-32/ISO-HDLC independently of the streaming CRC, revalidates every compatibility and bounds field, and compares CRC results and declared sizes.

Only after successful complete read-back does the bootloader program the mutable slot state from `WRITING` to `VALID`, read it back, and emit successful `COMPLETE`. Failure leaves or changes the slot to a non-installable state and reports the exact terminal status. No communication ACK alone makes an image installable.

`UPLOAD_ABORT` contains only the operation ID. It is idempotent. It stops further data acceptance, marks a `WRITING` slot `INVALID` when safely possible, releases volatile operation state, and returns `OK`. It never erases another slot and never modifies internal Flash.

`VALIDATE_SLOT` contains slot plus three reserved-zero bytes. It performs the same complete read-back manifest/image validation without changing a valid slot. The terminal event reports manifest status, compatibility status, exact image size, expected/computed CRC, and final slot state.

### Installation, Application Start, and Reset

`INSTALL_SLOT` request is 8 bytes: slot `0:1`, reserved `1:3`, and validated confirmation value `4:4` equal to `0x494E5354` (ASCII `INST` little-endian). This confirmation prevents an accidental UI or stale generic command from initiating destructive internal-Flash work; it is not authentication.

Before accepting installation, the bootloader revalidates the selected external slot, all lock/rollback invariants, manifest and image CRC, fixed target address, image size, and target compatibility. It then follows `Master Installation Flow`, writes persistent results, consumes applicable request state, and restricts every internal erase/program operation to `0x08010000..0x0807FFFF`. It returns `ACCEPTED`, emits bounded progress by phase/bytes, and emits `COMPLETE` only after internal read-back, exact CRC, vectors, descriptor, and trial-state persistence have reached a defined terminal state.

`START_APPLICATION` has no payload. It never accepts an arbitrary address. It validates the Installed Application Descriptor, exact internal image CRC, vector table, stack pointer, reset vector, and trial/KNOWN_GOOD policy. On success the bootloader sends `OK`, waits for bounded TX completion, deinitializes bootloader DMA/peripherals, disables and clears interrupts, sets the application vector context/MSP according to the reviewed jump helper, and branches to the descriptor load address. Failure returns `NO_VALID_APPLICATION` or a more specific validation status and remains in recovery.

`RESET_DEVICE` request is 4 bytes containing confirmation value `0x52535421` (ASCII `RST!` little-endian). The bootloader returns `OK`, waits for bounded TX completion, and performs a controlled system reset. It does not alter requests, slots, or installation state solely because reset was requested.

### Progress and Completion Events

`PROGRESS` payload is 20 bytes: operation ID `0:4`, operation type `4:1`, phase `5:1`, reserved `6:2`, completed units/bytes `8:4`, total units/bytes `12:4`, and latest status `16:2`, reserved `18:2`. Phases are command-specific stable numeric values documented with the shared codec. The Qt application displays phase and counts but does not infer success from reaching 100 percent.

`COMPLETE` payload is 20 bytes: operation ID `0:4`, operation type `4:1`, selected slot or `0xFF` `5:1`, reserved `6:2`, terminal status `8:2`, detail code `10:2`, result generation `12:4`, and next expected stream/offset or zero `16:4`. Only this event or a synchronous terminal response ends a long operation.

### Host Application Contract

The Qt SerialBootloader application shall:

1. enumerate serial ports and open the selected port with the fixed USART settings
2. send delimiter bytes and `HELLO`, then verify protocol compatibility and device identity
3. query boot, slot, lock, and protection state before enabling destructive controls
4. load the `.bin` as a read-only stream, reject size outside `1..0x00070000`, calculate CRC-32/ISO-HDLC, and display the metadata the bootloader will encode into its compact manifest
5. show target, version, build identity, image size/CRC, selected slot, and protection state for operator review
6. perform `UPLOAD_BEGIN`, stream only the BIN in at most 256-byte stop-and-wait frames, and finish with complete device-side verification
7. keep upload and installation as separate explicit operator actions
8. retry only the identical outstanding frame, never manufacture a new sequence for an uncertain side effect
9. reconnect and query persistent state after timeout, disconnect, reset, or ambiguous completion
10. maintain timestamped host logs of commands, statuses, progress, device identity, image identity, and final results without logging arbitrary binary payloads

The host shall not expose generic address, memory-write, bootloader-update, or force-jump controls. UI cancellation maps to `UPLOAD_ABORT` only while the protocol reports an active upload; cancellation of erase/install is not promised and the UI instead waits for terminal state or reconnects and queries recovery state.

### Serial Protocol Verification

Host and bootloader tests shall cover COBS known vectors, zero-containing payloads, maximum frames, truncated/oversized frames, invalid magic/version/type/flags/length/CRC, delimiter noise, parser timeout, session replacement, sequence wrap, exact duplicate replay, mismatched duplicate rejection, lost ACK, three-retry exhaustion, upload inactivity, malformed/incompatible metadata, rejection of raw-manifest stream IDs, wrong offset/operation, page-boundary splitting, exact maximum image, one-byte oversize rejection, protected-slot rejection, full read-back CRC mismatch, power loss before/after `WRITING` and `VALID`, reset during erase/program/verify, no-resume behavior, installation boundary enforcement, and rejection of every route to an arbitrary internal address.

## Watchdog and Reset

- Application staging reports bounded progress; Supervisor services STWD100 only while mandatory tasks remain healthy.
- Controlled reset waits only for bounded persistence and response-acceptance steps.
- Bootloader watchdog service/configuration must account for maximum sector erase, internal program, verification, and serial transfer deadlines.
- Watchdog is serviced only at verified forward-progress points; an interrupted operation restarts from a defined recovery path.

## Resource Requirements and CubeMX Impact

| Resource | Value | Status |
|---|---:|---|
| Permanent bootloader internal Flash | 64 KiB | Confirmed; current Debug image uses 38,880 loadable Flash bytes and ends at `0x080097E7`, leaving 26,648 bytes |
| Master application internal Flash | 448 KiB | Confirmed fitted-device maximum |
| Master external slot | 960 KiB each x2 | Confirmed |
| Slave external staging slot | 192 KiB each x2; 128-KiB BIN envelope | Confirmed Master-side |
| Manifest RAM parse workspace | 512 bytes | Confirmed provisional |
| OTA workflow state | 512 bytes | Confirmed provisional |
| CRC/program page reuse | 256 bytes | Confirmed |
| LoRa OTA data/packet | 160/234 bytes | Confirmed in `03` |
| Bootloader UART | USART6 PC6 TX / PC7 RX, circular RX DMA, TX DMA, UART/DMA interrupts | Confirmed generated baseline |

Storage/OTA core workspace is 2,304 bytes. Separate shared pools are 512-byte HTTP upload and 1,024-byte log export pools; neither is included in the core subtotal. No complete image is held in SRAM.

## Verification and Failure Injection

- Application linker origin/vector relocation is exactly `0x08010000`.
- Bootloader rejects any erase/program range below `0x08010000`, beyond `0x0807FFFF`, overflowing arithmetic, or crossing the reserved boundary.
- Option-byte/write-protection commissioning check detects an unprotected permanent region where protection is required.
- A maximum 448-KiB image installs through sector 7; one extra byte is rejected before erase.
- Invalid stack pointer, reset vector, Thumb state, load address, target, hardware, size, manifest CRC, or image CRC prevents jump/install.
- Power loss during internal erase/program recovers from a VALID slot from the beginning.
- Installed application remains verifiable from its descriptor after the source external slot is overwritten.
- Descriptor commit followed by power loss before trial-state commit reconstructs TRIAL_BOOT_PENDING; SUCCESS_RECOVERED never promotes KNOWN_GOOD.
- Master candidate/rollback slot erase, upload, invalidation, and AUTO reuse are rejected throughout every pending trial state.
- Trial confirmation occurs only after Supervisor observes fresh progress from all five tasks; two failed pre-confirmation boots restore known-good or enter stable recovery.
- Durable confirmation triggers Supervisor reset; persistence failure does not reset, and power loss before reset promotes safely next boot.
- Protected known-good slot cannot be erased/uploaded/AUTO-reused; both slots lock during trial and promotion transfers the protected role atomically.
- Power interruption at every descriptor/trial immutable write, CRC write, verification, and commit step selects an old or new valid copy.
- CRC-32/ISO-HDLC known-vector and commit-exclusion tests pass.
- IN_PROGRESS exact match writes SUCCESS_RECOVERED before start.
- No-match reinstalls; no-slot preserves independently valid application with INSTALL_INTERRUPTED.
- Both slots and internal application invalid enter stable serial recovery.
- Forced slot never bypasses validation; consumed requests cannot replay.
- Master and slave slot capacity/partition overlap tests match document `06`.
- Gateway reset/LoRa retry exhaustion preserves OTA ownership and requires full slave-transfer restart.
- Serial recovery cannot address permanent bootloader sectors.
- Slave-project partition proofs account for local configuration, local history, OTA staging, metadata, and reserve without adding Master history retrieval.

## Decision Status

### Confirmed Decisions

- Fitted STM32F407 Master memory geometry and sector-aligned 64-KiB bootloader / 448-KiB application layout.
- Master linker/vector origin `0x08010000`, bootloader non-write boundary, and bootloader update exclusion.
- Exact Master/slave external slots from document `06`.
- Integrity-only policy, 4-KiB manifest reserve, four slot states, no resume, redundant request/result records, interrupted-install policy, one slave session/chunk, and serial-recovery boundary.
- Slave implementation is a separate project; Master-side staging envelope and protocol contract remain authoritative here.
- Node local-history partitions/export belong to separate node projects and create no Master history-retrieval ownership.

### Open Decisions

- Numeric Master/slave product, hardware, and protocol compatibility codes.
- Bootloader watchdog and application-confirmation timing after measurement; trial-attempt limit is confirmed as two.
- Slave-project interface values listed above.

### Deferred Implementation Choices

- Internal Flash programming helper and exact final bootloader stack/RAM after protocol implementation.

## Back-Annotation Required

Back-annotate measured maximum serial-transfer/erase/install timing, application-confirmation timing, final bootloader size/RAM, and future slave-project interface values.

## Out of Scope

Cryptographic signature/authenticity, resumable upload, dynamic partitions, bootloader OTA update, slave internal implementation, production source code, and current CubeMX allocation.
