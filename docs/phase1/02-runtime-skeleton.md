# Runtime Skeleton

## Design Principle

Use a small number of application-level FreeRTOS tasks with clear ownership boundaries.

Use message-driven interactions for task-to-task commands and events, and use the authoritative runtime-state module for shared latest-state access.

The runtime is explicitly based on FreeRTOS, with CycloneTCP as the embedded network stack for local HTTP and JSON services.
The system supports multiple concurrent public read-only clients and at most one active authenticated engineering maintenance session at a time.

## Proposed Application Tasks

1. System Supervisor Task
2. Network / HTTP Task
3. LoRa Task
4. Sensor + RS-485 Task
5. Storage + OTA Runtime Task

Do not add a dedicated Runtime State / Data Manager task.

## Runtime Ownership

- The System Supervisor owns health-gated watchdog decisions and system supervision state.
- The Network / HTTP Task owns CycloneTCP servicing, web requests, authentication, and responses.
- The LoRa Task owns radio ingress/egress, packet validation, and command/ack flow.
- The Sensor + RS-485 Task owns local master measurements, wired sensor acquisition, sensor-bus timing, and validation of locally acquired / wired-sensor measurements before they are accepted into runtime state or historical logging.
- The Storage + OTA Runtime Task owns flash logging, OTA staging, boot-request writes, persistent runtime storage operations, and the overall slave-node OTA workflow state.

The LoRa Task owns the LoRa transport used by OTA, including OTA packet transmission/reception, packet-level validation, transport acknowledgements, transport retry/reliability behavior, and radio timing.

The LoRa Task must not maintain its own OTA workflow state machine; it reports transport outcomes only, and the Storage + OTA Runtime Task remains the single owner of overall OTA workflow progression.

Conceptually, the Storage + OTA Runtime Task coordinates the OTA workflow and requests transport actions from the LoRa Task. The LoRa Task performs the radio transport and reports transport results back to the Storage + OTA Runtime Task so the workflow can advance.

The System Supervisor Task owns PE1 status indication policy and state.

The Sensor + RS-485 Task owns isolated external output execution/state and protected RS-485 sensor power control/state.

The Network / HTTP Task may receive authenticated engineering requests for those functions, but it does not directly own or manipulate those hardware domains.

Conceptually:

Engineering request
    -> Network / HTTP Task
    -> command/event to the owning application task
    -> owning task performs the hardware/state transition
    -> owning task updates its authoritative runtime-state domain

The Sensor + RS-485 Task remains a combined task for local onboard SHT31 acquisition and RS-485 wired-sensor bus servicing.

The Master W25Q32 and E22/SX1262 share the physical SPI2 peripheral. A passive Shared SPI2 Bus Module exclusively owns the SPI2 HAL handle, DMA transaction state, bus configuration, and transaction serialization. It is not a FreeRTOS task and does not own W25Q32 storage state, SX1262 radio state, or either subsystem's workflow.

The Storage + OTA Runtime Task remains the exclusive owner of W25Q32 device state and storage/OTA workflows. The LoRa Task remains the exclusive owner of E22/SX1262 device state and radio transport workflows. Each task accesses its device through bounded Shared SPI2 Bus Module transactions using its own chip select.

Shared SPI2 access uses one statically allocated priority-inheritance mutex. A complete SPI/DMA transaction holds the bus until completion and chip-select deassertion. Flash erase/program internal-busy waits and multi-page transfers must release the bus; Storage polls Flash status later through separate bounded transactions so latency-sensitive LoRa work is not blocked by a Flash busy interval.

The later runtime design must ensure that RS-485 bus timing, slave response waits/timeouts, and polling activity do not prevent the required SHT31 acquisition timing or unnecessarily reduce responsiveness of the task.

At the Phase 1 architecture level, the detailed design may later use a staged bus state machine and DMA-assisted I/O where appropriate to help preserve SHT31 timing while servicing RS-485.

## Authoritative Runtime State

The system has exactly one logical Runtime State Module for the latest application runtime state.

It is the single logical source of truth for current runtime state such as:

- master measurement state
- slave-node state
- system health / supervision state
- application-visible time context derived from the RTC
- application-visible I/O / control state where required

The Runtime State Module is a passive software module, not a dedicated FreeRTOS task.

It has no independent execution loop and does not require a centralized State Manager task.

Its functions execute in the context of whichever application task calls them.

The term `single authoritative` means there is one logical source of truth for the latest runtime state.

It does not mean:

- one dedicated execution context
- one writer for the entire runtime state
- one State Manager task
- or that every access must pass through one globally serialized execution path

Each state domain has one designated writer.

Current designated writers are:

- local / master measurement state -> Sensor + RS-485 Task
- remote slave-node measurement / state -> LoRa Task
- supervision / health state -> System Supervisor Task
- PE1 status indication state -> System Supervisor Task
- isolated external output execution/state -> Sensor + RS-485 Task
- protected RS-485 sensor power-domain state -> Sensor + RS-485 Task

Different application tasks may read those state domains when required.

Designated-writer ownership does not by itself solve reader/writer concurrency.

For example, the Network / HTTP Task may be reading a slave-node state while the LoRa Task updates that same state.

The Runtime State Module therefore needs safe access semantics for concurrent readers and writers.

Readers that consume multiple related fields must observe a coherent state rather than a mixture of old and newly updated fields.

Concurrent access must preserve state consistency while avoiding unnecessary blocking of unrelated runtime activity.

Snapshot-based reading is the preferred architectural direction for consumers such as HTTP/JSON and diagnostics.

Those consumers should preferably obtain a coherent local snapshot of the required state and then perform longer operations using that snapshot.

Conceptually:

Runtime State
    -> obtain coherent snapshot
    -> release shared-state access
    -> JSON generation / diagnostics / network transmission

Long operations such as JSON formatting or TCP transmission should not require the shared Runtime State to remain protected for their entire duration.

The later design may use snapshots at an appropriate scope, such as:

- one slave-node snapshot
- master-state snapshot
- health-state snapshot
- or a larger system snapshot when needed

This document does not define the synchronization implementation.

The detailed design may later evaluate mechanisms such as mutex protection, per-domain protection, short critical sections, versioned snapshots, double buffering, or another suitable synchronization strategy.

## Local HTTP and Web Service

The Network / HTTP Task provides the local HTTP server, public JSON access, web monitoring, and authenticated engineering access.

This Runtime Skeleton defines only runtime ownership and service/access boundaries.

Endpoint names, public JSON structure, and engineering API details are defined in the corresponding later Phase 1 interface documents.

## ISR Rule

Interrupt handlers and DMA callbacks must remain short and only notify tasks or capture minimal hardware state.

They must not perform:

- packet parsing
- application-level measurement validation
- Flash operations
- JSON generation
- state-machine transitions
- long blocking waits
