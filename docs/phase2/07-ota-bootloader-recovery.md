# OTA, Bootloader, and Recovery

## Purpose

Define Master OTA, the Master-side slave OTA interface, permanent bootloader behavior, manifests, boot requests, installation results, interrupted-install recovery, boot-loop prevention, and physical-UART recovery.

## Confirmed Architecture and Security Inputs

- Master is STM32F407VGT6, LQFP100, with 1 MiB internal Flash and 192 KiB SRAM including CCM RAM.
- Permanent Master bootloader is `0x08000000..0x0801FFFF` (128 KiB).
- Master application begins at `0x08020000` and has a maximum 896-KiB image region through `0x080FFFFF`.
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
| Permanent bootloader | `0x08000000` | `0x0801FFFF` | 128 KiB | STM32F407 sectors 0–4: 16+16+16+16+64 KiB |
| Master application | `0x08020000` | `0x080FFFFF` | 896 KiB | STM32F407 sectors 5–11: 128 KiB each |

- Master application linker `FLASH` origin is `0x08020000`, length 896 KiB.
- Application vector table is linked at `0x08020000`; startup configures vector relocation to that address before application interrupts are enabled.
- Manifest load address must equal `0x08020000`.
- Declared image size must be `1..0x0E0000` bytes and end at or before `0x08100000`.
- Bootloader erases/programs only sectors 5–11. It never erases sectors 0–4 during normal OTA or recovery installation.
- Application Flash-writing interfaces reject any internal address below `0x08020000`; normal application has no bootloader-update function.
- Production protection should use STM32 option-byte write protection for bootloader sectors where compatible with manufacturing/service policy. Protection configuration is verified during commissioning.
- Bootloader update is outside Version 1 normal OTA scope.

The 128-KiB bootloader reservation is sufficient as an architecture budget for a minimal W25Q32/CRC/internal-Flash/UART recovery bootloader that excludes FreeRTOS, CycloneTCP, HTTP, and normal LoRa application services. Compiled map-file proof remains mandatory.

The bootloader runs single-threaded while the application is absent and therefore owns SPI2 directly during boot/recovery W25Q32 access. It initializes both active-low chip selects high, asserts only W25Q32 CS for its transactions, never selects SX1262, and releases the bus between bounded commands and W25Q32 internal-busy polling intervals.

## Firmware Manifest and Compatibility Contract

Each slot contains a 4-KiB reserved manifest area followed by raw BIN data.

| Manifest field | Size |
|---|---:|
| Magic | 4 |
| Manifest format/protocol version | 4 |
| Header length | 2 |
| Target product/device identifier | 4 |
| Target MCU identifier | 4 |
| Hardware compatibility min/max or mask | 8 |
| Firmware major/minor/patch | 6 |
| Required bootloader version | 4 |
| Internal application load address | 4 |
| Binary image size | 4 |
| Whole-image CRC-32 | 4 |
| Build identity | 16 |
| Slot/image state | 4 |
| Flags | 4 |
| Future signature type/length | 4 |
| Reserved future signature/extension | 192 |
| Manifest CRC-32 | 4 |

Unused manifest bytes remain erased. Filename is traceability metadata only. Compatibility is decided from validated manifest numeric fields. The exact product, hardware, and protocol numeric encodings are cross-project contracts and must be assigned before implementation.

CRC uses `CRC-32/ISO-HDLC`: polynomial `0x04C11DB7` (`0xEDB88320` reflected), init/final XOR `0xFFFFFFFF`, RefIn/RefOut true, check `123456789` = `0xCBF43926`, stored little-endian. It detects accidental corruption only and does not authenticate origin. Slot mutable state is a separate word outside immutable manifest CRC coverage.

## External Slot Limits

Document `06` owns the exact physical map:

- Master Slot A: `0x040000`, length `0x0F0000`.
- Master Slot B: `0x130000`, length `0x0F0000`.
- Slave staging Slot A: `0x220000`, length `0x030000`.
- Slave staging Slot B: `0x250000`, length `0x030000`.

Master slot admission permits at most 896 KiB after the 4-KiB manifest reserve. Slave staging admission permits at most 128 KiB after its 4-KiB manifest reserve. Remaining aligned tail is reserved and must remain erased.

## Slot States and Upload

States are EMPTY, WRITING, VALID, and INVALID.

1. Erase only the selected slot.
2. Persist WRITING before accepting image bytes.
3. Stream complete manifest and BIN in bounded chunks.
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

- vector-table address is exactly `0x08020000`
- initial stack pointer lies in an allowed STM32F407VGT6 SRAM region and satisfies alignment requirements
- reset vector has Thumb bit set and points within `0x08020000..0x080FFFFF`
- descriptor magic/version/generation/commit/CRC and target/hardware compatibility
- declared image size is within 896 KiB and address arithmetic cannot overflow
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
5. Erase only application sectors 5–11 required by the declared image span; ensure stale bytes cannot be treated as part of the image.
6. Program from external slot into `0x08020000` using bounded chunks.
7. Read back and compute CRC over exactly the declared image size.
8. Validate application vectors and compatibility metadata.
9. Write/read-back the new Installed Application Descriptor.
10. Write `TRIAL_BOOT_PENDING`, increment persistent trial-attempt state, and start the application.

## Trial Boot and Health Confirmation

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

Permanent bootloader UART recovery supports device/layout/status display, slot summary, selected-slot erase, complete manifest+BIN upload, validation, VALID/INVALID transition, installation, internal verification, application-start attempt, and reset.

It does not support authentication, resume, chunk repair, arbitrary memory editing, dynamic partitions, bootloader overwrite, or full application diagnostics. Every command still receives framing, bounds, target, state, and integrity validation. Application debug is inactive while bootloader owns UART.

## Watchdog and Reset

- Application staging reports bounded progress; Supervisor services STWD100 only while mandatory tasks remain healthy.
- Controlled reset waits only for bounded persistence and response-acceptance steps.
- Bootloader watchdog service/configuration must account for maximum sector erase, internal program, verification, and serial transfer deadlines.
- Watchdog is serviced only at verified forward-progress points; an interrupted operation restarts from a defined recovery path.

## Resource Requirements and CubeMX Impact

| Resource | Value | Status |
|---|---:|---|
| Permanent bootloader internal Flash | 128 KiB | Confirmed; compiled map proof required |
| Master application internal Flash | 896 KiB | Confirmed maximum |
| Master external slot | 960 KiB each x2 | Confirmed |
| Slave external staging slot | 192 KiB each x2; 128-KiB BIN envelope | Confirmed Master-side |
| Manifest RAM parse workspace | 512 bytes | Confirmed provisional |
| OTA workflow state | 512 bytes | Confirmed provisional |
| CRC/program page reuse | 256 bytes | Confirmed |
| LoRa OTA data/packet | 160/234 bytes | Confirmed in `03` |
| Bootloader UART | Existing physical UART | Confirmed; pins deferred |

Storage/OTA core workspace is 2,304 bytes. Separate shared pools are 512-byte HTTP upload and 1,024-byte log export pools; neither is included in the core subtotal. No complete image is held in SRAM.

## Verification and Failure Injection

- Application linker origin/vector relocation is exactly `0x08020000`.
- Bootloader rejects any erase/program range below `0x08020000`, beyond `0x080FFFFF`, overflowing arithmetic, or crossing the reserved boundary.
- Option-byte/write-protection commissioning check detects an unprotected permanent region where protection is required.
- A maximum 896-KiB image installs through sector 11; one extra byte is rejected before erase.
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

- STM32F407VGT6 Master memory geometry and sector-aligned 128-KiB bootloader / 896-KiB application layout.
- Master linker/vector origin `0x08020000`, bootloader non-write boundary, and bootloader update exclusion.
- Exact Master/slave external slots from document `06`.
- Integrity-only policy, 4-KiB manifest reserve, four slot states, no resume, redundant request/result records, interrupted-install policy, one slave session/chunk, and serial-recovery boundary.
- Slave implementation is a separate project; Master-side staging envelope and protocol contract remain authoritative here.
- Node local-history partitions/export belong to separate node projects and create no Master history-retrieval ownership.

### Open Decisions

- Numeric Master/slave product, hardware, and protocol compatibility codes.
- Bootloader watchdog and application-confirmation timing after measurement; trial-attempt limit is confirmed as two.
- Slave-project interface values listed above.

### Deferred Implementation Choices

- Serial recovery framing, startup-entry window duration, internal Flash programming helper, exact bootloader stack/RAM, and compiled map proof.

## Back-Annotation Required

Back-annotate measured bootloader size/timing, generated linker/map checks, and future slave-project interface values. No CubeMX Resource Baseline is created before Phase 2 approval.

## Out of Scope

Cryptographic signature/authenticity, resumable upload, dynamic partitions, bootloader OTA update, slave internal implementation, production source code, and current CubeMX allocation.
