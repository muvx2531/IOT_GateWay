# CubeMX Resource Baseline

## 1. Purpose and status

This appendix is the consolidated resource-planning input for manually creating the first development STM32CubeMX `.ioc` for the Master Weather Gateway. It does not create or approve an `.ioc`, generate code, alter application ownership, or approve Phase 2.

Evidence status values are:

- `CONFIRMED_SCHEMATIC`: directly established by the schematic.
- `CONFIRMED_PCB`: directly established by PCB data.
- `CONFIRMED_DOCUMENT`: established by Phase 1/2 design documents.
- `DERIVED_FROM_MCU_AF`: legal MCU mapping derived from the STM32 alternate-function data after the hardware pin is known.
- `PROVISIONAL`: safe planning value requiring generation, measurement, or approval.
- `UNRESOLVED`: required evidence is absent.
- `CONFLICT`: available sources disagree.

The schematic/BOM report `F:/PCB_project/NetworkLinker/NetworkLinker/NetworkLinker.pdf` and STM32CubeMX configuration report `F:/ARM_work/F407_IOT_Gateway/IOT_GateWay/IOT_GateWay.pdf` were reviewed after the initial baseline. Schematic evidence is the hardware truth; CubeMX assignments are accepted only where they match it. The current report confirms many assignments but still requires the correction items recorded in Section 21 before the `.ioc` is implementation-ready.

Final approval requires schematic/PCB back-annotation, legal alternate-function verification, CubeMX conflict review, generated-code inspection, linker-map inspection, and target timing/RAM measurements.

## 2. MCU and package identity

| Item | Baseline | Status | Evidence / action |
|---|---|---|---|
| MCU | STM32F407VET6 | `CONFIRMED_HARDWARE` | Factory-fitted device; project metadata uses STM32F407VETx |
| Package | LQFP100 | `CONFIRMED_DOCUMENT` | Phase 2 documents `05`, `07` |
| Internal Flash | 512 KiB fitted capacity | `CONFIRMED_HARDWARE` | Approved memory contract; legacy VGT project label must not extend the linker region |
| SRAM1 | 112 KiB, DMA-visible | `DERIVED_FROM_MCU_AF` | Verify against selected STM32F407 reference material in the implementation toolchain |
| SRAM2 | 16 KiB, DMA-visible | `DERIVED_FROM_MCU_AF` | Same verification required |
| CCM RAM | 64 KiB, CPU-only; not DMA-visible | `CONFIRMED_DOCUMENT` | Phase 2 RAM policy; exact linker use remains provisional |
| Supply voltage | Not available | `UNRESOLVED` | Read schematic rails and decoupling network |
| Debug | SWD required | `CONFIRMED_DOCUMENT` | Pins and connector require schematic |
| BOOT0/boot straps | Not available | `UNRESOLVED` | Read schematic pulls, connector/test access, and option-byte expectations |
| Option bytes | No approved dependency recorded | `UNRESOLVED` | Define only after boot straps, watchdog policy, reset behavior, and read protection policy are reviewed |
| RTC backup | STM32F407 RTC backup domain, external 32.768-kHz clock on PC14/OSC32_IN, CR1220 | `CONFIRMED_HARDWARE` | Board implementation uses an external oscillator clock; CubeMX LSE bypass mode is required |

## 3. Complete pin and net mapping

### 3.1 Evidence limitation

The following application-relevant pins are mapped from the schematic and checked against the CubeMX report. Power, ground, reset, oscillator, boot, and SWD pins are included where they affect `.ioc` creation. Pins not listed remain subject to the complete schematic/PCB no-connect review before production approval.

| MCU Pin | GPIO Port/Pin | Schematic Net | Connected Device | Signal Function | Direction | Active Level | Required Startup State | Peripheral/AF | DMA Needed | EXTI Needed | Status | Evidence |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 12/13 | PH0/PH1 | OSC_IN/OSC_OUT | 25-MHz crystal | HSE | Clock | N/A | Crystal/Ceramic mode | RCC | No | No | `CONFIRMED_SCHEMATIC` | MainMCU sheet |
| 8/9 | PC14/PC15 | OSC32 | External 32.768-kHz clock source | LSE | Clock | N/A | Bypass mode on OSC32_IN | RCC/RTC | No | No | `CONFIRMED_HARDWARE` | User-confirmed board implementation; current CubeMX bypass mode is correct |
| 72/76 | PA13/PA14 | SWDIO/SWCLK | ST-Link connector | SWD | Mixed | N/A | Serial Wire | SYS | No | No | `CONFIRMED_SCHEMATIC` | MainMCU sheet |
| 98 | PE1 | LED_Blue | Status LED | LED_Blink | Output | High turns LED on | Low/off | GPIO | No | No | `CONFIRMED_SCHEMATIC` | LED/resistor to ground |
| 16/24/25/32/33/34/48/51/52 | PC1/PA1/PA2/PA7/PC4/PC5/PB11/PB12/PB13 | RMII signals | LAN8742A | MDC/REF_CLK/MDIO/CRS_DV/RXD0/RXD1/TX_EN/TXD0/TXD1 | Mixed | N/A | ETH AF | ETH RMII | ETH DMA | No PHY IRQ used | `CONFIRMED_SCHEMATIC` | Ethernet/MainMCU sheets |
| 47/17/18 | PB10/PC2/PC3 | SPI2_CLK/MISO/MOSI | W25Q32 + E22/SX1262 | Shared SPI2 | Mixed | N/A | SPI mode 0; both CS high before enable | SPI2 AF | RX/TX DMA selected | No | `CONFIRMED_SCHEMATIC` | Shared bus confirmed |
| 2 | PE3 | Mem_SPI_CS | W25Q32JVSSIQ | W25Q32 CS | Output | Low-active | High/deasserted | GPIO | No | No | `CONFIRMED_SCHEMATIC` | 10-kohm pull-up |
| 4 | PE5 | LoRa_CS | E22-900M22S | LoRa CS | Output | Low-active | High/deasserted | GPIO | No | No | `CONFIRMED_SCHEMATIC` | 10-kohm pull-up |
| 44/38/40/42/97 | PE13/PE7/PE9/PE11/PE0 | LoRa_RST/BSY/RXEN/TXEN/EXTI | E22-900M22S | Reset, busy, RF control, DIO1 | Mixed | Reset low-active | RXEN/TXEN low; controlled reset; PE0 EXTI input | GPIO/EXTI0 | No | PE0 yes | `CONFIRMED_SCHEMATIC` | PE0 is missing from current CubeMX report |
| 92/93/59 | PB6/PB7/PD12 | I2C_SCL/I2C_SDA/RST_SHT31 | SHT31-DIS-B | I2C1 and reset | Mixed | Reset low-active | PD12 high; I2C open drain | I2C1/GPIO | Optional I2C DMA | No | `CONFIRMED_SCHEMATIC` | 4.7-kohm pulls; ALERT not connected |
| 26/86/35 | PA3/PD5/PB0 | U2_RX/U2_TX/RS485_DIR | ISO7762 + SN65HVD82 | USART2 RX/TX and DE/RE | Mixed | DIR high transmits | PB0 low/receive | USART2/GPIO | RX/TX DMA | No | `CONFIRMED_SCHEMATIC` | DIR externally pulled low |
| 63/64 | PC6/PC7 | Debug_TX/Debug_RX | Local header | USART6 debug/recovery | Mixed | N/A | UART idle; bounded RX/TX | USART6 | TX DMA required; RX assisted | USART6 IRQ | `CONFIRMED_SCHEMATIC` | DMA/IRQ missing in current report |
| 31 | PA6 | Clr_wdt | STWD100NYWY3F | WDI service | Output | Edge service | High initially; Supervisor controls later transitions | GPIO | No | No | `CONFIRMED_SCHEMATIC` | External pull-up |
| 37/90/95/54/82/84 | PB2/PB4/PB8/PB15/PD1/PD3 | PLC controls | ISO7761 + DRV8803 | Enable/reset/outputs 1..4 | Output | Enable high; reset low-active | All low, reset asserted | GPIO | No | No | `CONFIRMED_SCHEMATIC` | Safe inactive startup |
| 65/78/80 | PC8/PC10/PC12 | Load_fault/PLC_OUT_Fault/eFuseON | ISO7762/TPS26400 | Fault inputs and power enable | Mixed | eFuse enable high | PC12 low/off | GPIO | No | Optional faults | `CONFIRMED_SCHEMATIC` | Fault nets confirmed |
| 56/60/62 | PD9/PD13/PD15 | On_3v3_ESP/Lora/Per | Power switches | Rail enables | Output | High enables | Low/off | GPIO | No | No | `CONFIRMED_SCHEMATIC` | ESP remains disabled V1 |
| 58 | PD11 | User_button | User switch | Button input | Input | Low when pressed | Input; external pull-up | GPIO | No | Optional | `CONFIRMED_SCHEMATIC` | MainMCU sheet |
| 68/69 | PA9/PA10 | U1_TX/U1_RX | ESP32 | USART1 | Mixed | N/A | Prepared but unused by Version 1 application services | USART1 asynchronous, ESP32 rail off | No DMA; IRQ currently enabled | `CONFIRMED_HARDWARE` | Interface remains generated for preparation; no Version 1 ESP32 workflow or task |
| 69/70 | PA11/PA12 | USB_DM/USB_DP | USB-C hierarchy | USB FS | Mixed | N/A | Disabled Version 1 | Disabled | No | No | `CONFIRMED_SCHEMATIC` | Do not enable USB middleware |
| 94 | BOOT0 | BOOT0 | 33-kohm pulldown | Boot strap | Input | High selects system memory | Low | SYS | No | No | `CONFIRMED_SCHEMATIC` | MainMCU sheet |

Remaining unused pins shall be reconciled against the native schematic/PCB netlist before production approval. The table above is sufficient for the current enabled/controlled functions but is not a substitute for a 100-pin manufacturing netlist audit.

## 4. Peripheral-instance allocation

| Function | MCU Peripheral Instance | Pins | Operating Mode | Driver Owner | DMA/Interrupt Method | Status | Notes |
|---|---|---|---|---|---|---|---|
| RTC | RTC | PC14/PC15 | External-LSE-clock-backed calendar RTC | Supervisor/time owner | RTC wake/alarm only if later justified | `CONFIRMED_HARDWARE` | CubeMX LSE bypass mode is correct |
| SHT31 | I2C1 | PB6/PB7; PD12 reset | Single-shot, 1-second absolute schedule | Sensor + RS-485 | RX/TX DMA currently selected but optional | `CONFIRMED_SCHEMATIC` | PD12 is generated and initializes high; 400 kHz remains provisional |
| Shared SPI2 bus | SPI2 | PB10/PC2/PC3 | Mode-0 shared master | Passive Shared SPI2 Bus Module | DMA1 Stream3 RX / Stream4 TX in current report | `CONFIRMED_SCHEMATIC` | One static priority-inheritance mutex; no sixth task |
| Master W25Q32 | SPI2 + PE3 CS | Shared pins | Bounded page/erase state machine | Storage + OTA Runtime owns device; Shared SPI2 module owns bus | Shared SPI2 DMA | `CONFIRMED_SCHEMATIC` | CS must initialize high; release bus during internal busy |
| E22/SX1262 | SPI2 + PE5 CS | Shared pins; PE0/PE7/PE9/PE11/PE13 controls | Direct SPI radio plus GPIO/EXTI | LoRa owns device; Shared SPI2 module owns bus | Shared SPI2 DMA; PE0 EXTI mandatory | `CONFIRMED_GENERATED` | PE0 EXTI0 and its IRQ handler are generated |
| RS-485 | USART2 | PA3/PD5/PB0 | Half-duplex UART plus DE/RE | Sensor + RS-485 | DMA1 Stream5 RX / Stream6 TX | `CONFIRMED_SCHEMATIC` | 115200 8E1 confirmed by audit decision |
| Local UART | USART6 | PC6/PC7 | Full-duplex debug/config/recovery | Passive UART module; Supervisor logical service owner; bootloader in recovery | DMA2 Stream1 circular RX / Stream6 TX plus USART IRQ | `CONFIRMED_GENERATED` | Generated resources match the baseline |
| Ethernet | ETH MAC | Confirmed RMII pins | RMII with LAN8742 | CycloneTCP/Ethernet middleware; Network application domain | Dedicated ETH DMA; IRQ/polling model pending CycloneTCP | `CONFIRMED_SCHEMATIC` | PHY provides REF_CLK from 25-MHz crystal |
| RNG | RNG | Internal | Hardware RNG | Security provider/Network | Polling or IRQ per generated integration | `CONFIRMED_DOCUMENT` | Requires 48-MHz domain |
| GPIO outputs | GPIO | Confirmed in Section 3 | PE1, four isolated outputs, sensor power, CS/reset/control, watchdog | Respective owners | No DMA | `CONFIRMED_SCHEMATIC` | Startup levels defined in Section 8 |
| GPIO inputs | GPIO | Confirmed in Section 3 | BUSY/DIO/fault/status/button | Respective owners | PE0 EXTI required; other EXTI optional | `CONFIRMED_GENERATED` | PE0 EXTI0 and its IRQ handler are generated |
| Protocol timer | Unknown or none | Unknown | RS-485 frame gap only if UART IDLE is insufficient | Sensor + RS-485 | Timer IRQ if selected | `PROVISIONAL` | Choose after baud/driver evaluation |
| Monotonic schedule | FreeRTOS tick | SysTick or generated timebase | Absolute deadlines | Kernel/application | Kernel interrupt | `CONFIRMED_DOCUMENT` | HAL timebase interaction must be reviewed |
| CRC | None required by architecture | N/A | Software CRC-16 and CRC-32 | Protocol/storage owners | None | `CONFIRMED_DOCUMENT` | Do not enable STM32 CRC peripheral solely because CRC is used |
| Internal watchdog | Not used in Version 1 | N/A | IWDG and WWDG disabled | None | N/A | `CONFIRMED` | External STWD100 is the sole authoritative watchdog path |
| ESP32 | USART1 prepared on PA9/PA10; PD9 rail control | Fitted interface | No Version 1 application workflow; rail remains off | None in Version 1 | USART1 IRQ generated; no DMA | `CONFIRMED_HARDWARE` | Prepared interface does not authorize an ESP32 task, protocol, or background traffic |
| USB CDC | USB resources | Unknown | Disabled Version 1 Master | None | None | `CONFIRMED_DOCUMENT` | Do not enable USB middleware |

## 5. Clock-tree requirements

| Clock Domain | Required Frequency | Source | Consumers | Constraint | Status |
|---|---:|---|---|---|---|
| HSE | 25 MHz | Board crystal | PLL/system | Crystal/Ceramic mode | `CONFIRMED_SCHEMATIC` |
| LSE | 32.768 kHz | External board oscillator clock | RTC backup domain | CubeMX bypass mode required | `CONFIRMED_HARDWARE` |
| SYSCLK | 168 MHz | 25-MHz HSE through PLL | CPU/AHB | Current CubeMX tree valid | `CONFIRMED_PCB` |
| AHB/HCLK | 168 MHz | SYSCLK /1 | CPU, SRAM, DMA, ETH | Current CubeMX tree valid | `CONFIRMED_PCB` |
| APB1 | 42 MHz | HCLK /4 | I2C1, SPI2, USART2, timers | Current CubeMX tree valid | `CONFIRMED_PCB` |
| APB2 | 84 MHz | HCLK /2 | USART1/6, timers | Current CubeMX tree valid | `CONFIRMED_PCB` |
| APB timer clocks | Not frozen | APB prescaler x1/x2 rule | Optional frame timer/timebase | Derive in CubeMX | `PROVISIONAL` |
| 48-MHz domain | 48 MHz required | PLLQ | RNG; USB remains disabled | RNG requires valid 48-MHz clock | `CONFIRMED_DOCUMENT` |
| RMII REF_CLK | 50 MHz | LAN8742 nINT/REFCLKO driven from PHY 25-MHz crystal | STM32 ETH PA1 | PHY-to-MCU direction | `CONFIRMED_SCHEMATIC` |
| RTC clock | 32.768 kHz | LSE | RTC | Preserve backup-domain behavior | `CONFIRMED_DOCUMENT` |

The PHY-to-MCU versus MCU-to-PHY 50-MHz topology, HSE frequency, any MCO dependency, target SYSCLK, voltage scale, Flash wait states, and peripheral kernel clocks cannot be selected safely without the schematic. CubeMX must be used to validate PLL/VCO/output limits after these inputs are known.

## 6. DMA allocation

| Peripheral Signal | Direction | Candidate DMA Controller/Stream/Channel | Circular/Normal | Buffer Region | Priority Class | Conflict | Status |
|---|---|---|---|---|---|---|---|
| Ethernet MAC | RX/TX | Dedicated ETH DMA, not STM32 DMA stream | Descriptor rings | DMA-visible SRAM | Transport-critical | Pin/clock/memory unresolved | `CONFIRMED_DOCUMENT` |
| Local UART RX | RX | Depends on selected UART AF | Circular/receive-to-idle candidate | DMA-visible SRAM | Normal service | Cannot derive before UART instance | `UNRESOLVED` |
| Local UART RX/TX | Both | USART6 DMA2 candidate mapping requires CubeMX selection | RX circular/IDLE; TX normal | DMA-visible SRAM | Normal service | Missing from current report; check selected DMA2 streams | `PROVISIONAL` |
| RS-485 UART RX | RX | USART2 DMA1 Stream5 | Circular | DMA-visible SRAM | Deadline-sensitive | None in current report | `CONFIRMED_PCB` |
| RS-485 UART TX | TX | USART2 DMA1 Stream6 | Normal | DMA-visible SRAM | Deadline-sensitive | None in current report | `CONFIRMED_PCB` |
| Shared SPI2 RX/TX | Both | DMA1 Stream3 RX / Stream4 TX | Normal | DMA-visible SRAM | Transport-critical while LoRa pending | Shared by W25Q32 and SX1262 through passive bus module | `CONFIRMED_PCB` |
| SHT31 I2C RX/TX | Both | Depends on selected I2C | Normal | DMA-visible SRAM if selected | Deadline-sensitive | DMA not justified yet for short transfers | `PROVISIONAL` |

No stream/channel conflict can be checked until schematic pins select peripheral instances. Polling or interrupt operation is acceptable for short SHT31 and radio/Flash control transfers only when measured bounds preserve the 1-second SHT31 and watchdog-health deadlines. Ethernet descriptors and packet buffers must never be placed in CCM.

## 7. Interrupt and NVIC inventory

| IRQ | Source | Application/Middleware Owner | Required Behavior | Proposed Relative Class | Numeric Priority | Status |
|---|---|---|---|---|---|---|
| ETH IRQ | Ethernet MAC/DMA | Ethernet middleware | Minimal descriptor/event service | Transport-critical | Open | `PROVISIONAL` |
| EXTI0 | SX1262 DIO1 on PE0 | LoRa | Record bounded pending state and notify; no parsing/SPI in ISR | Transport-critical | Open | `CONFIRMED_SCHEMATIC` |
| USART6/DMA2 candidate IRQs | Local UART RX/TX | Passive UART module | Preserve bytes/status, advance TX ring, notify Supervisor | Normal service | Open | `PROVISIONAL` |
| USART2 + DMA1 Stream5/6 | RS-485 RX/TX | Sensor + RS-485 | Preserve completion/error and notify task | Deadline-sensitive | Open | `CONFIRMED_PCB` |
| I2C event/error or DMA | SHT31 | Sensor + RS-485 | Completion/error only | Deadline-sensitive | Open | `UNRESOLVED` |
| DMA1 Stream3/4 | Shared SPI2 W25Q32 transaction | Shared SPI2 module, requested by Storage | Completion/error only | Normal service | Open | `CONFIRMED_PCB` |
| DMA1 Stream3/4 | Shared SPI2 SX1262 transaction | Shared SPI2 module, requested by LoRa | Completion/error only | Transport-critical | Open | `CONFIRMED_PCB` |
| EXTI unknown | Power/fault/status inputs | Owning task | Latch bounded event; safe-state decisions in task | Hardware-critical | Open | `UNRESOLVED` |
| RTC alarm/wakeup | RTC | Supervisor/time | Only if a reviewed RTC wake function is selected | Background | Open | `PROVISIONAL` |
| Timer IRQ unknown | Optional RS-485 frame gap | Sensor + RS-485 | End-frame timing only | Deadline-sensitive | Open | `PROVISIONAL` |
| SysTick/PendSV/SVC | FreeRTOS | Kernel | Scheduler and RTOS port | Kernel-defined | Generated | `CONFIRMED_DOCUMENT` |

Priority grouping and `configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY` must be selected together. Any ISR that calls a `FromISR` API must be at a FreeRTOS-permitted priority; hardware-critical ISR paths placed above that threshold must never call RTOS APIs. Numeric priorities remain provisional until CubeMX allocation and latency testing.

## 8. GPIO startup and safe-state table

| Signal | Reset-State Risk | Required Startup Level/Mode | Pull | Earliest Owner | Failure-Safe State | Evidence | Status |
|---|---|---|---|---|---|---|---|
| W25Q32 CS PE3 | Accidental command/write | High before output/SPI enable | External 10-kohm pull-up | Bootstrap/Storage or bootloader | High/deasserted | Schematic | `CONFIRMED_SCHEMATIC` |
| SX1262 NSS PE5 | Accidental transaction/bus contention | High before output/SPI enable | External 10-kohm pull-up | LoRa | High/deasserted | Schematic | `CONFIRMED_SCHEMATIC` |
| SX1262 NRST PE13 | Unintended reset/radio state | Controlled low during startup, then high after rail stable | External 10-kohm pull-up | LoRa | Radio non-transmitting | Schematic | `CONFIRMED_SCHEMATIC` |
| SX1262 BUSY PE7 / DIO1 PE0 | Floating/spurious IRQ | Inputs; PE0 rising-edge EXTI | Device/external behavior | LoRa | No transmit; ignore until initialized | Schematic | `CONFIRMED_SCHEMATIC` |
| RS-485 DE/RE PB0 | Bus contention | Low/receive | External pulldown | Sensor + RS-485 | Driver disabled | Schematic | `CONFIRMED_SCHEMATIC` |
| Sensor-power enable PC12 | Hazardous/unwanted power | Low/off | Isolation/eFuse circuit | Sensor + RS-485 | Power off | Schematic | `CONFIRMED_SCHEMATIC` |
| Isolated outputs/enable/reset | External activation | Channels/enable low; reset low/asserted | Isolation/driver circuit | Sensor + RS-485 | All inactive | Schematic | `CONFIRMED_SCHEMATIC` |
| STWD100 service PA6 | False service/reset loop | High initially; Supervisor controls later transitions | External 3.3-kohm pull-up | Supervisor | No unauthorized service pattern | Schematic | `CONFIRMED_SCHEMATIC` |
| LAN8742 reset/power-down | Link instability/current | Schematic-approved reset/power state | Schematic-defined | Network/platform | Defined PHY reset/down state | LAN function only | `UNRESOLVED` |
| PE1 indicator | False healthy indication | Non-healthy/off pattern | Schematic-defined | Supervisor | Does not claim healthy | PE1 confirmed | `UNRESOLVED` |

These states apply during MCU reset, early GPIO initialization, pre-task startup, Configuration Recovery, bootloader recovery, and watchdog/reset failure. CubeMX must set both active-low SPI chip selects high before changing their pins to output mode.

## 9. FreeRTOS application resource baseline

| Task | Creation Method | Ownership | Blocking Sources | Provisional Stack | Provisional Priority Class | Health Reporting | Finalization Dependency |
|---|---|---|---|---:|---|---|---|
| System Supervisor | Static startup creation | Health, watchdog, time, PE1, local service | Notifications/deadlines only | 2 KiB | Hardware/supervision critical | Fresh meaningful progress | Measured high-water and fault timing |
| Network / HTTP | Static startup creation | Cyclone-facing application service | Middleware events and bounded queues | 4 KiB | Latency-sensitive service | Bounded network progress | Generated CycloneTCP inventory |
| LoRa | Static startup creation | SX1262 transport and remote state | DIO, command queue, bounded radio deadlines | 2 KiB | Transport-critical | Radio/state-machine progress | Radio profile and timing |
| Sensor + RS-485 | Static startup creation | SHT31, wired bus, outputs, sensor power | Absolute deadlines, UART/I2C events, control queue | 2 KiB | Deadline-sensitive | Acquisition/bus/control progress | RS-485 and SHT31 measurements |
| Storage + OTA Runtime | Static startup creation | Master W25Q32 and OTA workflow | Requests, Flash deadlines, OTA transport results | 3 KiB | Normal service/critical metadata | Flash/workflow progress | Flash timing and workload |

Exactly five application-owned tasks remain. Idle, Timer Service if enabled, and CycloneTCP contexts are kernel/middleware-owned and must be inventoried separately.

| Object | Owner | Producer | Consumer | Capacity | Payload Size | Static Storage | Counted RAM Owner | Status |
|---|---|---|---|---:|---:|---|---|---|
| Runtime State mutexes | Runtime State | Tasks | Tasks | 3 | Static mutex control | Yes | Runtime State 8,576-byte budget | `CONFIRMED_DOCUMENT` |
| Shared SPI2 bus mutex | Shared SPI2 module | LoRa/Storage | Shared SPI2 module | 1 | Static priority-inheritance mutex | Yes | RTOS control-object allowance | `CONFIRMED_DOCUMENT` |
| Task notifications | Each task | ISR/tasks/middleware | Owning task | 5 task notification sets | No payload | In TCB | RTOS control allowance | `CONFIRMED_DOCUMENT` |
| Supervisor command queue | Supervisor | Network/UART/owners | Supervisor | 8 | 32 | Yes | Queue payload 2,592-byte aggregate | `CONFIRMED_DOCUMENT` |
| LoRa command queue | LoRa | Network/UART/registration | LoRa | 8 | 64 | Yes | Queue payload aggregate | `CONFIRMED_DOCUMENT` |
| Sensor/control queue | Sensor + RS-485 | Network/UART | Sensor + RS-485 | 8 | 64 | Yes | Queue payload aggregate | `CONFIRMED_DOCUMENT` |
| Storage request queue | Storage | Network/Supervisor/owners | Storage | 8 | 64 | Yes | Queue payload aggregate | `CONFIRMED_DOCUMENT` |
| Owner-result queue | Network | Owners | Network | 8 | 48 | Yes | Queue payload aggregate | `CONFIRMED_DOCUMENT` |
| Local Operation Table | Supervisor | Owners | Supervisor/UART formatter | 4 | 128 | Yes | Separate 512 bytes | `CONFIRMED_DOCUMENT` |
| Network operation table | Network | Network/owners | Network | 8 | 128 provisional | Yes | Network 13,568-byte workspace | `CONFIRMED_DOCUMENT` |
| SHT31 history queue | Storage | Sensor + RS-485 | Storage | 8 | 64 | Yes | Storage core 512 bytes | `CONFIRMED_DOCUMENT` |
| LoRa OTA request queue | Storage/LoRa | Storage | LoRa | 2 | 64 | Yes | Queue payload aggregate | `CONFIRMED_DOCUMENT` |
| LoRa OTA result queue | Storage/LoRa | LoRa | Storage | 2 | 48 | Yes | Queue payload aggregate | `CONFIRMED_DOCUMENT` |
| HTTP upload pool | Shared | Network | Storage | 2 | 256 | Yes | Shared 512 bytes | `CONFIRMED_DOCUMENT` |
| Upload ready/free queues | Shared | Network/Storage | Storage/Network | 2 each | Bounded descriptors/indices | Yes | Queue payload aggregate | `CONFIRMED_DOCUMENT` |
| Export pool | Shared | Storage | Network | 2 | 512 | Yes | Shared 1,024 bytes | `CONFIRMED_DOCUMENT` |
| Export ready/release queues | Shared | Storage/Network | Network/Storage | 2 each | Bounded descriptors/indices | Yes | Queue payload aggregate | `CONFIRMED_DOCUMENT` |
| Debug TX ring | UART module | Tasks | UART DMA | 2,048 bytes | Bounded records | Yes | Debug allowance | `PROVISIONAL` |

No application event group or application semaphore beyond the three mutexes is approved. Exact `StaticQueue_t`, `StaticTask_t`, mutex, and notification sizes require compilation.

## 10. Middleware-owned resources

| Middleware Resource | Generated/Manual | Task or Context | Stack | Buffer/Heap | Synchronization | DMA-visible Requirement | Status |
|---|---|---|---:|---:|---|---|---|
| CycloneTCP core | Generated/manual integration | Unknown contexts | Unknown | Part of provisional 49,152-byte envelope | Unknown | Packet path may require DMA-visible memory | `UNRESOLVED` |
| CycloneTCP HTTP server | Generated/manual | Unknown | Unknown | Connections/workspaces unknown | Unknown | No unless directly used by DMA | `UNRESOLVED` |
| Ethernet driver | Generated | ETH IRQ/DMA context | ISR, possible task/context | Descriptors and packet buffers unknown | Driver-specific | Yes | `UNRESOLVED` |
| FreeRTOS kernel | Generated/manual | Idle; Timer Service only if enabled | Unknown | Kernel controls in 8,192-byte allowance | Kernel objects | No DMA | `PROVISIONAL` |
| CycloneCrypto | Manual/generated | Caller context | None expected | Crypto workspace unknown | Provider-specific | No DMA unless hardware-specific | `PROVISIONAL` |
| cJSON | Manual | Network task | Uses Network stack | Fixed 4,096-byte arena plus 2,048-byte input/output buffers | Network-owned | No | `CONFIRMED_DOCUMENT` |
| HAL | Generated | ISR/caller contexts | N/A | Handles and DMA handles unknown | HAL locks/callback state | Handles no; DMA buffers yes | `UNRESOLVED` |

After generation collect every middleware task/context, stack, priority, timer, queue, semaphore, mutex, socket, connection, packet pool, descriptor, HTTP workspace, heap/pool, ISR path, and health implication. The 49,152-byte CycloneTCP/Ethernet envelope is planning reserve only, not measured usage.

## 11. SRAM-region placement plan

| Allocation | Size | Owner | DMA Access Required | Proposed Region | Alignment | Counted In | Status |
|---|---:|---|---|---|---|---|---|
| Runtime State, caller snapshots, 3 mutex storage blocks | 8,576 | Runtime State/callers | No | CCM candidate or DMA-visible SRAM | Natural/word | Subsystem data | `PROVISIONAL` |
| LoRa protocol/driver | 2,048 | LoRa | Some buffers if DMA | Split CPU state/ DMA buffers | Driver-required | Subsystem data | `PROVISIONAL` |
| RS-485/SHT31 | 2,048 | Sensor + RS-485 | RX/TX buffers if DMA | DMA-visible SRAM for DMA buffers | Driver-required | Subsystem data | `PROVISIONAL` |
| Network/cJSON | 13,568 | Network | No, except middleware packet path | CCM candidate for cJSON; packet path SRAM | Word/arena | Subsystem data | `PROVISIONAL` |
| Storage/OTA core | 2,304 | Storage | If SPI DMA | Split CPU state/page DMA buffer | Driver-required | Subsystem data | `PROVISIONAL` |
| HTTP upload pool | 512 | Shared Network/Storage | If SPI DMA directly consumes | DMA-visible SRAM safest | DMA alignment | Shared pool | `PROVISIONAL` |
| Log export pool | 1,024 | Shared Storage/Network | No direct peripheral DMA assumed | CCM or SRAM | Word | Shared pool | `PROVISIONAL` |
| Queue payload arrays | 2,592 | Application owners | No | CCM candidate/SRAM | FreeRTOS alignment | Queue payload aggregate | `PROVISIONAL` |
| Local Operation Table | 512 | Supervisor | No | CCM candidate/SRAM | Word | Separate table | `PROVISIONAL` |
| Debug ring/parser | 2,048 | UART module | TX ring may feed DMA | DMA-visible SRAM if direct DMA | DMA alignment | Debug allowance | `PROVISIONAL` |
| RTOS controls/TCBs | 8,192 | Kernel/application | No | CCM candidate only after ISR/toolchain review | Port alignment | RTOS allowance | `PROVISIONAL` |
| Five stacks | 13,312 | Tasks | No DMA | CCM candidate or SRAM | Port alignment | Stack allowance | `PROVISIONAL` |
| CycloneTCP/Ethernet | 49,152 envelope | Middleware | Descriptors/buffers yes | Split; DMA assets in SRAM, CPU-only optional CCM | Driver-specific | Middleware envelope | `PROVISIONAL` |
| Safety/growth | 24,576 | Project | Unknown | Unassigned | N/A | Growth margin | `PROVISIONAL` |

Counted-once total is 130,464 bytes, leaving 66,144 bytes against 192 KiB. Physical-region totals cannot yet be assigned because generated Ethernet requirements, DMA inventory, and linker-section sizes are absent. A conservative first placement keeps all data in DMA-visible SRAM except explicitly reviewed CPU-only stacks/workspaces moved to CCM. Since DMA-visible SRAM totals 128 KiB, the current 130,464-byte overall plan cannot fit there without using CCM; deliberate region assignment is mandatory.

The 2,816-byte Network full snapshot is already inside the 13,568-byte Network workspace, while Runtime State and snapshot support are inside the 8,576-byte Runtime State budget. Implementation must avoid a second hidden permanent full snapshot: caller-owned snapshots have one budget owner, and map-file symbols must prove each physical allocation is counted once.

## 12. Internal-Flash and linker requirements

| Sector | Address range | Size | Assignment |
|---:|---|---:|---|
| 0 | `0x08000000..0x08003FFF` | 16 KiB | Bootloader |
| 1 | `0x08004000..0x08007FFF` | 16 KiB | Bootloader |
| 2 | `0x08008000..0x0800BFFF` | 16 KiB | Bootloader |
| 3 | `0x0800C000..0x0800FFFF` | 16 KiB | Bootloader |
| 4 | `0x08010000..0x0801FFFF` | 64 KiB | Application |
| 5 | `0x08020000..0x0803FFFF` | 128 KiB | Application |
| 6 | `0x08040000..0x0805FFFF` | 128 KiB | Application |
| 7 | `0x08060000..0x0807FFFF` | 128 KiB | Application |

The fitted device reports 512 KiB internal Flash. The approved split is exactly sector-aligned and implementable: bootloader sectors 0..3 total 64 KiB; application sectors 4..7 total 448 KiB. Application linker origin and vector table are `0x08010000`; maximum end is `0x0807FFFF`. Startup must relocate VTOR before enabling application interrupts. Shared boot/application format headers define active manifest, boot request, result, and CRC codecs. Installed descriptors and trial records are not part of the Version 1 run decision. Normal mutable configuration is not stored in internal Flash. Compiled bootloader size and linker-map boundary proof remain mandatory.

## 13. Master W25Q32 hardware and partition baseline

| Hardware property | Baseline | Status |
|---|---|---|
| Exact fitted part/suffix | W25Q32JVSSIQ | `CONFIRMED_SCHEMATIC` |
| Expected capacity | 4,194,304 bytes (`0x400000`) | `CONFIRMED_DOCUMENT` |
| Page size | 256 bytes | `CONFIRMED_DOCUMENT` |
| Minimum sector | 4 KiB | `CONFIRMED_DOCUMENT` |
| Blocks | 32 KiB and 64 KiB | `CONFIRMED_DOCUMENT` |
| JEDEC ID | Validate against W25Q32JV at startup before destructive access | `PROVISIONAL` |
| Voltage | 3.3 V MCU rail | `CONFIRMED_SCHEMATIC` |
| SPI mode | Mode 0 on shared SPI2 | `CONFIRMED_SCHEMATIC` |
| Maximum intended SPI clock | Common speed must satisfy both W25Q32 and E22/SX1262; generated speed is approximately 10.5 MHz pending hardware validation | `PROVISIONAL` |
| HOLD/WP wiring | HOLD/RESET and WP tied high to 3.3 V | `CONFIRMED_SCHEMATIC` |
| CS reset behavior | PE3 with external 10-kohm pull-up; CubeMX output level must initialize high | `CONFIRMED_SCHEMATIC` |

| Range | Purpose | Size |
|---|---|---:|
| `0x000000..0x03FFFF` | Metadata/configuration/credentials | 256 KiB |
| `0x040000..0x12FFFF` | Master firmware Slot A | 960 KiB |
| `0x130000..0x21FFFF` | Master firmware Slot B | 960 KiB |
| `0x220000..0x24FFFF` | Slave firmware staging Slot A | 192 KiB |
| `0x250000..0x27FFFF` | Slave firmware staging Slot B | 192 KiB |
| `0x280000..0x3EFFFF` | Master SHT31 history | 1,472 KiB |
| `0x3F0000..0x3FFFFF` | Reserve | 64 KiB |

Arithmetic ends exactly at `0x400000`, with no gap or overlap. It fits a confirmed 32-Mbit device geometry, but destructive use is blocked until the fitted part and JEDEC capacity are verified at startup.

## 14. Ethernet and LAN8742 baseline

LAN8742A with STM32 Ethernet MAC in RMII mode is confirmed. Pins are PC1 MDC, PA1 REF_CLK, PA2 MDIO, PA7 CRS_DV, PC4 RXD0, PC5 RXD1, PB11 TX_EN, PB12 TXD0, and PB13 TXD1. The PHY uses its own 25-MHz crystal and drives 50-MHz REFCLKO to STM32 PA1. PHY nRST is tied to board NRST rather than a separate MCU GPIO. Strap/pull networks are schematic-confirmed; final PHY address value shall be documented from the strap decode during driver integration. The current CubeMX polling-mode versus Ethernet-IRQ model remains provisional until CycloneTCP integration.

Ethernet descriptors and packet buffers require DMA-visible SRAM and driver-required alignment. STM32F407 has no Cortex-M7-style data cache, so M7 cache-maintenance rules do not apply; ownership and memory barriers still follow the generated driver. CycloneTCP 2.5.2 binds to the generated Ethernet interface, but its task/context, descriptor, packet, connection, socket, HTTP, stack, heap/pool, and synchronization inventory must be captured after generation.

## 15. SX1262 / E22 resource baseline

The E22-900M22S/SX1262 direct-SPI interface is confirmed on shared SPI2: PB10 SCK, PC2 MISO, PC3 MOSI, PE5 NSS, PE7 BUSY, PE0 DIO1/EXTI0, PE13 NRST, PE9 RXEN, PE11 TXEN, and PD13 LoRa rail enable. W25Q32 uses the same SPI2 signals with PE3 CS. The passive Shared SPI2 Bus Module owns HAL/DMA serialization; LoRa owns radio state and controls. DIO1 requires bounded EXTI0. Both chip selects initialize high, and only one may be active.

The audit-approved factory RF profile is 923.2 MHz, bandwidth 125 kHz, SF7, coding rate 4/5, preamble 8, explicit header, payload CRC enabled, normal IQ, private sync word, and 14 dBm conducted TX power. These values are persistently configurable within validated Thailand 920..925-MHz and approved EIRP limits. Final four-node/10-second airtime and hardware range remain measurement gates rather than open architecture choices.

## 16. RS-485 resource baseline

RS-485 uses USART2 RX PA3, TX PD5, and combined DE/active-low-RE control PB0. The isolated-side transceiver is SN65HVD82DR; ISO7762DBQ carries UART/control/fault signals. PB0 low selects receive/driver-disabled and has an external pulldown. The bus includes 120-ohm termination and protection shown in the schematic. TPS26400RHFR protected power is controlled through PC12 eFuseON with PC8 load-fault feedback; PLC fault uses PC10.

RX/TX-assisted operation is required; DMA is preferred and the reviewed receive path uses UART IDLE. The wire contract is 115200 8E1 with an initial 100-ms response timeout and 60-second unavailable-node probes. Exact DMA/IRQ integration, measured frame-gap margins, transceiver timing, and sensor profiles remain implementation-validation items. The transaction state machine must preserve the 1-second SHT31 deadline while servicing four wired nodes on a fixed 10-second normal cycle.

## 17. Local Debug / Config / Recovery UART

One dedicated physical USART6 uses PC6 TX and PC7 RX at 3.3-V MCU logic on the local four-pin header with 3.3 V and ground. During application runtime the passive Serial Debug / Local Service Module owns hardware state; Supervisor owns the logical service. During bootloader recovery the bootloader exclusively owns the UART. These modes never execute concurrently and do not create a sixth application task.

RX uses interrupt- or DMA-assisted bounded buffering. TX uses the bounded 2,048-byte ring and TX DMA. No task waits for physical transmission. Physical access is the authorization boundary, while syntax, framing, bounds, target, state, and safety validation remain mandatory.

## 18. SHT31 resource baseline

The onboard SHT31-DIS-B uses I2C1 PB6 SCL and PB7 SDA with external 4.7-kohm pull-ups. ADDR is pulled high, selecting address `0x45`; ALERT is not connected. PD12 drives active-low SHT31 reset and shall initialize high. The current 400-kHz bus speed remains provisional. Single-shot acquisition occurs every 1 second on an absolute monotonic schedule, with CRC/range validation and bounded error recovery. Master history has a separate 300..86,400-second schedule and must not be conflated with acquisition.

For the short SHT31 transfers, interrupt-driven or bounded polling is acceptable if timing tests pass; DMA is optional and should not consume a scarce stream without demonstrated benefit.

## 19. Watchdog and reset resources

The external watchdog is STWD100NYWY3F. PA6 drives WDI (`Clr_wdt`) with a 3.3-kohm pull-up; WDO drives the board RESET net. Supervisor alone controls servicing and withholds it when mandatory task progress is unhealthy. PA6 shall initialize high to avoid an unintended transition during GPIO setup. Exact device timeout behavior shall be confirmed from the fitted suffix/datasheet. Early startup, Configuration Recovery, bootloader recovery, fatal faults, and controlled resets must not accidentally generate a valid service sequence.

Controlled application reset uses the reviewed system-reset mechanism after persistent request/confirmation read-back. Reset-cause capture must include MCU reset flags and any board-visible watchdog/fault information. Version 1 shall not use STM32 IWDG or WWDG. Enabling either internal watchdog in a later version would require a new reviewed architecture decision.

## 20. CubeMX configuration checklist

| Step | Action | Status at baseline |
|---:|---|---|
| 1 | Select STM32F407VET6, LQFP100 | Confirmed factory-fitted target |
| 2 | Configure RCC and SWD debug | SWD confirmed; pins/boot straps require hardware evidence |
| 3 | Configure 25-MHz HSE crystal and external 32.768-kHz LSE clock | Confirmed; current LSE bypass setting is correct |
| 4 | Configure 168/168/42/84/48-MHz clock tree | Current CubeMX tree accepted provisionally; PHY supplies RMII REF_CLK |
| 5 | Assign GPIO and alternate functions from Section 3 | PE0 EXTI0 and PD12 SHT31 reset are generated; USART1 remains prepared but unused by Version 1 services |
| 6 | Configure RTC from LSE | Confirmed function; backup-domain behavior to verify |
| 7 | Configure RNG and 48-MHz domain | Confirmed function; clock tree dependent |
| 8 | Configure SHT31 I2C | Instance/pins/speed require hardware/user evidence |
| 9 | Configure shared SPI2, W25Q32 PE3 CS, and Shared SPI2 Bus Module contract | Both CS high; common prescaler provisional; DMA1 Stream3/4 selected |
| 10 | Configure SX1262 PE5 NSS, PE0 DIO1, PE7 BUSY, PE9/11 RF controls, PE13 reset | Add PE0 EXTI0; no separate SPI peripheral |
| 11 | Configure USART2 RS-485 and PB0 DE/RE | Pins/polarity confirmed; 115200 8E1 confirmed |
| 12 | Configure USART6 Local UART, RX assist, TX DMA | Pins confirmed; DMA2/IRQ selection still required |
| 13 | Configure Ethernet RMII/LAN8742 | Pins and PHY-to-MCU REF_CLK confirmed; CycloneTCP polling/IRQ model open |
| 14 | Configure protocol timer only if UART IDLE is insufficient | Provisional |
| 15 | Allocate DMA after instances are known | Unresolved; run CubeMX conflict check |
| 16 | Configure NVIC and FreeRTOS-compatible priority grouping | Relative classes defined; numeric values provisional |
| 17 | Configure FreeRTOS static allocation and exactly five application tasks | Architecture confirmed; generated object sizes/stacks provisional |
| 18 | Add CycloneTCP only when generated inventory can be audited | Must remain provisional until generation |
| 19 | Keep ESP32 application functions and Master USB CDC disabled | USART1 remains prepared; ESP32 rail and all Version 1 ESP32 workflows remain disabled |
| 20 | Apply linker sections and application origin outside CubeMX as needed | Origin `0x08010000` confirmed; SRAM placement provisional |
| 21 | Generate code and audit every task, object, IRQ, DMA, buffer, heap, stack, and pin | Mandatory before approval |
| 22 | Inspect linker map and measure stack/RAM/timing on target | Mandatory before approval |

## 21. Conflict and blocker report

| Issue | Affected Resource | Severity | Blocks `.ioc` Creation? | Blocks Driver Bring-up? | Blocks Integration? | Required Resolution |
|---|---|---|---|---|---|---|
| LSE source-mode mismatch | RCC/RTC | Critical | Yes | Yes | Yes | Resolved: external 32.768-kHz source requires and uses bypass mode |
| PE0 LoRa DIO1 missing | SX1262/EXTI0 | Critical | Yes | Yes | Yes | Resolved: PE0 GPIO_EXTI0, NVIC, and handler are generated |
| PD12 SHT31 reset missing | SHT31 recovery | High | Yes | Partly | Yes | Resolved: PD12 is generated and initializes high |
| PE3 and PE5 chip selects initialize low | Shared SPI2 devices | Critical | Yes | Yes | Yes | Resolved: both active-low chip selects initialize high |
| Shared SPI2 ownership absent from earlier architecture | SPI2/W25Q32/SX1262 | Critical | No | Yes | Yes | Resolved by passive Shared SPI2 Bus Module and static priority-inheritance mutex |
| SPI2 current 21 MHz may exceed common-device limit | Shared SPI2 | High | No | Yes | Yes | Resolved provisionally: generated speed is approximately 10.5 MHz; final hardware validation remains required |
| USART6 DMA/IRQ absent | Local UART | High | No | Yes | Yes | Resolved: conflict-free DMA2 RX/TX and USART6/DMA IRQs are generated |
| Internal IWDG enabled contrary to external-watchdog architecture | Reset supervision | High | Yes | Yes | Yes | Resolved: IWDG and WWDG are disabled |
| USART1/ESP32 scope ambiguity | Pins/IRQ/power | Medium | Yes | No | Yes | Resolved: USART1 is prepared, while the ESP32 rail and all Version 1 ESP32 application functions remain disabled |
| Ethernet polling/IRQ model not selected for CycloneTCP | Network | Medium | No | No | Yes | Select after generated CycloneTCP driver review |
| CycloneTCP generated inventory absent | Network RAM/tasks | Medium | No | No for skeleton | Yes | Generate then inventory resources; measure 49,152-byte envelope |
| SRAM region allocation provisional | DMA/linker | Medium | No | No for CPU-only skeleton | Yes | Generate DMA inventory and linker map; assign sections |
| LoRa airtime/range measurement pending | Radio | Medium | No | No for pin/driver skeleton | Yes | Profile is frozen; measure four-node 10-second feasibility and range |
| RS-485 timing measurement pending | Wired bus | Medium | No | Driver skeleton only | Yes | 115200 8E1 is frozen; measure timeout/frame margins and sensor response |
| Numeric task/IRQ priorities and stacks open | RTOS | Low initially | No | No | Yes | Measure latency and high-water behavior |
| Bootloader compiled size unproven | Internal Flash | Medium | No | No for application skeleton | Yes | Build/map bootloader within sectors 0..3 and prove end address does not exceed `0x0800FFFF` |

Schematic and CubeMX evidence now expose the correction items above. No MCU alternate-function collision is visible in the reported pin set, and current DMA1 assignments do not conflict. USART6 DMA2 selection and PE0 EXTI0/NVIC remain to be completed and regenerated for verification.

## 22. User decision list

Only decisions that cannot be resolved from current repository evidence are listed:

1. **Confirm any board assembly variants or fitted-but-disabled options.**
   - Why required: ESP32, USB, optional IRQs, RF controls, or alternate components can change pin constraints even when disabled in Version 1.
   - Recommended: identify the exact production assembly variant and mark every DNP option.
   - Consequence: unresolved fitted options can create hidden pin, pull, power, or EXTI conflicts.

2. **Approve the final common SPI2 clock after checking the exact E22/SX1262 limit.**
   - Why required: current CubeMX reports 21 MHz, while both W25Q32 and E22/SX1262 share one bus profile unless the module safely switches profiles per transaction.
   - Recommended: begin at approximately 10.5 MHz, then increase only after both device limits and signal integrity are verified.
   - Consequence: an excessive clock can make radio or Flash transactions unreliable; a conservative clock affects throughput but not architecture.

All other open values—numeric priorities, stack sizes, DMA choices where optional, CycloneTCP usage, communication timing, and final SRAM placement—should be derived, generated, or measured rather than selected arbitrarily by the user.

## Fitted but not enabled in Version 1

- ESP32 application support: disabled and not allocated to a runtime subsystem; USART1 remains generated only as a prepared interface and the ESP32 rail remains off.
- USB CDC hardware, if fitted: disabled on the Master; no USB middleware, endpoints, buffers, interrupts, or application task.
- STM32 CRC peripheral: disabled unless a later measured implementation deliberately uses it; current integrity contracts permit software CRC.
- STM32 internal watchdogs: IWDG and WWDG are disabled for Version 1; STWD100 is the sole approved watchdog mechanism.

## Baseline conclusion

The appendix now contains the hardware-confirmed application pin map, external-LSE bypass decision, prepared-but-unused USART1 decision, shared-SPI2 ownership model, clock topology, storage part, peripheral instances, and safe startup requirements. The generated sources confirm PE0 EXTI0, PD12 reset-high startup, deasserted SPI chip selects, USART6 DMA/IRQ, disabled CRC and internal watchdogs, and the provisional 10.5-Mbit/s SPI2 speed. Final readiness still requires the approved FreeRTOS runtime resources, a clean generated-project build, and linker-map review.
