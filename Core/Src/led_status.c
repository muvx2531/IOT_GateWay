#include "led_status.h"

#include <stdbool.h>
#include "main.h"

static LedStatusState currentState = LED_STATUS_STARTUP;
static uint32_t stateEpochMs;

static bool IsPulseActive(uint32_t phaseMs, const uint16_t *edges,
                          uint32_t edgeCount)
{
  uint32_t i;
  for(i = 0U; i < edgeCount; i += 2U)
  {
    if((phaseMs >= edges[i]) && (phaseMs < edges[i + 1U])) return true;
  }
  return false;
}

void LedStatus_Init(uint32_t nowMs)
{
  currentState = LED_STATUS_STARTUP;
  stateEpochMs = nowMs;
  HAL_GPIO_WritePin(LED_Blink_GPIO_Port, LED_Blink_Pin, GPIO_PIN_RESET);
}

void LedStatus_SetState(LedStatusState state, uint32_t nowMs)
{
  if(state != currentState)
  {
    currentState = state;
    stateEpochMs = nowMs;
    HAL_GPIO_WritePin(LED_Blink_GPIO_Port, LED_Blink_Pin, GPIO_PIN_RESET);
  }
}

LedStatusState LedStatus_GetState(void)
{
  return currentState;
}

void LedStatus_Process(uint32_t nowMs)
{
  static const uint16_t startupEdges[] = {0U, 100U, 200U, 300U, 400U, 500U};
  static const uint16_t networkEdges[] = {0U, 120U};
  static const uint16_t runningEdges[] = {0U, 90U, 180U, 270U};
  static const uint16_t degradedEdges[] = {0U, 300U, 600U, 900U};
  uint32_t elapsed = nowMs - stateEpochMs;
  uint32_t phase;
  bool ledOn = false;

  switch(currentState)
  {
    case LED_STATUS_STARTUP:
      phase = elapsed % 1500U;
      ledOn = IsPulseActive(phase, startupEdges,
                            sizeof(startupEdges) / sizeof(startupEdges[0]));
      break;

    case LED_STATUS_NETWORK_WAIT:
      phase = elapsed % 2000U;
      ledOn = IsPulseActive(phase, networkEdges,
                            sizeof(networkEdges) / sizeof(networkEdges[0]));
      break;

    case LED_STATUS_RUNNING:
      phase = elapsed % 2000U;
      ledOn = IsPulseActive(phase, runningEdges,
                            sizeof(runningEdges) / sizeof(runningEdges[0]));
      break;

    case LED_STATUS_OTA_BUSY:
      ledOn = ((elapsed % 200U) < 100U);
      break;

    case LED_STATUS_DEGRADED:
      phase = elapsed % 3000U;
      ledOn = IsPulseActive(phase, degradedEdges,
                            sizeof(degradedEdges) / sizeof(degradedEdges[0]));
      break;

    case LED_STATUS_FATAL:
    default:
      ledOn = ((elapsed % 120U) < 60U);
      break;
  }

  HAL_GPIO_WritePin(LED_Blink_GPIO_Port, LED_Blink_Pin,
                   ledOn ? GPIO_PIN_SET : GPIO_PIN_RESET);
}
