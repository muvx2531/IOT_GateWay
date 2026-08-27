# Network, HTTP, and Security

## Purpose

Define the bounded local-LAN CycloneTCP/HTTP service, public current-state API, authenticated Engineering service, asynchronous operation model, cJSON memory policy, diagnostics, and resource dependencies.

## Confirmed Architecture Inputs

- Master MCU is the fitted STM32F407 100-pin device with 512 KiB internal Flash and 192 KiB SRAM including CCM RAM. Main Application owns `0x08010000..0x0807FFFF` (448 KiB).
- CycloneTCP 2.5.2 shall be generated and integrated through STM32CubeMX with FreeRTOS and LAN8742.
- Trusted local LAN only; no Internet, cloud, MQTT, VPN, relay, or public routing.
- Gateway is HTTP-server-only for external telemetry access: clients pull current JSON with GET. No MQTT client, MQTT task, broker configuration, QoS, or offline replay path exists.
- Public current weather is unauthenticated and read-only.
- At most one authenticated Engineering session exists.
- Cross-task commands are asynchronous; HTTP never waits for LoRa, RS-485, Flash, OTA, reset, or recovery completion.
- Network owns service, parsing, authentication, admission, and response behavior, not hardware, RTC, Runtime State, W25Q32, or OTA workflow.
- Four LoRa and four wired sources are supported.
- cJSON is imported as source and its exact version/commit shall be pinned at import.

## CycloneTCP 2.5.2 Integration Boundary

CycloneTCP 2.5.2 is a confirmed middleware dependency. Absence of generated files is not a product-policy blocker.

- Network / HTTP Task owns application HTTP policy, Runtime State snapshots, sessions, request validation, operation admission, cJSON use, and responses.
- Generated middleware contexts have fixed lifetime and own only stack, protocol, and Ethernet-driver mechanics.
- Ethernet ISR/DMA performs bounded driver signaling; descriptor and frame-buffer ownership follows the generated driver.
- No generated context becomes a sixth application task or a new application ownership domain.
- Generated dynamic allocation, if required, is a separately reviewed bounded middleware exception. Application RTOS objects and cJSON remain statically supplied.
- Exact generated task/context inventory, OS-port behavior, descriptors, packet buffers, sockets, HTTP workspaces, stacks, heap/pools, synchronization objects, macros, and Ethernet interrupt/DMA mapping remain pending inspection.

The generated package shall be back-annotated into documents `01`, `05`, and the later CubeMX Resource Baseline before final resource approval.

## IPv4 and Network Configuration

Version 1 supports both Static IPv4 and DHCP. Factory default is Static IPv4; DHCP is an optional authenticated Engineering setting. The bounded configuration record contains mode, static address, subnet, gateway, optional DNS, and hostname.

Invalid configuration is rejected. DHCP uses bounded retry/backoff and diagnostics. DHCP failure never silently switches to Static mode, and no automatic mode switch may create an address conflict. The selected persisted mode remains active until an authenticated validated change succeeds.

Link down keeps measurement, logging, local UART, and supervision operating. Network remains healthy while it performs bounded link observation and recovery progress. Link/IP changes close affected connections. Network service becomes ready only after valid configuration, Ethernet initialization, link/IP readiness, and required CycloneTCP contexts are operational.

## Connection Admission and HTTP Limits

| Limit | Version 1 design value |
|---|---:|
| Simultaneous HTTP clients | 4 total |
| Active Engineering sessions | 1 |
| URI | 128 bytes |
| Request line | 256 bytes |
| Aggregate headers | 1,024 bytes |
| Non-OTA body / JSON input | 2,048 bytes |
| OTA body | Streamed; bounded by selected slot |
| Maximum logical public JSON response | 16,384 bytes |
| Per-source serialized output chunk | 2,048 bytes |
| Maximum Engineering/diagnostic logical response | 8,192 bytes, staged |
| Asynchronous operation slots | 8 static slots |
| Engineering inactivity timeout | 60 minutes monotonic |
| Terminal operation retention | 10 minutes monotonic |

Four clients are admitted across public and Engineering traffic. Engineering authentication does not reserve an extra connection. A fifth connection is rejected or left to the generated bounded listen backlog; no application allocation is attempted.

Header, body, URI, nesting, and object-count limits are checked before or during bounded parsing. Slow clients have generated/configured receive, header-completion, body-progress, send-progress, keep-alive, and idle deadlines. Deadline expiry closes the connection and releases all Network-owned request state. Malformed or oversized requests receive a bounded 4xx response when practical and never dispatch owner commands.

## Public Service and Current JSON

`GET /` returns the bounded static monitoring page. `GET /api/current` returns:

```json
{
  "MasterNode": {},
  "SensorNodes": [],
  "WiredSensors": []
}
```

- `MasterNode` is the onboard SHT31 indoor reference.
- `SensorNodes` contains up to four confirmed LoRa nodes.
- `WiredSensors` contains up to four configured wired nodes.
- Unsupported fields are omitted; supported-invalid fields are `null`; numeric zero remains valid.
- JSON keys, units, ranges, normalization, and origins follow the authoritative registry in `02`. LoRa Runtime/Public masks include Gateway-derived RSSI after augmentation; slave packet masks do not. Wired RSSI is omitted unless explicitly supported by a reviewed product.
- Public JSON uses canonical units after driver conversion. Numeric `DT=0` means valid None; JSON `null` means unavailable/invalid and never means no precipitation.
- Master SHT31 uses Master RTC UTC.
- LoRa and wired entries preserve source RTC UTC and separately expose synchronization/availability state and Gateway monotonic age.
- Gateway acquisition/reception time never replaces source measurement UTC.
- Normal public output excludes Engineering counters, credentials, control state, and OTA internals.
- Snapshot admission failure returns service unavailable rather than partial uninitialized JSON.

The full response is not constructed as one cJSON tree. Network obtains the bounded Runtime State snapshot, emits the envelope, serializes one source at a time, and streams bounded chunks. This keeps arena demand independent of the total source count.

## Engineering Authentication and Session

- One Engineering account/role and one static active-session record.
- Basic Local-LAN credential security prefers PBKDF2-HMAC-SHA-256 with unique hardware-random salt at least 128 bits, stored algorithm/version/work factor, and derived verifier. Iterations are measured for approximately 20–50 ms without disturbing mandatory deadlines.
- PBKDF2 absence is not a blocker. Reviewed fallback is versioned salted SHA-256 over an unambiguous encoding containing domain separator, salt length, salt, password length, and password bytes. Algorithm/version identifies the selected scheme; plaintext, reversible storage, CRC, unsalted hash, constant salt, and silent substitution are prohibited.
- Login admission permits at most one expensive credential verification per monotonic second. Excess/repeated attempts receive bounded rejection/delay and increment failed/rate-limited/RNG-failed counters without blocking public service or acquisition.
- Successful login creates session and CSRF tokens with at least 128 bits entropy each using STM32F407VET6 hardware RNG.
- RNG failure fails closed and creates no session. RTC-only, tick-only, MAC-only, constant, or unseeded-PRNG fallback is prohibited.
- Tokens use bounded encoding, comparisons avoid obvious early-exit timing leakage where practical, and token bytes are cleared on logout, timeout, and reset.
- Session cookie is `HttpOnly` and `SameSite=Strict`; lack of HTTPS is an accepted trusted-LAN limitation.
- Authenticated Engineering requests refresh the 60-minute inactivity deadline; public requests do not.
- A second login while a valid session exists returns busy.
- Logout, timeout, or reset invalidates the session immediately.
- State-changing browser requests require both valid session and CSRF token.
- Logs never contain passwords, verifier material, cookies, or CSRF tokens.

## Asynchronous Operation Model

Eight static operation slots contain operation ID, session generation, owner, type, admission/terminal state, reason, creation/update/expiry ticks, and bounded result summary.

Network owner results use the separate eight-record Network path. Physical-UART operations reserve the separate four-slot Supervisor-owned Local Operation Table and never route through Network; notifications only wake scanning and are not terminal-result storage.

- Network-local reads may complete synchronously.
- Cross-owner work returns accepted, pending, busy, or rejected immediately.
- The actual owner executes the command and reports progress/terminal result.
- Network presents status but never becomes execution owner.
- Slot exhaustion returns busy.
- Terminal entries expire after 10 minutes; querying refreshes no Engineering session unless the request is authenticated.
- Reset clears volatile operations. Persistent OTA installation result is reconstructed from Storage/boot records.
- Expired or unknown operation IDs return a bounded not-found/expired result.

Protected route groups cover login/logout, Engineering page, node diagnostics, configuration including node-local history intervals, LoRa/wired commands, isolated outputs, protected sensor power, RTC correction, Master-local SHT31 log export, OTA upload/start/status, restart, and recovery entry. Exact route suffixes and field names may be finalized without changing ownership.

## RTC and Synchronization API

- Public current response exposes valid source timestamp, synchronization/availability state, and Gateway monotonic age.
- Engineering status exposes Master RTC validity, correction/discontinuity status, LoRa/wired time state, last synchronization, drift, fault/loss reason, and measurement-permitted state.
- Authenticated RTC set/correction requests are range-validated and dispatched asynchronously to the Supervisor/time owner.
- Network never writes RTC or persistent time metadata directly.
- Forward/backward correction never alters monotonic deadlines.

## Storage Export and OTA APIs

- Historical export is limited to Master-local SHT31 history, is authenticated, requested through Storage, and transferred in bounded CSV/text chunks.
- Export yields to Master-local logging and reports explicit gaps if requested records are overwritten.
- No HTTP, JSON, CSV, or HTML endpoint retrieves, proxies, caches, or exports LoRa or wired-node historical records.
- Engineering may asynchronously query/change each node's local history interval; ACK is admission and terminal success reflects node-local verified persistence.
- No Web API may change the fixed 10-second LoRa reporting cadence or fixed 10-second RS-485 normal polling cycle.
- Master and node-local history intervals accept integer seconds 300..86,400, default 300.
- OTA upload is authenticated and streamed through bounded Network buffers into a Storage-owned slot; Network never buffers a complete image.
- Upload uses two static 256-byte buffers. Network fills a free buffer, then enqueues only index, valid length, offset, and operation ID; successful enqueue transfers ownership to Storage until verified write and release. Two-entry free/ready queues provide bounded backpressure. Disconnect, malformed/duplicate offset, deadline expiry, cancellation, or reset returns every owned buffer exactly once; no raw unbounded pointer crosses a queue.
- Export uses two static 512-byte buffers. Storage validates records and emits complete CSV lines, then transfers index/length/sequence-gap/status/operation ID through a two-entry ready queue. Network owns a buffer only during send and releases it through a two-entry release queue. Slow-client or disconnect cancellation returns buffers and cannot block logging indefinitely.
- Manifest target and declared size are checked before admission; the selected slot remains authoritative for the final bound.
- Upload acceptance does not claim image validity or installation success.
- Install/start requests create asynchronous operations and return an accepted/restarting acknowledgment only after the boot request is durably verified.

## cJSON Fixed-Arena Design

- Only Network / HTTP Task may call cJSON.
- cJSON objects are request-local and never enter Runtime State, queues, middleware contexts, or owner commands.
- Hooks are initialized once during controlled startup and never changed at runtime.
- Custom hooks allocate only from one Network-owned 4,096-byte monotonic arena; general `malloc()` and `free()` are prohibited.
- One cJSON parse/build operation is active at a time and is serialized by the Network task.
- The arena resets only after every object/reference from the operation is dead; no JSON pointer survives reset.
- Input is limited to 2,048 bytes before parse. Nesting depth is limited to 8 and total cJSON nodes to 32 for Engineering requests.
- Responses use `cJSON_PrintPreallocated()` or equivalent bounded output into a 2,048-byte buffer.
- Public and large Engineering responses are staged per source/section. The 16,384-byte and 8,192-byte bounds are logical transmission limits, not contiguous RAM buffers.
- Arena or output exhaustion aborts serialization, increments diagnostics, and returns a bounded error when possible.
- No Runtime State mutex is held during parse, tree construction, printing, or TCP send.
- cJSON never waits for LoRa, RS-485, Flash, OTA, reset, or recovery.

### Preliminary JSON Sizing

A worst-case source object contains identity/time/synchronization metadata plus up to 18 weather values. Budgeting 32 nodes at 64 bytes each gives 2,048 bytes of cJSON nodes; 1,024 bytes covers copied keys/value strings and allocator alignment; 1,024 bytes remains for overhead and growth. Therefore the per-operation arena is 4,096 bytes.

The exact pinned cJSON build must measure `sizeof(cJSON)` and allocator alignment. A permitted worst-case 32-node request must fit; 33 nodes are rejected before unsafe arena use. If 32 does not fit, reduce the node limit rather than silently increasing the arena.

A 2,048-byte output buffer accommodates one worst-case source object using bounded field names, ISO-8601 timestamp, worst-case numeric text, commas, and null values. Nine sources are serialized sequentially. The complete envelope is capped at 16,384 transmitted bytes. Configuration and diagnostic arrays are similarly emitted in bounded sections.

## Diagnostics and Health Progress

Track link/IP transitions, connection peak/rejections, malformed/oversized/time-out requests, slow-client closures, login/session/CSRF failures, operation occupancy/expiry/rejections, snapshot failures, cJSON arena/output exhaustion, generated middleware pool/heap failures, Ethernet errors, and task progress.

Network health does not require cable, IP lease, or connected client. It requires bounded processing of available middleware events, link-state progress, release of expired clients, and no unbounded request or response stall.

## Resource Requirements and CubeMX Impact

| Application-owned static resource | Bytes | Status |
|---|---:|---|
| Runtime State full snapshot | 2,816 | Confirmed provisional from `02` |
| cJSON arena | 4,096 | Confirmed preliminary |
| JSON input buffer | 2,048 | Confirmed preliminary |
| JSON staged output buffer | 2,048 | Confirmed preliminary |
| Eight operation slots | 1,024 | Confirmed provisional |
| Session/auth/CSRF workspace | 512 | Confirmed provisional |
| HTTP parser/route/error scratch | 1,024 | Confirmed provisional |
| **Network application workspace total** | **13,568** | Excludes task stack and CycloneTCP |

Shared pools are counted separately in `01`: upload 512 bytes and export 1,024 bytes. They are not included in the 13,568-byte Network workspace or 2,304-byte Storage core.

Generated CycloneTCP 2.5.2 dependencies still requiring measurement are task/context inventory, OS-port behavior, descriptors, packet buffers, socket objects, HTTP workspace, stacks, heap/pools, synchronization objects, configuration macros, and Ethernet IRQ/DMA mapping.

STM32 hardware RNG and its interrupt/polling/resource configuration are required inputs to the future CubeMX Resource Baseline. RNG initialization and health failures are diagnostic.

## Verification and Failure Injection

- Four concurrent clients remain bounded; excess admission cannot consume unbounded objects.
- Slow, malformed, and oversized requests release resources.
- Public JSON matches 4+4 Runtime State semantics and remains within 16,384 transmitted bytes.
- Arena exhaustion, output exhaustion, oversized input, excessive nesting, and excessive node count fail safely and increment counters.
- Target-build tests prove worst-case 32-node request fits and 33-node request is rejected.
- Upload/export ownership tests prevent double ownership/leaks; HTTP disconnect returns all buffers and export slow-client deadlines preserve Master logging.
- Instrumented cJSON hooks never call general `malloc()`/`free()`.
- Poison/reference tests prove no cJSON object or pointer survives arena reset.
- Concurrent clients cannot cause concurrent arena use; requests are serialized at the cJSON boundary.
- Runtime State locks are not held during cJSON parse/build/serialization/send.
- Second Engineering session is rejected; timeout/logout/reset invalidates the session.
- RNG failure prevents login/session creation; session and CSRF token entropy and encoded lengths meet the 128-bit policy.
- PBKDF2 and versioned salted-SHA-256 paths are tested; PBKDF2 absence does not block product readiness, the selected path is measured against the approximately 20–50 ms target without missing mandatory deadlines, salts are unique and at least 128 bits, login rate limiting bounds expensive verification frequency, and constant-time verifier comparison is exercised where implemented. RNG failure fails credential and session creation closed; plaintext, reversible, CRC, unsalted, malformed, or unknown-algorithm records never authenticate. HTTP credentials remain observable in transit without TLS, an accepted trusted-LAN limitation.
- HTTP owner commands are asynchronous and never wait for physical completion.
- Link loss/flap does not stop acquisition or storage.
- Storage logging and OTA remain bounded under concurrent public traffic.
- Remote-history URL attempts return bounded not-found/unsupported behavior and create no LoRa, RS-485, Storage, or operation-table work.
- Node history-interval changes remain asynchronous through the normal owner command and terminal-result path.
- History interval endpoints accept only integer 300..86,400 seconds; current-cadence modification attempts are rejected as unsupported.
- Generated CycloneTCP resource inventory is compared against documents `01`, `05`, and the eventual CubeMX baseline.

## Decision Status

### Confirmed Decisions

- CycloneTCP 2.5.2 through STM32CubeMX/FreeRTOS, with generated resource details pending inspection.
- Static IPv4 and DHCP are supported; factory default is Static and DHCP is an optional Engineering setting with no silent fallback mode switch.
- Historical export is Master-local SHT31 only; remote-node history is configured but never retrieved through the Master.
- Public read-only service, one Engineering session, four total clients, bounded request/response limits, eight asynchronous operation slots, and slow-client deadlines.
- cJSON is Network-only, statically arena-backed, serialized, staged, and prohibited from general allocation.
- Network application workspaces total 13,568 bytes excluding stack and CycloneTCP.

### Open Decisions

- Generated CycloneTCP 2.5.2 task/object/buffer/stack/heap/configuration inventory. Partially back-annotated 2026-08-26 after a live-GDB-diagnosed stack overflow on the per-connection `"HTTP Connection"` task during OTA upload testing: `HTTP_SERVER_STACK_SIZE` is `2,048` words (was the vendor default `650`) and `configTOTAL_HEAP_SIZE` is `81,920` bytes (was `32,767`) - see `docs/phase2/01-freertos-runtime-design.md`'s resource-budget section and `docs/validation/2026-08-26-ota-upload-stack-fix.md` for the full account. Still open: the remaining CycloneTCP task/object/buffer inventory beyond these two values.
- Measured PBKDF2 iteration count when available and measured fallback performance.
- Final route/payload spelling and compiled Network task stack measurement.

### Deferred Implementation Choices

- Static-page styling, exact operation-ID bit split, and exact cJSON version/commit until source import.

## Back-Annotation Required

After STM32CubeMX generation, update `01` and `05` with the actual CycloneTCP 2.5.2 task inventory, priorities, stacks, heap/pools, objects, IRQ/buffer path, and health implications. Final values later feed the CubeMX Resource Baseline.

## Out of Scope

Cloud, Internet exposure, MQTT, VPN, multiple users/roles, TLS requirement, historical graph UI, source code, and current CubeMX allocation.
