# CubeMX Post-Generation Checklist

เอกสารนี้เป็น baseline สำหรับโปรเจกต์ `IOT_GateWay` หลัง Generate Code จาก
STM32CubeMX ใช้กับ STM32F407VETx และ standalone application ที่เริ่มจาก
`0x08000000` ในช่วง hardware bring-up

## 1. ตรวจ target และ linker ก่อนแก้โค้ด

- MCU ต้องเป็น `STM32F407VETx` ตรงกับชิปจริง
- Startup file ต้องเป็น `startup_stm32f407vetx.s`
- Linker ต้องเป็น `STM32F407VETX_FLASH.ld`
- ช่วง standalone bring-up ต้องกำหนด Flash เป็น:

  ```text
  FLASH ORIGIN = 0x08000000, LENGTH = 512K
  RAM   ORIGIN = 0x20000000, LENGTH = 128K
  CCMRAM ORIGIN = 0x10000000, LENGTH = 64K
  ```

- ห้ามใช้ linker/application offset ของ bootloader จนกว่า standalone hardware
  test จะผ่านครบ

## 2. ทำ Clean Build จากศูนย์

- หลัง Generate ให้ Clean project ก่อน Build ทุกครั้ง
- ห้ามใช้ผล incremental build เป็น baseline เพราะ object เก่าอาจซ่อน
  configuration error ได้
- Build ต้อง compile source ทั้งหมดใหม่และจบด้วย exit code 0
- ตรวจ ELF/map ว่า vector table และ code เริ่มที่ `0x08000000`

## 3. FreeRTOS และ CycloneCommon

โปรเจกต์นี้ใช้ FreeRTOS จึงต้องทำให้ CycloneCommon เลือก FreeRTOS port จริง
ไม่ใช่ `os_port_none.h`

- ต้องมี define `RTE_RTOS_FreeRTOS_CORE` ในทุก build configuration
- ตรวจ include path ให้ตรงกับ CMSIS-RTOS version ที่ CubeMX generate
- ต้อง compile `os_port_freertos.c`
- ถ้าเห็น type conflict ของ `OsMutex`, `OsSemaphore`, `OsEvent` หรือ warning
  `control reaches end of non-void function` ให้ตรวจ OS-port selection ก่อน
  ห้ามแก้ด้วยการเติม return ที่ปลายฟังก์ชัน เพราะไม่ใช่สาเหตุจริง

## 4. UART6 baseline

- USART6 ใช้ `PC6 = TX`, `PC7 = RX`
- รูปแบบ `115200, 8 data bits, no parity, 1 stop bit`
- การต่อ ST-LINK VCP:
  - VCP RX -> PC6 / USART6_TX
  - VCP TX -> PC7 / USART6_RX
  - GND -> Board GND
- Firmware bring-up ต้องส่ง startup banner และ heartbeat ต่อเนื่อง
- ต้องยืนยันทั้งข้อมูลที่รับผ่าน COM port และ register USART6 เมื่อจำเป็น

## 5. PD15 / Ethernet PHY power sequencing

`PD15 / On_3v3_Per` เป็น enable ของไฟเลี้ยง LAN8742 และต้อง High ก่อนเริ่ม
Ethernet ทุกครั้ง

- CubeMX generate ค่าเริ่มต้น PD15 เป็น Low ซึ่งไม่เหมาะกับบอร์ดนี้
- แยก `On_3v3_Per_Pin` ออกจากกลุ่ม output ที่เขียน Low ใน `MX_GPIO_Init()`
- เขียน PD15 High ใน `MX_GPIO_Init()` ก่อนเรียก Ethernet initialization
- รออย่างน้อย 20 ms ก่อนเริ่มเข้าถึง PHY/MDIO

## 6. Ethernet driver

ห้ามใช้ `MX_ETH_Init()`/HAL_ETH เป็น data path หลักของบอร์ดนี้ เนื่องจากเคยพบ
อาการ HAL รายงานส่งสำเร็จ แต่ frame ไม่ออกบนสาย

ใช้ CycloneTCP native STM32F4 driver ดังนี้:

- ไม่เรียก `MX_ETH_Init()`
- เรียก `netInit()` ภายใน RTOS task หลัง scheduler เริ่มแล้ว
- ตั้ง MAC driver เป็น `stm32f4xxEthDriver`
- ตั้ง PHY driver เป็น `lan8742PhyDriver`
- ตั้ง RMII GPIO hook ให้ตรงกับบอร์ด:
  - PA1: REF_CLK
  - PA2: MDIO
  - PA7: CRS_DV
  - PB11: TX_EN
  - PB12: TXD0
  - PB13: TXD1
  - PC1: MDC
  - PC4: RXD0
  - PC5: RXD1
- เพิ่ม bounded timeout ตอนรอ `ETH_DMABMR_SR` clear เพื่อไม่ให้ startup task
  ค้างตลอดไป
- default network task stack อย่างน้อย 512 words สำหรับ bring-up

ค่าทดสอบที่ยืนยันแล้ว:

```text
IPv4:  192.168.0.239/24
PC:    192.168.0.222/24
MAC:   02-AB-CD-EF-04-01
PHY:   LAN8742 ID 0007:C131
Ping:  0% loss
```

## 7. Hardware smoke tests ก่อนพัฒนา application

ให้ทดสอบตามลำดับ เพื่อแยกสาเหตุได้ง่าย:

1. UART6 startup banner และ heartbeat
2. PD15 เป็น High
3. W25Q32 ผ่าน SPI2; JEDEC ID ต้องเป็น `EF4016`
4. I2C1 scan พบ SHT31 ที่ `0x44`
5. SHT31 อ่าน temperature/humidity และ CRC ผ่าน
6. RNG สร้างค่าได้
7. RTC อ่านได้ เวลาเดินต่อ และรักษาค่าข้าม reset/flash ตามที่ออกแบบ
8. CycloneTCP link เปลี่ยนเป็น UP
9. PC เห็น ARP ของ `02-AB-CD-EF-04-01`
10. Ping `192.168.0.239` ต้องผ่านโดยไม่มี packet loss ใน baseline test

## 8. Watchdog ระหว่าง bring-up

- Internal IWDG/WWDG ต้องไม่ถูก CubeMX เปิดโดยไม่ตั้งใจ
- ตรวจทั้ง source และ Option Bytes; `WDG_SW` ต้องเป็น software mode
- `PA6 / Clr_WDT` เป็น external watchdog คนละตัวกับ MCU IWDG
- ถ้าเปิด external watchdog ต้อง service อย่างมีจังหวะใน task ที่ตรวจสุขภาพระบบจริง
  ไม่ควร toggle แบบไม่มีเงื่อนไขใน production
- หากอนาคตมี bootloader และ bootloader start IWDG แล้ว APP ต้อง reload ตั้งแต่
  `USER CODE BEGIN 1` และ service ต่อเนื่อง เพราะ IWDG ที่ start แล้วปิดไม่ได้

## 9. กฎเมื่อ Generate Code ซ้ำ

- เก็บ custom code ไว้ใน `USER CODE BEGIN/END` เท่าที่ทำได้
- หลัง Generate ให้ตรวจ diff ของ `main.c`, `main.h`, MSP, interrupt files,
  FreeRTOS config, `.cproject`, startup และ linker ทุกครั้ง
- ยืนยันว่า CubeMX ไม่ดึง PD15 กลับเป็น Low ก่อน Ethernet
- ยืนยันว่า CubeMX ไม่เพิ่ม `MX_ETH_Init()` กลับเข้า data path ของ CycloneTCP
- ยืนยัน Cyclone include paths, sources และ `RTE_RTOS_FreeRTOS_CORE`
- ทำ Clean Build และรัน hardware smoke tests ใหม่ก่อนรวม application feature

## 10. สิ่งที่ยังไม่ถือว่าผ่าน

รายการต่อไปนี้ต้องมี loopback fixture หรืออุปกรณ์ปลายทางก่อนทดสอบ:

- UART1
- UART2 / RS485
- LoRa
- ESP
- PLC inputs/outputs
- eFuse fault path

