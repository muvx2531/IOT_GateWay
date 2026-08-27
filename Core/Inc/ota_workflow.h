#ifndef OTA_WORKFLOW_H
#define OTA_WORKFLOW_H

#include "ota_service.h"
#include "stm32f4xx_hal.h"

#include <stdbool.h>
#include <stdint.h>

typedef enum
{
  OTA_WORKFLOW_OK = 0,
  OTA_WORKFLOW_BAD_SLOT,
  OTA_WORKFLOW_BOUNDS,
  OTA_WORKFLOW_IO,
  OTA_WORKFLOW_CRC_MISMATCH
} OtaWorkflowStatus;

typedef struct
{
  bool hasManifest;
  uint32_t state;       /* 0xFFFFFFFC=VALID, 0xFFFFFFFE=WRITING, 0xFFFFFFF8=INVALID */
  uint16_t major, minor, patch;
  uint32_t imageSize;
  uint32_t imageCrc;
} OtaManifestSummary;

void OtaWorkflow_Init(SPI_HandleTypeDef *spi);

/* Read-only manifest decode -- same 48-byte format the bootloader reads.
   hasManifest is false when the sector doesn't hold a validly-encoded
   manifest at all (erased, or magic/CRC mismatch), which is exactly the
   safe non-installable state left behind by a not-yet-finished upload. */
OtaWorkflowStatus OtaWorkflow_ReadManifestSummary(OtaSlot slot, OtaManifestSummary *out);

/* Erases only the manifest sector plus the sectors the declared image size
   needs (not the whole 960-KiB slot - see docs/07's "erase only the
   selected slot" scoped to what an upload actually needs). Its manifest
   sector is left erased (fails the bootloader's magic/CRC check, i.e.
   non-installable) until OtaWorkflow_FinishUpload() commits a verified
   manifest. Services the watchdog between sectors, since a full-image erase
   can otherwise run long enough to starve it on this single-task build. */
OtaWorkflowStatus OtaWorkflow_BeginUpload(OtaSlot slot, uint32_t imageSize);

/* Programs one chunk (<=256 bytes) at the given image-relative offset and
   reads it back to verify -- same page semantics as the bootloader's own
   BootStorage_WriteImage. */
OtaWorkflowStatus OtaWorkflow_WriteChunk(OtaSlot slot, uint32_t offset,
                                        const uint8_t *data, uint16_t length);

/* Reads back the complete image, computes CRC-32/ISO-HDLC, compares it
   against expectedCrc, and -- only on a match -- programs and verifies a
   VALID manifest in the exact 48-byte format the bootloader reads
   (Bootloader_IOT_Gateway/Core/Src/boot_storage.c). */
OtaWorkflowStatus OtaWorkflow_FinishUpload(OtaSlot slot, uint32_t imageSize,
                                          uint32_t expectedCrc, uint16_t major,
                                          uint16_t minor, uint16_t patch,
                                          const uint8_t buildId[16]);

/* Writes a persistent Boot Request record (INSTALL_SLOT_A/B) at W25Q32
   0x000000/0x001000 for the bootloader to consume on the next reset, then
   triggers a controlled MCU reset. Does not return on success -- the caller
   should have already sent its HTTP response and flushed the connection. */
void OtaWorkflow_RequestInstallAndReset(OtaSlot slot);

#endif
