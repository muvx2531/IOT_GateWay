#ifndef OTA_SERVICE_H
#define OTA_SERVICE_H

#include <stdbool.h>
#include <stdint.h>

#define OTA_MASTER_SLOT_SIZE       0x000F0000UL
#define OTA_MASTER_IMAGE_OFFSET    0x00001000UL
#define OTA_MASTER_MAX_IMAGE_SIZE  0x00070000UL
#define OTA_MASTER_SLOT_A_BASE     0x00040000UL
#define OTA_MASTER_SLOT_B_BASE     0x00130000UL

/* Slot manifest, image size, and CRC protect OTA receive/install operations.
 * They are deliberately not prerequisites for Bootloader APP execution. */

typedef enum
{
  OTA_SLOT_A = 0,
  OTA_SLOT_B = 1
} OtaSlot;

typedef enum
{
  OTA_RUNTIME_UNAVAILABLE = 0,
  OTA_RUNTIME_READY,
  OTA_RUNTIME_BUSY,
  OTA_RUNTIME_FAULT
} OtaRuntimeState;

typedef struct
{
  OtaRuntimeState state;
  bool flashPresent;
  uint32_t jedecId;
  uint32_t operationId;
  uint32_t completedBytes;
  uint32_t totalBytes;
  OtaSlot selectedSlot;
  const char *phase;
  const char *detail;
} OtaStatusSnapshot;

void OtaService_Init(void);
void OtaService_GetStatus(OtaStatusSnapshot *snapshot);
bool OtaService_IsImageRangeValid(OtaSlot slot, uint32_t offset, uint32_t length);

/* Simple in-RAM progress reporting for the HTTP status API; not persisted --
   the durable outcome lives in the W25Q32 manifest/boot-request records. */
void OtaService_BeginOperation(OtaSlot slot, const char *phase);
void OtaService_UpdateProgress(uint32_t completedBytes, uint32_t totalBytes);
void OtaService_EndOperation(const char *phase, const char *detail, bool success);

#endif
