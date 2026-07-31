# Data and Interface Model

## Public Data Flow

- Slave-node measurement records are received and processed by the LoRa Task
- Master indoor ambient measurements are produced by the onboard SHT31 sensor
- Wired sensor measurements are acquired through the RS-485 sensor-ingress interface
- Acquired or received measurement records are validated before acceptance into current state or historical logging
- Only validated measurement records may update the authoritative runtime state or enter historical logging
- HTTP and diagnostics obtain coherent snapshots from the authoritative runtime state
- Historical events are queued for persistent flash logging

## Current State vs Historical Event

Current state means the latest accepted measurement and operational state for each node and field.

Historical event means each accepted measurement record that must be preserved in order for logging.

The logger must consume accepted historical events and must not reconstruct history later by reading the latest runtime state.

The authoritative runtime state is the single logical source of truth for latest values.

Different state domains have different designated writers, but readers such as HTTP and diagnostics should obtain coherent snapshots rather than reading partially updated fields directly.

## Runtime State Contains

- node registry
- latest measurements
- field validity
- last slave reception time
- online/offline state
- cached transmission interval
- interval confirmation state
- communication counters
- master RTC-derived time context
- PE1 status indication state
- isolated external output execution/state
- protected RS-485 sensor power-domain execution/state

The authoritative runtime state may also include application-visible time context derived from the battery-backed RTC.

The runtime state does not include consumer-local HTTP/service snapshots.

## Public JSON Model

- One MasterNode object
- One SensorNodes array
- Heterogeneous node field sets
- Optional sensor values omitted when unsupported
- Installed-but-invalid values represented as null
- Public read-only clients may access the JSON service concurrently without authentication
- Engineering access is a separate single-session authenticated service path

The exact array/property names may be refined later in the Phase 1 interface design.

Preserve existing field names where practical because they are already used by the current system.

Existing field names include:

- DateTime
- MasterN
- NodeN
- Bat
- RSSI
- Temp
- Hum
- Prs
- ALS
- PM05
- PM10
- PM25
- PM40
- PM100
- WS
- WD
- DT
- Rain
- accR
- CldAmbTemp
- CldObjTemp

JSON semantics:

- `MasterNode` represents the local master-gateway measurement point
- Each slave-node object is identified by `NodeN`
- Slave nodes may expose different sensor-field sets
- If a node does not support or does not have a sensor installed, that sensor field is omitted
- If a sensor is installed/supported but its current value is invalid or unavailable, the field is present with value `null`
- Numeric zero is a valid measurement and must not be used to represent invalid or unsupported data
- `DateTime` represents the timestamp associated with that measurement state

## Master vs Slave Measurement Role

- The master gateway measures indoor ambient conditions locally using the onboard SHT31
- Slave nodes provide distributed remote weather measurements for monitoring and comparison
- The master measurement is a separate local reference point for the observatory environment, not a slave-node substitute
- Master measurements must not be treated as a substitute for unavailable slave-node measurements

## Timekeeping and Control Interfaces

- The RTC uses the CR2016-backed backup domain and 32.768 kHz LSE for retained timekeeping
- The PE1 LED is a local status indicator and may represent boot, runtime, warning, or fault states
- PLC outputs are controlled through the isolated external I/O domain and are not part of the weather JSON model
- Sensor power control via the eFuse is a runtime control responsibility and should be exposed through engineering or maintenance functions only if required
- The protected/eFuse sensor power domain applies only to wired sensors connected through the RS-485 interface
- The gateway may control or monitor the protected power domain for those wired RS-485 sensors as a runtime control responsibility
- Such RS-485 sensor power control may be exposed through authenticated engineering or maintenance functions if required
- LoRa slave nodes are independently powered, typically from their own solar/battery systems, and are not powered or power-controlled through the gateway eFuse
- RS-485 is strictly a wired sensor-ingress interface and is not a maintenance or debug interface
- The dedicated debug UART is reserved for maintenance, recovery, and debug service access

## Persistent Storage Responsibilities

- W25Q32 stores historical logs, persistent configuration, engineering access data / credentials, and OTA staging content
- Bootloader-owned installation result records are read-only from the application perspective

Conceptually:

- Application-owned OTA/install requests may be written by the application for consumption by the bootloader
- Bootloader-owned installation result records are written by the bootloader and are read-only from the application perspective

Credential storage policy:

- Plaintext engineering password storage should be avoided
- The final credential representation and authentication method are defined in the Phase 1 authentication/interface design
- Storing credentials on W25Q32 does not make them secure against physical extraction

RTC time-source policy:

- Version 1 uses the battery-backed RTC as the local retained time source
- Automatic external or network time synchronization is not required
- RTC time may be set or corrected through authorized engineering or maintenance interfaces
