#include "w25q32.h"

#include "main.h"

#define CMD_JEDEC_ID      0x9FU
#define CMD_STATUS_1      0x05U
#define CMD_STATUS_2      0x35U
#define CMD_UNIQUE_ID     0x4BU
#define CMD_READ          0x03U
#define CMD_WRITE_ENABLE  0x06U
#define CMD_PAGE_PROGRAM  0x02U
#define CMD_SECTOR_ERASE  0x20U
#define IO_TIMEOUT_MS     100U

static void Select(void)
{
  HAL_GPIO_WritePin(W25Q32_CS_GPIO_Port, W25Q32_CS_Pin, GPIO_PIN_RESET);
}

static void Deselect(void)
{
  HAL_GPIO_WritePin(W25Q32_CS_GPIO_Port, W25Q32_CS_Pin, GPIO_PIN_SET);
}

static HAL_StatusTypeDef ReadCommand(SPI_HandleTypeDef *spi, uint8_t command,
                                     uint8_t *data, uint16_t length)
{
  HAL_StatusTypeDef status;
  Select();
  status = HAL_SPI_Transmit(spi, &command, 1U, IO_TIMEOUT_MS);
  if(status == HAL_OK)
  {
    status = HAL_SPI_Receive(spi, data, length, IO_TIMEOUT_MS);
  }
  Deselect();
  return status;
}

static HAL_StatusTypeDef WriteEnable(SPI_HandleTypeDef *spi)
{
  uint8_t command = CMD_WRITE_ENABLE;
  HAL_StatusTypeDef status;
  Select();
  status = HAL_SPI_Transmit(spi, &command, 1U, IO_TIMEOUT_MS);
  Deselect();
  return status;
}

HAL_StatusTypeDef W25Q32_WaitReady(SPI_HandleTypeDef *spi, uint32_t timeoutMs)
{
  uint32_t start = HAL_GetTick();
  uint8_t statusRegister;
  HAL_StatusTypeDef status;
  do
  {
    status = ReadCommand(spi, CMD_STATUS_1, &statusRegister, 1U);
    if(status != HAL_OK) return status;
    if((statusRegister & 0x01U) == 0U) return HAL_OK;
  } while((HAL_GetTick() - start) < timeoutMs);
  return HAL_TIMEOUT;
}

HAL_StatusTypeDef W25Q32_Read(SPI_HandleTypeDef *spi, uint32_t address,
                             uint8_t *data, uint32_t length)
{
  uint8_t command[4];
  HAL_StatusTypeDef status;
  if((spi == NULL) || (data == NULL) || (length == 0U) ||
     (address >= W25Q32_CAPACITY_BYTES) ||
     (length > (W25Q32_CAPACITY_BYTES - address))) return HAL_ERROR;

  command[0] = CMD_READ;
  command[1] = (uint8_t)(address >> 16);
  command[2] = (uint8_t)(address >> 8);
  command[3] = (uint8_t)address;
  Select();
  status = HAL_SPI_Transmit(spi, command, sizeof(command), IO_TIMEOUT_MS);
  if(status == HAL_OK)
  {
    while(length > 0U)
    {
      uint16_t chunk = (length > UINT16_MAX) ? UINT16_MAX : (uint16_t)length;
      status = HAL_SPI_Receive(spi, data, chunk, IO_TIMEOUT_MS);
      if(status != HAL_OK) break;
      data += chunk;
      length -= chunk;
    }
  }
  Deselect();
  return status;
}

HAL_StatusTypeDef W25Q32_Program(SPI_HandleTypeDef *spi, uint32_t address,
                                const uint8_t *data, uint32_t length)
{
  uint8_t command[4];
  if((spi == NULL) || (data == NULL) || (length == 0U) ||
     (address >= W25Q32_CAPACITY_BYTES) ||
     (length > (W25Q32_CAPACITY_BYTES - address))) return HAL_ERROR;

  while(length > 0U)
  {
    uint32_t chunk = W25Q32_PAGE_SIZE - (address % W25Q32_PAGE_SIZE);
    HAL_StatusTypeDef status;
    if(chunk > length) chunk = length;
    status = WriteEnable(spi);
    if(status != HAL_OK) return status;
    command[0] = CMD_PAGE_PROGRAM;
    command[1] = (uint8_t)(address >> 16);
    command[2] = (uint8_t)(address >> 8);
    command[3] = (uint8_t)address;
    Select();
    status = HAL_SPI_Transmit(spi, command, sizeof(command), IO_TIMEOUT_MS);
    if(status == HAL_OK)
      status = HAL_SPI_Transmit(spi, (uint8_t *)data, (uint16_t)chunk, IO_TIMEOUT_MS);
    Deselect();
    if(status != HAL_OK) return status;
    status = W25Q32_WaitReady(spi, 20U);
    if(status != HAL_OK) return status;
    address += chunk;
    data += chunk;
    length -= chunk;
  }
  return HAL_OK;
}

HAL_StatusTypeDef W25Q32_EraseSector(SPI_HandleTypeDef *spi, uint32_t address)
{
  uint8_t command[4];
  HAL_StatusTypeDef status;
  if((spi == NULL) || (address >= W25Q32_CAPACITY_BYTES) ||
     ((address % W25Q32_SECTOR_SIZE) != 0U)) return HAL_ERROR;
  status = WriteEnable(spi);
  if(status != HAL_OK) return status;
  command[0] = CMD_SECTOR_ERASE;
  command[1] = (uint8_t)(address >> 16);
  command[2] = (uint8_t)(address >> 8);
  command[3] = (uint8_t)address;
  Select();
  status = HAL_SPI_Transmit(spi, command, sizeof(command), IO_TIMEOUT_MS);
  Deselect();
  if(status != HAL_OK) return status;
  return W25Q32_WaitReady(spi, 3000U);
}

HAL_StatusTypeDef W25Q32_ReadInfo(SPI_HandleTypeDef *spi, W25Q32_Info *info)
{
  uint8_t jedec[3];
  uint8_t uniqueCommand[5] = {CMD_UNIQUE_ID, 0U, 0U, 0U, 0U};
  HAL_StatusTypeDef status;
  if((spi == NULL) || (info == NULL)) return HAL_ERROR;
  Deselect();
  status = ReadCommand(spi, CMD_JEDEC_ID, jedec, sizeof(jedec));
  if(status != HAL_OK) return status;
  info->manufacturerId = jedec[0];
  info->memoryType = jedec[1];
  info->capacityId = jedec[2];
  status = ReadCommand(spi, CMD_STATUS_1, &info->statusRegister1, 1U);
  if(status != HAL_OK) return status;
  status = ReadCommand(spi, CMD_STATUS_2, &info->statusRegister2, 1U);
  if(status != HAL_OK) return status;
  Select();
  status = HAL_SPI_Transmit(spi, uniqueCommand, sizeof(uniqueCommand), IO_TIMEOUT_MS);
  if(status == HAL_OK)
    status = HAL_SPI_Receive(spi, info->uniqueId, sizeof(info->uniqueId), IO_TIMEOUT_MS);
  Deselect();
  return status;
}
