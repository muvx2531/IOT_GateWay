# Hardware Bring-up Report — 2026-08-22

## เป้าหมายของวันนี้

สร้าง baseline ใหม่จากโปรเจกต์ STM32CubeMX ที่ compile ผ่าน ทดสอบฮาร์ดแวร์หลัก
โดยยังไม่ใช้ bootloader และยืนยันว่า CycloneTCP สามารถสื่อสารผ่าน Ethernet ได้จริง
ก่อนเริ่ม full project development ในวันถัดไป

โปรเจกต์ที่ใช้ทดสอบ:

```text
F:\ARM_work\F407_IOT_Gateway\IOT_GateWay
```

## ลำดับเหตุการณ์และการแก้ปัญหา

### 1. เริ่มใหม่จากโปรเจกต์ที่ Generate ด้วย CubeMX

- เปลี่ยนมาใช้โปรเจกต์ใหม่ที่ผู้ใช้สร้างและยืนยันว่า compile ผ่าน
- Target คือ `STM32F407VETx` ไม่ใช่ `STM32F407VGTx`
- ใช้ startup และ linker สำหรับ VETX
- Application แบบ standalone เริ่มที่ `0x08000000`
- ยังไม่รวม bootloader เพื่อแยกการทดสอบฮาร์ดแวร์ออกจาก boot flow

### 2. ปัญหา CycloneCommon/FreeRTOS หลัง Generate

อาการที่พบ:

```text
os_port_freertos.c: In function 'osCreateMutex':
warning: control reaches end of non-void function [-Wreturn-type]
```

แนวทางแก้ที่ผู้ใช้ระบุและยืนยันจากการสร้างโปรเจกต์ใหม่:

1. เพิ่ม compile-time symbol `RTE_RTOS_FreeRTOS_CORE`
2. ปิด implementation ของ `vApplicationGetIdleTaskMemory()` ใน
   `os_port_freertos.c` เพราะซ้ำกับ FreeRTOS/CubeMX configuration
3. ทำ Clean Build หลังแก้ configuration เพื่อไม่ให้ object เดิมซ่อนปัญหา

ข้อสรุป: warning ใน `osCreateMutex()` ไม่ได้แก้ด้วยการเติม `return` ที่ปลายฟังก์ชัน
แต่ต้องทำให้ CycloneCommon เลือก FreeRTOS port ที่ถูกต้องตั้งแต่ compile time

### 3. UART6

- UART6 ใช้ `PC6 = TX`, `PC7 = RX`, 115200 8N1
- ช่วงแรกมีข้อสงสัยว่า TX/RX ต่อสลับกัน
- ผู้ใช้สลับสายและทดสอบใหม่
- ยืนยัน startup banner และ heartbeat ผ่าน UART6 ได้

ผล: **PASS**

### 4. Watchdog และกรณี bootloader

- ตรวจแล้ว standalone APP นี้ไม่ได้เปิด STM32 IWDG/WWDG
- `PA6 / Clr_WDT` เป็น external watchdog และไม่ใช่ MCU IWDG
- ประเด็นสำคัญจากผู้ใช้: หาก bootloader เปิด IWDG ก่อน jump เข้า APP จะปิด IWDG
  จาก APP ไม่ได้
- เมื่อเพิ่ม bootloader ในอนาคต APP ต้องตรวจ reset/watchdog state และเริ่ม reload
  IWDG ตั้งแต่ช่วง `USER CODE BEGIN 1` ก่อน initialization ที่ใช้เวลานาน

ผลสำหรับ standalone baseline วันนี้: **IWDG/WWDG disabled**

### 5. PD15 และ LAN8742

- `PD15 / On_3v3_Per` เป็น enable ไฟเลี้ยงของ Ethernet PHY
- CubeMX ตั้ง output เริ่มต้นเป็น Low ซึ่งทำให้ LAN8742 ไม่มีไฟและ link ไม่ขึ้น
- แก้ให้ PD15 เป็น High ก่อนเริ่ม Ethernet และเว้นเวลาให้ rail/PHY พร้อม

ผล: PHY มีไฟและ link สามารถขึ้นได้

### 6. ปัญหา Ethernet/HAL Ethernet

ข้อมูลจากการทดสอบก่อนหน้าและโปรเจกต์อ้างอิงของอีกทีม:

- Hardware MCU, LAN8742, RMII, PD15, สาย และ PC ใช้งานได้
- HAL Ethernet สามารถรายงาน `HAL_OK` แต่ frame ไม่ออกบนสาย
- lwIP ที่อาศัย HAL Ethernet จึง ping ไม่ผ่าน
- Legacy firmware ที่ใช้ CycloneTCP และคุย register โดยตรงสามารถสื่อสารได้

แนวทางแก้ใน baseline นี้:

- ไม่ใช้ `MX_ETH_Init()`/HAL Ethernet เป็น network data path หลัก
- ใช้ CycloneTCP native STM32F4 MAC driver กับ LAN8742 PHY driver
- กำหนด RMII pins ให้ตรงกับบอร์ด
- เพิ่ม bounded timeout ระหว่างรอ Ethernet DMA software reset เพื่อป้องกัน task ค้าง
- เปิด PD15 ก่อนเริ่ม network stack

ค่าที่ใช้ทดสอบ:

```text
Gateway IPv4: 192.168.0.239/24
PC IPv4:      192.168.0.222/24
Gateway MAC:  02-AB-CD-EF-04-01
PHY ID:       0007:C131
```

ผล: link UP, ARP พบ MAC และ ping ผ่าน 6/6 ครั้ง (0% loss)

### 7. Hardware smoke-test results

| รายการ | ผลยืนยัน |
|---|---|
| UART6 PC6/PC7 | PASS |
| PD15 peripheral/Ethernet LDO | ON / PASS |
| W25Q32 ผ่าน SPI2 | JEDEC ID `EF4016` / PASS |
| SHT31 ผ่าน I2C1 | Address `0x44`, CRC และ sample ผ่าน |
| Hardware RNG | PASS |
| RTC | เวลาเดินต่อและรักษาค่าข้าม reset / PASS |
| FreeRTOS scheduler/task | PASS |
| CycloneTCP + LAN8742 | Link UP / PASS |
| Ethernet ping | 6/6, 0% loss / PASS |

## สิ่งที่ยังไม่ได้ถือว่าทดสอบผ่าน

รายการเหล่านี้ต้องมีอุปกรณ์ปลายทางหรือ test fixture ก่อน:

- UART1
- UART2 / RS-485
- LoRa/E22-SX1262
- ESP interface
- PLC inputs/outputs
- eFuse fault path
- Bootloader, application offset และ IWDG hand-off

## Baseline สำหรับเริ่ม full project development

- ใช้โปรเจกต์ `IOT_GateWay` ตัวเต็มเท่านั้น; โปรเจกต์ Lite ถูกถอดออกตามคำสั่ง
- Hardware bring-up วันนี้ใช้ standalone application ที่ `0x08000000`
- ก่อนเริ่มพัฒนา feature ต้องรักษา post-CubeMX fixes ได้แก่
  `RTE_RTOS_FreeRTOS_CORE`, การปิด duplicate idle-task memory hook, PD15 power
  sequencing และ CycloneTCP native Ethernet path
- ผลทดสอบวันนี้เป็น baseline อ้างอิง หาก full application ทำให้ peripheral ใดล้มเหลว
  ให้เปรียบเทียบกับชุด smoke test และ configuration ใน commit ของวันนี้ก่อน

## สถานะปิดงานวันนี้

Hardware หลักที่มีอุปกรณ์พร้อมทดสอบผ่านครบตามขอบเขต standalone bring-up
พร้อมใช้เป็นฐานเริ่ม full project development ในวันถัดไป โดยยังไม่มี bootloader
และยังไม่มีการประกาศว่ารายการที่ต้องใช้อุปกรณ์ปลายทางผ่านการทดสอบแล้ว
