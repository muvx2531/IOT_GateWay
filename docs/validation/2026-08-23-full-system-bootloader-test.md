# Full-System Bootloader Validation — 2026-08-23

## Tested hardware and images

- MCU: STM32F407, device ID `0x413`, 512-KiB internal Flash
- Probe: STLINK-V3SET, serial `003B00483234510733353533`
- Target voltage during testing: 3.26–3.27 V
- UART: USART6 on COM4, 115200 8-N-1
- PHY/storage power: PD15 asserted high by Main APP
- Bootloader 1.1.1 BIN: 38,612 bytes, SHA-256
  `6E79C809356C7FFDB3F6B02F7B24BBB7EBD8BC2DDCCE773D361FC9625003C3B1`
- Main APP BIN: 132,800 bytes, CRC-32/ISO-HDLC `0x483912A7`, SHA-256
  `F5E5CD571D18836B26B2F9F275E536F2BC36734C1C701F8CEC3B72DF6D41EFEA`

## Boot contract results

- Bootloader programmed and verified at `0x08000000`.
- Main APP programmed and verified at `0x08010000`.
- Boot banner reported Bootloader `1.1.1`, W25Q32 `EF4016`, and APP
  `RUNNABLE (vectors present)`.
- With no serial `HELLO`, Main APP started at approximately 2.2 seconds.
- Boot decision used only MSP/reset-vector checks. No installed descriptor or
  internal-image CRC was required to start the directly programmed APP.
- A repeated reset restored first ping at approximately 4.26 seconds.

## Defect found and corrected during hardware validation

The first vector-only build set `VTOR=0x08010000` and branched successfully, but
left `PRIMASK=1`. The generated Main APP consequently stopped in `HAL_Delay()`
because SysTick interrupts could not run. Hardware evidence was:

- PC in `HAL_Delay()` at `0x08012810`
- `VTOR=0x08010000`
- `PRIMASK=1`, `IPSR=0`, and no Cortex fault flags

Bootloader 1.1.1 now clears pending NVIC state, sets VTOR/MSP, restores
reset-like `PRIMASK=0`, and then branches. The retest showed normal SysTick,
Main APP startup, Ethernet operation, and `PRIMASK=0`.

## Serial recovery and Qt protocol results

- `HELLO`: success with a fresh nonzero session ID
- `GET_BOOT_STATE`: status `OK`, `runnable=1`, `uploadActive=0`
- `START_APPLICATION`: status `OK`; Main APP hardware report followed
- Slot A full validation: accepted, progress events received, terminal status
  `0x0000`
- Slot A image size/CRC matched the current Main APP BIN
- `INSTALL_SLOT A`: completed successfully through external-slot validation,
  internal erase/program/read-back, CRC verification, and vector-last commit
- The installed internal APP was uploaded through SWD and matched the expected
  BIN byte-for-byte by SHA-256

## Main APP hardware results

- UART6 PC6/PC7: PASS
- PD15 peripheral LDO: ON
- W25Q32 JEDEC `EF4016`: PASS
- SHT31 read and sensor CRC: PASS
- RNG: PASS
- RTC peripheral read: PASS; calendar remained at its unprovisioned baseline
- I2C1 scan: sensor found at `0x44`

## Ethernet and HTTP results

- Host link: 100 Mbps
- Static address: `192.168.0.239/24`
- Ping: 4/4 replies, less than 1 ms during the primary run
- `GET /api/current`: `200 OK`
- `GET /api/system`: `200 OK`, `ethernet.link=true`
- `GET /api/ota/status`: `200 OK`, W25Q32 present, state `ready`
- OTA upload from the Main APP remains intentionally write-locked until the
  Storage task ownership handover is implemented.

## Result

The vector-only normal boot, direct ST-Link development path, serial recovery,
Qt wire protocol, W25Q32 Slot A validation/install path, vector-last interrupted
install protection, Main APP hardware startup, Ethernet, and HTTP read-only APIs
passed on the tested hardware.
# Bootloader 1.2.1 addendum

- Bootloader `1.2.1` changed the startup recovery window from 2,000 ms to 30,000 ms.
- BIN size: 38,944 bytes.
- BIN SHA-256: `1DEBA22F5ABFC703AA915D19592559A4709A47A2C653B6314037A80541B2B0A8`.
- ST-LINK programming and read-back verification passed on probe
  `003B00483234510733353533`; only STM32 sectors 0..2 were erased.
- The Main APP initial stack vector at `0x08010000` remained `0x20020000` before and after
  programming.
- Ethernet `192.168.0.239` remained unavailable beyond the previous 2-second window and
  returned after the 30-second recovery interval plus Main APP network initialization.
- No destructive `ERASE_SLOT` or `ERASE_ALL` command was executed during this addendum.

## Bootloader 1.2.2 external-watchdog correction

- A 40-second UART timing test exposed an external-watchdog reset at approximately 24.5
  seconds, before the new 30-second recovery window could expire.
- Bootloader `1.2.2` now toggles `Clr_WDT`/PA6 every 500 ms while idle and from the
  long-operation progress callback during W25Q32 erase/validate and MCU installation.
- This correction is required for a recovery window longer than the external-watchdog period.
- Bootloader `1.2.2` BIN size is 39,008 bytes; SHA-256 is
  `218CB507DA95A2EBFD8ED18D20510749D4848E787B23099DC5FBD3E2D993E23D`.
- ST-LINK download/read-back verification passed. A repeated 42-second UART observation had
  no watchdog reset near 24.5 seconds, and the boot banner reported a 30-second window.
- After the window, Main APP Ethernet responded 3/3 at `192.168.0.239` and HTTP returned
  status 200 with 7,569 bytes, confirming a successful vector-based jump.
