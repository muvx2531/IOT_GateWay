# System Architecture

## System Boundary

The system is a local-LAN weather gateway built around an STM32F407 master node. It serves public weather monitoring and authenticated engineering functions over Ethernet and coordinates multiple LoRa slave nodes and wired RS-485 sensor interfaces.

## Major Subsystems

- STM32F407 gateway application
- FreeRTOS runtime scheduler
- CycloneTCP embedded network stack
- Local HTTP server and JSON web service
- LAN8742 Ethernet interface
- LoRa E22 gateway interface
- SHT31 onboard measurement
- STM32F407 RTC backup domain with 32.768 kHz LSE and CR1220 backup battery
- RS-485 wired-sensor interface
- Isolated external I/O domain via ISO7761DBQR / ISO7762DBQ
- TPS26400RHFR eFuse for sensor-slave power rail
- PLC output control block for 4 external outputs
- W25Q32 external flash
- Shared SPI2 bus used by the W25Q32 and E22/SX1262 through separate active-low chip selects
- STWD100 external watchdog
- PE1 status LED
- Local debug / configuration / recovery UART
- Bootloader and OTA recovery path

## System Responsibilities

- Collect master indoor ambient weather data and slave-node weather data
- Validate received measurements before accepting them as current or historical data
- Maintain the latest accepted measurements in RAM
- Maintain slave-node identity, communication status, and online/offline state
- Log historical measurements in external flash
- Expose public JSON and web monitoring to multiple concurrent read-only clients without authentication
- Allow at most one active authenticated engineering maintenance session at a time for configuration, diagnostics, control functions, and OTA operations
- Support gateway and slave-node OTA workflows
- Recover safely from resets, power loss, and partial updates
- Maintain battery-backed time for logs, diagnostics, and recovery records
- Allow RTC time to be set or corrected through authorized engineering or maintenance interfaces
- Drive status indication through the PE1 LED
- Control isolated external outputs and protected sensor power rails
- Supervise runtime health and service the external watchdog only while required system functions remain healthy
- Use the dedicated debug UART for maintenance, recovery, and debug service access
- Keep RS-485 strictly as a sensor-ingress interface, not a maintenance or debug path
- Preserve device ownership while serializing the physically shared SPI2 bus through one passive shared-bus module; Storage owns W25Q32 state/workflows and LoRa owns E22/SX1262 state/workflows

## Excluded from Version 1

- Cloud connectivity
- Public internet access
- VPN or port forwarding support
- MQTT
- USB CDC usage
- ESP32 usage
