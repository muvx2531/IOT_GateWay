# Approved Implementation Decisions

## Purpose and precedence

This document records the implementation decisions approved during the Main Application audit. These decisions are frozen inputs to implementation. When an older Phase 1 or Phase 2 statement conflicts with this document, this document governs until the older section is back-annotated. A conflict with the fitted hardware, the frozen bootloader boundary, or an implemented bootloader/Qt contract must be reported before changing those projects.

## Frozen memory and boot boundary

- The factory-fitted MCU is STM32F407VET6 with 512 KiB internal Flash. Main project target metadata shall use `STM32F407VETx`; legacy generated filenames may retain `VGTX` until a controlled CubeMX regeneration.
- Bootloader owns `0x08000000..0x0800FFFF` (64 KiB, sectors 0..3).
- Main Application owns `0x08010000..0x0807FFFF` (448 KiB, sectors 4..7).
- The application vector table is at `0x08010000`; VTOR offset is `0x00010000`.
- No bootloader erase/program operation may target an address below `0x08010000` for application installation.
- W25Q32 provides independent Master firmware Slot A and Slot B. Uploading a slot does not select it for installation.
- Persistent install intent in the slot-manifest contract identifies the user-selected Slot A or Slot B to install. The Qt UI must expose that selection. Intent update requires version/generation and CRC rules that cannot leave both manifests ambiguously selected after power loss. This is a required contract addition and must be reconciled with the frozen bootloader/Qt implementation before either project is changed.
- A successful verified internal-Flash installation is accepted immediately. Version 1 has no application-side post-install confirmation handshake, trial boot, health promotion, or automatic runtime-health rollback.
- After interrupted internal-Flash programming, the bootloader may retry from any retained valid selected/eligible slot.
- If an installed application is unusable, the user enters serial recovery and reinstalls either retained valid slot. There is no automatic runtime-health decision. If no valid retained image exists, serial recovery remains active for a new upload.

## Main Application runtime

- Exactly five application-owned tasks are created statically during controlled startup.
- Each application task has its own source/header implementation files. Task creation and task bodies do not live in `main.c`, and unrelated task bodies are not combined into one application source file.
- FreeRTOS tick frequency is 1000 Hz. Periodic application work uses absolute scheduling with `vTaskDelayUntil()` or an equivalent wrap-safe absolute deadline.
- Application tasks have fixed lifetime and are not deleted/recreated as a recovery mechanism.
- System Supervisor alone services the external STWD100 watchdog. Every mandatory application task reports meaningful progress; stale mandatory progress inhibits watchdog service and causes system-level reset.
- STM32 IWDG and WWDG remain disabled in Version 1.

## LoRa Version 1 profile and provisioning

- The deployment profile is a private LoRa network in Thailand using the 920..925 MHz band.
- Factory RF profile: 923.2 MHz, bandwidth 125 kHz, SF7, coding rate 4/5, preamble 8, explicit header, payload CRC enabled, normal IQ, private sync word, and 14 dBm conducted TX power.
- Frequency, bandwidth, spreading factor, coding rate, preamble, TX power, and sync word are persistent configurable values with validation and factory defaults.
- Firmware enforces the Thailand frequency range and a configured conducted-power ceiling that keeps system EIRP at or below 50 mW for the approved antenna/cable configuration.
- RF configuration is normally performed once during assembly/commissioning. Gateway sends a new profile to one selected node; the node validates and persists it, acknowledges using the old profile, then applies the new profile immediately. The user subsequently changes the Gateway profile.
- Gateway and Sensor Nodes provide a physical USER-button factory reset. Factory reset restores the common RF profile and clears pairing/configuration while preserving firmware, hardware UID, and sensor calibration. Exact button pin/polarity must be verified from the schematic and `.ioc` before implementation.
- Each node has an immutable STM32 hardware UID and a Gateway-assigned logical Node ID 1..4. An unknown UID is admitted only while the physical USER-button pairing workflow is active. After admission, registration/capability exchange may proceed automatically but may not create another pairing or rewrite the configured logical ID.
- Version 1 intentionally provides no LoRa encryption, cryptographic authentication, or key provisioning. Network ID, Node ID, sequence, private sync word, and CRC provide routing, duplicate/error diagnostics, and accidental-corruption detection only.

## Measurement validity

- Reports continue at the fixed 10-second cadence even when individual sensors fail.
- Per-field states are `VALID`, `STALE`, `ERROR`, and `NOT_PRESENT`; numeric zero is never used as a missing/error sentinel.
- Nodes retain last-known-good values. A failed current acquisition may publish the prior value only with `STALE` state.
- Gateway does not fabricate or correct source measurements. Sensor Nodes do not require calendar RTC synchronization in Version 1; they send sample sequence and uptime. Gateway reception UTC from its own RTC is the authoritative record timestamp and remains distinct from source uptime/sequence.
- Sensor failure does not reset the whole node; bounded retry, consecutive-failure diagnostics, and automatic recovery to `VALID` are required.

## Time

- STM32 RTC is the sole Gateway calendar-time source. Version 1 has no NTP or SNTP client.
- Gateway RTC can be set from the local Web UI. The browser may supply its current time only as an explicit user-initiated RTC-setting operation.
- Internal records and APIs use UTC; local-time presentation belongs to the browser UI.
- Invalid RTC state is explicit and never replaced with fabricated calendar time. Factory reset does not intentionally clear a valid RTC.

## Storage and history

- The exact W25Q32 partition map in `06-storage-logging-time.md` remains frozen. Storage + OTA Runtime is the sole W25Q32 owner during application runtime.
- Master-local SHT31 history remains a 64-byte-record overwrite-oldest circular log in `0x280000..0x3EFFFF`, with configurable interval 300..86,400 seconds and default 300 seconds.
- Current data is read as JSON from Runtime State. Master-local historical data is requested from the Web UI through the existing bounded HTTP CSV/text export path.
- LoRa and wired nodes retain their own history locally. Version 1 does not add remote-history retrieval through the Master.

## Network and external data access

- Gateway is an HTTP server on the trusted local LAN. Clients pull current JSON with HTTP GET; Gateway does not push telemetry.
- Version 1 has no MQTT client, MQTT task, broker configuration, topic model, QoS handling, or MQTT offline/replay queue.
- Existing Phase 2 Static-default/optional-DHCP policy remains unchanged unless separately reviewed.
- Public current-state reads and authenticated Engineering operations retain the bounded CycloneTCP/HTTP design in `05-network-http-security.md`.

## RS-485

- Modbus RTU uses USART2 at 115200 baud, 8 data bits, even parity, and 1 stop bit (`115200 8E1`).
- RX uses the reviewed DMA/UART-IDLE framing path; Modbus silent-interval validation still applies.
- Initial response timeout is 100 ms. An unavailable node is probed every 60 seconds.

## Items determined by implementation evidence

The following are not new architecture-choice discussions. They are verified and back-annotated from generated source, build output, linker map, datasheets, schematic, and hardware measurement:

- CycloneTCP/FreeRTOS `os_port` integration and middleware-owned contexts/resources.
- Application link origin, vector placement, VTOR, final Flash fit, SRAM/CCM/DMA placement, task high-water marks, and heap/pool requirements.
- Shared SPI2 timing, Ethernet IRQ/PHY address, SHT31 bus timing, RS-485 timing margins, W25Q32 JEDEC capacity, RTC backup hardware, USER-button wiring, and STWD100 service waveform/deadline.
