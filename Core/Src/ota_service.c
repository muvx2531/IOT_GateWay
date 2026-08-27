#include "ota_service.h"

#include <string.h>
#include "main.h"
#include "w25q32.h"

extern SPI_HandleTypeDef hspi2;

static OtaStatusSnapshot status;

_Static_assert((OTA_MASTER_SLOT_A_BASE % 0x10000UL) == 0U,
               "Master Slot A must be 64-KiB aligned");
_Static_assert((OTA_MASTER_SLOT_B_BASE % 0x10000UL) == 0U,
               "Master Slot B must be 64-KiB aligned");
_Static_assert((OTA_MASTER_SLOT_B_BASE + OTA_MASTER_SLOT_SIZE) <= W25Q32_CAPACITY_BYTES,
               "Master OTA slots exceed W25Q32 capacity");
_Static_assert((OTA_MASTER_IMAGE_OFFSET + OTA_MASTER_MAX_IMAGE_SIZE) <= OTA_MASTER_SLOT_SIZE,
               "Master image envelope exceeds its physical slot");

void OtaService_Init(void)
{
  W25Q32_Info info;
  memset(&status, 0, sizeof(status));
  status.selectedSlot = OTA_SLOT_A;
  status.phase = "idle";
  status.detail = "Storage owner not started";

  if(W25Q32_ReadInfo(&hspi2, &info) == HAL_OK)
  {
    status.jedecId = ((uint32_t)info.manufacturerId << 16) |
                     ((uint32_t)info.memoryType << 8) | info.capacityId;
    status.flashPresent = (status.jedecId == W25Q32_EXPECTED_JEDEC);
  }

  if(status.flashPresent)
  {
    status.state = OTA_RUNTIME_READY;
    status.detail = "W25Q32 verified; ready for authenticated OTA upload";
  }
  else
  {
    status.state = OTA_RUNTIME_FAULT;
    status.detail = "W25Q32 identity check failed";
  }
}

void OtaService_GetStatus(OtaStatusSnapshot *snapshot)
{
  if(snapshot != NULL) *snapshot = status;
}

bool OtaService_IsImageRangeValid(OtaSlot slot, uint32_t offset, uint32_t length)
{
  uint32_t base;
  uint32_t end;
  if((slot != OTA_SLOT_A) && (slot != OTA_SLOT_B)) return false;
  if((length == 0U) || (offset >= OTA_MASTER_MAX_IMAGE_SIZE) ||
     (length > (OTA_MASTER_MAX_IMAGE_SIZE - offset))) return false;
  base = (slot == OTA_SLOT_A) ? OTA_MASTER_SLOT_A_BASE : OTA_MASTER_SLOT_B_BASE;
  end = base + OTA_MASTER_IMAGE_OFFSET + offset + length;
  return end <= (base + OTA_MASTER_SLOT_SIZE);
}

void OtaService_BeginOperation(OtaSlot slot, const char *phase)
{
  status.state = OTA_RUNTIME_BUSY;
  status.selectedSlot = slot;
  status.operationId++;
  status.completedBytes = 0U;
  status.totalBytes = 0U;
  status.phase = phase;
  status.detail = "";
}

void OtaService_UpdateProgress(uint32_t completedBytes, uint32_t totalBytes)
{
  status.completedBytes = completedBytes;
  status.totalBytes = totalBytes;
}

void OtaService_EndOperation(const char *phase, const char *detail, bool success)
{
  status.state = success ? OTA_RUNTIME_READY : OTA_RUNTIME_FAULT;
  status.phase = phase;
  status.detail = detail;
  if (success)
  {
    /* A fault state should stay visible until the next attempt; a
       successful terminal state is not itself an ongoing fault. */
    status.state = OTA_RUNTIME_READY;
  }
}
