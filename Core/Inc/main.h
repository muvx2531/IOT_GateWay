/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.h
  * @brief          : Header for main.c file.
  *                   This file contains the common defines of the application.
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */

/* Define to prevent recursive inclusion -------------------------------------*/
#ifndef __MAIN_H
#define __MAIN_H

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "stm32f4xx_hal.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */

/* USER CODE END Includes */

/* Exported types ------------------------------------------------------------*/
/* USER CODE BEGIN ET */

/* USER CODE END ET */

/* Exported constants --------------------------------------------------------*/
/* USER CODE BEGIN EC */

/* USER CODE END EC */

/* Exported macro ------------------------------------------------------------*/
/* USER CODE BEGIN EM */

/* USER CODE END EM */

/* Exported functions prototypes ---------------------------------------------*/
void Error_Handler(void);

/* USER CODE BEGIN EFP */

/* USER CODE END EFP */

/* Private defines -----------------------------------------------------------*/
#define W25Q32_CS_Pin GPIO_PIN_3
#define W25Q32_CS_GPIO_Port GPIOE
#define LoRa_CS_Pin GPIO_PIN_5
#define LoRa_CS_GPIO_Port GPIOE
#define Clr_WDT_Pin GPIO_PIN_6
#define Clr_WDT_GPIO_Port GPIOA
#define RS485_DIR_Pin GPIO_PIN_0
#define RS485_DIR_GPIO_Port GPIOB
#define Enable_PLC_OUTPUT_Pin GPIO_PIN_2
#define Enable_PLC_OUTPUT_GPIO_Port GPIOB
#define LoRa_BSY_Flag_Pin GPIO_PIN_7
#define LoRa_BSY_Flag_GPIO_Port GPIOE
#define LoRa_RXEN_Pin GPIO_PIN_9
#define LoRa_RXEN_GPIO_Port GPIOE
#define LoRa_TXEN_Pin GPIO_PIN_11
#define LoRa_TXEN_GPIO_Port GPIOE
#define LoRa_RST_Pin GPIO_PIN_13
#define LoRa_RST_GPIO_Port GPIOE
#define PLC_OUTPUT_CH1_Pin GPIO_PIN_15
#define PLC_OUTPUT_CH1_GPIO_Port GPIOB
#define On_3v3_ESP_Pin GPIO_PIN_9
#define On_3v3_ESP_GPIO_Port GPIOD
#define User_button_Pin GPIO_PIN_11
#define User_button_GPIO_Port GPIOD
#define RST_SHT31_Pin GPIO_PIN_12
#define RST_SHT31_GPIO_Port GPIOD
#define On_3v3_Lora_Pin GPIO_PIN_13
#define On_3v3_Lora_GPIO_Port GPIOD
#define On_3v3_Per_Pin GPIO_PIN_15
#define On_3v3_Per_GPIO_Port GPIOD
#define MCU_DEBUG_TX_Pin GPIO_PIN_6
#define MCU_DEBUG_TX_GPIO_Port GPIOC
#define MCU_DEBUG_RX_Pin GPIO_PIN_7
#define MCU_DEBUG_RX_GPIO_Port GPIOC
#define eFuse_load_fault_Pin GPIO_PIN_8
#define eFuse_load_fault_GPIO_Port GPIOC
#define ESP32_RX_Pin GPIO_PIN_9
#define ESP32_RX_GPIO_Port GPIOA
#define ESP32_TX_Pin GPIO_PIN_10
#define ESP32_TX_GPIO_Port GPIOA
#define PLC_DriveOUT_Fault_Pin GPIO_PIN_10
#define PLC_DriveOUT_Fault_GPIO_Port GPIOC
#define eFuseON_Pin GPIO_PIN_12
#define eFuseON_GPIO_Port GPIOC
#define PLC_OUTPUT_CH2_Pin GPIO_PIN_1
#define PLC_OUTPUT_CH2_GPIO_Port GPIOD
#define PLC_OUTPUT_CH3_Pin GPIO_PIN_3
#define PLC_OUTPUT_CH3_GPIO_Port GPIOD
#define PLC_OUTPUT_RST_Pin GPIO_PIN_4
#define PLC_OUTPUT_RST_GPIO_Port GPIOB
#define PLC_OUTPUT_CH0_Pin GPIO_PIN_8
#define PLC_OUTPUT_CH0_GPIO_Port GPIOB
#define LoRa_EXTI_Pin GPIO_PIN_0
#define LoRa_EXTI_GPIO_Port GPIOE
#define LoRa_EXTI_EXTI_IRQn EXTI0_IRQn
#define LED_Blink_Pin GPIO_PIN_1
#define LED_Blink_GPIO_Port GPIOE

/* USER CODE BEGIN Private defines */

/* USER CODE END Private defines */

#ifdef __cplusplus
}
#endif

#endif /* __MAIN_H */
