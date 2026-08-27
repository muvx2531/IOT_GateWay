# IOT_GateWay

Master Weather Gateway for the STM32F407-based distributed weather station.

## Phase 1 Documentation

Phase 1 covers the system architecture baseline for the gateway:

- system scope and boundaries
- runtime architecture and task ownership
- data ownership and storage model
- public monitoring and engineering access
- LoRa, RS-485, Ethernet, logging, OTA, and recovery concepts
- implementation roadmap

### Documents

- `docs/phase1/00-phase1-overview.md`
- `docs/phase1/01-system-architecture.md`
- `docs/phase1/02-runtime-skeleton.md`
- `docs/phase1/03-data-interfaces.md`
- `docs/phase1/04-roadmap.md`
- `docs/phase1/05-storage-policy.md`

## Current Status

- Phase 1 architecture: approved baseline
- Main APP link address: `0x08010000` (448 KiB); permanent bootloader owns the first 64 KiB
- Ethernet: CycloneTCP 2.5.2 + STM32F4 MAC + LAN8742, static IPv4 `192.168.0.239`
- HTTP: four bounded clients, embedded responsive console, and read-only status APIs
- W25Q32: shared bootloader-compatible driver and compile-time checked Master Slot A/B bounds
- OTA writes: implemented via `POST /api/ota/upload` (authenticated Engineering session +
  CSRF required); streams the body into the selected slot in 256-byte chunks with
  read-back verify, independently recomputes the whole-image CRC-32/ISO-HDLC, and only
  then commits a VALID manifest -- matches the manifest format the bootloader itself
  reads. Still runs inline on the single `defaultTask` rather than the documented
  separate Storage + OTA task with two-buffer handover; a long upload blocks one of the
  four HTTP connection slots for its duration but does not block the other three.
  **Confirmed working end-to-end with a real ~300 KiB image, both slots** -- see
  `docs/validation/2026-08-26-ota-upload-stack-fix.md`. Getting there required fixing a
  full-slot-erase watchdog starvation bug and, more importantly, CycloneTCP's
  per-connection `"HTTP Connection"` task stack (`HTTP_SERVER_STACK_SIZE` in the
  vendored `http_server.h`) being far too small for the upload call chain; the FreeRTOS
  heap was enlarged accordingly and `vApplicationStackOverflowHook`/
  `vApplicationMallocFailedHook` were added so a recurrence is reported instead of the
  affected task silently dying.
- OTA install: `POST /api/ota/install` writes a persistent Boot Request record
  (`INSTALL_SLOT_A`/`INSTALL_SLOT_B`) at W25Q32 `0x000000/0x001000` and resets: the
  bootloader consumes that request on the next boot, reuses its existing
  `BootInstall_FromSlot()` path to erase/program/verify internal Flash sectors 4..7,
  and jumps to the Main APP immediately on success instead of waiting out the recovery
  window. See `Bootloader_IOT_Gateway/Core/Src/boot_workflow.c` for the record codec.
- Engineering auth: minimal login at `POST /api/auth/login` (one static session,
  salted-SHA-256 password verifier, HW-RNG session/CSRF tokens, `HttpOnly`+
  `SameSite=Strict` cookie, 60-minute inactivity timeout, 1/second login rate limit).
  The password verifier is a compile-time placeholder in `auth_service.c` -- it must
  move to the persistent Engineering Credential record (W25Q32 `0x020000`, PBKDF2)
  before production, per `docs/phase2/05-network-http-security.md`.

## Bootloader contract

- Normal boot waits 30 seconds for a serial recovery session, then checks only the
  Main APP vector table before jumping (extended from 2 seconds in Bootloader 1.2.1;
  see `docs/validation/2026-08-23-full-system-bootloader-test.md`).
- A pending Boot Request (`INSTALL_SLOT_A/B`, written by the Main APP above) is
  consumed before that normal decision and can trigger an install-then-jump instead.
- Direct ST-Link programming of the APP at `0x08010000` requires no W25Q32
  descriptor or CRC metadata.
- Manifest, image size, and CRC remain mandatory while receiving an OTA image,
  validating a W25Q32 slot, and installing that slot into MCU Flash. They are not
  a runtime permission to execute an already programmed APP.

Latest hardware evidence: [Full-system Bootloader validation](docs/validation/2026-08-23-full-system-bootloader-test.md),
[OTA upload/install stack-overflow fix](docs/validation/2026-08-26-ota-upload-stack-fix.md).

## Embedded Web Console

The editable web source lives at:

`F:\ARM_work\F407_IOT_Gateway\ResourceCompiler\web\www`

Compile it with the supplied ResourceCompiler and then copy the generated file into the application:

```text
ResourceCompiler\bin\rc.exe ResourceCompiler\web ResourceCompiler\web\res.c 196608
ResourceCompiler\web\res.c -> IOT_GateWay\Core\Src\res.c
```

Read-only endpoints: `GET /api/current`, `GET /api/system`, `GET /api/ota/status`,
`GET /api/auth/status`.

Engineering endpoints (session + CSRF required except login itself):
`POST /api/auth/login` (raw password as body), `POST /api/auth/logout`,
`POST /api/ota/upload?slot=0|1&size=N&crc=0xNNNNNNNN&csrf=...` (raw `.bin` body),
`POST /api/ota/install?slot=0|1&csrf=...` (writes the boot request and resets).
Any other `/api/ota/*` route returns 404.

## PE1 Status LED

The Main APP patterns are deliberately different from the permanent
bootloader's continuous 500-ms toggle:

| State | PE1 pattern |
|---|---|
| Startup | Three 100-ms pulses every 1.5 seconds |
| Waiting for Ethernet link | One 120-ms pulse every 2 seconds |
| Running, Ethernet ready | Two 90-ms pulses every 2 seconds |
| OTA active | Continuous 100-ms on / 100-ms off |
| Degraded storage | Two long 300-ms pulses every 3 seconds |
| Fatal fault | Continuous 60-ms on / 60-ms off; watchdog service stops |
