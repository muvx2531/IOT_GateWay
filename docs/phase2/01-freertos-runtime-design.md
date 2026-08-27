# FreeRTOS Runtime Design

## Purpose

This document defines the detailed FreeRTOS execution model for the STM32F407 Master Weather Gateway.

It refines the frozen Phase 1 runtime skeleton into an implementation-ready model for task responsibilities, relative scheduling, inter-task communication, blocking behavior, ISR/DMA handoff, startup, supervision, watchdog control, and runtime resource planning.

This document defines the logical RTOS-object topology and preliminary finite application-owned capacities. Final compiled object sizes and measured capacity validation remain subject to implementation timing, generated middleware, and map-file review. Protocol payloads, peripheral/pin/DMA assignments, exact stack sizes, and numeric interrupt priorities remain with their owning documents or later resource consolidation.

## Design Objectives

- Use the smallest practical application task set.
- Preserve the five task ownership boundaries established in Phase 1.
- Keep interrupt handlers short and deterministic.
- Prevent network, Flash, RS-485, LoRa, or maintenance operations from blocking unrelated runtime work.
- Preserve timely SHT31 sampling, packet reception, communication timeouts, and health supervision.
- Use bounded communication and memory resources.
- Make overload, timeout, and queue-full behavior explicit.
- Service the external watchdog only when required runtime functions remain healthy.
- Support later measurement of task timing, queue loading, stack margin, and runtime progress.

## Confirmed Architecture Inputs

- The runtime uses FreeRTOS.
- The factory-fitted Master MCU is STM32F407VET6 with 512 KiB internal Flash and 192 KiB SRAM including CCM RAM.
- Version 1 uses preemptive FreeRTOS scheduling.
- The application has five application-level tasks:
  1. System Supervisor Task
  2. Network / HTTP Task
  3. LoRa Task
  4. Sensor + RS-485 Task
  5. Storage + OTA Runtime Task
- No Runtime State Manager task shall be added.
- The Runtime State Module is passive and executes in the calling task context.
- Each authoritative state domain has one designated writer.
- Long consumers such as HTTP and diagnostics use coherent snapshots rather than holding shared-state protection during formatting or transmission.
- CycloneTCP 2.5.2, generated through STM32CubeMX, provides the Ethernet/TCP/IP/HTTP foundation.
- cJSON source is restricted to Network / HTTP Task context and uses a fixed Network-owned arena without general allocation.
- The Network / HTTP Task owns public and engineering network services.
- The LoRa Task owns LoRa communication and OTA transport outcomes, but not the overall OTA workflow.
- The Sensor + RS-485 Task owns SHT31 acquisition, RS-485 acquisition, isolated output execution, and protected wired-sensor power control.
- The Storage + OTA Runtime Task owns W25Q32 runtime operations and overall OTA workflow progression.
- The System Supervisor Task alone decides whether the external watchdog may be serviced.
- Only one physical Local Debug / Config / Recovery UART exists; application runtime and bootloader recovery use it in different operating modes.
- During application runtime, the System Supervisor Task is the logical owner of the local debug/configuration service, while the passive Serial Debug / Local Service Module exclusively owns the UART hardware and driver state.
- Physical UART access is trusted and requires no credentials or privilege model.
- The physical-UART authorization policy is separate from the authenticated Web Engineering interface.
- The five application tasks are created during controlled startup and have fixed application lifetimes.
- Normal runtime does not create, delete, restart, suspend as a recovery mechanism, or dynamically reprioritize application tasks.

## Runtime Block Model

The application consists of exactly five application-owned task contexts plus passive modules and interrupt-driven drivers.

### Application-Owned Task Contexts

The five application-owned task contexts are:

1. System Supervisor Task
2. Network / HTTP Task
3. LoRa Task
4. Sensor + RS-485 Task
5. Storage + OTA Runtime Task

FreeRTOS kernel-owned contexts and any middleware-owned contexts are separate from these five application ownership domains. The FreeRTOS Idle Task is a kernel-owned task and is included in scheduling, stack, RAM, diagnostics, and watchdog-impact analysis where applicable.

Version 1 does not rely on a FreeRTOS Timer Service Task. FreeRTOS software timers are disabled by default unless a later reviewed requirement explicitly justifies enabling them.

#### System Supervisor Task

Responsibilities:

- evaluate required subsystem health and progress
- decide whether the external watchdog may be serviced
- own supervision and fault-summary state
- own PE1 status indication policy and state
- coordinate controlled restart requests
- observe task progress, queue pressure, persistent faults, and startup completion
- maintain runtime reset/fault diagnostics that belong to supervision
- own local debug policy, runtime filtering, bounded local-command parsing, and local diagnostic-query handling
- validate local maintenance and controlled reset/recovery-entry requests
- dispatch subsystem-specific local commands to their actual owning tasks

The Supervisor shall not directly perform network processing, sensor transactions, packet parsing, Flash writes, or OTA transport.

Local-service work shall be bounded so command parsing or response handling cannot delay health evaluation or watchdog decisions. The Supervisor shall not wait synchronously for long LoRa, RS-485, Flash, OTA, or network operations.

#### Network / HTTP Task

Responsibilities:

- service the selected CycloneTCP integration model
- process public weather monitoring requests
- process authenticated engineering requests
- own engineering authentication and active-session behavior
- obtain coherent runtime-state snapshots for responses
- validate incoming engineering requests at the service boundary
- submit bounded commands to owning tasks
- return asynchronous admission state for every command that crosses an application ownership boundary
- retrieve or expose bounded operation status without becoming the operation-state owner
- format and transmit HTTP and JSON responses

The Network / HTTP Task shall not directly manipulate LoRa hardware, RS-485 hardware, isolated outputs, sensor power control, W25Q32, boot metadata, or another task's authoritative state domain.

#### LoRa Task

Responsibilities:

- own E22 runtime communication
- exclusively own E22-900M22S/SX1262 device state, chip-select/control sequencing, radio-driver state, radio FIFO access, DIO/IRQ processing, BUSY handling, and radio reset/reinitialization; physical SPI2 transfers use the passive Shared SPI2 Bus Module
- receive and transmit LoRa application messages
- perform packet framing, integrity, message-type, `NodeN`, and `DateTime` validation
- process accepted slave measurement packets
- own remote slave-node runtime-state updates
- manage command/acknowledgment transport
- manage LoRa transport retries and transport deadlines
- execute explicitly requested Local History Interval Query/Change transactions; no current-reporting-period query exists
- report OTA transport progress and outcomes to the Storage + OTA Runtime Task
- own all LoRa node time-synchronization transport and protocol execution
- maintain bounded time-sync transaction deadlines and retry/backoff state
- report per-node synchronization state, drift, RTC faults, and failures into the LoRa authoritative Runtime State domain
- reject accepted Measurement Report processing from nodes whose time is not confirmed
- report health and communication progress to supervision

The LoRa Task shall not write W25Q32 directly and shall not maintain a second overall OTA workflow state machine.

E22/SX1262 DIO signals produce minimal EXTI ISR work. The ISR records bounded pending/status indication and notifies the LoRa Task. Radio IRQ status is read and cleared in LoRa Task context; complete payloads are moved from the radio FIFO into bounded driver-owned packet buffers before application parsing begins.

BUSY/status waits and SPI transactions use bounded monotonic deadlines. Stale or coalesced interrupt indications shall not cause duplicate packet acceptance, and the task shall drain/recheck radio state to avoid lost work. Radio recovery resets/reinitializes the driver and device without recreating the LoRa Task.

No other application task accesses E22/SX1262 device state, chip select, radio FIFO, DIO control, BUSY state, or radio reset pin. The SPI2 HAL handle and DMA transaction state belong only to the passive Shared SPI2 Bus Module.

Version 1 has no Sensor-Node calendar-time synchronization transaction. LoRa Task accepts node sample sequence/uptime and records Gateway RTC UTC at reception; radio processing and diagnostics remain bounded.

#### Sensor + RS-485 Task

Responsibilities:

- schedule and acquire onboard SHT31 measurements
- validate local SHT31 measurement records
- own master indoor ambient runtime-state updates
- service the RS-485 wired-sensor bus using a staged transaction state machine
- validate wired-sensor measurement records
- execute isolated external output commands
- execute and track protected RS-485 sensor power-domain commands
- at every independent history deadline, snapshot latest coherent Master SHT31 state, release mutex, and enqueue one immutable event
- report health, acquisition progress, and bus faults to supervision

The task shall avoid blocking for an entire RS-485 response interval. Bus waits shall use event-driven completion or bounded task waits so SHT31 deadlines and control requests remain serviceable.

#### Storage + OTA Runtime Task

Responsibilities:

- serialize application runtime access to W25Q32
- own W25Q32 device state, chip-select sequencing, and Flash command/workflow state while issuing physical SPI2 transfers through the passive Shared SPI2 Bus Module
- consume due Master SHT31 historical events
- write only Master-local SHT31 history to Master W25Q32
- read and write persistent configuration owned by the application
- maintain power-loss-safe persistent update sequences
- stage and validate OTA images
- write application-owned boot requests
- own overall gateway and slave-node OTA workflow progression at application level
- request LoRa OTA transport actions and consume LoRa transport outcomes
- report storage and OTA health/progress to supervision

Flash erase, program, verification, and bounded wait operations may block this owning task, but shall not block other tasks or execute while shared runtime-state protection is held.

#### Shared SPI2 Bus Module

The Master W25Q32 and E22/SX1262 physically share SPI2 SCK, MISO, and MOSI and use separate active-low chip selects. The passive Shared SPI2 Bus Module is the exclusive owner of the SPI2 HAL handle, SPI2 DMA state, current bus profile, and physical transaction serialization. It creates no task and owns no authoritative application state or subsystem workflow.

The module uses one statically allocated priority-inheritance mutex separate from the three Runtime State mutexes. LoRa and Storage reserve the bus only for a complete bounded SPI/DMA transaction, assert only their own device chip select, wait through the approved bounded completion path, deassert chip select, and release the bus. Both chip selects are high whenever the bus is idle, and simultaneous selection is prohibited.

Storage shall release SPI2 after sending a W25Q32 erase/program command and shall not hold the bus during the device's internal busy interval. Status polling occurs through later short transactions. Multi-page reads, writes, image staging, verification, and export are divided into bounded chunks with release opportunities between chunks. New noncritical Storage chunks yield to pending latency-sensitive LoRa work according to the reviewed fairness policy; an active transaction is never forcibly preempted.

Bootloader operation is single-threaded and may own SPI2 directly while the application is not executing, but it preserves separate chip-select discipline and the same bounded transfer/device-busy rules.

### Passive Modules

Passive modules execute in the caller's task context and do not own independent loops.

They include at least:

- Runtime State Module
- Serial Debug / Local Service Module
- measurement validation helpers
- protocol encoding/decoding helpers
- configuration validation helpers
- diagnostic counters and snapshots
- RTC access helpers
- driver abstractions that do not create hidden worker tasks

Passive modules shall not introduce hidden ownership or uncontrolled blocking.

The Serial Debug / Local Service Module is the exclusive application-level owner of the physical UART hardware and driver mechanisms. It owns UART RX/TX driver state, RX buffering, the bounded TX ring buffer, UART DMA state, and UART interrupt/DMA callback integration.

Other application tasks and passive modules shall use its controlled logging and local-service interfaces. They shall not directly access the UART handle, call blocking UART transmission functions for ordinary runtime logging, or manipulate UART DMA state.

No sixth application task shall be added for the local serial service.

### Interrupt and DMA Context

Interrupt handlers and DMA callbacks shall:

- capture only the minimum required peripheral status
- clear or acknowledge the hardware condition
- record minimal transfer metadata when necessary
- notify the owning task using an ISR-safe mechanism
- request a context switch only when required
- return promptly

They shall not perform:

- packet or JSON parsing
- application-level measurement validation
- node registration
- Runtime State Module multi-field updates
- Flash erase/program operations
- protocol or OTA workflow progression
- authentication or HTTP processing
- blocking waits
- print logging, string formatting, or TX ring-buffer record insertion

No print-log function, `printf`-style function, or logging macro shall be called from any ISR, DMA callback, timer interrupt, Ethernet interrupt context, or fault/status GPIO interrupt context.

An ISR may update a bounded diagnostic counter or compact event state when safe, then notify the owning task. Any resulting warning or diagnostic log is generated later in task context.

For the local UART RX path, the ISR/DMA callback may preserve received data in driver-owned buffering, capture minimal RX status/errors, notify the System Supervisor Task, and return. It shall not parse local commands.

## Local Serial Debug and Service Design

### Ownership and Operating Modes

There is one physical Local Debug / Config / Recovery UART.

Application runtime ownership is divided as follows:

- The System Supervisor Task is the logical owner of debug policy, runtime filtering, local command parsing, diagnostic queries, local maintenance requests, and controlled reset/recovery-entry requests.
- The passive Serial Debug / Local Service Module is the exclusive application-level owner of the UART hardware, driver state, RX/TX buffering, TX DMA, and ISR/DMA integration.

Bootloader recovery mode uses the same physical UART. In that mode, the Bootloader Recovery Service is the exclusive owner. The application and bootloader do not execute concurrently and do not share runtime UART ownership.

Application debug output shall not operate while the bootloader recovery protocol owns the UART.

### Physical-Access Authorization Policy

Physical UART access is trusted and requires no credentials or privilege model.

No password, login, authenticated session, user role, privilege level, unlock challenge, or credential check is required for:

- application local debug and diagnostic commands
- local configuration and maintenance commands
- controlled reset or recovery-entry requests
- bootloader serial-recovery commands when the bootloader owns the UART

This policy is separate from the Web Engineering interface, which remains authenticated.

Absence of authentication does not bypass command validation or subsystem ownership. Every UART command shall undergo applicable:

- syntax and framing validation
- input-length and parameter-range validation
- target validation
- current-state and safety precondition checks
- bounded-capacity and conflict checks
- dispatch to the actual owning task
- bounded timeout, rejection, or asynchronous-result behavior

### Debug TX Path

Debug output shall use:

- a bounded TX ring buffer
- UART TX DMA
- a non-blocking logging API
- FIFO transmission based on successful record-commit order

A FreeRTOS queue shall not be the primary debug-log transport.

Conceptually:

`task or passive module -> logging API -> filtering -> bounded formatting -> atomic TX-ring commit -> UART TX DMA -> physical UART`

A logging caller shall not wait for complete UART transmission. Ordinary runtime logging shall not call blocking UART functions such as `HAL_UART_Transmit()` directly.

The record that successfully commits to the TX ring buffer first shall be transmitted first. The global log sequence number shall be assigned as part of the same ordered record-commit operation so sequence order and transmission order remain consistent.

A short critical section or equivalent bounded synchronization may reserve and commit ring-buffer space. Synchronization shall not remain held during string formatting where avoidable, UART transmission, active DMA transfer, hardware-completion waits, or task blocking.

### Task and Module Identification

Every normal runtime log record shall identify both:

- the FreeRTOS task that executed the logging call
- the compile-time source module that generated the call

The five application tasks shall have fixed Debug Task IDs:

- System Supervisor
- Network / HTTP
- LoRa
- Sensor + RS-485
- Storage + OTA Runtime

After task creation, their FreeRTOS task handles shall be registered with the Serial Debug / Local Service Module. The registration maps task handle to stable Debug Task ID, display name, enabled state, and minimum log level.

Task handle is the runtime identity. Fixed Debug Task ID is the stable firmware identity. Display name is presentation text and shall not be the primary identity or require string comparison.

Each logging source module shall provide a compile-time Debug Module ID. Module identity is recorded from the beginning even though runtime per-module filtering is deferred.

For a normal task-context log call:

1. Obtain the current FreeRTOS task handle.
2. Map it to the registered Debug Task ID.
3. Check the task's enable state and minimum accepted level.
4. Return immediately when filtered out.
5. Format a bounded record.
6. Commit it atomically to the TX ring buffer if capacity permits.

Before the scheduler starts, diagnostic output shall use an explicit context such as `BOOT`, `STARTUP`, or `PLATFORM`; it shall not claim one of the five application task identities.

An unregistered task-context caller may be recorded as `UNKNOWN_TASK`, and an unknown-context diagnostic counter shall be incremented. Any middleware-owned task that emits normal identified logs shall be explicitly registered.

### Log Record Metadata and Filtering

Each normal runtime log record shall support bounded metadata containing at least:

- global sequence number
- monotonic timestamp
- current Debug Task ID
- Debug Module ID
- log level
- bounded message payload

RTC calendar time is not required for normal runtime log ordering. Exact binary or text representation remains a deferred implementation choice.

Version 1 shall support per-task:

- logging enabled/disabled state
- minimum accepted log level

Filtering shall occur before expensive formatting whenever practical. Optional runtime per-module filtering is deferred; module identity remains mandatory in every normal record.

### TX Overload Policy

Debug congestion shall never become a correctness requirement.

When the bounded TX ring buffer lacks capacity:

- the caller shall not block indefinitely
- the record may be dropped according to the approved bounded policy
- the total dropped-record counter shall increment
- per-task dropped-record counters should be maintained where practical
- congestion shall be visible through diagnostics
- mandatory runtime tasks shall continue operating

Lower-severity output may be dropped first. No ordinary logging level may cause an unbounded wait in any application task. Exact ring capacity and level-specific drop policy remain deferred decisions.

### UART RX and Local Commands

UART RX shall use interrupt- or DMA-assisted reception as selected during later resource design.

The System Supervisor Task performs bounded local-command parsing in task context. It may directly handle short local-service operations such as logging configuration, diagnostic/status queries, and controlled-maintenance request validation.

Subsystem commands shall be dispatched through the approved bounded command path:

- LoRa configuration to the LoRa Task
- output or protected sensor-power control to the Sensor + RS-485 Task
- persistent configuration or OTA operations to the Storage + OTA Runtime Task
- controlled reset to the Supervisor-owned reset coordination path

Parsing shall have bounded input length, work per activation, commands processed per activation, result behavior, timeout behavior, and rejection behavior. Cross-task or long-running operations shall be asynchronous or use bounded result handling.

## Relative Scheduling Model

Final numeric priorities are deferred until task timing, CycloneTCP integration, the full kernel/middleware task inventory, ISR policy, and worst-case execution estimates are reviewed.

Version 1 shall use preemptive FreeRTOS scheduling.

Application correctness shall not depend on equal-priority time slicing. Each task shall perform bounded work and then block or yield through its approved event, queue, notification, or deadline mechanism when no immediate work remains.

Application-task priorities remain fixed after controlled startup. Runtime priority changes shall not be used for flow control, overload management, fault recovery, or temporary performance boosting.

### Priority Rules

- Priority shall follow deadline and latency need, not subsystem importance.
- Network / HTTP, LoRa, and Sensor + RS-485 are latency-sensitive execution domains.
- The final relative ordering among those three domains shall be determined only after their actual service-latency and timing requirements are available from documents `03`, `04`, and `05`.
- Storage + OTA Runtime shall normally run below latency-sensitive communication and acquisition work while still receiving enough CPU time to avoid persistent backlog.
- System Supervisor does not need to be numerically highest, but its scheduling shall be guaranteed before every watchdog health-decision deadline.
- A task shall not be raised in priority to compensate for an unbounded critical section or blocking call.
- Shared-resource locking shall not create unbounded priority inversion.
- Any mutex used across tasks shall support FreeRTOS priority inheritance where appropriate.
- CPU-intensive formatting, CRC, image validation, or log processing shall be staged or yield when worst-case execution could delay higher-urgency work.
- The final design shall check starvation under simultaneous Ethernet, LoRa, RS-485, logging, and engineering activity.
- Equal-priority time slicing, if enabled by the final kernel configuration, is a scheduling convenience and not a correctness dependency.
- Every task loop shall contain a bounded-work boundary and a defined block or yield path.
- Final scheduling, starvation, stack, RAM, diagnostics, and watchdog-impact analysis shall account for the FreeRTOS Idle Task and every approved middleware-owned task. Numeric priority assignment applies only where kernel or middleware configuration permits it.

## FreeRTOS Kernel Configuration Policy

- Version 1 uses preemptive FreeRTOS scheduling.
- Application correctness does not depend on equal-priority time slicing.
- The fixed application-task lifetime and fixed-priority policies remain in force.
- The runtime uses a 32-bit unsigned monotonic FreeRTOS tick.
- The approved FreeRTOS tick frequency is 1000 Hz. Periodic application work uses `vTaskDelayUntil()` or equivalent wrap-safe absolute deadlines; the value is intentional and shall not be inherited accidentally from a CubeMX default.
- Tickless idle is disabled for Version 1.
- FreeRTOS software timers are disabled by default.
- A later owning document may request software timers only for a concrete short, non-blocking trigger that is clearer than an owning-task deadline or event wait.
- If software timers are approved later, the Timer Service Task and timer command queue shall be included in task, priority, stack, RAM, diagnostics, and watchdog-impact analysis.
- A software-timer callback may only update bounded state, increment a bounded counter, set an event, or notify the actual owning task.
- A software-timer callback shall not perform protocol processing, sensor transactions, Flash operations, OTA progression, JSON generation, authentication, blocking waits, or long computation.

## Kernel Assertions, Stack Detection, and Fatal Hooks

- FreeRTOS assertions are required during development and integration.
- Stack-overflow detection is required.
- Stack high-water monitoring is required during verification and combined-load testing.
- Allocation-failure handling is required whenever dynamic allocation remains enabled.
- Kernel faults and fatal hooks shall use a bounded fatal path.
- Fatal hooks shall not use the ordinary Serial Debug logging path or wait for UART DMA, mutexes, queues, network transmission, Flash operations, or another task.
- Minimal bounded fault information may be captured when safe; the exact crash-record representation belongs to later fault/storage design.
- An unrecoverable kernel, stack, or memory failure shall enter the approved fatal-reset path or inhibit external-watchdog servicing so system-level reset occurs.
- Individual application tasks shall not be recreated as a recovery mechanism.

## FreeRTOS ISR Syscall-Priority Policy

Every interrupt shall be classified as either kernel-aware or kernel-independent.

- A kernel-aware ISR may call only an approved FreeRTOS `...FromISR()` API.
- Every kernel-aware ISR shall be configured within the approved FreeRTOS syscall-priority boundary.
- An interrupt configured at a higher hardware urgency than that boundary is kernel-independent and shall never call any FreeRTOS API.
- RTOS-calling interrupts shall not remain at an unreviewed default highest urgency.
- One consistent NVIC priority-grouping policy shall be used for the project.
- Numeric syscall boundary and IRQ priorities remain deferred until the complete interrupt inventory and future CubeMX Resource Baseline are available.

Classification is an architecture requirement even while numeric values remain open.

## Application-Task Lifecycle Policy

The five application tasks have fixed lifetimes for the complete application runtime.

Required behavior:

- All five tasks are created during controlled startup before normal runtime operation begins.
- Application tasks shall never return from their task-entry functions.
- Application tasks shall not self-delete.
- Application tasks shall not delete or recreate another application task.
- Normal runtime shall not create replacement application tasks.
- Normal runtime shall not dynamically change application-task priorities.
- Individual task recreation shall not be used as a fault-recovery mechanism.

Recoverable peripheral, driver, transaction, and protocol failures shall be handled within the owning task. Recovery may reset or reinitialize the affected peripheral driver, transaction state, communication state machine, protocol state, or bounded local resource without changing task identity or lifetime.

A mandatory task that stalls or fails to make meaningful progress within its approved bound shall be detected by the System Supervisor Task and shall prevent external-watchdog servicing.

Kernel faults, stack corruption, memory corruption, invalid execution state, and other unrecoverable execution failures shall enter the approved fatal-fault or system-reset path.

Version 1 uses system-level recovery rather than attempting to delete and recreate an individual application task.

## Task Activation and Blocking Model

Tasks shall normally block on a queue, task notification, event, or bounded deadline rather than poll continuously.

| Task | Primary activation | Permitted blocking | Prohibited blocking |
|---|---|---|---|
| System Supervisor | Absolute health schedule plus supervision events | Bounded wait until next health deadline | Waiting indefinitely for another subsystem response before watchdog evaluation |
| Network / HTTP | CycloneTCP/network events, requests, and operation-status queries | Bounded Network-local waits only | Holding HTTP requests open for cross-task physical-operation completion; holding runtime-state protection during JSON/TCP work; direct Flash/hardware waits |
| LoRa | E22/SX1262 DIO/EXTI events, command queue, bounded SPI-radio transactions, and transport deadlines | Bounded radio-event waits, BUSY/SPI deadlines, and protocol deadlines | Flash operations; overall OTA workflow waits; blocking another task while awaiting radio ACK |
| Sensor + RS-485 | Absolute SHT31 schedule, UART/DMA events, bus deadlines, and control queue | Bounded event/deadline waits within staged acquisition | Sleeping for an entire RS-485 response while ignoring SHT31/control events |
| Storage + OTA Runtime | Log/config/OTA requests and workflow deadlines | Bounded W25Q32 driver operations and workflow waits | Holding shared runtime-state protection during Flash operations; direct waiting inside LoRa driver |

All driver waits shall have a defined completion, timeout, cancellation, or reset path. An infinite wait is permitted only on a task's primary event source when an independent health mechanism can still detect loss of required progress and when no periodic deadline is being missed.

## Inter-Task Communication Model

This document owns the logical communication mechanisms and topology. Documents `02` through `07` provide payload structures, rates, record sizes, timing, and subsystem-specific overload requirements used later to finalize capacities and any required physical queue separation.

### General Rules

- Commands and ownership transfers use bounded message-driven interfaces.
- State observation uses coherent Runtime State Module snapshots.
- ISR completion normally uses direct-to-task notification or an equally bounded ISR-safe signal.
- Bulk data shall not be copied repeatedly through multiple queues.
- Queue payloads shall be fixed-size or use a bounded handle to explicitly owned preallocated storage.
- Ambiguous raw-pointer ownership transfer is prohibited.
- No queue shall be unbounded.
- Every queue-full condition shall have a defined data-loss, retry, rejection, or fault-reporting policy.
- Request/response correlation shall not depend on a task blocking while holding a shared mutex.

### Required Logical Communication Paths

#### Engineering Command Path

`Network / HTTP Task -> owning task -> result -> Network / HTTP Task`

Every Version 1 command that crosses an application task-ownership boundary is asynchronous. The request contains validated fixed-size command data or a bounded handle to explicitly owned storage plus a bounded operation correlation identifier.

The Network / HTTP Task shall not hold an HTTP request open while waiting for LoRa acknowledgment, RS-485 response, Flash completion, OTA progression, controlled reset, or recovery completion. Admission may return accepted, pending, busy, or rejected according to the later API contract.

The executing task owns operation execution and terminal state. Network / HTTP may retrieve or expose bounded operation status without becoming the execution-state owner. Exact Operation ID fields, HTTP status codes, endpoints, result-retention duration, and JSON representation belong to `05-network-http-security.md`.

Read-only operations and Network-local operations may remain synchronous.

#### Historical Measurement Event Path

`Sensor + RS-485 Task (Master SHT31 only) -> Storage + OTA Runtime Task`

SHT31 acquisition/current state runs independently every 1 second. The separate absolute history schedule emits exactly one event at every 300..86,400-second deadline using the latest coherent SHT31 state and its age context; it does not require a new successful acquisition at the exact deadline.

Every absolute monotonic history deadline emits one event using the latest coherent SHT31 state, including explicit-invalid field reasons and UTC-invalid status when needed. Invalid sensor/RTC state does not silently skip the expected history point.

LoRa and wired current measurements update Runtime State only. They do not enter a Master historical queue, Master W25Q32, remote-history retrieval operation, or Network export path.

The path uses eight 64-byte entries (512 bytes) provisionally. Capacity and overload timing are finalized after W25Q32 measurements.

The historical-event path is logically dedicated to Storage + OTA Runtime and remains separate from OTA transport requests/results.

#### LoRa OTA Transport Path

`Storage + OTA Runtime Task -> LoRa Task -> Storage + OTA Runtime Task`

The Storage + OTA Runtime Task requests a bounded transport action. The LoRa Task reports transport completion, timeout, retry exhaustion, cancellation, or radio error. The LoRa Task does not decide overall OTA workflow progression.

#### Supervision Path

`all required tasks -> System Supervisor Task`

Each required task exposes progress and fault information without directly servicing the external watchdog. Health reporting shall be non-blocking and shall not rely on a queue that can be permanently filled by repetitive health messages.

The preferred direction is a per-task progress counter, timestamp, state flag, event bit, or equivalent bounded mechanism that allows the Supervisor to detect fresh progress rather than mere task existence.

#### Local Serial Service Path

`UART ISR/DMA -> Serial Debug / Local Service Module -> System Supervisor Task -> owning task when required`

RX ISR/DMA handling preserves bounded data and signals the Supervisor. The Supervisor parses and validates local commands in task context. Commands that belong to another subsystem are dispatched to that task using the same bounded ownership rules as engineering commands.

Debug TX uses direct calls to the non-blocking logging API and the module-owned TX ring buffer rather than a primary FreeRTOS log queue.

Long or cross-task UART commands follow the same asynchronous operation model as equivalent Network engineering commands and use the same owning-task command paths.

#### ISR-to-Task Path

`peripheral ISR/DMA callback -> owning task notification/event`

The signal identifies bounded completion, pending-data, timeout-source, or error metadata. Parsing and recovery occur in task context.

### Task Notification and Driver-Data Ownership

A task notification is a wakeup, event indication, bit set, or bounded count. It is not storage for a DMA payload, UART stream, Ethernet frame, or sequence of detailed completion records.

- Received data remains in driver-owned DMA buffers, ring buffers, descriptor pools, or another explicitly bounded storage area.
- ISR/DMA callbacks publish only bounded status, index, length, generation, error, or completion metadata as required, then signal the owning task.
- The owning task drains or processes driver-owned data in task context.
- Binary/coalescing notification semantics are allowed only when multiple signals may safely collapse into `work pending`.
- When every occurrence must be preserved, the design shall use a counting notification, bounded counter, queue, or bounded event-record structure.
- Buffer ownership, producer/consumer indices, release responsibility, and overrun policy shall be explicit.
- The owning task shall drain pending data and recheck producer state to prevent lost wakeups.
- DMA completion notification does not transfer buffer ownership unless the driver contract explicitly defines that transfer.
- RX overflow, descriptor exhaustion, event coalescing, and notification saturation require bounded diagnostics and recovery behavior.

This policy applies to the LoRa SPI radio interface, RS-485 UART, Local Debug UART, Ethernet/DMA, and any later DMA-assisted driver. Exact buffer sizes and DMA assignments belong to their owning documents.

For the E22/SX1262 path, DIO/EXTI notification indicates pending radio work and is not payload storage. Actual payload remains in the radio FIFO and driver-owned packet buffers until the LoRa Task reads, validates, processes, and releases it.

The final physical queue and RTOS-object inventory shall be back-annotated into this document before Phase 2 exit after dependent payload and rate information is approved.

## Runtime-State Synchronization Boundary

This document defines the scheduling rules around shared runtime state; `02-runtime-state-data-model.md` owns the exact structures and synchronization mechanism.

Required rules:

- Each state domain has one designated writer.
- Writers update all related fields as one coherent logical transaction.
- Readers obtain coherent snapshots of the required scope.
- Shared-state protection is held only for bounded copy/update work.
- JSON formatting, TCP transmission, Flash operations, LoRa transmission, and RS-485 waits occur after shared-state protection is released.
- ISR context does not perform authoritative multi-field state updates.
- Runtime-state access shall not require a central state task.
- The selected mechanism shall prevent partially updated timestamps, values, validity flags, counters, and status from being observed together.

Confirmed Version 1 synchronization from document `02`:

- three statically allocated mutexes: Sensor-domain, LoRa-domain, and Supervisor-domain
- one state-domain mutex maximum per Runtime State API call
- nested state-domain locking is prohibited
- designated writers perform only bounded fixed-size updates while protected
- readers use bounded copy-out snapshots
- full-system snapshots are assembled sequentially without holding multiple mutexes
- fixed capacities are four LoRa nodes and four wired sensors
- provisional Runtime State and snapshot RAM budget is 8,576 bytes

## Complete Application RTOS-Object Inventory

All listed objects are statically allocated. Reset cancels volatile work and recreates none; controlled startup initializes every object once.

| Object | Producer -> consumer | Payload / capacity | Full, reset, ISR, diagnostics |
|---|---|---|---|
| Supervisor notification | tick/approved ISR/task events -> Supervisor | notification bits/count, no payload | Coalesce bounded events; reset clears; approved ISR permitted; count coalescing/latency |
| Network notification | Cyclone/application events -> Network | wake/count only | No request payload; reset clears; ISR only through approved driver path; count wake loss/coalescing |
| LoRa DIO notification | E22 EXTI -> LoRa | wake/count only, driver buffers own data | Drain/recheck radio; reset clears; ISR permitted; count DIO/coalescing/overrun |
| Sensor driver notification | I2C/UART/DMA ISR -> Sensor + RS-485 | completion/error bits only | Driver buffers own bytes; reset clears; ISR permitted; count overruns/errors |
| Storage driver notification | SPI/DMA if selected -> Storage | completion/error bits only | Reset clears; ISR permitted only if configured; count timeout/error |
| Supervisor command queue | Network/UART/owners -> Supervisor | 8 x 32-byte fixed commands | Reject busy; reset cancels; no ISR; queue-full/rejection counter |
| LoRa command queue | Network/UART/registration -> LoRa | 8 x 64-byte commands; four transaction slots | Reject busy/target conflict; reset cancels; no ISR; occupancy/retry/rejection counters |
| Sensor/control queue | Network/UART -> Sensor + RS-485 | 8 x 64-byte commands for four nodes/outputs/power | Reject busy/conflict; reset cancels; no ISR; occupancy/rejection counters |
| Storage request queue | Network/Supervisor/owners -> Storage | 8 x 64-byte descriptors referencing bounded owner pools | Reject busy; reset cancels volatile requests; no ISR; occupancy/type rejection counters |
| Owner-result queue | Supervisor/LoRa/Sensor/Storage -> Network | 8 x 48-byte result/progress records | Terminal result retained in eight-slot operation table; overflow diagnosed/fails operation; reset clears; no ISR |
| Local Operation Table + wake notification | Supervisor-owned; subsystem owners commit through bounded result API | 4 x 128-byte slots containing ID/owner/type/admission/terminal/status/reason/ticks/summary | Admission reserves slot before dispatch; fifth rejects; wake loss/coalescing cannot lose table state; Supervisor scans/expires; parser cancellation marks correlation; reset clears; no ISR; Debug TX formats after observation |
| Master SHT31 history queue | Sensor + RS-485 -> Storage | 8 x 64-byte immutable events | Drop/count history point on full without blocking acquisition; reset clears; no ISR |
| LoRa OTA request queue | Storage -> LoRa | 2 x 64-byte transport descriptors; one session/chunk active | Busy/reject second workflow; reset cancels; no ISR; retry/cancel counters |
| LoRa OTA result queue | LoRa -> Storage | 2 x 48-byte outcomes | Overflow fails workflow safely; reset cancels; no ISR; result-loss counter |
| HTTP upload free/ready path | Network <-> Storage | two 256-byte static buffers; ready queue 2 x bounded index/length/offset/op-ID descriptors; release uses two-index free queue | Backpressure/fail when both occupied; disconnect cancels and returns ownership; reset returns both free; no ISR; ownership/high-water/leak counters |
| Log export ready/release path | Storage <-> Network | two 512-byte static buffers; ready/release queues each capacity 2 with index/length/sequence/status/op-ID | Slow-client deadline cancels and releases; no full-log buffering; reset returns both free; no ISR; full/gap/cancel/high-water counters |
| Runtime State mutexes | task readers/writers | 3 static mutexes: Sensor, LoRa, Supervisor | Bounded wait/fail snapshot; no ISR; timeout/contention counters; never nested |
| Shared SPI2 bus mutex | LoRa/Storage -> passive Shared SPI2 Bus Module | 1 static priority-inheritance mutex; no payload | Bounded transaction ownership only; no ISR; timeout/contention/max-hold diagnostics; never held during W25Q32 internal busy waits |
| Debug TX ring synchronization | task log producers -> UART module/DMA | 2,048-byte provisional static ring, bounded records | Drop according to log policy; reset clears; DMA ISR advances tail only; high-water/drop/DMA counters |
| Network operation table | Network with owner results | 8 static slots, not a queue | Busy on exhaustion; timeout/reset expires; no ISR; occupancy/expiry counters |

No application event group or counting/binary semaphore is currently required. Adding one requires an owning document and bounded purpose. Generated CycloneTCP 2.5.2 objects remain a separate back-annotation inventory and do not change the five application ownership domains.

Exact mutex wait ticks and final compiled structure sizes remain open.

## Timing and Deadline Model

The runtime distinguishes four timing mechanisms:

- RTC calendar time for human-readable timestamps and retained date/time
- 32-bit unsigned FreeRTOS monotonic tick for intervals, ages, deadlines, and timeouts
- absolute periodic task scheduling for stable recurring work
- event/deadline waits for communication transactions and command completion

RTC calendar time shall not be used to determine node online/offline age, protocol retry deadlines, session inactivity, task health, or watchdog service eligibility because RTC correction may move calendar time.

Elapsed time shall be calculated using wrap-safe unsigned subtraction. Absolute deadline checks shall use a reviewed wrap-safe helper or appropriate FreeRTOS API; code shall not rely on an unqualified raw comparison such as `now >= deadline` or casual signed tick arithmetic.

Any relative timeout represented by the wrap-safe deadline model shall remain below half of the monotonic counter range.

Stable recurring work such as SHT31 acquisition and Supervisor health evaluation shall use an absolute-periodic mechanism such as the appropriate FreeRTOS delay-until pattern so execution delay does not accumulate into long-term drift.

Event waits shall use the nearest relevant deadline. RTC correction shall not alter existing monotonic deadlines.

FreeRTOS software timers are disabled by default under the Version 1 kernel policy. If a later approved requirement enables them, callbacks remain restricted to short non-blocking signaling as defined in this document.

Hardware timers shall be reserved for requirements that cannot be met reliably by task deadlines, peripheral hardware, DMA, or the RTOS tick. Exact timer use remains open pending documents `03`, `04`, and `06`.

## SHT31 and RS-485 Coexistence

The combined Sensor + RS-485 Task shall use a staged event-driven state machine.

Required behavior:

- SHT31 sampling has an independent periodic deadline.
- RS-485 polling is divided into request, transmit completion, receive wait, validation, and completion/recovery stages.
- While waiting for an RS-485 response, the task blocks on events only until the nearest relevant deadline.
- SHT31 sampling and safety-related control requests are not postponed for an entire RS-485 timeout.
- UART/DMA completion signals return processing to task context.
- A failed or silent RS-485 sensor cannot monopolize the task.
- eFuse power and isolated-output commands remain bounded and observable.

Exact transaction ordering, DMA use, polling intervals, and response timeouts belong in `04-rs485-and-local-sensors.md`.

## CycloneTCP Runtime Integration

CycloneTCP 2.5.2 is pinned and shall be generated through STM32CubeMX with the FreeRTOS OS port and LAN8742 Ethernet integration. The generated execution/resource model shall be inspected and back-annotated before final resource approval.

The design shall determine whether CycloneTCP requires:

- only the existing Network / HTTP Task
- one or more middleware-owned task contexts
- dedicated Ethernet receive/transmit processing
- timer or periodic service callbacks

Any middleware-owned task is not an application ownership domain and shall not take ownership of HTTP policy, authentication, runtime state, engineering commands, or hardware control.

Any approved CycloneTCP middleware-owned task shall have a fixed and documented lifetime and shall be included in priority, stack, RAM, scheduling, diagnostics, allocation, and watchdog-impact analysis. It shall be registered explicitly with the Serial Debug / Local Service Module if it emits identified runtime logs.

The selected integration shall preserve the Phase 1 limit of a small number of application tasks while accurately accounting for middleware-created tasks, stacks, synchronization objects, descriptors, and buffers.

The core FreeRTOS runtime design in this document may be approved before the exact CycloneTCP execution model is known.

The exact generated CycloneTCP tasking model remains owned by `05-network-http-security.md`. Any resulting middleware-owned contexts, stacks, priorities, synchronization objects, buffers, heap requirements, and health implications shall be back-annotated here before final resource approval.

Final numeric task priorities, stack budgets, heap configuration, and middleware health expectations remain open until that back-annotation is complete.

## Pre-Scheduler W25Q32 Bootstrap and Runtime Handover

Before the scheduler starts, a single-threaded Platform Bootstrap Context is the temporary exclusive application owner of W25Q32 access.

The Platform Bootstrap Context may:

- initialize the minimum low-level Flash access path
- perform the minimum required storage validation
- read required startup configuration
- inspect required bootloader-owned installation-result information in read-only form
- validate and copy startup configuration into a bounded bootstrap configuration structure

This temporary ownership does not create another application task or permanent storage owner.

Before handover:

- no SPI/DMA Flash transaction may remain pending
- Flash, bus, chip-select, and driver state shall be left idle and defined
- Runtime State shall be initialized with explicit unavailable or unconfirmed values; no measurement shall be fabricated

After scheduler start, the Storage + OTA Runtime Task initializes its runtime service, accepts the validated bootstrap state, and explicitly assumes exclusive application runtime ownership of W25Q32.

After handover, no other task or passive module may directly access W25Q32. All runtime reads, writes, logs, configuration updates, OTA staging, and boot-request writes use the Storage + OTA Runtime Task path.

Bootloader and application W25Q32 ownership remain mutually exclusive because they do not execute concurrently. Partition addresses and persistent-record layouts remain owned by documents `06` and `07`.

## Startup Sequence

Application startup shall proceed in controlled stages:

1. Hardware begins in board-approved safe output states established before scheduler start.
2. Essential clocks, memory, GPIO, debug service, RTC access, and low-level drivers are initialized.
3. The Platform Bootstrap Context temporarily owns W25Q32, validates required startup data, and copies valid configuration into the bounded bootstrap structure.
4. The Runtime State Module is initialized with explicit unavailable/unconfirmed states rather than fabricated measurements.
5. Static RTOS objects and application tasks are created.
6. The scheduler starts.
7. Storage + OTA Runtime explicitly accepts the bootstrap state and assumes exclusive application runtime W25Q32 ownership; all owning tasks initialize their services and report initialization state.
8. Network service becomes available only after required network configuration and CycloneTCP initialization succeed.
9. Measurement interfaces begin normal acquisition independently of network availability.
10. The System Supervisor enables watchdog servicing only after all mandatory health participants reach an acceptable startup state.

Once created, the five application tasks retain their identities, priorities, and lifetimes until system reset. A startup failure shall enter the approved degraded or fatal startup path; startup shall not repeatedly create and delete application tasks while attempting recovery.

A failure in one nonessential external service shall not automatically prevent unrelated measurement acquisition or local diagnostics when safe operation remains possible.

## Startup Readiness and Degraded Operation

The conceptual system readiness model distinguishes:

- bootstrap
- task and peripheral initialization
- operational readiness
- degraded but safe operation
- reset pending
- fatal or non-operational state

Each application task shall report initialization state and meaningful progress. Service readiness is dependency-specific rather than controlled by one global barrier.

- Measurement acquisition may start independently of Network availability.
- Network service becomes available only after its own configuration and middleware dependencies are ready.
- Local diagnostics remain available when practical if Network service is unavailable.
- One failed external node, one silent RS-485 sensor, no Ethernet link, or no HTTP client does not make its owning task unhealthy.
- An owning task remains healthy while it processes deadlines, failures, retries, control requests, and recovery actions within approved bounds.
- A failed optional interface may enter bounded retry or degraded operation without blocking unrelated services.
- Unsafe hardware control remains in its board-approved safe state until its actual owning task reports readiness.

All five application tasks are mandatory watchdog-health participants after scheduler startup. Mandatory participation means each task remains initialized or in an approved bounded degraded/recovery state and continues meaningful firmware progress; it does not require every cable, client, radio node, or external sensor to be available.

External-watchdog servicing may begin only after all five tasks report an acceptable startup state, the Supervisor observes fresh meaningful progress from each, no fatal startup condition is active, and controlled hardware outputs remain in approved states.

If required startup configuration cannot be validated, the system shall not declare normal operational readiness. Document `06` may later approve a specifically validated fallback configuration profile; arbitrary fabricated or unchecked defaults do not qualify.

If W25Q32 fails after valid startup configuration has been loaded, restricted degraded mode is permitted only when safe:

- current acquisition and public current-state monitoring may continue
- persistent logging, configuration writes, credential changes, OTA staging, and boot-request writes are disabled or rejected
- Storage + OTA Runtime remains alive, reports progress/fault state, and performs bounded recovery attempts
- no safety-relevant control or operation may depend on an unconfirmed persistent write

A task that cannot enter either operational readiness or an explicitly approved bounded degraded state shall prevent watchdog servicing. Exact readiness deadlines and retry intervals remain open.

## Controlled Shutdown and Reset

The STM32F407 application has no general power-off shutdown requirement, but controlled reset requests shall follow an owned sequence.

For an authenticated Web request or physically trusted UART request for restart, OTA installation, or entry into serial recovery:

1. The applicable request-ingress owner validates and accepts the request:
   - Network / HTTP Task for authenticated Web requests
   - System Supervisor Task for physically trusted Local Debug / Config / Recovery UART requests
2. The ingress owner performs the applicable syntax, parameter, state, safety, capacity, conflict, and authorization-boundary validation.
3. The validated request is dispatched to the actual owning task when persistent preparation, OTA preparation, hardware action, or other subsystem-owned work is required.
4. The owning task completes required persistent metadata writes and read-back verification where applicable.
5. The request-ingress path returns an accepted result when practical and does not wait for physical-operation completion.
6. New conflicting maintenance actions are rejected.
7. The System Supervisor Task coordinates the controlled reset.
8. Reset occurs after the required acknowledgment transmission or a bounded timeout.

A local UART request shall not be routed through the Network / HTTP Task. Web and UART operations that cross a task-ownership boundary remain asynchronous.

No task other than the approved reset-control path shall perform an uncoordinated software reset during normal operation. Immediate reset from a fatal hardware fault remains an exception and shall be recorded when practical.

## Health and External Watchdog Model

The System Supervisor Task is the sole application owner of the external watchdog service decision.

It shall service the watchdog only when all mandatory health conditions are satisfied within their approved deadlines.

Health shall represent meaningful progress, not simply that a task has executed recently.

Each mandatory task shall provide enough information to distinguish:

- initialized and operating
- temporarily busy within an allowed bound
- degraded but safe
- stalled or overdue
- persistent fault
- intentionally unavailable during a controlled mode transition

The Supervisor shall evaluate at least:

- freshness of required task progress
- missed task deadlines
- queue or event backlog indicating loss of service
- repeated driver or communication failures where system operation is affected
- storage operation exceeding its permitted bound
- network-stack progress when network service is mandatory
- LoRa and sensor-task progress independent of whether external nodes or sensors respond
- pending controlled reset state

A remote node being offline, an RS-485 sensor not responding, a client disconnecting, or the LAN cable being unplugged shall not by itself prove that the owning task is unhealthy. Task health measures firmware progress and ability to handle the condition.

The Supervisor shall distinguish a recoverable subsystem fault being handled by a progressing owner task from failure of the task itself. A task that continues bounded recovery work may remain healthy; a task that stops meaningful progress beyond its approved bound shall inhibit watchdog servicing.

System Supervisor observes LoRa transport and registration health through bounded Runtime State snapshots and diagnostics. Sensor-Node calendar synchronization is not a Version 1 health condition.

All five application tasks are mandatory health participants. Repetitive heartbeat messages are insufficient; each task exposes responsibility-appropriate meaningful progress and bounded execution state.

Queue saturation, permanent backlog, missed deadlines, driver failure loops, or operations exceeding approved maximum bounds may inhibit watchdog servicing. Controlled reset and recovery transitions explicitly change the expected health state.

The exact task-health deadlines, STWD100 waveform timing, and permitted Storage busy duration remain open until subsystem timing and hardware details are available.

## Overload and Backpressure Rules

- Public HTTP concurrency shall remain bounded by the approved network design.
- Only one authenticated engineering session may be active.
- Engineering commands shall be rejected as busy when the owning command path has no bounded capacity.
- Repetitive diagnostics or health events should be coalesced into counters/state rather than filling queues.
- Historical log events shall have a defined overload policy; silent replacement with current-state snapshots is prohibited.
- OTA traffic shall not consume unbounded queue or buffer capacity and shall yield to required measurement/control traffic according to the LoRa protocol design.
- Debug logging shall be lossy or rate-limited when necessary; it shall not block mandatory runtime work.
- The debug TX ring buffer is bounded and uses non-blocking record admission; successful record-commit order defines FIFO transmission order.
- Debug filtering occurs before expensive formatting whenever practical.
- Local serial commands are physically trusted but still require syntax, parameter, target, state, safety, capacity, and conflict validation.
- Local command parsing and response work shall be limited per Supervisor activation so watchdog and health deadlines remain serviceable.
- Queue-full, pool-exhausted, and allocation-failure events shall be counted and exposed to supervision/diagnostics as applicable.

## Memory and Allocation Direction

The Version 1 application allocation policy is:

- all five application tasks use statically supplied storage
- all application-owned long-lived queues, mutexes, semaphores, event groups, and other RTOS objects use statically supplied storage
- major application communication buffers use fixed-size storage or bounded preallocated pools
- normal application runtime does not create or delete RTOS objects
- no RTOS object is dynamically created per HTTP client, LoRa node, RS-485 transaction, local command, or OTA operation
- the application performs no unbounded runtime allocation
- large temporary data is not automatically placed on task stacks
- cJSON is called only by Network / HTTP Task and uses one statically supplied 4,096-byte Network-owned arena
- cJSON custom hooks are initialized once during controlled startup and never changed during runtime
- cJSON hooks never call general `malloc()` or `free()`; arena exhaustion is a bounded request failure rather than a system allocation failure
- JSON input/output buffers are static, JSON work is serialized, and JSON processing adds no task
- Engineering session/CSRF tokens use STM32 hardware RNG with at least 128 bits entropy each; RNG failure fails closed and is diagnosed

Dynamic allocation may remain enabled only for a reviewed CycloneTCP or other approved middleware requirement. Every approved dynamic user shall have an explicit maximum or bounded pool, allocation-failure behavior, exhaustion/failure instrumentation, and inclusion in RAM/heap budgets.

Exact FreeRTOS heap implementation and size remain open until `05-network-http-security.md` confirms CycloneTCP memory requirements. No application or middleware feature may assume allocation always succeeds.

Stack sizes shall be estimated from call paths and local storage, then verified during implementation with stack-overflow detection, high-water monitoring, and worst-case combined-load tests. Large buffers shall not be placed automatically on task stacks.

## Diagnostics and Instrumentation

The runtime design shall support low-overhead collection of:

- task progress markers and last-progress age
- task stack high-water marks
- queue current and maximum observed occupancy
- queue-full and command-rejection counters
- ISR/DMA error and overrun counters
- execution-time or deadline-overrun evidence where needed
- watchdog inhibition reason
- reset request and reset-cause information
- storage busy duration and failure counters
- middleware allocation or pool exhaustion indicators where available
- debug TX ring-buffer current/high-water usage
- total and per-task dropped log-record counters where practical
- UART RX overrun, framing, and noise-error counters
- UART TX DMA error counter
- invalid and oversized local-command counters
- unknown or unregistered logging-context counter
- current per-task logging enable state and minimum level

Instrumentation shall be bounded and shall not make debug UART availability a condition for correct runtime operation.

## Resource Requirements and CubeMX Impact

| Resource category | Requirement | Status | Owning document / dependency |
|---|---|---|---|
| Application tasks | Five application tasks defined in this document | Confirmed | Phase 1 and this document |
| Kernel contexts | FreeRTOS Idle Task is explicitly accounted; Timer Service Task absent by default | Confirmed | This document |
| Scheduler mode | Preemptive FreeRTOS scheduling | Confirmed | This document; exact kernel values deferred |
| Monotonic tick | 32-bit unsigned tick at 1000 Hz with wrap-safe arithmetic | Confirmed | Audit-approved implementation decision |
| Tickless idle | Disabled for Version 1 | Confirmed | This document |
| Software timers | Disabled by default; later enablement requires reviewed concrete need | Confirmed policy | This document and requesting owner |
| Application-task lifetime | Created during controlled startup; fixed until reset; no runtime create/delete/restart | Confirmed | This document |
| Runtime priority changes | Prohibited for application tasks | Confirmed | This document |
| Equal-priority time slicing | Correctness shall not depend on it | Confirmed policy; final kernel setting deferred | This document |
| Middleware tasks | Determine whether CycloneTCP creates additional fixed-lifetime contexts and back-annotate them here | Open | `05-network-http-security.md` |
| Relative priorities | Deadline-based policy defined; final task ordering requires timing review | Open | This document with `03`-`05` |
| Numeric priorities | Assign only after timing and interrupt policy review | Deferred implementation choice | This document and future CubeMX baseline |
| Queues | Bounded owning-task commands/results, local operations, history, OTA, upload/export paths | Logical topology and preliminary finite capacity selected; compiled sizes/timing/high-water open | This document |
| Task notifications | Wakeup/event/count only; driver payload remains in explicitly owned bounded storage | Confirmed policy; exact mapping open | This document with `03`-`05` |
| Runtime State mutexes | Three static per-domain mutexes; no nesting; bounded copy-out snapshots | Confirmed | `02-runtime-state-data-model.md` |
| Runtime State capacity/RAM | Four LoRa + four wired entries; provisional 8,576 bytes including snapshots | Confirmed provisional | `02`; final compiled sizes open |
| Event groups | Use only if a concrete multi-condition need is approved | Deferred implementation choice | This document |
| Semaphores | Use only for a concrete driver/resource need | Deferred implementation choice | This document with driver designs |
| Hardware timers | No allocation yet; justify from precise timing requirements | Open | `03`, `04`, `06` and hardware review |
| ISR priority policy | Kernel-aware/kernel-independent classification and syscall-boundary compliance required | Confirmed policy; numeric boundary open | This document and future IRQ inventory |
| DMA | ISR-to-task model defined; exact use and allocation open | Open | `03`-`06` |
| LoRa radio interface | E22-900M22S/SX1262 device state exclusively owned by LoRa Task; physical SPI2 serialized by passive Shared SPI2 Bus Module with W25Q32 | Confirmed | This document, `03-lora-application-protocol.md`, and CubeMX Resource Baseline |
| LoRa radio IRQ | Minimal DIO/EXTI ISR signals pending work; IRQ status/payload handled in task context | Confirmed policy; exact EXTI/pins open | This document and future CubeMX Resource Baseline |
| LoRa packet buffers | Bounded driver-owned buffers; notifications never contain payload | Confirmed policy; sizes open | `03-lora-application-protocol.md` |
| LoRa protocol/driver RAM | Two 240-byte RX, one 240-byte TX, fixed transaction/OTA state; 2,048-byte provisional total | Confirmed provisional | `03` |
| LoRa timestamping | Node sequence/uptime plus Gateway RTC UTC at reception; no node calendar-time prerequisite | Confirmed | `03`, `08` |
| LoRa SPI/DMA | Bounded SPI transactions required; DMA use not assumed | Open | `03` and future CubeMX Resource Baseline |
| Local service UART | One physical UART with mode-dependent application/bootloader ownership | Confirmed | This document and `07-ota-bootloader-recovery.md` |
| Local UART authorization | Physical access is trusted; no credentials or privilege model | Confirmed | This document; separate from authenticated web access in `05` |
| Debug TX DMA | Required for non-blocking TX-ring draining | Confirmed requirement; allocation open | This document and future CubeMX baseline |
| Debug TX ring buffer | Bounded, module-owned, non-blocking, FIFO by commit order | Confirmed design; capacity open | This document |
| Debug RX mode | Interrupt- or DMA-assisted bounded reception | Open | This document and future CubeMX baseline |
| Debug task/module identities | Fixed task IDs plus compile-time module IDs | Confirmed | This document |
| RS-485 buffers/task RAM | Two 256-byte RX, one 256-byte TX; 2,048-byte provisional task-owned total | Confirmed provisional | `04` |
| Network application workspaces | Snapshot, 4,096-byte cJSON arena, 2,048-byte input, 2,048-byte staged output, operations/session/scratch; 13,568 bytes excluding CycloneTCP | Confirmed preliminary | `05` |
| Historical event path | Master SHT31 only; dedicated 8 x 64-byte provisional queue | Confirmed provisional | `06`; final after Flash timing |
| Storage task RAM | Page/scan/config/event workspaces; 2,304-byte provisional total excluding stack | Confirmed provisional | `06` |
| OTA workflow/manifest RAM | 512-byte workflow + 512-byte manifest parse allowance, streaming CRC workspace reused | Confirmed provisional | `07` |
| Task stacks | Measurement method and margin requirement defined; sizes open | Open | This document plus middleware/call paths |
| Application RTOS allocation | Static storage for all application tasks and long-lived application RTOS objects | Confirmed | This document |
| Application buffers | Fixed-size storage or bounded preallocated pools | Confirmed policy; sizes open | This document with `02`-`07` |
| Heap | Dynamic allocation permitted only for reviewed bounded middleware need; implementation/size open | Open | `05-network-http-security.md` and this document |
| Static buffers | Required and bounded; inventory/size open | Open | `02`-`07` |
| Persistent storage | Storage task is the application runtime owner | Confirmed | `06-storage-logging-time.md` |
| Pre-scheduler Flash owner | Single-threaded Platform Bootstrap Context, followed by explicit Storage-task handover | Confirmed | This document with record details from `06`/`07` |
| Master firmware layout | Bootloader `0x08000000..0x0800FFFF` (64 KiB, sectors 0..3); application `0x08010000..0x0807FFFF` (448 KiB, sectors 4..7) | Confirmed | `07`, `08` |
| Master external Flash layout | Two Master slots, two slave staging slots, exact log and reserve partitions | Confirmed | `06` |

### Preliminary Master SRAM Budget

STM32F407VET6 provides 192 KiB total SRAM including 64 KiB CCM RAM. DMA/Ethernet-visible buffers must be placed in DMA-accessible SRAM rather than CCM; final linker placement remains part of implementation and CubeMX review.

| Category | Bytes | Counted in / exclusion |
|---|---:|---|
| Runtime State, snapshots, three mutex storage blocks | 8,576 | Subsystem static data |
| LoRa protocol/driver | 2,048 | Subsystem static data |
| RS-485/SHT31 | 2,048 | Subsystem static data |
| Network/cJSON including Network operation table | 13,568 | Subsystem static data |
| Storage/OTA core: history payload 512 + page 256 + scan 512 + config/metadata/workflow 1,024 | 2,304 | Core only; excludes shared pools |
| HTTP upload pool | 512 | Shared pool, 2 x 256 |
| Log export pool | 1,024 | Shared pool, 2 x 512 |
| Application queue payload arrays excluding history queue | 2,592 | Command/result/OTA and pool descriptor queues |
| Supervisor Local Operation Table | 512 | 4 x 128; wake notification has no payload |
| **Known application data subtotal** | **33,184** | Counted once; excludes controls/stacks/debug/CycloneTCP |
| Debug UART rings/parser allowance | 2,048 | Separate static data |
| RTOS control-object allowance | 8,192 | Includes queue control/static structures, five TCBs, notification state, and Shared SPI2 bus mutex control/storage; excludes all queue payload arrays, pools, Runtime State, and three Runtime State mutex storage blocks counted above |
| Five application task stacks | 13,312 | Provisional 2/4/2/2/3 KiB |
| Generated CycloneTCP/Ethernet envelope | 49,152 | Generated-package-dependent |
| Safety/growth margin | 24,576 | Provisional |
| **Preliminary planned total** | **130,464** | 127.406 KiB |
| **Remaining against 192 KiB** | **66,144** | 64.594 KiB before map proof |

The 49,152-byte middleware envelope is a planning reserve, not an assertion about generated CycloneTCP 2.5.2. Final approval requires generated object/buffer/heap values, compiled task-stack high-water results, linker placement across DMA-accessible SRAM and CCM, and map-file measurement.

**Partial back-annotation, 2026-08-26** (see `docs/validation/2026-08-26-ota-upload-stack-fix.md` for the full hardware account): a real stack-overflow on CycloneTCP's per-connection `"HTTP Connection"` task, found via live GDB during OTA-upload testing, forced two of these placeholder numbers to be measured rather than estimated. `HTTP_SERVER_STACK_SIZE` (the listener task and each of up to `APP_HTTP_CONNECTIONS = 4` connection tasks) is `2,048` words (8 KiB) each, not the vendor default `650` words. `configTOTAL_HEAP_SIZE` — from which every FreeRTOS task stack/TCB is allocated, not only CycloneTCP's — is `81,920` bytes, not the `49,152`-byte envelope planned above (**+32,768 bytes over that reserve**); confirmed safe by a successful link (`.data`+`.bss` = 122,160 bytes of 131,072-byte SRAM, ~8.9 KiB free) and by extended runtime/OTA testing with no further faults. This is not the complete generated CycloneTCP task/object inventory the Open Decision below still asks for — only the two values this incident happened to measure.

Restricting Master history to SHT31 reduces the provisional event queue from 4,096 bytes to 512 bytes, saving 3,584 bytes of static application RAM. It also eliminates any future Master remote-history page buffers, retrieval sessions, protocol queues, and history-specific operation state before those resources were allocated; no additional numeric saving is claimed for resources that were never budgeted.

### Remaining Resource Review

| Area | Requirement | Status | Dependency |
|---|---|---|---|
| Throughput | Must withstand simultaneous bounded network, LoRa, RS-485, and logging load | Open | `03`-`06` |
| Latency | Communication, SHT31, supervision, and command deadlines must remain bounded | Confirmed principle; values open | `03`-`05` and this document |
| CubeMX impact | FreeRTOS kernel options, task definitions if generated, NVIC policy, timers, DMA, and middleware integration | Open until documents are approved | Future CubeMX Resource Baseline |
| Resource conflicts | No allocation conclusion yet; conflicts must be recorded in owning documents | Open | Documents `01`-`07` |

## Verification and Failure-Injection Requirements

- Instantiate every application object in the complete inventory statically at its selected finite capacity; force each full/exhaustion path and verify reset cancellation and diagnostics.
- No trial-boot confirmation exists in Version 1; watchdog health remains independent of firmware acceptance.
- Four local operations reserve Supervisor-owned table slots before dispatch; the fifth rejects. Wake congestion, cancellation, owner timeout, and UART TX delay cannot destroy committed terminal state; IDs reuse only after expiry/release.
- Reset clears volatile local operations; notification congestion cannot hide terminal state because Supervisor scans the table.
- Upload/export pools cannot be double-owned or leaked across cancellation/reset, and pool RAM plus queue-object allowance is counted exactly once.

The implementation shall later verify at least:

- all tasks block when idle and no unintended busy loop exists
- all five application tasks are created during controlled startup and retain stable task handles until reset
- no normal runtime path creates, deletes, self-deletes, recreates, or dynamically reprioritizes an application task
- no application task returns from its task-entry function
- correctness remains intact when equal-priority time slicing is unavailable or provides no useful execution opportunity
- every task performs bounded work before reaching an approved block, wait, or yield path
- recoverable peripheral, driver, and protocol faults are recovered within the owning task without task recreation
- a deliberately stalled mandatory task prevents watchdog servicing within the approved health bound
- stack-overflow, kernel-fault, and unrecoverable-corruption tests enter the approved fatal-fault or reset path rather than attempting task recreation
- SHT31 scheduling remains within its approved tolerance during RS-485 timeouts
- LoRa reception remains reliable during Flash logging and public HTTP traffic
- public concurrent HTTP load does not prevent measurement processing
- an engineering command cannot directly bypass the owning task
- runtime-state protection is released before network transmission or Flash operations
- queue-full and pool-exhaustion behavior matches the approved policy
- a stalled task prevents watchdog servicing within the required bound
- an offline slave or disconnected LAN does not falsely mark a functioning owner task as stalled
- ISR handlers perform only bounded minimal work
- repeated DMA/UART errors return to a defined task-context recovery path
- E22 DIO interrupt bursts/coalescing cause the LoRa Task to drain and recheck radio status without packet loss or duplicate acceptance
- LoRa packet payload is read from the radio FIFO into bounded driver-owned storage before parsing
- SPI timeout, BUSY stuck-active, radio fault, and packet-buffer exhaustion follow bounded diagnostics and recovery
- radio reset/reinitialization occurs inside the LoRa Task without task recreation
- no non-LoRa task accesses E22/SX1262 device state, FIFO, DIO, BUSY, chip select, or reset control; only the Shared SPI2 Bus Module accesses SPI2 HAL/DMA state
- W25Q32 and SX1262 chip selects are never active simultaneously; bus timeout, contention, and maximum hold time are bounded and diagnosed
- W25Q32 erase/program busy waits and multi-page operations release SPI2 between bounded transactions/chunks so LoRa work cannot be blocked for a Flash busy interval
- unsynchronized LoRa Measurement Reports are rejected and counted
- LoRa time-sync retry/backoff remains bounded and does not make a progressing LoRa Task unhealthy
- Supervisor observes synchronization state without directly executing the exchange
- all-unsynchronized/no-online-node operation still produces meaningful LoRa Task health progress
- Storage task Flash delays do not block communication or supervision tasks
- OTA LoRa transport failure is reported to the Storage + OTA Runtime Task without creating a second workflow owner
- debug UART congestion cannot stall mandatory runtime operation
- concurrent task logs preserve successful commit order and matching global sequence order
- filtered records return before expensive formatting where practical
- TX ring-buffer exhaustion follows the bounded drop policy and increments diagnostics
- no ISR or DMA callback calls a print-log API or writes a log record to the TX ring
- UART RX ISR/DMA handling performs no command parsing
- oversized, malformed, out-of-range, unsafe, conflicting, and capacity-exceeding local commands are rejected
- unauthenticated physical UART commands cannot bypass validation or owning-task dispatch
- local command bursts do not delay Supervisor health evaluation or watchdog decisions
- unregistered task logging is identified and counted
- pre-scheduler output does not claim a normal application task identity
- application and bootloader never own or operate the physical UART concurrently
- controlled reset acknowledgment and timeout behavior are bounded
- stack high-water marks retain the approved margin under worst-case combined load
- runtime allocation failure, if dynamic allocation is enabled, produces a defined health/fault response
- the complete kernel-owned and middleware-owned task inventory is included in priority, stack, RAM, diagnostics, and watchdog-impact analysis
- all application tasks and long-lived application RTOS objects use statically supplied storage
- normal application operation creates or deletes no RTOS object
- no per-client, per-node, per-transaction, per-command, or per-OTA RTOS object is dynamically allocated
- any approved middleware dynamic pool is exhausted deliberately and follows its bounded failure/diagnostic policy
- FreeRTOS assertions and stack-overflow hooks enter the bounded fatal path without ordinary serial logging or blocking operations
- every ISR is classified kernel-aware or kernel-independent and all `...FromISR()` calls comply with the approved syscall-priority boundary
- no high-urgency kernel-independent ISR calls a FreeRTOS API
- every cross-task Network and local-UART command is admitted asynchronously through the owning-task path
- authenticated Web requests enter through Network / HTTP, while physically trusted UART requests enter through System Supervisor
- a UART request reaches the actual owning task without passing through Network / HTTP
- no HTTP request remains open waiting for LoRa ACK, RS-485 response, Flash completion, OTA progression, controlled reset, or recovery completion
- System Supervisor alone performs final controlled-reset coordination for both request sources
- the Platform Bootstrap Context is the sole pre-scheduler application W25Q32 owner
- no Flash DMA/SPI transaction remains pending at bootstrap-to-Storage handover
- after handover, no task or passive module other than Storage + OTA Runtime directly accesses W25Q32
- startup without Ethernet link still permits safe measurement acquisition and local diagnostics where practical
- startup without LoRa nodes does not make the LoRa Task unhealthy when it continues meaningful processing
- a silent RS-485 sensor does not make the Sensor + RS-485 Task unhealthy when bounded timeout/recovery work continues
- invalid required startup configuration prevents normal operational readiness
- runtime W25Q32 failure after valid startup enters only the approved restricted degraded mode
- binary notification coalescing does not lose driver data because data remains in owned buffers and producer state is rechecked
- DMA/RX overflow, descriptor exhaustion, notification saturation, and event loss follow bounded diagnostics and recovery
- monotonic timeout, deadline, and periodic scheduling behavior remains correct across 32-bit tick rollover
- a healthy task handling an unavailable external device remains watchdog-eligible while making bounded meaningful progress

## Decision Status

### Confirmed Decisions

- Five application tasks remain the smallest practical application task model.
- Version 1 uses preemptive FreeRTOS scheduling.
- The system has exactly five application-owned task contexts; kernel-owned and middleware-owned contexts are separately accounted.
- The FreeRTOS Idle Task is kernel-owned, tickless idle is disabled, and software timers are disabled by default.
- The runtime uses a 32-bit unsigned 1000-Hz monotonic tick with wrap-safe elapsed/deadline arithmetic.
- The five application tasks are created during controlled startup and have fixed lifetimes until system reset.
- Normal runtime does not create, delete, restart, or dynamically reprioritize application tasks.
- Application tasks never return from their entry functions or self-delete.
- Application correctness does not depend on equal-priority time slicing.
- Recoverable peripheral, driver, and protocol failures are handled inside the owning task without task recreation.
- Unrecoverable execution failure uses system-level fatal-fault/reset recovery rather than individual task recreation.
- No Runtime State Manager task is added.
- Inter-task ownership transfers use bounded message-driven paths.
- Cross-task commands use bounded owning-task command paths and asynchronous operation-status/result handling.
- Network / HTTP does not wait synchronously for completion of cross-task physical operations.
- Only Master SHT31 due-history events use the bounded Storage path; remote current measurements are never persisted as Master history.
- LoRa OTA request/results remain logically separate from historical logging.
- Task notifications signal bounded events or pending work; driver data remains in explicitly owned bounded storage.
- E22-900M22S/SX1262 is an SPI radio owned exclusively by the LoRa Task; it is not modeled as a transparent UART modem.
- E22 DIO/EXTI ISR work is minimal, while IRQ-status handling, FIFO reads, packet buffering, and recovery occur in LoRa Task context.
- LoRa Task exclusively owns node time-sync protocol execution and rejects normal Measurement Reports until node time is confirmed.
- System Supervisor observes LoRa transport/registration health; Sensor-Node calendar synchronization is absent.
- Coherent runtime-state snapshots are used for longer readers.
- ISR/DMA handlers perform minimal work and hand off to owning task context.
- SHT31 and RS-485 share one task using staged, event-driven operation.
- Storage + OTA Runtime Task is the overall OTA workflow owner; LoRa Task is transport-only.
- System Supervisor Task alone decides whether to service the external watchdog.
- All five application tasks are mandatory watchdog-health participants after scheduler startup.
- External-device availability is separate from owning-task health; meaningful bounded progress controls watchdog eligibility.
- Platform Bootstrap temporarily owns W25Q32 before scheduler start and explicitly hands exclusive runtime ownership to Storage + OTA Runtime.
- Required startup configuration must be validated before normal operational readiness.
- Safe restricted degraded operation after runtime W25Q32 failure disables persistent writes, logging, OTA staging, and boot-request writes.
- All application tasks and long-lived application-owned RTOS objects use statically supplied storage.
- Application communication buffers use fixed-size storage or bounded preallocated pools.
- Application runtime performs no unbounded allocation and creates no RTOS objects dynamically.
- FreeRTOS assertions, stack-overflow detection, stack high-water monitoring, and bounded fatal hooks are required.
- Every ISR is classified kernel-aware or kernel-independent; only compliant kernel-aware ISRs may call approved `...FromISR()` APIs.
- RTC calendar time is not used for monotonic deadlines or health ages.
- Debug output must not block mandatory runtime work.
- The System Supervisor Task is the logical application owner of the local debug/configuration service.
- The passive Serial Debug / Local Service Module exclusively owns application UART hardware and driver state.
- No sixth application task is added for local serial service.
- Debug TX uses a bounded ring buffer, UART TX DMA, and a non-blocking logging API rather than a primary FreeRTOS log queue.
- Successful TX-ring record-commit order defines log transmission order, and sequence assignment is part of that ordered commit.
- Print logging is prohibited in ISR and DMA callback context.
- Normal log records include monotonic sequence/time, fixed task identity, compile-time module identity, level, and bounded payload.
- Version 1 supports per-task logging enable state and minimum level.
- Physical UART access is trusted and requires no credentials or privilege model.
- UART commands remain subject to validation, safety/precondition checks, bounded capacity, and owning-task dispatch.
- Application runtime and bootloader recovery own the single physical UART in mutually exclusive modes.
- CycloneTCP is pinned to version 2.5.2 and will be generated through STM32CubeMX; exact generated resources remain subject to back-annotation.
- cJSON runs only in Network / HTTP Task using once-initialized hooks, a fixed arena, static input/output buffers, and no general `malloc()`/`free()`.
- Master application origin is `0x08010000`; the permanent 64-KiB bootloader at `0x08000000..0x0800FFFF` is outside normal application write and OTA scope. Application erase/program is limited to sectors 4..7 through `0x0807FFFF`.
- Current cadence is fixed: SHT31 1 second, LoRa reports 10 seconds, each wired-node poll 10 seconds; history intervals alone are configurable 300..86,400 seconds, default 300.
- Specifically, SHT31 acquisition/current-state update occurs exactly once every 1 second; each synchronized LoRa node reports exactly once every 10 seconds; each enabled wired node is stagger-polled exactly once every 10-second normal cycle. All use absolute monotonic schedules.
- Supervisor never authorizes or persists firmware acceptance; verified installation is accepted immediately and recovery image selection is user-driven through serial recovery.

### Open Decisions

- Final relative and numeric task priorities after deadline inputs from `03`, `04`, `05`, plus kernel/middleware task inventory from `05`.
- Exact generated CycloneTCP 2.5.2 tasking/integration model and middleware-owned contexts, owned by `05-network-http-security.md` and requiring back-annotation here.
- CycloneTCP-owned task/object/buffer inventory remains unavailable until STM32CubeMX generates the pinned package; application-owned Network limits are defined in `05`.
- Exact task-health deadlines, STWD100 waveform timing, and allowed Storage busy duration after subsystem timing and hardware inputs.
- Exact measured execution budgets and subsystem-specific timeout tuning after implementation; the 32-bit tick frequency is frozen at 1000 Hz.
- Exact FreeRTOS heap implementation and size after CycloneTCP memory requirements from `05`; application static-allocation policy is already confirmed.
- Preliminary and final task-stack sizes after call paths and middleware contexts are complete.
- Any justified hardware-timer requirement from `03`, `04`, or `06`; software timers remain disabled unless a reviewed owner requests them.
- Numeric FreeRTOS syscall-priority boundary, NVIC grouping values, and IRQ priorities after the complete interrupt inventory and future CubeMX Resource Baseline.
- Exact DMA mappings, driver-buffer sizes, and ISR-to-task signal mappings from `03` through `06` and the future CubeMX Resource Baseline.
- Shared SPI2 prescaler, DMA completion behavior, fairness bounds, DIO/EXTI configuration, and numeric IRQ priorities from the CubeMX Resource Baseline and target measurement. The schematic-confirmed instance is SPI2.

These decisions block final runtime approval or CubeMX finalization. The schematic-confirmed shared-SPI2 topology is back-annotated here and in Phase 1 as an approved hardware correction without changing the five-task architecture.

### Deferred Implementation Choices

- Internal function and source-file names.
- Exact diagnostic counter representation.
- Use of event groups where a later concrete multi-condition wait justifies them.
- Debug message formatting and non-blocking buffering implementation.
- Exact Local Debug / Config / Recovery UART peripheral instance and pins.
- Exact local UART baud rate.
- Exact RX DMA or interrupt operating mode.
- TX ring-buffer capacity.
- Exact log-record binary or text representation.
- Exact local-command syntax.
- Level-specific dropped-record policy.
- Exact UART DMA controller, stream, and channel.
- Numeric UART/DMA NVIC priorities.
- Optional runtime per-module filtering.
- Local implementation details that do not alter ownership, timing feasibility, resource bounds, or externally visible behavior.

## Out of Scope

- Production source code
- STM32CubeMX `.ioc` creation
- Numeric pin, DMA, clock, and NVIC allocation
- Byte-level LoRa protocol encoding
- Runtime-state structure definitions
- HTTP endpoint and payload definitions
- W25Q32 partition addresses
- Detailed bootloader implementation
