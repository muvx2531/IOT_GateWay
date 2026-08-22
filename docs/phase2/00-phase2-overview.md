# Phase 2 Overview

## Purpose

Phase 2 converts the frozen Phase 1 architecture baseline into an implementation-ready detailed design for the Master Weather Gateway.

Phase 2 defines how the approved architecture will operate in sufficient detail for firmware implementation, integration, and verification to begin without reopening major system ownership or boundary decisions.

This document is the control document for Phase 2. It defines the scope, document organization, dependencies, shared design rules, deliverables, and exit criteria. Detailed subsystem decisions belong in the corresponding Phase 2 documents.

The audit-approved implementation decisions in `08-approved-implementation-decisions.md` are the latest frozen decision layer. They supersede older conflicting wording and must be checked before implementing any subsystem.

## Phase 1 Baseline

The following Phase 1 decisions are inputs to Phase 2 and shall not be changed silently:

- The gateway is based on factory-fitted STM32F407VET6 and FreeRTOS.
- CycloneTCP provides the Ethernet, TCP/IP, HTTP, and local web-service foundation through the LAN8742 interface.
- The system operates only on the trusted local LAN in Version 1.
- Public weather monitoring and current-weather JSON are read-only and available without authentication to multiple concurrent local clients.
- Configuration, diagnostics, control functions, maintenance functions, and OTA operations share one authenticated engineering access path, with at most one active engineering session.
- The master gateway measures indoor ambient temperature and humidity using its onboard SHT31.
- Remote outdoor measurements may arrive from heterogeneous LoRa slave nodes.
- Wired outdoor sensor measurements may arrive through the RS-485 sensor-ingress interface.
- RS-485 is not a maintenance or debug interface.
- The dedicated debug UART is used for local debug, maintenance, and recovery access.
- Received remote records are validated before current-state acceptance; locally acquired Master SHT31 records are separately validated before current-state acceptance and Master-local historical logging.
- The authoritative Runtime State Module is passive and is not a dedicated FreeRTOS task.
- Each runtime-state domain has one designated writer, while readers obtain coherent snapshots.
- The System Supervisor Task owns system health, watchdog decisions, and PE1 status indication state.
- The Network / HTTP Task owns CycloneTCP servicing, HTTP processing, authentication, and web responses.
- The LoRa Task owns LoRa measurement and command transport, including OTA transport outcomes, but does not own the overall OTA workflow.
- The Sensor + RS-485 Task owns onboard SHT31 acquisition, wired RS-485 sensor acquisition, isolated external output execution/state, and protected RS-485 sensor power-domain execution/state.
- The Storage + OTA Runtime Task owns Master W25Q32 runtime operations, Master-local SHT31 historical logging, OTA staging, boot-request writes, and overall slave-node OTA workflow progression.
- Master W25Q32 and E22/SX1262 share SPI2. A passive Shared SPI2 Bus Module owns the SPI2 HAL/DMA transaction state and serialization while Storage retains W25Q32 ownership and LoRa retains E22/SX1262 ownership.
- STM32F407 internal Flash is reserved for the permanent bootloader and application firmware.
- Master W25Q32 stores Master configuration, engineering access data, Master-local SHT31 history, OTA staging, OTA metadata, and required cached data. Each remote node owns its own local W25Q32 history.
- Timekeeping uses the STM32F407 RTC backup domain with 32.768 kHz LSE and CR1220 backup battery.
- ESP32, USB CDC, cloud connectivity, MQTT, VPN, port forwarding, and public-internet operation are outside Version 1 scope.

Confirmed audit refinements: Gateway remains an HTTP server and clients pull current JSON; MQTT is absent. Gateway calendar time comes only from STM32 RTC and is set explicitly through the local Web UI; NTP/SNTP is absent. Sensor Nodes publish uptime/sequence and do not require calendar-time synchronization. The factory-fitted MCU is STM32F407VET6 with 512 KiB total internal Flash and Main Application at `0x08010000..0x0807FFFF`. Full values and precedence are recorded in `08-approved-implementation-decisions.md`.

Confirmed Phase 2 refinement: the device-local historical-ownership decision supersedes the generic Phase 1 wording that could be read as sending every accepted remote measurement to the Master logger. Task ownership is unchanged, but only Master SHT31 events enter Master W25Q32; LoRa and wired nodes retain their own history locally. Frozen Phase 1 files remain unchanged and this explicit refinement is the governing detailed-design interpretation.

Confirmed Phase 2 cadence refinement: fixed 10-second LoRa reporting and fixed 100-second offline timeout supersede the Phase 1 provisional cached-transmission-interval and interval-confirmation fields. No ownership or task-model decision changes.

If detailed design work reveals a genuine technical contradiction with this baseline, the issue shall be recorded explicitly and reviewed as an architecture change before any Phase 1 decision is revised.

## Phase 2 Goals

- Define the concrete FreeRTOS execution and synchronization model.
- Define implementation-ready runtime-state structures and snapshot semantics.
- Define LoRa measurement, configuration, acknowledgment, retry, timeout, registration, and OTA transport behavior.
- Define onboard SHT31 and RS-485 acquisition timing and control behavior.
- Define CycloneTCP integration, HTTP service boundaries, authentication behavior, and API contracts.
- Define W25Q32 partitioning, persistent records, weather logging, retention, and power-loss behavior.
- Define RTC use, timestamp ownership, and time-correction behavior.
- Complete the Master OTA/bootloader/recovery design and the Master-side interface contract for the separate slave project; do not finalize slave internal bootloader/linker layout here.
- Define measurable resource limits and failure-handling behavior.
- Define verification and failure-injection requirements for implementation.

## Phase 2 Document Set

Phase 2 shall use the following eight documents:

1. `00-phase2-overview.md`
   - Phase scope, baseline, document map, dependencies, shared rules, deliverables, and exit criteria.

2. `01-freertos-runtime-design.md`
   - Task execution model, priorities, timing constraints, events, queues, notifications, synchronization, blocking rules, DMA/ISR interaction, stack-budget method, startup sequencing, and watchdog health reporting.

3. `02-runtime-state-data-model.md`
   - Master, wired-sensor, and LoRa-node runtime structures; node capacity; field capability and validity; current-state updates; coherent snapshots; counters; online/offline state; and concurrency rules.

4. `03-lora-application-protocol.md`
   - Measurement and command message classes, packet validation, pairing-gated registration, configuration query/change flows, acknowledgments, retries, timeouts, duplicate handling, and the boundary between OTA workflow and LoRa transport.

5. `04-rs485-and-local-sensors.md`
   - Onboard SHT31 acquisition, RS-485 sensor-bus state machine, DMA-assisted I/O, wired-sensor polling and validation, eFuse-controlled sensor power, isolated PLC outputs, and timing constraints.

6. `05-network-http-security.md`
   - CycloneTCP runtime integration, connection limits, HTTP request and response boundaries, public and engineering service separation, authentication, single engineering session, inactivity timeout, request validation, and API contracts.

7. `06-storage-logging-time.md`
   - Exact Master W25Q32 partition map and persistent records, plus contractual/deferred storage requirements for separate node projects, Master-local SHT31 logging, node-local history, and future USB CDC export boundary.

8. `07-ota-bootloader-recovery.md`
   - Complete Master manifests, dual slots, installed descriptor, trial boot, OTA metadata, installation/recovery, and serial recovery; Master-side manifest/transport contract for the separate slave project.

After documents `01` through `07` have been fully reviewed and approved, Phase 2 shall produce the following supporting artifact:

- `appendices/cubemx-resource-baseline.md`
  - Consolidated implementation input for creating and reviewing the future STM32CubeMX `.ioc` project, covering approved MCU/package, clocks, pins, peripherals, DMA, interrupts, RTOS objects, task stacks, heap policy, static RAM, buffers, timers, safe startup states, and generated-code boundaries.

The CubeMX Resource Baseline shall not be created or populated before the owning technical documents are approved. It is not a second authority for subsystem design. It shall consolidate approved resource requirements from documents `01` through `07` and reference the owning document for each decision.

The detailed documents shall reference shared decisions rather than copying large sections from one another. The document that owns a design decision remains authoritative for that topic.

## Document Ownership Boundaries

- FreeRTOS scheduling, inter-task communication, synchronization mechanisms, ISR interaction, and runtime health reporting belong in `01-freertos-runtime-design.md`.
- Runtime data structures, designated-writer update behavior, coherent reads, and node-state semantics belong in `02-runtime-state-data-model.md`.
- LoRa application messages and radio command/acknowledgment behavior belong in `03-lora-application-protocol.md`.
- SHT31, RS-485, eFuse sensor power, and isolated output execution belong in `04-rs485-and-local-sensors.md`.
- HTTP, JSON/API transport contracts, authentication, sessions, and browser-facing service behavior belong in `05-network-http-security.md`.
- Persistent storage layout, records, logs, retention, RTC/time persistence, and storage recovery belong in `06-storage-logging-time.md`.
- Firmware-image lifecycle, boot decisions, installation results, bootloader behavior, and serial recovery belong in `07-ota-bootloader-recovery.md`.

Cross-subsystem behavior shall be defined by identifying the owner, requester, request data, completion result, timeout behavior, and failure behavior. A document shall not create a second owner for state or hardware already assigned elsewhere.

## Recommended Design Order

The recommended working order is:

1. FreeRTOS runtime design
2. Runtime state and data model
3. LoRa application protocol
4. RS-485 and local-sensor design
5. Storage, logging, and time design
6. Network, HTTP, and security design
7. OTA, bootloader, and recovery design
8. Final Phase 2 consistency review and overview completion

The sequence is dependency-driven:

- The runtime-state model depends on finalized task ownership and concurrency rules.
- Communication and acquisition designs depend on the runtime execution and state-update model.
- Storage design depends on accepted measurement-event and configuration ownership models.
- HTTP/API design depends on stable runtime snapshots, commands, diagnostics, and persistent configuration models.
- OTA detailed design depends on runtime messaging, LoRa transport, HTTP upload behavior, storage layout, reset behavior, and bootloader/application ownership boundaries.

Documents may be reviewed iteratively, but dependent decisions shall not be treated as final before their required inputs are stable.

## Shared Detailed-Design Rules

Every Phase 2 technical document shall clearly distinguish:

- confirmed Phase 1 architecture decisions
- new Phase 2 detailed-design decisions
- unresolved decisions requiring review
- implementation choices that may be selected during coding
- optional future improvements
- Version 1 requirements
- out-of-scope behavior

Each subsystem design shall define, where applicable:

- responsibilities and ownership
- inputs, outputs, and state transitions
- timing and latency constraints
- blocking and non-blocking behavior
- concurrency and synchronization boundaries
- resource limits and capacity assumptions
- normal operating flow
- validation and error handling
- timeout, retry, reset, and power-loss behavior
- diagnostics and health reporting
- acceptance and failure-injection tests

Every Phase 2 technical design document shall include a standard section named `Resource Requirements and CubeMX Impact`.

That section shall identify, where applicable:

- peripherals
- GPIOs
- DMA
- interrupts
- timers
- RTOS objects
- task stacks
- buffers and memory pools
- persistent storage
- expected throughput
- latency constraints
- CubeMX configuration impact
- unresolved resource dependencies or conflicts

Every item shall be marked `Confirmed`, `Open`, `Deferred implementation choice`, or `Not applicable` and shall identify the owning document when the decision is cross-subsystem.

During the design and review of documents `01` through `07`, resource requirements, unresolved dependencies, and possible conflicts shall be recorded in their owning documents. After those documents are approved, the approved resource decisions shall be consolidated in `appendices/cubemx-resource-baseline.md` for STM32CubeMX project creation and review.

Names established in Phase 1, including `MasterNode`, `SensorNodes`, `MasterN`, `NodeN`, and the approved weather-field names, shall remain consistent unless a documented compatibility issue requires review.

## Decision Management

Each Phase 2 document shall maintain a short decision-status section containing:

- Confirmed decisions
- Open decisions
- Deferred implementation choices

An open decision shall identify why it remains open and which later documents or implementation activities it blocks.

A deferred implementation choice shall not block Phase 2 exit and shall not alter architecture ownership, externally visible behavior, persistent compatibility, safety behavior, or resource feasibility.

Major decisions shall not exist only in diagrams, meeting notes, or source code. They shall be recorded in the owning Phase 2 document.

No important architectural or resource-allocation decision shall exist only in the STM32CubeMX `.ioc` file or generated-code comments. The `.ioc` project shall implement reviewed design decisions and shall not silently create new architecture decisions.

## Phase 2 Deliverables

Phase 2 shall produce an implementation-ready design containing:

- a complete task, event, queue, notification, synchronization, and ISR/DMA interaction model
- defined runtime-state structures, capacities, designated writers, and snapshot behavior
- defined LoRa application protocol behavior and message-flow state machines
- defined SHT31 and RS-485 timing, acquisition, power-control, and output-control behavior
- defined public and engineering HTTP/API contracts and access rules
- defined authentication and single-session behavior
- an exact fixed Master W25Q32 partition plan and bounded storage/partition/interface requirements for separate LoRa and RS-485 node projects; exact node-local maps remain separate-project deliverables
- defined persistent record formats and power-loss update policies
- defined historical logging, retention, and export behavior
- defined RTC and timestamp behavior
- defined OTA, bootloader, installation-result, and serial-recovery behavior
- preliminary RAM, stack, Flash, connection, queue, and throughput budgets
- subsystem verification plans and failure-injection requirements
- a resolved list of all architecture-blocking and implementation-blocking decisions
- a CubeMX Resource Baseline created after approval of documents `01` through `07`, consolidating their approved hardware, middleware, FreeRTOS, memory, timing, and interrupt requirements
- a schematic and PCB pin-assignment cross-check for the CubeMX Resource Baseline

## Out of Scope for Phase 2

- Production firmware implementation
- Final HTML/CSS visual styling
- Manufacturing test-fixture implementation
- Cloud services or internet-facing services
- MQTT, VPN, port forwarding, or cloud relay
- ESP32 integration
- USB CDC integration
- A general-purpose operating shell
- Multiple engineering users or roles
- Historical graphing or continuous log visualization unless later approved as a Version 1 requirement
- Features explicitly assigned to a future version

Small prototypes, calculations, packet examples, state diagrams, or test harnesses may be used to validate design feasibility, but they are not Phase 2 production deliverables.

## Phase 2 Exit Criteria

Phase 2 is complete when:

- All seven technical design documents have been reviewed and approved.
- Every Version 1 responsibility has one clear owning subsystem or task.
- Task timing, blocking, synchronization, and watchdog-health behavior are defined sufficiently for implementation.
- Runtime-state structures, maximum capacities, update rules, and coherent-read behavior are defined.
- LoRa and RS-485 normal and failure flows are defined without ownership conflicts.
- Public and engineering service contracts are defined with bounded resource use.
- W25Q32 partitions and persistent record-update behavior are defined and checked against physical capacity.
- Weather-log retention and export behavior are defined.
- RTC and timestamp ownership are unambiguous.
- OTA, bootloader, installation recovery, and serial recovery flows are internally consistent.
- Reset and power-loss behavior is defined for all persistent operations.
- Preliminary RAM, internal-Flash, external-Flash, stack, queue, and network-resource budgets fit the STM32F407 and W25Q32 targets with stated margin.
- Required verification and failure-injection tests are identified.
- No unresolved decision can force a major ownership, storage, protocol, API, or boot-flow redesign during implementation.
- Documents `01` through `07` have been approved before the CubeMX Resource Baseline is created.
- The completed CubeMX Resource Baseline has passed the CubeMX Readiness Gate before the `.ioc` project is created or finalized.
- The consolidated resource allocation has been reviewed against the schematic and PCB pin assignments.
- No architecture-critical configuration exists only in the `.ioc` file.

Phase 2 does not require every local function name, source-file name, constant, or low-level driver choice to be finalized. Those may remain implementation decisions when they do not affect system behavior, compatibility, resource feasibility, or ownership.

## CubeMX Readiness Gate

This gate is evaluated only after documents `01` through `07` have been reviewed and approved and their approved resource decisions have been consolidated into `appendices/cubemx-resource-baseline.md`.

It is not a Phase 2 starting assessment and shall not be used to draw resource-allocation conclusions while the detailed designs remain under development.

The project may proceed to creation or final review of the STM32CubeMX `.ioc` baseline only when:

- the exact STM32F407 device and package are confirmed
- required clock sources and clock constraints are known
- peripheral instances and pins are assigned and checked against the schematic and PCB
- alternate-function conflicts have been checked
- proposed DMA streams and channels have been checked for STM32F407 conflicts
- the FreeRTOS interrupt-priority policy is defined before final numeric NVIC priorities are assigned
- required FreeRTOS objects are inventoried and justified
- preliminary task-stack and heap/allocation policies are defined
- hardware timers, software timers, task scheduling, event timeouts, and RTC responsibilities are distinguished
- major static buffers and DMA placement/alignment requirements are inventoried
- safe GPIO startup states are defined for the watchdog signal, isolated outputs, protected sensor-power control, UART controls, chip selects, and other controlled outputs
- ownership of the single physical Local Debug / Config / Recovery UART is defined for application runtime and bootloader recovery mode
- CycloneTCP Ethernet, descriptor, packet-buffer, connection, and HTTP workspace requirements are known sufficiently for configuration
- no unresolved resource decision is likely to force a major `.ioc` redesign

The CubeMX baseline may contain clearly marked preliminary values when they do not affect architecture or pin/peripheral feasibility. No architecture-critical selection may be hidden or undocumented.

The future `.ioc` project shall implement the approved resource baseline. It shall not be used as the sole place to decide task ownership, protocol behavior, queue semantics, memory ownership, health policy, or other application architecture.

## Initial Status

- Phase 1 architecture baseline: frozen
- Master hardware baseline: factory-fitted STM32F407VET6, 512 KiB internal Flash, 192 KiB SRAM including CCM RAM
- Master firmware layout: 64-KiB permanent bootloader at `0x08000000..0x0800FFFF` (sectors 0..3) and 448-KiB application at `0x08010000..0x0807FFFF` (sectors 4..7)
- `01-freertos-runtime-design.md`: core design drafted/reviewed; generated CycloneTCP and measured timing/stack back-annotations remain open
- `02-runtime-state-data-model.md`: drafted and cross-document semantics synchronized; compiled-size verification remains open
- `03-lora-application-protocol.md`: drafted; RF profile is audit-confirmed and measured airtime/timing margins remain open
- `04-rs485-and-local-sensors.md`: drafted; hardware/timing dependencies remain open
- `05-network-http-security.md`: core Network/API/session/cJSON design complete; Static-default/optional-DHCP policy confirmed and generated CycloneTCP resources remain open
- `06-storage-logging-time.md`: exact W25Q32 partition and retention design complete; measured Flash timing remains open
- `07-ota-bootloader-recovery.md`: Master layout/workflow and slave cross-project contract complete; measured bootloader and slave-project values remain open
- No technical document is marked user-approved without explicit user approval
- CubeMX Resource Baseline: deferred until documents `01` through `07` are reviewed and approved
- CubeMX Readiness Gate: to be evaluated after the approved resource baseline is consolidated
- Current recommended next work: consolidated user review and resolution of remaining hardware/RF/timing decisions before CubeMX consolidation
