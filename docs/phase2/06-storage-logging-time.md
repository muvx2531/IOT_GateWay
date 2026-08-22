# Storage, Logging, and Time

## Purpose

Define exact Master W25Q32 partitioning, power-loss-safe persistent records, Master-authoritative UTC, Master-local SHT31 circular logging, restricted degraded operation, and OTA storage boundaries.

## Confirmed Architecture Inputs

- The fitted Master MCU is STM32F407 with 512 KiB internal Flash and 192 KiB SRAM including CCM RAM. The legacy project part label is not authority for usable Flash capacity.
- Permanent Master bootloader is `0x08000000..0x0800FFFF` (64 KiB).
- Master application starts at `0x08010000` and may occupy 448 KiB through `0x0807FFFF` on the fitted 512-KiB device.
- Master and each STM32L071CB LoRa slave use W25Q32 external Flash.
- Master W25Q32 preserves two Master firmware slots and two slave-image staging slots.
- Maximum Master BIN envelope is 448 KiB; maximum Master-side slave BIN staging envelope is 128 KiB per slot.
- Storage + OTA Runtime exclusively owns normal Master runtime W25Q32 access after bootstrap handover.
- Master RTC is authoritative UTC.
- STM32 RTC is the sole Gateway calendar-time source. Version 1 has no NTP/SNTP client; RTC correction is an explicit user action through the local Web UI/HTTP Engineering path.
- LoRa/wired latest Runtime State preserves synchronized source RTC UTC plus Gateway monotonic reception/acquisition tick, but Master W25Q32 never stores those remote records. Master-local SHT31 history uses Master RTC UTC.
- Master, LoRa-node, and wired-node local history intervals are independently configurable integer seconds, default/minimum 300 and maximum 86,400.
- Persistent and whole-image records use CRC-32/ISO-HDLC for accidental-corruption detection.

## W25Q32 Geometry

| Property | Value |
|---|---:|
| Capacity | 4,194,304 bytes (`0x400000`) |
| Page program | 256 bytes (`0x100`) |
| Minimum erase sector | 4,096 bytes (`0x1000`) |
| 32-KiB block | 32,768 bytes (`0x8000`) |
| 64-KiB block | 65,536 bytes (`0x10000`) |
| Erased value | `0xFF` |

Partitions and every erase/program request use compile-time checked offset/length bounds. Firmware slots and the log/reserve boundaries are 64-KiB aligned. A/B persistent copies occupy separate 4-KiB sectors inside their assigned 64-KiB regions.

## Ownership

- Pre-scheduler Platform Bootstrap temporarily reads minimum configuration/metadata, leaves the device idle, then hands ownership to Storage + OTA Runtime.
- Only Storage + OTA Runtime accesses Master W25Q32 during application runtime.
- Storage exclusively owns W25Q32 device state, chip-select sequencing, commands, and workflows. Because W25Q32 shares physical SPI2 with E22/SX1262, physical SPI2 HAL/DMA transactions are serialized by the passive Shared SPI2 Bus Module.
- Permanent bootloader owns W25Q32 while the application is not executing.
- Application writes boot-request records; bootloader consumes requests and writes installation-result records.
- Record-format definitions are shared contracts, but writer ownership remains explicit per partition.
- Slave internal storage implementation belongs to the separate slave project; Master defines only staging and protocol contracts.

## Exact Master W25Q32 Partition Map

| Offset | Length | Erase alignment | Purpose | Writer/owner | Format owner | Power-loss behavior |
|---:|---:|---:|---|---|---|---|
| `0x000000` | `0x010000` (64 KiB) | 4 KiB | Boot requests, installation results, OTA workflow metadata | Application/bootloader by record ownership; Storage during runtime | `07` | Redundant A/B generations; newest valid CRC/commit wins |
| `0x010000` | `0x010000` (64 KiB) | 4 KiB | Master persistent configuration | Storage | `06` | A/B sector commit; old valid copy preserved |
| `0x020000` | `0x010000` (64 KiB) | 4 KiB | Engineering credential record | Storage; Network reads verifier through bounded interface | `05` policy / `06` envelope | A/B sector commit; plaintext prohibited |
| `0x030000` | `0x010000` (64 KiB) | 4 KiB | Persistent metadata, time discontinuity/index checkpoints | Storage; bootloader reads compatible subset | `06` | A/B critical records; append/commit for discontinuities |
| `0x040000` | `0x0F0000` (960 KiB) | 64 KiB | Master firmware Slot A | Storage upload; bootloader install/read | `07` | WRITING never selectable; VALID only after complete verification |
| `0x130000` | `0x0F0000` (960 KiB) | 64 KiB | Master firmware Slot B | Storage upload; bootloader install/read | `07` | Same as Slot A |
| `0x220000` | `0x030000` (192 KiB) | 64 KiB | Slave-image staging Slot A | Storage workflow | `07` Master/slave contract | WRITING/VALID/INVALID; no resume |
| `0x250000` | `0x030000` (192 KiB) | 64 KiB | Slave-image staging Slot B | Storage workflow | `07` Master/slave contract | Same as slave Slot A |
| `0x280000` | `0x170000` (1,472 KiB) | 64 KiB sectors/blocks | Master-local SHT31 circular log and time-discontinuity events | Storage | `06` | Append/commit; reconstruct; overwrite oldest |
| `0x3F0000` | `0x010000` (64 KiB) | 64 KiB | Reserved growth/recovery space | No normal writer until future format assignment | Future | Remains erased; excluded from all normal operations |

### Capacity Arithmetic

- Fixed metadata/configuration/credential reservation: `4 x 0x010000 = 0x040000` = 256 KiB.
- Each Master slot retains the existing `0x0F0000` = 960-KiB partition for compatibility, but Version 1 admits only a 4-KiB manifest plus a 448-KiB BIN; the remaining tail stays reserved.
- Two Master slots: `2 x 0x0F0000 = 0x1E0000` = 1,920 KiB.
- Each slave staging slot: 4-KiB manifest + 128-KiB envelope = 132 KiB; 64-KiB alignment produces `0x030000` = 192 KiB.
- Two slave staging slots: `0x060000` = 384 KiB.
- Reserved growth/recovery: `0x010000` = 64 KiB.
- Historical log: `0x400000 - 0x040000 - 0x1E0000 - 0x060000 - 0x010000 = 0x170000` = 1,507,328 bytes (1,472 KiB).
- Final end: `0x280000 + 0x170000 + 0x010000 = 0x400000`; unallocated gap is zero and overlap is zero.

No frozen dual-slot requirement is reduced. The 60-KiB unused tail inside each Master slot and 60-KiB unused tail inside each slave staging slot provide per-slot alignment/growth margin beyond manifest plus maximum current envelope.

### Exact OTA Metadata Subpartitions

| Range | A/B sectors | Record | Writer ownership |
|---|---|---|---|
| `0x000000..0x001FFF` | `0x000000`, `0x001000` | Boot Request A/B | Application through Storage |
| `0x002000..0x003FFF` | `0x002000`, `0x003000` | Installation Result A/B | Bootloader only |
| `0x004000..0x005FFF` | `0x004000`, `0x005000` | Installed Application Descriptor A/B | Bootloader only |
| `0x006000..0x007FFF` | `0x006000`, `0x007000` | Legacy trial/application-confirmation allocation; reserved pending boot-contract reconciliation | Version 1 Main Application does not write post-install confirmation; do not reuse until frozen bootloader/Qt contract is reconciled |
| `0x008000..0x009FFF` | `0x008000`, `0x009000` | OTA Workflow Metadata A/B | Storage |
| `0x00A000..0x00FFFF` | six sectors | Metadata growth/recovery reserve | No normal writer |

Each copy has its own 4-KiB erase sector. An erase for one record type cannot touch another type. The `0x030000` persistent metadata partition stores only summaries, indexes, checkpoints, and latest discontinuity metadata; authoritative Time Discontinuity events exist once in the Master circular history stream.

## Persistent Record Envelope

| Field | Size |
|---|---:|
| Magic | 4 |
| Format version | 2 |
| Header length | 2 |
| Payload length | 4 |
| Generation | 4 |
| State/commit marker | 4 |
| Payload CRC-32 | 4 |
| Header CRC-32 | 4 |
| Reserved extension | 8 |

Critical mutable records use A/B sectors:

1. Validate magic, version, bounds, header CRC, payload CRC, and committed state.
2. Select newest valid generation using unsigned modular comparison.
3. Erase the inactive sector.
4. Write WRITING envelope and payload.
5. Read back and verify.
6. Program the one-way committed marker last.
7. Re-read and select the new copy before retiring the previous copy.

Interrupted WRITING copies are ignored. If both required configuration copies fail, application enters explicit Configuration Recovery / Provisioning Mode: no normal readiness or network service, no silent defaults, and outputs/protected power remain board-safe. Trusted local application provisioning may intentionally restore defaults only by validated command followed by new versioned write, read-back, CRC/commit, and newest-generation verification. Normal startup resumes only after valid selection. This mode is distinct from bootloader serial recovery, which repairs firmware when application recovery cannot run.

## CRC-32 and Commit Rules

All Master persistent records, manifests, installed descriptors, boot requests/results, confirmation records, and whole images use `CRC-32/ISO-HDLC`: width 32, polynomial `0x04C11DB7`, reflected representation `0xEDB88320`, init `0xFFFFFFFF`, RefIn/RefOut true, final XOR `0xFFFFFFFF`, check value for ASCII `123456789` equal to `0xCBF43926`. Stored CRC integers are little-endian. CRC provides accidental-corruption detection only.

- Payload CRC covers payload bytes only; Header CRC covers immutable header bytes only.
- Mutable commit/state words are outside immutable CRC coverage.
- Historical record and sector commit words are excluded from immutable CRCs.
- No CRC-covered byte changes after its CRC is written.
- Slot mutable state uses a separate word outside immutable manifest CRC coverage.
- Boot request/result/descriptor/confirmation records use the same immutable-plus-commit rule.

NOR-safe state words are `ERASED=0xFFFFFFFF`, `WRITING=0xFFFFFFFE`, `COMMITTED=0xFFFFFFFC`, and `INVALID=0xFFFFFFF8`. Transitions only program `1 -> 0`; reuse requires erase.

## Exact Persistent Binary Codec

All multibyte integers are little-endian and decoded with explicit bounds-checked helpers; Flash bytes are never cast to unpacked C structures. Every A/B sector record uses this exact 64-byte envelope:

| Offset | Size | Field |
|---:|---:|---|
| 0 | 4 | Magic |
| 4 | 2 | Record type |
| 6 | 2 | Format version = 1 |
| 8 | 4 | Total encoded length = 64 + fixed payload length |
| 12 | 4 | Payload length |
| 16 | 4 | Generation |
| 20 | 8 | Reserved zero |
| 28 | 4 | Header CRC over `[0,28)` |
| 32 | 4 | Mutable state/commit word; excluded from immutable CRCs |
| 36 | 4 | Payload CRC over `[64,64+PayloadLength)` |
| 40 | 24 | Reserved zero |
| 64 | fixed | Record-specific payload |

Maximum payload is 4,032 bytes. Valid selection requires known type/version, exact lengths, reserved-zero, COMMITTED state, both CRCs, and newest generation by modular comparison. ERASED/WRITING/INVALID, malformed, unknown, overflowed, or conflicting records are rejected. A/B updates preserve the old valid sector until new immutable bytes/CRCs/read-back/commit verify.

| Record | Writer -> readers | A/B sectors | Payload / total | Exact payload offsets |
|---|---|---|---:|---|
| Boot Request | Storage -> bootloader | `000000/001000` | 32 / 96 | `0 seq:4, 4 code:2, 6 slot:1, 7 reserved:1, 8 target:4, 12 semver:6, 18 reserved:14` |
| Installation Result | bootloader -> application | `002000/003000` | 48 / 112 | `0 result_seq:4, 4 source_req:4, 8 action:2, 10 slot:1, 11 code:1, 12 semver:6, 18 detail:2, 20 reserved:28` |
| Installed Application Descriptor | bootloader -> bootloader/application | `004000/005000` | 80 / 144 | `0 request_gen:4, 4 semver:6, 10 build_id:16, 26 product:4, 30 mcu:4, 34 hw:8, 42 load:4, 46 size:4, 50 image_crc:4, 54 source_slot:1, 55 install_state:1, 56 reserved:24` |
| Trial/Confirmation | Storage and bootloader by state ownership | `006000/007000` | 48 / 112 | `0 descriptor_gen:4, 4 state:1, 5 attempts:1, 6 candidate:1, 7 rollback:1, 8 confirmation_gen:4, 12 role_flags:4, 16 reason:4, 20 reserved:28` |
| OTA Workflow | Storage -> bootloader/application | `008000/009000` | 64 / 128 | `0 candidate_gen:4, 4 rollback_gen:4, 8 candidate_slot:1, 9 known_good_slot:1, 10 trial_state:1, 11 attempts:1, 12 lock_flags:4, 16 candidate_id:16, 32 known_good_id:16, 48 reserved:16` |
| Master Configuration | Storage -> application | `010000/011000` | 2,048 / 2,112 | fixed versioned TLV area; canonical ordering, zero-filled remainder, duplicates/unknown mandatory TLVs rejected |
| Engineering Credential | Storage -> Network | `020000/021000` | 128 / 192 | `0 algorithm:2, 2 verifier_version:2, 4 salt_len:2, 6 verifier_len:2, 8 work_factor:4, 12 salt:32, 44 verifier:64, 108 reserved:20` |
| Time/Index Metadata | Storage -> application | `030000/031000` | 128 / 192 | `0 rtc_state:4, 4 latest_utc:8, 12 log_generation:4, 16 oldest_seq:4, 20 newest_seq:4, 24 write_offset:4, 28 discontinuity_summary:32, 60 reserved:68` |

Each Master slot reserves one 4,096-byte erase sector for its manifest, but the private-test Version 1 encoded manifest is exactly 48 bytes at sector offset zero. Bytes `48..4095` remain erased `0xFF`; they are not transferred, CRC-covered, parsed, or programmed. The little-endian codec is: magic `0:4`, format version `4:2` (=1), encoded length `6:2` (=48), semantic version `8:6` as three `uint16`, reserved zero `14:2`, image size `16:4`, image CRC `20:4`, build identity `24:16`, manifest CRC `40:4` over immutable bytes `[0,40)`, and mutable slot state `44:4` outside CRC coverage. Product, MCU, hardware compatibility, load address, required bootloader version, flags, and signature fields are intentionally absent from this private-test format. The Master bootloader is built for one fixed STM32F407 gateway target and always installs to compiled constant `0x08010000`; the state word is written only by the storage owner. A future production or multi-target format requires a new manifest version rather than reinterpreting Version 1.

Compile-time and host-vector tests verify every offset/length, sector fit/non-overlap, little-endian round trip, CRC range, commit exclusion, state transition, generation wrap selection, unknown-version rejection, and reserved-byte rule.

## Installed Descriptor and Trial Confirmation Storage

Installed Application Descriptor A/B records are bootloader-owned and contain magic/version, generation, source request generation, semantic version, build identity, target product/MCU/hardware compatibility, load address, exact image size, whole-image CRC-32, source slot, installation state, commit word, record CRC, and reserved extension.

The former trial/application-confirmation state machine is superseded for Version 1 by `08-approved-implementation-decisions.md`. A verified installation is accepted immediately and Main Application writes no post-install confirmation. The legacy A/B allocation remains reserved until the frozen bootloader/Qt contract is reconciled; application storage must not repurpose or erase it speculatively.

For Version 1, OTA workflow metadata persists upload/install progress, explicit install intent, selected slot, image identity, and terminal installation result. It does not contain application confirmation, trial attempts, health promotion, or automatic rollback state. A previously valid image should be retained in the non-selected slot when practical so the user can reinstall it through serial recovery.

## Configuration and Credential Recovery

Master configuration includes network mode/addresses, hostname, MasterN, RTC policy metadata, LoRa profile, registered-node cache, cached confirmed node-local history intervals, wired addresses, output/power safe policy, Master-local history interval, schema version, and CRC. Current LoRa reporting and wired polling cadences are fixed product constants and are not persistent configuration.

- Every update is validated and asynchronous through Storage.
- Terminal success requires write, read-back, CRC, commit, and newest-generation selection verification.
- Credential material is a separate versioned verifier record supporting preferred PBKDF2-HMAC-SHA-256 or reviewed salted SHA-256 fallback. It contains algorithm/version, unique hardware-random salt at least 128 bits, work factor where applicable, verifier length/bytes, and envelope integrity. Fallback hashing uses encoded domain separator and explicit salt/password lengths; plaintext, reversible, CRC, unsalted, constant-salt, or ambiguous concatenation formats are prohibited.
- PBKDF2 iterations target measured 20–50 ms. PBKDF2 absence is not a blocker; fallback performance is also measured and recorded.
- Weather logs never contain credentials or session data.

## Master RTC and Time Records

RTC validity distinguishes unknown, valid, fault, backup-domain loss, and corrected/discontinuous states. Startup validates calendar ranges, backup-domain evidence, persistent metadata, and plausibility against last persisted UTC where available. Failure never fabricates time.

Authenticated Web correction is validated by Network and dispatched to Supervisor/time owner. Trusted local UART correction is validated by Supervisor. Storage records validity and discontinuity metadata asynchronously.

Every forward/backward correction appends a Time Discontinuity record containing old/new UTC, monotonic tick, source, reason, delta, sequence, CRC, and commit marker. Monotonic deadlines never change.

## Master Historical Event Format

Master W25Q32 stores only onboard SHT31 history. Records are versioned 64-byte encodings and never cross a 4-KiB erase-sector boundary.

| Field | Bytes |
|---|---:|
| Magic, version, type, length | 8 |
| Record sequence | 4 |
| Master RTC UTC seconds and milliseconds/status | 12 |
| Gateway monotonic acquisition tick | 4 |
| Temperature FLOAT32 and validity/reason | 8 |
| Humidity FLOAT32 and validity/reason | 8 |
| Acquisition/status flags and reserved extension | 8 |
| Record CRC-32 and commit marker | 8 |
| Alignment/reserved | 4 |
| **Total** | **64** |

Every absolute monotonic Master history deadline creates one expected 64-byte record using the latest coherent SHT31 state. Valid values are stored normally; unavailable fields are stored explicit-invalid with reason. Invalid Master RTC produces UTC-invalid status plus available monotonic acquisition/deadline context without fabricated UTC. A history point is not skipped solely because SHT31 or RTC is invalid. SHT31 acquisition remains exactly every 1 second and Flash is not written at that cadence.

LoRa and wired measurements are never written, cached, mirrored, reconstructed, or temporarily staged as Master history.

## Circular Log and Erase Management

- Each 4-KiB sector has a versioned header with generation, starting sequence, CRC, and commit state.
- Records append then commit; uncommitted tails are ignored.
- Storage pre-erases the next sector during bounded slack before current-sector exhaustion.
- On wrap, the oldest committed sector is erased and reused; overwrite-oldest is explicit.
- Startup scans sector headers, then only boundary sectors in detail, to reconstruct oldest/newest sequence and write position. Periodic A/B index checkpoints accelerate but never replace reconstruction validity.
- Export snapshots bounded start/end sequences. Overwritten requested data returns an explicit gap.
- Time-discontinuity records share the Master-local stream so ordering with SHT31 records is preserved.

## Retention Calculation

At minimum 300-second Master history interval:

`86400 / 300 = 288 SHT31 records/day`

At 64 bytes per record:

`288 x 64 = 18,432 bytes/day`

For the exact `0x170000` log:

`1,507,328 / 64 = 23,552 records`

`23,552 x 300 seconds = 7,065,600 seconds = 81.78 days`

Sector headers, occasional time-discontinuity records, and unusable tail bytes reduce realized retention slightly. Therefore 81.78 days is the record-capacity calculation, not a guarantee including all overhead. Longer configured intervals increase retention proportionally.

## Scheduling, Overload, and Busy State

Request classes are critical metadata, Master SHT31 logging, Master-local Engineering export, OTA staging, and maintenance erase.

Storage participates in the static two-buffer upload pool (2 x 256 bytes) and export pool (2 x 512 bytes) defined in `01`/`05`. Buffer ownership transfers only by index through capacity-two ready/release queues. Cancellation/reset returns ownership deterministically; Storage never retains released buffers. Export formatting uses complete bounded CSV lines and page-level fairness with logging/OTA.

Every W25Q32 command uses a bounded Shared SPI2 transaction with only W25Q32 CS asserted. Storage releases SPI2 immediately after issuing erase/program and never holds the shared-bus mutex during W25Q32 internal busy time. Status polling is scheduled as later short transactions. Page programming, image upload, CRC verification, history scans, and export reads release SPI2 between bounded chunks, allowing pending LoRa transactions to proceed without waiting for a full Flash operation.

- Critical commit integrity has highest storage priority.
- Master-local logging receives bounded fairness during export/OTA.
- Export and OTA operate in page/chunk increments and yield between increments.
- Driver waits use datasheet-derived finite program/erase deadlines and reset/reprobe on timeout.
- A 256-byte page workspace and 512-byte scan/index workspace are static.
- Accepted-event queue is provisionally 8 x 64 = 512 bytes pending measured erase timing.
- Queue overflow never blocks current-state publication and is never silent: dropped-history counters increment and sustained failure affects Storage health/watchdog eligibility.
- Storage publishes operation type, busy duration, progress generation, backlog, and last successful progress tick to Supervisor.

## Restricted Degraded Mode

After valid startup configuration is loaded, runtime W25Q32 failure may enter restricted mode:

- acquisition and current HTTP remain available
- logging, persistent configuration/credential writes, OTA staging, and boot requests are rejected
- Storage remains alive and performs bounded recovery probes
- no operation claims persistent success

Before valid startup configuration is loaded, unrecoverable storage invalidity prevents normal readiness.

## Resource Requirements and CubeMX Impact

| Storage-owned static resource | Bytes | Status |
|---|---:|---|
| Master SHT31 event queue | 512 | Provisional, 8 x 64 |
| Page workspace | 256 | Confirmed preliminary |
| Scan/index workspace | 512 | Confirmed preliminary |
| Configuration/metadata/manifest workspace | 1,024 | Confirmed provisional |
| **Storage/OTA workspace total** | **2,304** | Excludes task stack |

The 2,304-byte core is exactly event queue 512 + page 256 + scan/index 512 + configuration/metadata/manifest/workflow 1,024. Shared upload 512 and export 1,024 pools are separate and counted only in `01`.

W25Q32 partition arithmetic is exact for the confirmed envelopes. Final measured Flash busy bounds require the selected SPI clock, driver, and device timing policy.

## Verification and Failure Injection

- Compile-time and host-side tests prove every partition start/end, alignment, non-overlap, and total `0x400000` bound.
- Maximum 448-KiB Master BIN plus the reserved manifest sector fits both existing `0x0F0000` physical slots; one byte beyond the 448-KiB application envelope is rejected even though the external slot has an unused reserved tail.
- Maximum 128-KiB slave BIN plus manifest fits both `0x030000` slots; one extra byte is rejected.
- No operation can address the 64-KiB reserve or another partition accidentally.
- Power loss at every A/B erase/write/commit step selects old or new valid copy.
- Power loss at every immutable write, CRC write, descriptor/trial update, read-back, and final commit selects a valid old or new state.
- CRC-32/ISO-HDLC known vector `123456789` produces `0xCBF43926`; commit-word changes are excluded while immutable-byte mutation is detected.
- Erasing any metadata A/B copy cannot erase another record type.
- Both invalid required configuration copies prevent readiness.
- Both-invalid configuration enters safe Configuration Recovery / Provisioning Mode with no normal network/default load; intentional provisioning must write/read-back/CRC/commit/select a new valid generation before readiness.
- SHT31 acquisition remains 1 second while every independent history deadline emits exactly one immutable valid/explicit-invalid event with sample-age context; Storage never reconstructs it later.
- Master RTC UTC and Gateway monotonic acquisition tick remain distinct through append/export.
- LoRa and wired accepted measurements never enter Master W25Q32 or Master export.
- Master-local export iterates and formats one bounded 64-byte record at a time without full-range RAM buffering.
- Every absolute history deadline writes either valid values or explicit-invalid sensor/UTC state; invalid input never silently removes the expected history point.
- RTC correction records discontinuity and preserves monotonic deadlines.
- Partial records/sectors reconstruct safely; wrap overwrites oldest and reports gaps.
- Queue overload increments loss diagnostics and affects health according to the approved bound.
- Shared-SPI2 contention, timeout, CS-overlap prevention, Flash-busy release, and LoRa-latency tests prove that no W25Q32 operation monopolizes SPI2.
- Runtime Flash failure enters restricted mode.
- Concurrent public HTTP, Master-local export, logging, and OTA preserve bounded page-level scheduling.

## Decision Status

### Confirmed Decisions

- STM32F407VET6 Master layout inputs and exact W25Q32 partition map.
- Two 960-KiB Master slots, two 192-KiB slave staging slots, 1,472-KiB log, and 64-KiB reserve.
- A/B commit strategy, 64-byte Master SHT31 record, overwrite-oldest ring, source-time policy, and restricted degraded mode.
- Master history interval minimum 300 seconds and calculated 81.78-day record-capacity retention before overhead.
- Remote nodes own their own W25Q32 history and future transport-independent local CSV export architecture.
- 2,304-byte provisional Storage/OTA application workspace excluding stack.

### Open Decisions

- Measured PBKDF2 iteration count when available and measured salted-SHA-256 fallback performance.
- Final Storage busy limits after measured W25Q32 timing; event-queue depth is selected as eight.

### Deferred Implementation Choices

- Future assignment of reserved Master space.

## Back-Annotation Required

Update `01` with the exact partition result, eight-event queue, 2,304-byte workspace, and later measured Storage busy bound. Coordinate manifest/slot behavior with `07`.

## Remote-Node Local History Contract

Each LoRa and RS-485 node stores only its own measurements in its own W25Q32 circular log. Node projects shall implement compact versioned records with integrity checking and an independently configurable history interval of at least 300 seconds.

Future local export architecture is transport-independent:

`W25Q32 circular history log -> bounded time-range reader/iterator -> bounded CSV/text formatter -> abstract byte-stream output -> future USB CDC transport`

The reader accepts optional UTC start/end bounds, validates one record at a time, reports corruption without fabricating values, exposes oldest/newest retained UTC and record-count/partial-range information where possible, supports cancellation, and coexists with acquisition/log writes. The formatter emits one bounded CSV line at a time. Neither component calls USB APIs, buffers the full log, or uses unbounded allocation.

USB CDC command syntax, descriptors, endpoints, middleware, buffers, interrupts, pins, and resource budgets belong to the separate node projects and are outside current Version 1.

## Out of Scope

Filesystem, cloud export, Master retrieval of remote history, dynamic partition resizing, slave internal partition implementation, USB CDC implementation, source code, and current CubeMX allocation.
