#include "ota_workflow.h"

#include "app_crc.h"
#include "w25q32.h"
#include "main.h"

#include <string.h>

#define MANIFEST_SIZE           48U
#define MANIFEST_FORMAT         1U
#define MANIFEST_STATE_VALID    0xFFFFFFFCUL
#define READ_CHUNK              256U

/* Persistent Boot Request record -- must stay byte-identical to the
   bootloader's boot_workflow.c decoder (docs/phase2/06-storage-logging-time.md
   "Exact Persistent Binary Codec", 07-ota-bootloader-recovery.md). */
#define BOOT_REQUEST_SECTOR_A     0x00000000UL
#define BOOT_REQUEST_SECTOR_B     0x00001000UL
#define RECORD_TYPE_BOOT_REQUEST  1U
#define RECORD_FORMAT_VERSION     1U
#define HEADER_SIZE               64U
#define BOOT_REQUEST_PAYLOAD      32U

#define BOOT_REQUEST_INSTALL_SLOT_A  3U
#define BOOT_REQUEST_INSTALL_SLOT_B  4U

#define STATE_WRITING     0xFFFFFFFEUL
#define STATE_COMMITTED   0xFFFFFFFCUL

static SPI_HandleTypeDef *workflowSpi;

static uint16_t ReadU16(const uint8_t *data)
{
  return (uint16_t)data[0] | ((uint16_t)data[1] << 8);
}

static uint32_t ReadU32(const uint8_t *data)
{
  return (uint32_t)data[0] | ((uint32_t)data[1] << 8) |
         ((uint32_t)data[2] << 16) | ((uint32_t)data[3] << 24);
}

static void WriteU16(uint8_t *data, uint16_t value)
{
  data[0] = (uint8_t)value;
  data[1] = (uint8_t)(value >> 8);
}

static void WriteU32(uint8_t *data, uint32_t value)
{
  data[0] = (uint8_t)value;
  data[1] = (uint8_t)(value >> 8);
  data[2] = (uint8_t)(value >> 16);
  data[3] = (uint8_t)(value >> 24);
}

static bool IsAllZero(const uint8_t *data, uint32_t length)
{
  for (uint32_t i = 0U; i < length; ++i)
  {
    if (data[i] != 0U) return false;
  }
  return true;
}

static uint32_t SlotBase(OtaSlot slot)
{
  return (slot == OTA_SLOT_A) ? OTA_MASTER_SLOT_A_BASE : OTA_MASTER_SLOT_B_BASE;
}

void OtaWorkflow_Init(SPI_HandleTypeDef *spi)
{
  workflowSpi = spi;
}

OtaWorkflowStatus OtaWorkflow_BeginUpload(OtaSlot slot, uint32_t imageSize)
{
  uint32_t base;
  uint32_t eraseSpan;

  if ((slot != OTA_SLOT_A) && (slot != OTA_SLOT_B))
  {
    return OTA_WORKFLOW_BAD_SLOT;
  }
  if ((imageSize == 0U) || (imageSize > OTA_MASTER_MAX_IMAGE_SIZE))
  {
    return OTA_WORKFLOW_BOUNDS;
  }
  base = SlotBase(slot);
  /* Manifest sector (OTA_MASTER_IMAGE_OFFSET, 4 KiB) plus every sector the
     image spans - not the full 960-KiB slot. A full-slot erase (240
     sectors) can run long enough on this single-task build to starve the
     Clr_WDT service loop and trip the external watchdog mid-upload. */
  eraseSpan = OTA_MASTER_IMAGE_OFFSET +
              (((imageSize + W25Q32_SECTOR_SIZE - 1U) / W25Q32_SECTOR_SIZE) * W25Q32_SECTOR_SIZE);
  for (uint32_t offset = 0U; offset < eraseSpan; offset += W25Q32_SECTOR_SIZE)
  {
    if (W25Q32_EraseSector(workflowSpi, base + offset) != HAL_OK)
    {
      return OTA_WORKFLOW_IO;
    }
    /* Service the external watchdog between sectors - erase alone can still
       take multiple seconds for a large image. */
    HAL_GPIO_TogglePin(Clr_WDT_GPIO_Port, Clr_WDT_Pin);
  }
  return OTA_WORKFLOW_OK;
}

OtaWorkflowStatus OtaWorkflow_WriteChunk(OtaSlot slot, uint32_t offset,
                                        const uint8_t *data, uint16_t length)
{
  uint32_t base;
  uint8_t verify[256];

  if (!OtaService_IsImageRangeValid(slot, offset, length))
  {
    return OTA_WORKFLOW_BOUNDS;
  }
  base = SlotBase(slot) + OTA_MASTER_IMAGE_OFFSET + offset;
  if (W25Q32_Program(workflowSpi, base, data, length) != HAL_OK)
  {
    return OTA_WORKFLOW_IO;
  }
  if ((W25Q32_Read(workflowSpi, base, verify, length) != HAL_OK) ||
      (memcmp(data, verify, length) != 0))
  {
    return OTA_WORKFLOW_IO;
  }
  return OTA_WORKFLOW_OK;
}

OtaWorkflowStatus OtaWorkflow_FinishUpload(OtaSlot slot, uint32_t imageSize,
                                          uint32_t expectedCrc, uint16_t major,
                                          uint16_t minor, uint16_t patch,
                                          const uint8_t buildId[16])
{
  uint32_t base;
  uint32_t crc;
  uint32_t offset = 0U;
  uint8_t buffer[READ_CHUNK];
  uint8_t encoded[MANIFEST_SIZE] = {0};
  uint8_t verify[MANIFEST_SIZE];

  if ((slot != OTA_SLOT_A) && (slot != OTA_SLOT_B))
  {
    return OTA_WORKFLOW_BAD_SLOT;
  }
  if ((imageSize == 0U) || (imageSize > OTA_MASTER_MAX_IMAGE_SIZE))
  {
    return OTA_WORKFLOW_BOUNDS;
  }
  base = SlotBase(slot);

  /* Independently recompute the CRC over what was actually programmed and
     read back -- never trust the byte count/CRC claimed by the upload
     alone, matching the bootloader's own UPLOAD_FINISH re-validation. */
  crc = AppCrc32Start();
  while (offset < imageSize)
  {
    uint32_t chunk = imageSize - offset;
    if (chunk > sizeof(buffer)) chunk = sizeof(buffer);
    if (W25Q32_Read(workflowSpi, base + OTA_MASTER_IMAGE_OFFSET + offset,
                    buffer, chunk) != HAL_OK)
    {
      return OTA_WORKFLOW_IO;
    }
    crc = AppCrc32Update(crc, buffer, chunk);
    offset += chunk;
    /* Same watchdog-starvation risk as the erase loop for a large image. */
    HAL_GPIO_TogglePin(Clr_WDT_GPIO_Port, Clr_WDT_Pin);
  }
  crc = AppCrc32Finish(crc);
  if (crc != expectedCrc)
  {
    return OTA_WORKFLOW_CRC_MISMATCH;
  }

  memcpy(encoded, "MFW1", 4U);
  WriteU16(&encoded[4], MANIFEST_FORMAT);
  WriteU16(&encoded[6], MANIFEST_SIZE);
  WriteU16(&encoded[8], major);
  WriteU16(&encoded[10], minor);
  WriteU16(&encoded[12], patch);
  WriteU16(&encoded[14], 0U);
  WriteU32(&encoded[16], imageSize);
  WriteU32(&encoded[20], crc);
  if (buildId != NULL)
  {
    memcpy(&encoded[24], buildId, 16U);
  }
  WriteU32(&encoded[40], AppCrc32(encoded, 40U));
  WriteU32(&encoded[44], MANIFEST_STATE_VALID);

  if (W25Q32_Program(workflowSpi, base, encoded, sizeof(encoded)) != HAL_OK)
  {
    return OTA_WORKFLOW_IO;
  }
  if ((W25Q32_Read(workflowSpi, base, verify, sizeof(verify)) != HAL_OK) ||
      (memcmp(encoded, verify, sizeof(encoded)) != 0))
  {
    return OTA_WORKFLOW_IO;
  }
  return OTA_WORKFLOW_OK;
}

OtaWorkflowStatus OtaWorkflow_ReadManifestSummary(OtaSlot slot, OtaManifestSummary *out)
{
  uint32_t base;
  uint8_t encoded[MANIFEST_SIZE];

  memset(out, 0, sizeof(*out));
  if ((slot != OTA_SLOT_A) && (slot != OTA_SLOT_B))
  {
    return OTA_WORKFLOW_BAD_SLOT;
  }
  base = SlotBase(slot);
  if (W25Q32_Read(workflowSpi, base, encoded, sizeof(encoded)) != HAL_OK)
  {
    return OTA_WORKFLOW_IO;
  }
  if ((memcmp(encoded, "MFW1", 4U) != 0) ||
      (ReadU16(&encoded[4]) != MANIFEST_FORMAT) ||
      (ReadU16(&encoded[6]) != MANIFEST_SIZE) ||
      (ReadU16(&encoded[14]) != 0U) ||
      (ReadU32(&encoded[40]) != AppCrc32(encoded, 40U)))
  {
    return OTA_WORKFLOW_OK; /* hasManifest stays false: not a valid manifest. */
  }
  out->hasManifest = true;
  out->major = ReadU16(&encoded[8]);
  out->minor = ReadU16(&encoded[10]);
  out->patch = ReadU16(&encoded[12]);
  out->imageSize = ReadU32(&encoded[16]);
  out->imageCrc = ReadU32(&encoded[20]);
  out->state = ReadU32(&encoded[44]);
  return OTA_WORKFLOW_OK;
}

/* --- Boot Request record: mirrors Bootloader_IOT_Gateway/Core/Src/boot_workflow.c --- */

typedef struct
{
  uint32_t generation;
  uint16_t payloadLength;
  uint8_t payload[BOOT_REQUEST_PAYLOAD];
} DecodedRecord;

static bool ReadAndValidate(uint32_t sectorBase, DecodedRecord *out)
{
  uint8_t buffer[HEADER_SIZE + BOOT_REQUEST_PAYLOAD];

  if (W25Q32_Read(workflowSpi, sectorBase, buffer, sizeof(buffer)) != HAL_OK)
  {
    return false;
  }
  if ((memcmp(buffer, "WKF1", 4U) != 0) ||
      (ReadU16(&buffer[4]) != RECORD_TYPE_BOOT_REQUEST) ||
      (ReadU16(&buffer[6]) != RECORD_FORMAT_VERSION) ||
      (ReadU32(&buffer[8]) != sizeof(buffer)) ||
      (ReadU32(&buffer[12]) != BOOT_REQUEST_PAYLOAD) ||
      !IsAllZero(&buffer[20], 8U) ||
      (ReadU32(&buffer[28]) != AppCrc32(buffer, 28U)) ||
      (ReadU32(&buffer[32]) != STATE_COMMITTED) ||
      !IsAllZero(&buffer[40], 24U) ||
      (ReadU32(&buffer[36]) != AppCrc32(&buffer[HEADER_SIZE], BOOT_REQUEST_PAYLOAD)))
  {
    return false;
  }
  out->generation = ReadU32(&buffer[16]);
  out->payloadLength = BOOT_REQUEST_PAYLOAD;
  memcpy(out->payload, &buffer[HEADER_SIZE], BOOT_REQUEST_PAYLOAD);
  return true;
}

void OtaWorkflow_RequestInstallAndReset(OtaSlot slot)
{
  DecodedRecord recordA, recordB;
  bool validA = ReadAndValidate(BOOT_REQUEST_SECTOR_A, &recordA);
  bool validB = ReadAndValidate(BOOT_REQUEST_SECTOR_B, &recordB);
  uint32_t nextGeneration = 1U;
  uint32_t target = BOOT_REQUEST_SECTOR_A;
  uint8_t buffer[HEADER_SIZE + BOOT_REQUEST_PAYLOAD];
  uint8_t verify[HEADER_SIZE + BOOT_REQUEST_PAYLOAD];

  if (validA && validB)
  {
    bool aIsNewer = ((int32_t)(recordA.generation - recordB.generation)) >= 0;
    nextGeneration = (aIsNewer ? recordA.generation : recordB.generation) + 1U;
    target = aIsNewer ? BOOT_REQUEST_SECTOR_B : BOOT_REQUEST_SECTOR_A;
  }
  else if (validA)
  {
    nextGeneration = recordA.generation + 1U;
    target = BOOT_REQUEST_SECTOR_B;
  }
  else if (validB)
  {
    nextGeneration = recordB.generation + 1U;
    target = BOOT_REQUEST_SECTOR_A;
  }

  memset(buffer, 0, sizeof(buffer));
  memcpy(&buffer[0], "WKF1", 4U);
  WriteU16(&buffer[4], RECORD_TYPE_BOOT_REQUEST);
  WriteU16(&buffer[6], RECORD_FORMAT_VERSION);
  WriteU32(&buffer[8], sizeof(buffer));
  WriteU32(&buffer[12], BOOT_REQUEST_PAYLOAD);
  WriteU32(&buffer[16], nextGeneration);
  WriteU32(&buffer[28], AppCrc32(buffer, 28U));
  WriteU32(&buffer[32], STATE_WRITING);
  WriteU32(&buffer[HEADER_SIZE + 0U], nextGeneration);
  WriteU16(&buffer[HEADER_SIZE + 4U],
          (slot == OTA_SLOT_A) ? BOOT_REQUEST_INSTALL_SLOT_A : BOOT_REQUEST_INSTALL_SLOT_B);
  buffer[HEADER_SIZE + 6U] = (uint8_t)slot;
  WriteU32(&buffer[36], AppCrc32(&buffer[HEADER_SIZE], BOOT_REQUEST_PAYLOAD));

  if ((W25Q32_EraseSector(workflowSpi, target) != HAL_OK) ||
      (W25Q32_Program(workflowSpi, target, buffer, sizeof(buffer)) != HAL_OK) ||
      (W25Q32_Read(workflowSpi, target, verify, sizeof(buffer)) != HAL_OK) ||
      (memcmp(buffer, verify, sizeof(buffer)) != 0))
  {
    return; /* Leave the MCU running rather than reset into an unwritten request. */
  }
  WriteU32(&buffer[32], STATE_COMMITTED);
  if ((W25Q32_Program(workflowSpi, target + 32U, &buffer[32], 4U) != HAL_OK) ||
      (W25Q32_Read(workflowSpi, target + 32U, verify, 4U) != HAL_OK) ||
      (ReadU32(verify) != STATE_COMMITTED))
  {
    return;
  }

  /* TODO: route through a Supervisor task once one exists, per
     docs/phase2/07-ota-bootloader-recovery.md ("asks Supervisor for
     controlled reset"); no such task exists yet in this single-task build. */
  HAL_Delay(50U);
  NVIC_SystemReset();
}
