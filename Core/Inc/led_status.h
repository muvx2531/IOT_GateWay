#ifndef LED_STATUS_H
#define LED_STATUS_H

#include <stdint.h>

typedef enum
{
  LED_STATUS_STARTUP = 0,
  LED_STATUS_NETWORK_WAIT,
  LED_STATUS_RUNNING,
  LED_STATUS_OTA_BUSY,
  LED_STATUS_DEGRADED,
  LED_STATUS_FATAL
} LedStatusState;

void LedStatus_Init(uint32_t nowMs);
void LedStatus_SetState(LedStatusState state, uint32_t nowMs);
LedStatusState LedStatus_GetState(void);
void LedStatus_Process(uint32_t nowMs);

#endif
