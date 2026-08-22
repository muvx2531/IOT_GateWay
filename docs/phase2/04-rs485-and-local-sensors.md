# RS-485 and Local Sensors

## Purpose

This document defines the combined Sensor + RS-485 Task design for onboard SHT31 acquisition, four new wired weather-sensor nodes, Modbus RTU communication, wired-node UTC synchronization, isolated outputs, and protected sensor-power control.

No legacy wired protocol compatibility is required.

## Confirmed Architecture Inputs

- Master MCU is factory-fitted STM32F407VET6; peripheral, pin, DMA, and interrupt allocation follows the CubeMX Resource Baseline.
- Sensor + RS-485 Task owns SHT31, RS-485 transactions, isolated output execution, and protected wired-sensor power control.
- Master is Modbus RTU client/controller; wired nodes are servers and never transmit unsolicited frames.
- Maximum wired nodes: four fixed addresses.
- Every wired node owns a local W25Q32 for its own configuration and history.
- Wired node has an internal RTC without backup battery.
- Wired node loses valid calendar time when Master-controlled sensor power is removed.
- Master RTC is authoritative UTC.
- Wired measurements are prohibited until time assignment and confirmation succeed.
- RS-485 is sensor ingress only, not maintenance/debug.
- Runtime waits are staged and cannot block SHT31, output/power commands, or Supervisor deadlines.
- CRC-16/Modbus protects Modbus RTU frames from accidental corruption only.

## Responsibilities and Ownership

Sensor + RS-485 Task exclusively owns:

- SHT31 I2C transaction state and accepted master measurement state
- RS-485 UART, transceiver direction, DMA/interrupt state, buffers, polling, retry, and node state machine
- wired-node latest Runtime State updates only; no Master persistence of wired measurements
- wired-node time assignment/confirmation
- four isolated output requested/applied state
- protected sensor-power requested/applied/fault state

Network and local UART ingress dispatch asynchronous commands to this task. They never access the hardware directly.

## Onboard SHT31 Design

### Acquisition Policy

- Use periodic single-shot high-repeatability measurement without clock stretching.
- Master SHT31 acquisition period: 1 second using an absolute schedule.
- Schedule with absolute monotonic delay-until behavior.
- Start conversion, wait by bounded task deadline, then read six bytes.
- Validate the SHT31 CRC-8 independently for temperature and humidity: polynomial `0x31`, initial `0xFF`.
- Convert only after CRC success.
- Validate finite values and physical ranges: temperature -40..125 degrees C; humidity 0..100 percent RH.
- Capture Master UTC timestamp at accepted acquisition; if Master RTC is invalid, do not fabricate valid calendar time.

### Failure and Recovery

- One bounded retry is permitted for transient I2C/CRC failure.
- After three consecutive failed acquisition cycles, mark current supported fields invalid and attempt bounded sensor reinitialization.
- Missing/faulted SHT31 does not stop RS-485/control processing.
- Each completed success or bounded failure/recovery cycle is meaningful task progress.
- Every accepted SHT31 acquisition coherently updates Master Runtime State. An independent history deadline snapshots the latest coherent state after releasing the mutex and emits exactly one immutable event even when the latest sample is invalid or older than the deadline.

Exact I2C instance, address-pin configuration, bus speed, pins, DMA use, and timeout ticks remain hardware/CubeMX inputs.

## RS-485 Physical and Framing Policy

- Modbus RTU framing is used.
- Fixed node addresses are 1, 2, 3, and 4; address 0 broadcast is not used for time assignment or safety-relevant commands because it has no response.
- Maximum RTU ADU is 256 bytes.
- CRC-16/Modbus parameters match document `03`: polynomial `0xA001`, initial `0xFFFF`, reflected input/output, no final XOR, low byte first.
- UART format is confirmed as 115200 baud, 8 data bits, even parity, one stop bit (`115200 8E1`).
- Frame boundaries follow Modbus RTU silent-interval rules derived from final baud rate.
- Driver-enable is asserted only for bounded Master transmission and returned to receive state after physical TX completion.
- RX uses the reviewed DMA/UART-IDLE path. The initial response timeout is 100 ms and unavailable-node recovery probing remains every 60 seconds; measured hardware timing may tighten implementation margins without changing the wire contract.

## Function-Code Policy

| Function | Use |
|---:|---|
| `0x03` Read Holding Registers | Read configuration and writable state |
| `0x04` Read Input Registers | Read identity, status, time, measurements, diagnostics |
| `0x06` Write Single Register | Short command/control register writes |
| `0x10` Write Multiple Registers | Atomic UTC assignment and bounded configuration blocks |
| `0x2B/0x0E` Read Device Identification | Optional standard identification supplement |

Unsupported functions return Modbus exception `0x01`. Invalid register returns `0x02`; invalid value `0x03`; device busy/not ready `0x06`; device failure `0x04`.

## Register Encoding

- Each register is 16 bits in standard Modbus big-endian byte order.
- Multi-register unsigned values place the most-significant 16-bit word first.
- FLOAT32 uses two registers, IEEE-754 binary32, most-significant word first.
- Register maps are versioned; reserved registers read zero and reject writes unless explicitly writable.

## Input Register Map (`0x04`)

| Address | Count | Meaning |
|---:|---:|---|
| `0x0000` | 1 | Register-map version = 1 |
| `0x0001` | 1 | Product type |
| `0x0002` | 1 | Hardware revision |
| `0x0003` | 3 | Firmware semantic version |
| `0x0006` | 2 | Device unique/serial fragment |
| `0x0010` | 2 | Capability mask bits 0..31 |
| `0x0012` | 1 | Node status flags |
| `0x0013` | 1 | Time status flags |
| `0x0014` | 2 | Accepted measurement count |
| `0x0016` | 2 | Rejected/error count |
| `0x0018` | 2 | Communication/reset diagnostics |
| `0x001A` | 2 | Applied local history interval seconds, unsigned 32-bit |
| `0x001C` | 1 | Local history interval/configuration status |
| `0x0100` | 4 | Current node UTC seconds, unsigned 64-bit |
| `0x0104` | 1 | Current milliseconds 0..999 |
| `0x0105` | 2 | Last time-sync transaction ID |
| `0x0107` | 2 | Signed last observed drift milliseconds |
| `0x0109` | 1 | Time-sync result/status |
| `0x0200` | 2 | Measurement generation at block start |
| `0x0202` | 4 | Measurement UTC seconds |
| `0x0206` | 1 | Measurement milliseconds |
| `0x0207` | 2 | Capability mask |
| `0x0209` | 2 | Present mask |
| `0x020B` | 2 | Valid mask |
| `0x020D` | 3 | Reserved; Input Registers read zero |
| `0x0210` | 36 | 18 FLOAT32 weather fields in document `02` field-index order |
| `0x0234` | 9 | 18 packed UINT8 invalid reasons; high byte even field, low byte following odd field |
| `0x023D` | 2 | Measurement generation at block end |
| `0x0300` | 16 | Bounded diagnostic counters |

Every committed normal bank requires `PresentMask == CapabilityMask`; `ValidMask` is a subset. Every supported field is represented in one generation and shares one source timestamp. Unavailable supported fields carry explicit invalid state/reason; Gateway never combines generations or retains stale valid values under a newer timestamp.

Drivers convert raw values into the canonical units and DT enum defined in `02` before bank commit. Raw RK400-13 codes are never exposed; `DT=0` is valid None, while unavailable/unknown classification is explicit-invalid.

## Holding Register Map (`0x03`, `0x06`, `0x10`)

| Address | Count | Meaning |
|---:|---:|---|
| `0x1000` | 1 | Command code |
| `0x1001` | 2 | Command transaction ID |
| `0x1010` | 4 | Master UTC seconds for assignment |
| `0x1014` | 1 | Master UTC milliseconds |
| `0x1015` | 2 | Time assignment transaction ID |
| `0x1017` | 1 | Time assignment command/commit |
| `0x1020` | 2 | Reserved/read-only diagnostic constant 10 seconds; writes rejected |
| `0x1022` | 2 | Requested local history interval seconds, unsigned 32-bit |
| `0x1024` | 1 | Apply/query local history interval command/status |
| `0x1030` | 16 | Versioned node-specific configuration block |

Command values: `0` none, `1` apply time, `2` capture coherent measurement, `3` clear resettable diagnostics, `4` apply validated configuration. NodeN changes are not defined through this bus map unless a later local node-service design explicitly owns them.

No Modbus register range is allocated for history pages, historical records, history chunks, or export sessions. The Master may read or change only the node-local history interval through the normal asynchronous configuration transaction. Values below 300 seconds are rejected. ACK/admission does not mean persistence success; terminal success requires node-local W25Q32 write and read-back verification.

## Superseded Design History: Wired-Node Time Synchronization

Version 1 does not synchronize a wired node calendar RTC and does not reject measurements for missing node calendar time. Wired nodes provide sequence/uptime; Gateway records its own RTC UTC at reception. The former exchange below is retained only as design history and shall not be implemented.

### Node Time States

- unsynchronized/time required
- synchronization in progress
- confirmed
- fault

Node status exposes `TIME_SYNC_REQUIRED`, `TIME_CONFIRMED`, `RTC_FAULT`, and `MEASUREMENT_PERMITTED` bits.

### Controller-Driven Exchange

1. After power-up/discovery, Master reads identity/time status.
2. If time is required or invalid, Master records request/response monotonic timing.
3. Master writes authoritative UTC seconds, milliseconds, and transaction ID atomically with function `0x10`.
4. Master writes/commits apply-time command.
5. Node adjusts RTC and updates read-back status/value.
6. Master reads current node UTC, transaction ID, and result.
7. Master compensates/bounds bus delay using monotonic request/response timestamps.
8. Master confirms success only when adjusted node time is within plus or minus one second.
9. Runtime State marks measurement publication permitted.

Resynchronization occurs after every boot/eFuse power cycle, every 24 hours, after RTC fault, or when observed drift exceeds two seconds.

Failure leaves measurement acceptance prohibited. Master continues bounded polling/retry with monotonic deadlines; node may initialize sensors but its normal measurement-valid status remains false. No timestamp is fabricated.

Exact serial-delay compensation is finalized after baud rate and measured node processing time are known.

## Coherent Measurement Read

The wired node prepares a stable measurement bank and increments a 32-bit generation only after all related timestamp, masks, values, and status are committed.

Master reads the complete 63-register block from `0x0200` through `0x023E`, within the Modbus 125-register read maximum. It accepts only matching generations, confirmed time, `PresentMask == CapabilityMask`, `ValidMask` subset, all 18 supported fields represented, valid-field reason zero, invalid-field reason from the stable `03` registry, and valid encodings/ranges. Reason packing uses high byte for even field index and low byte for the following odd index.

If block size requires multiple RTU reads at the selected implementation limit, Master rechecks both generation values after all segments. A changed generation causes bounded retry rather than mixed-state acceptance.

## RS-485 Task State Machine

Per bus transaction states:

1. select next due work by nearest deadline
2. build bounded request
3. assert driver enable
4. transmit using interrupt/DMA-assisted UART
5. wait for physical TX complete
6. return transceiver to receive
7. receive bounded frame until RTU completion/deadline
8. validate address, function, length, CRC, exception, payload
9. update node/time/measurement state or command result
10. schedule retry/recovery and select next work

While waiting, task uses event/deadline waits and services the nearest SHT31, output, power, or health deadline. One node cannot monopolize the task.

## Polling, Retry, and Timeout

- Each enabled node is stagger-polled exactly once per fixed 10-second normal cycle using an absolute monotonic schedule.
- While unavailable, a node uses a bounded 60-second recovery probe cadence. Successful validated communication restores the fixed normal cycle.
- Poll scheduling is staggered across four addresses.
- Provisional response deadline: 200 ms after request TX completion; finalized from baud/frame/node measurements.
- Read-only poll permits initial attempt plus one retry.
- Time/configuration command permits initial plus two retries with idempotent transaction ID.
- CRC, wrong address/function, malformed length, exception, and timeout are counted separately.
- A silent node enters unavailable state after bounded failures but remains polled at a slower provisional 60-second recovery cadence.
- Recovery success restores normal cadence after a valid response.

## Protected Sensor-Power Sequence

Startup power state must match the board-approved safe state; polarity is hardware-open.

Power-on sequence:

1. Sensor + RS-485 Task accepts authorized asynchronous command/startup policy.
2. Ensure RS-485 transmitter inactive and outputs safe.
3. Enable TPS26400 protected domain.
4. Wait bounded rail-settle deadline.
5. Observe available eFuse/fault indication.
6. Initialize UART/bus receive state.
7. Discover/configured-poll nodes 1..4.
8. Attach Gateway RTC UTC reception time and source sequence/uptime before measurement publication; node calendar synchronization is not required.

Power-off sequence stops new transactions, reaches bounded bus idle/cancel state, disables power, invalidates wired-node time/measurement publication state, and records the transition.

An unconfirmed power transition cannot be represented as successfully applied.

## Isolated Output Control

Four outputs are fixed board resources and default inactive until Sensor + RS-485 Task readiness.

Commands contain output index, requested logical state, operation ID, and applicable safety precondition. The task validates index/state/current transition, applies hardware, updates authoritative state, and reports asynchronous terminal result.

Outputs are not weather fields and are unavailable to public read-only clients. Reset/startup returns them to board-approved inactive state unless a later safety-reviewed persistent policy explicitly changes that behavior.

## Timing and Blocking Behavior

- SHT31 uses an independent absolute schedule.
- RS-485 uses staged state and nearest-deadline event waits.
- No full response timeout is spent in a blocking HAL call.
- DMA/ISR carries only status/index/length; bytes remain in fixed driver buffers.
- Output and power commands receive bounded admission and execution.
- No state mutex is held during I2C, UART, CRC, GPIO transition, or response wait.
- Calendar RTC never controls transaction timeout or retry.

## Capacity and Resource Budget

| Resource | Count | Size | Budget |
|---|---:|---:|---:|
| RS-485 RX buffers | 2 | 256 bytes | 512 bytes |
| RS-485 TX buffer | 1 | 256 bytes | 256 bytes |
| Parsed measurement workspace | 1 | 192 bytes | 192 bytes |
| Four node transaction states | 4 | 64 bytes | 256 bytes |
| SHT31 state/workspace | 1 | 64 bytes | 64 bytes |
| Output/power command state | 1 | 128 bytes | 128 bytes |
| Driver/diagnostic allowance | 1 | 256 bytes | 256 bytes |
| Alignment/growth margin | 1 | 384 bytes | 384 bytes |
| **Provisional task-owned RAM** |  |  | **2,048 bytes** |

Runtime State wired entries are budgeted separately in document `02`.

## Validation and Error Handling

- Accept only configured addresses 1..4.
- Validate function, byte/register count, exception, CRC, map version, generation, masks, encodings, ranges, and confirmed time.
- Invalid frame updates no measurement state/history.
- Field-invalid accepted record uses explicit validity, never numeric sentinels.
- Fifth wired registration/configuration is rejected.
- Unexpected node identity at a configured address creates address/identity conflict and blocks measurement acceptance.
- UART overrun, framing/noise, DMA error, and transceiver-state faults have counters and bounded reinitialization.

## Diagnostics and Health Reporting

Expose SHT31 success/failure/CRC/reinit counts; per-node polls, successes, timeouts, CRC/errors, exceptions, generation retries, time-sync state/drift/failures; UART/DMA overruns; eFuse transitions/faults; output operations/failures; queue/admission failures.

Task health means it continues SHT31 deadlines, bus state, timeout/recovery, time sync, controls, and diagnostics. No powered node response is required for health when bounded progress continues.

## Cross-Task Interaction Contracts

| Interaction | Requester | Owner | Admission/execution/result |
|---|---|---|---|
| Output/power command | Network or Supervisor UART ingress | Sensor + RS-485 | Bounded async command; task validates/applies/owns terminal state |
| Wired configuration | Network or Supervisor UART ingress | Sensor + RS-485 transport; node owns local apply | Async operation; no ingress wait for bus completion |
| Master SHT31 history event | Sensor + RS-485 | Storage + OTA Runtime | Every independent deadline snapshots latest coherent state, releases mutex, then enqueues one immutable event; wired measurements never enter this path |
| RTC authority | Supervisor/time context | Sensor + RS-485 executes node assignment | Master snapshot copied before transaction; result updates wired state |

## Resource Requirements and CubeMX Impact

| Resource | Requirement | Status | Dependency |
|---|---|---|---|
| SHT31 I2C | Single-shot bounded acquisition | Confirmed; instance/pins open | Hardware/CubeMX baseline |
| RS-485 UART | One half-duplex UART plus DE control | Confirmed; instance/pins/baud open | Hardware/CubeMX baseline |
| UART DMA/interrupt | RX/TX assisted; exact mapping open | Confirmed direction | CubeMX baseline |
| RTU frame timer | Frame-gap detection required; UART IDLE/hardware timer choice open | Open | Baud/driver evaluation |
| Four node addresses | 1..4 | Confirmed | This document |
| Buffers | 2 RX + 1 TX at 256 bytes | Confirmed provisional | This document |
| Task-owned RAM | 2,048 bytes | Confirmed provisional | Final implementation measurement |
| GPIO | DE, four outputs, eFuse control/status | Confirmed functions; pins/polarities open | Hardware/CubeMX baseline |
| RTOS objects | Task notification plus bounded command/event paths | Logical topology and preliminary finite capacity selected; compiled size/timing/high-water open | `01` |

## Verification and Failure-Injection Requirements

- SHT31 CRC/range failure cannot update valid master state/history.
- SHT31 current state updates at the 1-second schedule while local history emits no faster than the configured minimum 300-second interval.
- SHT31 deadline remains within tolerance during four silent RS-485 nodes.
- Four enabled nodes are staggered and each receives exactly one normal poll per absolute 10-second cycle.
- Engineering, UART, and Modbus attempts cannot change normal current polling cadence; recovery probes alone may use 60 seconds while unavailable.
- Every committed bank represents all capability fields in one generation; invalid fields are explicit and no stale field inherits the bank timestamp.
- Packed invalid reasons survive one coherent read; packing/register bounds cannot index beyond 18 fields, and every valid field requires reason zero.
- Reserved `0x020D..0x020F` reads zero; the complete `0x0200..0x023E` bank has no undocumented hole.
- Complete-bank read remains exactly 63 registers; reason packing covers 18 bytes/fields and no index exceeds field 17.
- Addresses 1..4 operate; fifth registration/configuration is rejected.
- Modbus CRC, malformed length, wrong address/function, and exceptions are rejected/counted.
- DMA/interrupt coalescing loses no buffered frame.
- RS-485 timeout does not block output, power, SHT31, or health deadlines.
- Every eFuse power cycle invalidates wired time and requires synchronization.
- Measurement with invalid framing/CRC/identity is rejected; missing node calendar time is not a rejection reason.
- Time readback within +/-1 second confirms; outside bound retries/fails.
- 24-hour, RTC-fault, and drift-over-two-second resynchronization trigger correctly across tick wrap.
- Generation change during segmented measurement read causes retry, not mixed record.
- Zero value remains valid; unsupported/invalid semantics match documents `02`/`03`.
- Output startup is inactive and invalid index/conflict is rejected.
- eFuse fault prevents false applied-power state.
- A silent external node does not make a progressing task unhealthy.
- History interval below 300 seconds is rejected and ACK cannot be confused with verified node-local persistence success.
- Reads of unallocated history-page ranges return the defined Modbus illegal-address behavior and create no Master history state.

## Decision Status

### Confirmed Decisions

- New Version 1 Modbus RTU protocol, Master controller only, four fixed server addresses.
- Wired nodes never initiate unsolicited frames.
- Version 1 does not assign calendar UTC to wired nodes; Gateway timestamps valid responses at reception.
- Wired measurement acceptance requires valid identity/framing/CRC/data and does not depend on node calendar time.
- Coherent weather block uses generation bracketing plus capability/present/valid masks.
- Sensor + RS-485 Task uses a staged nearest-deadline state machine.
- SHT31 uses periodic single-shot acquisition and independent CRC validation.
- Master SHT31 acquisition is every 1 second; Master-local history interval is independently configurable with minimum 300 seconds.
- Master history interval default is 300 seconds and accepts only integer 300..86,400 seconds; each deadline emits valid or explicit-invalid state.
- Each wired node stores its own local history in its own W25Q32 using an independently configurable minimum 300-second interval.
- No wired history transfer through Modbus is supported.
- Fixed RS-485 buffers and provisional task-owned RAM budget are 2,048 bytes.

### Open Decisions

- Exact wired node MCU/sensor complement and product/identity code.
- Exact RS-485 baud rate, parity confirmation, response timing, and frame-gap mechanism.
- Exact I2C/UART/DMA/timer/GPIO allocation.
- Remaining product field contracts listed in `02`, including final RK400-13 raw DT mapping and Rain maximum.
- Hardware signal polarities, eFuse settle/fault timing, and safe startup levels.

### Deferred Implementation Choices

- Driver state/function names.
- UART IDLE versus hardware-timer frame completion after measurement.
- DMA versus interrupt TX for short frames.
- Optional standard Device Identification objects.

## Back-Annotation Required

Back-annotate `01` with RS-485 buffers, DMA/notification mapping, nearest-deadline timing, health-progress definition, possible frame timer, and 2,048-byte RAM input. Coordinate `02`, `05`, and `06` with wired time/capability/status/register semantics.

## Resource-Feasibility Status

The bounded four-node design uses a provisional 2,048-byte task-owned RAM budget. UART is frozen at 115200 8E1; final timing and CubeMX feasibility require hardware validation of pinout, DMA/UART-IDLE framing, transceiver/eFuse timing, and the complete MCU resource inventory.

## Out of Scope

- Production source code
- Legacy RS-485 compatibility
- Final CubeMX pin/DMA/timer/NVIC allocation
- Node firmware implementation
- Public HTTP representation
- Persistent log/partition format
