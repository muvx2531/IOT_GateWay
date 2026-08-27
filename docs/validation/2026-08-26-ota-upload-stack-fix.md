# OTA Upload/Install Stack-Overflow Fix — 2026-08-26

## Tested hardware and images

- MCU: STM32F407, device ID `0x413`, 512-KiB internal Flash
- Probe: STLINK-V3SET, serial `003B00483234510733353533`
- Bootloader: `Bootloader_IOT_Gateway` at `0x08000000` (unchanged this session)
- Main APP BIN (post-fix): 303,056 bytes, CRC-32/ISO-HDLC `0x82BC6673`, SHA-256
  `77CFF19C7A03250B177C27919BBE91B0B04E29D9FA8E2D705E6E599B42F6BFA4`
- Static address: `192.168.0.239/24`, Engineering password `GatewayEngineer2026!`

## Defects found and corrected during hardware validation

Testing OTA upload with a real `.bin` (not just small synthetic payloads) reliably
crashed or hung the board. Three distinct issues were found and fixed, the last
one confirmed by breaking on FreeRTOS fault hooks with a live GDB session rather
than inferring from HTTP-level symptoms:

**1. Full-slot erase starved the external watchdog.**
`OtaWorkflow_BeginUpload()` erased the entire 960-KiB slot (240 sectors) before
accepting any upload data. Because this app runs on a single FreeRTOS task, that
long synchronous erase prevented the `Clr_WDT`/PA6 toggle from running long enough
to trip the external watchdog mid-upload. Fixed by scoping the erase to only the
manifest sector plus the sectors the declared image size actually needs
(`Core/Src/ota_workflow.c`), and by adding `Clr_WDT` toggles inside the erase
loop, the CRC read-back loop in `OtaWorkflow_FinishUpload`, and the upload chunk
loop in `Core/Src/http_service.c`'s `HandleOtaUpload`.

**2. `defaultTask` stack was undersized.**
`osThreadDef(defaultTask, StartDefaultTask, osPriorityNormal, 0, 512)` gave this
task only 512 words (2 KiB). Raised to 2048 words (`Core/Src/main.c`). This task
was not the one actually overflowing (see below) but was genuinely too small
regardless and is a reasonable safety margin.

**3. Root cause: CycloneTCP's per-connection `"HTTP Connection"` task stack.**
Confirmed directly via a live GDB session breaking on `HardFault_Handler`, then
on a purpose-built `vApplicationStackOverflowHook` — the fault's backtrace named
the overflowing task `"HTTP Connection"`, not `defaultTask`, landing inside
FreeRTOS's `PendSV_Handler` with GDB explicitly reporting a corrupt stack. This
task's stack size comes from `HTTP_SERVER_STACK_SIZE` in the vendored
`Middlewares/.../cyclone_tcp/http/http_server.h` (default 650 words, ~2.5 KiB) —
`IOT_GateWay` has no project-level `net_config.h` override, so the vendor
default was actually in effect. The OTA upload path's call depth
(`HandleOtaUpload` -> `OtaWorkflow_WriteChunk`/`FinishUpload` -> `W25Q32_Program`/
`Read` -> HAL SPI) plus several 256-byte local buffers exceeded that budget,
while ordinary GET requests never approached it — explaining why only uploads
crashed. Raised to 2048 words directly in that vendor header (documented inline
at the change).

Since `HTTP_SERVER_STACK_SIZE` applies to the listener task *and* each of up to
`APP_HTTP_CONNECTIONS = 4` connection tasks, all allocated from the same FreeRTOS
heap, `configTOTAL_HEAP_SIZE` (`Core/Inc/FreeRTOSConfig.h`) was raised from
32,767 to 81,920 bytes to cover the worst case (~5 x 8 KiB of stacks alone).
Final link: `.data` 96 B + `.bss` 122,064 B = 122,160 B of 131,072 B SRAM
(~8.9 KiB free); confirmed by a successful link and by extended runtime testing
with no further crashes.

`vApplicationStackOverflowHook` and `vApplicationMallocFailedHook` were added
(`configCHECK_FOR_STACK_OVERFLOW = 2`, `configUSE_MALLOC_FAILED_HOOK = 1` in
`FreeRTOSConfig.h`) so a recurrence of either failure class is visible instead
of the affected task silently disappearing, as originally happened. The first
implementation printed over UART6 via the existing `HwTest_Print()` (blocking
`HAL_UART_Transmit`) before looping forever - this was corrected after review
against `docs/phase2/01-freertos-runtime-design.md`'s explicit requirement that
"FreeRTOS assertions and stack-overflow hooks enter the bounded fatal path
without ordinary serial logging or blocking operations." The final
implementation drives PE1 directly with the documented "Fatal fault" LED
pattern (continuous 60 ms on/off, see the README's PE1 Status LED table) using
only GPIO writes and a busy-wait counter - no library calls that assume a
healthy stack/heap - and deliberately does not service `Clr_WDT`, so the
external watchdog provides the actual bounded reset. Re-verified after this
correction: login and a full upload/install cycle both still passed cleanly.

## OTA results after the fix

- `POST /api/auth/login` with the real password: `200 OK`
- `POST /api/ota/upload?slot=0` with the 303,056-byte BIN above: `200 OK` in
  6.79 s, `{"result":"ok","slot":"A","size":303056,"crc":"0x82BC6673"}`
- `GET /api/ota/slots`: Slot A `VALID`, version `2.0.0`, size/CRC matched exactly
- `POST /api/ota/install?slot=0`: `202 Accepted`, board reset, bootloader
  reprogrammed internal Flash from Slot A and jumped to the new APP; confirmed
  by `uptimeMs` resetting and `GET /api/system` returning `200 OK` immediately
  after
- Repeated the full upload+install cycle into Slot B with the identical BIN:
  `200 OK` in 6.69 s, install accepted, reboot confirmed, `200 OK` after

## Result

The OTA upload and install path, previously unable to complete a real (not
synthetic-small) upload without crashing or hanging the board, now completes
reliably for both Master slots with real hardware confirmation of the full
upload -> independent CRC verify -> commit VALID -> boot request -> bootloader
install -> jump cycle.
