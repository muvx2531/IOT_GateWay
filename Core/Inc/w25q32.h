#ifndef W25Q32_H
#define W25Q32_H

#include "stm32f4xx_hal.h"

#define W25Q32_CAPACITY_BYTES 0x00400000UL
#define W25Q32_PAGE_SIZE      256U
#define W25Q32_SECTOR_SIZE    4096U
#define W25Q32_EXPECTED_JEDEC 0xEF4016UL

typedef struct
{
  uint8_t manufacturerId;
  uint8_t memoryType;
  uint8_t capacityId;
  uint8_t statusRegister1;
  uint8_t statusRegister2;
  uint8_t uniqueId[8];
} W25Q32_Info;

HAL_StatusTypeDef W25Q32_ReadInfo(SPI_HandleTypeDef *spi, W25Q32_Info *info);
HAL_StatusTypeDef W25Q32_Read(SPI_HandleTypeDef *spi, uint32_t address,
                             uint8_t *data, uint32_t length);
HAL_StatusTypeDef W25Q32_Program(SPI_HandleTypeDef *spi, uint32_t address,
                                const uint8_t *data, uint32_t length);
HAL_StatusTypeDef W25Q32_EraseSector(SPI_HandleTypeDef *spi, uint32_t address);
HAL_StatusTypeDef W25Q32_WaitReady(SPI_HandleTypeDef *spi, uint32_t timeoutMs);

#endif
