/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Main program body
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
/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include "string.h"
#include "cmsis_os.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include <stdio.h>
#include "os_port.h"
#include "core/net.h"
#include "drivers/mac/stm32f4xx_eth_driver.h"
#include "network_service.h"
#include "ota_service.h"
#include "ota_workflow.h"
#include "auth_service.h"
#include "led_status.h"

/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
#define HWTEST_LAN8742_PHY_ADDRESS 0U
#define HWTEST_IP_ADDRESS          "192.168.0.239"
#define HWTEST_SUBNET_MASK         "255.255.255.0"
#define HWTEST_GATEWAY             "0.0.0.0"
#define HWTEST_MAC_ADDRESS         "02-AB-CD-EF-04-01"

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/

ETH_TxPacketConfig TxConfig;
ETH_DMADescTypeDef  DMARxDscrTab[ETH_RX_DESC_CNT]; /* Ethernet Rx DMA Descriptors */
ETH_DMADescTypeDef  DMATxDscrTab[ETH_TX_DESC_CNT]; /* Ethernet Tx DMA Descriptors */

ETH_HandleTypeDef heth;

I2C_HandleTypeDef hi2c1;
DMA_HandleTypeDef hdma_i2c1_rx;
DMA_HandleTypeDef hdma_i2c1_tx;

RNG_HandleTypeDef hrng;

RTC_HandleTypeDef hrtc;

SPI_HandleTypeDef hspi2;
DMA_HandleTypeDef hdma_spi2_rx;
DMA_HandleTypeDef hdma_spi2_tx;

UART_HandleTypeDef huart1;
UART_HandleTypeDef huart2;
UART_HandleTypeDef huart6;
DMA_HandleTypeDef hdma_usart2_rx;
DMA_HandleTypeDef hdma_usart2_tx;
DMA_HandleTypeDef hdma_usart6_rx;
DMA_HandleTypeDef hdma_usart6_tx;

osThreadId defaultTaskHandle;
/* USER CODE BEGIN PV */

/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_DMA_Init(void);
static void MX_ETH_Init(void) __attribute__((unused));
static void MX_RTC_Init(void);
static void MX_USART2_UART_Init(void);
static void MX_SPI2_Init(void);
static void MX_USART1_UART_Init(void);
static void MX_USART6_UART_Init(void);
static void MX_I2C1_Init(void);
static void MX_RNG_Init(void);
void StartDefaultTask(void const * argument);

/* USER CODE BEGIN PFP */
static void HwTest_Print(const char *text);
static uint32_t HwTest_ReadW25q32JedecId(void);
static uint8_t HwTest_Sht31Crc8(const uint8_t *data, uint32_t length);

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */

static void HwTest_Print(const char *text)
{
  HAL_UART_Transmit(&huart6, (uint8_t *) text, (uint16_t) strlen(text), 1000U);
}

static uint32_t HwTest_ReadW25q32JedecId(void)
{
  uint8_t command = 0x9FU;
  uint8_t id[3] = {0U, 0U, 0U};

  HAL_GPIO_WritePin(W25Q32_CS_GPIO_Port, W25Q32_CS_Pin, GPIO_PIN_RESET);
  if(HAL_SPI_Transmit(&hspi2, &command, 1U, 100U) == HAL_OK)
  {
    (void) HAL_SPI_Receive(&hspi2, id, sizeof(id), 100U);
  }
  HAL_GPIO_WritePin(W25Q32_CS_GPIO_Port, W25Q32_CS_Pin, GPIO_PIN_SET);

  return ((uint32_t) id[0] << 16) | ((uint32_t) id[1] << 8) | id[2];
}

static uint8_t HwTest_Sht31Crc8(const uint8_t *data, uint32_t length)
{
  uint8_t crc = 0xFFU;

  for(uint32_t i = 0U; i < length; i++)
  {
    crc ^= data[i];
    for(uint32_t bit = 0U; bit < 8U; bit++)
    {
      crc = (crc & 0x80U) ? (uint8_t) ((crc << 1) ^ 0x31U) : (uint8_t) (crc << 1);
    }
  }

  return crc;
}

/* Diagnostic hooks enabled in FreeRTOSConfig.h (configCHECK_FOR_STACK_OVERFLOW,
   configUSE_MALLOC_FAILED_HOOK) after a stack-overflow/heap-exhaustion bug
   went unreported: the affected task simply stopped running (observed via
   GDB as the CPU idling) with no log line and no fault. Per
   docs/phase2/01-freertos-runtime-design.md ("FreeRTOS assertions and
   stack-overflow hooks enter the bounded fatal path without ordinary serial
   logging or blocking operations"), this drives PE1 directly with the
   documented "Fatal fault" pattern (continuous 60 ms on / 60 ms off, see
   README's PE1 Status LED table) instead of the blocking HAL_UART_Transmit
   this file uses elsewhere for normal diagnostics - no library calls that
   assume a healthy stack/heap, no watchdog service, so the external
   watchdog provides the actual bounded reset. */
static void EnterFatalPath(void)
{
  for (;;)
  {
    HAL_GPIO_WritePin(LED_Blink_GPIO_Port, LED_Blink_Pin, GPIO_PIN_SET);
    for (volatile uint32_t i = 0; i < 2000000UL; i++) { }
    HAL_GPIO_WritePin(LED_Blink_GPIO_Port, LED_Blink_Pin, GPIO_PIN_RESET);
    for (volatile uint32_t i = 0; i < 2000000UL; i++) { }
  }
}

void vApplicationStackOverflowHook(TaskHandle_t xTask, char *pcTaskName)
{
  (void)xTask;
  (void)pcTaskName;
  EnterFatalPath();
}

void vApplicationMallocFailedHook(void)
{
  EnterFatalPath();
}

/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{

  /* USER CODE BEGIN 1 */

  /* USER CODE END 1 */

  /* MCU Configuration--------------------------------------------------------*/

  /* Reset of all peripherals, Initializes the Flash interface and the Systick. */
  HAL_Init();

  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* Configure the system clock */
  SystemClock_Config();

  /* USER CODE BEGIN SysInit */

  /* USER CODE END SysInit */

  /* Initialize all configured peripherals */
  MX_GPIO_Init();
  MX_DMA_Init();
  /* CycloneTCP configures the Ethernet MAC directly in the RTOS task. */
  MX_RTC_Init();
  MX_USART2_UART_Init();
  MX_SPI2_Init();
  MX_USART1_UART_Init();
  MX_USART6_UART_Init();
  MX_I2C1_Init();
  MX_RNG_Init();
  /* USER CODE BEGIN 2 */

  char report[96];
  uint32_t jedecId;
  uint32_t randomValue = 0U;
  RTC_TimeTypeDef rtcTime = {0};
  RTC_DateTypeDef rtcDate = {0};
  uint32_t i2cFound = 0U;
  uint8_t shtCommand[2] = {0x24U, 0x00U};
  uint8_t shtData[6] = {0U};

  /* Enable the peripheral/Ethernet 3V3 rail before hardware tests. */
  HAL_GPIO_WritePin(On_3v3_Per_GPIO_Port, On_3v3_Per_Pin, GPIO_PIN_SET);
  LedStatus_Init(HAL_GetTick());
  LedStatus_Process(HAL_GetTick());
  HAL_Delay(20U);

  HwTest_Print("\r\n[HWTEST] STM32F407 standalone start\r\n");
  HwTest_Print("[HWTEST] UART6 PC6/PC7 115200 8N1: PASS\r\n");
  HwTest_Print("[HWTEST] PD15 peripheral LDO: ON\r\n");

  jedecId = HwTest_ReadW25q32JedecId();
  (void) snprintf(report, sizeof(report),
      "[HWTEST] W25Q32 JEDEC ID: %06lX (%s)\r\n",
      (unsigned long) jedecId,
      (jedecId == 0xEF4016UL) ? "PASS" : "CHECK");
  HwTest_Print(report);

  if((HAL_I2C_Master_Transmit(&hi2c1, (0x44U << 1), shtCommand,
       sizeof(shtCommand), 100U) == HAL_OK))
  {
    HAL_Delay(20U);
    if((HAL_I2C_Master_Receive(&hi2c1, (0x44U << 1), shtData,
         sizeof(shtData), 100U) == HAL_OK) &&
       (HwTest_Sht31Crc8(&shtData[0], 2U) == shtData[2]) &&
       (HwTest_Sht31Crc8(&shtData[3], 2U) == shtData[5]))
    {
      uint32_t rawTemperature = ((uint32_t) shtData[0] << 8) | shtData[1];
      uint32_t rawHumidity = ((uint32_t) shtData[3] << 8) | shtData[4];
      int32_t temperatureCentiC = -4500 + (int32_t) ((17500UL * rawTemperature) / 65535UL);
      uint32_t humidityCentiPercent = (10000UL * rawHumidity) / 65535UL;
      (void) snprintf(report, sizeof(report),
          "[HWTEST] SHT31: %ld.%02ld C, %lu.%02lu %%RH (CRC PASS)\r\n",
          (long) (temperatureCentiC / 100),
          (long) ((temperatureCentiC < 0 ? -temperatureCentiC : temperatureCentiC) % 100),
          (unsigned long) (humidityCentiPercent / 100),
          (unsigned long) (humidityCentiPercent % 100));
    }
    else
    {
      (void) snprintf(report, sizeof(report), "[HWTEST] SHT31: READ/CRC FAIL\r\n");
    }
  }
  else
  {
    (void) snprintf(report, sizeof(report), "[HWTEST] SHT31: COMMAND FAIL\r\n");
  }
  HwTest_Print(report);

  if(HAL_RNG_GenerateRandomNumber(&hrng, &randomValue) == HAL_OK)
  {
    (void) snprintf(report, sizeof(report),
        "[HWTEST] RNG: %08lX (PASS)\r\n", (unsigned long) randomValue);
  }
  else
  {
    (void) snprintf(report, sizeof(report), "[HWTEST] RNG: FAIL\r\n");
  }
  HwTest_Print(report);

  if((HAL_RTC_GetTime(&hrtc, &rtcTime, RTC_FORMAT_BIN) == HAL_OK) &&
     (HAL_RTC_GetDate(&hrtc, &rtcDate, RTC_FORMAT_BIN) == HAL_OK))
  {
    (void) snprintf(report, sizeof(report),
        "[HWTEST] RTC: %02u:%02u:%02u date %02u/%02u/%02u (PASS)\r\n",
        rtcTime.Hours, rtcTime.Minutes, rtcTime.Seconds,
        rtcDate.Date, rtcDate.Month, rtcDate.Year);
  }
  else
  {
    (void) snprintf(report, sizeof(report), "[HWTEST] RTC: FAIL\r\n");
  }
  HwTest_Print(report);

  HwTest_Print("[HWTEST] I2C1 scan:");
  for(uint16_t address = 1U; address < 128U; address++)
  {
    if(HAL_I2C_IsDeviceReady(&hi2c1, (uint16_t) (address << 1), 1U, 5U) == HAL_OK)
    {
      (void) snprintf(report, sizeof(report), " 0x%02X", address);
      HwTest_Print(report);
      i2cFound++;
    }
  }
  (void) snprintf(report, sizeof(report), " (%lu found)\r\n", (unsigned long) i2cFound);
  HwTest_Print(report);

  /* Platform bootstrap is the only pre-scheduler W25Q32 reader. Runtime
     ownership transfers to the Storage + OTA task in the next milestone. */
  OtaService_Init();
  OtaWorkflow_Init(&hspi2);
  AuthService_Init(&hrng);

  /* USER CODE END 2 */

  /* USER CODE BEGIN RTOS_MUTEX */
  /* add mutexes, ... */
  /* USER CODE END RTOS_MUTEX */

  /* USER CODE BEGIN RTOS_SEMAPHORES */
  /* add semaphores, ... */
  /* USER CODE END RTOS_SEMAPHORES */

  /* USER CODE BEGIN RTOS_TIMERS */
  /* start timers, add new ones, ... */
  /* USER CODE END RTOS_TIMERS */

  /* USER CODE BEGIN RTOS_QUEUES */
  /* add queues, ... */
  /* USER CODE END RTOS_QUEUES */

  /* Create the thread(s) */
  /* definition and creation of defaultTask */
  /* 512 words (2 KiB) was too small: the OTA upload path's deep call chain
     (HandleOtaUpload -> OtaWorkflow_WriteChunk/FinishUpload -> W25Q32_Program/
     Read -> HAL SPI) plus its stacked local buffers (chunk[256], verify[256],
     buffer[256], etc.) overflowed it, corrupting adjacent memory and later
     HardFaulting inside FreeRTOS's PendSV context switch - confirmed via a
     live GDB session breaking on HardFault_Handler, whose backtrace showed
     "corrupt stack" at the next PendSV after an OTA upload. Normal GET
     requests never approached this depth, which is why only uploads crashed. */
  osThreadDef(defaultTask, StartDefaultTask, osPriorityNormal, 0, 2048);
  defaultTaskHandle = osThreadCreate(osThread(defaultTask), NULL);

  /* USER CODE BEGIN RTOS_THREADS */
  /* add threads, ... */
  /* USER CODE END RTOS_THREADS */

  /* Start scheduler */
  osKernelStart();

  /* We should never get here as control is now taken by the scheduler */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
  }
  /* USER CODE END 3 */
}

/**
  * @brief System Clock Configuration
  * @retval None
  */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  /** Configure the main internal regulator output voltage
  */
  __HAL_RCC_PWR_CLK_ENABLE();
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE|RCC_OSCILLATORTYPE_LSE;
  RCC_OscInitStruct.HSEState = RCC_HSE_ON;
  RCC_OscInitStruct.LSEState = RCC_LSE_BYPASS;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
  RCC_OscInitStruct.PLL.PLLM = 25;
  RCC_OscInitStruct.PLL.PLLN = 336;
  RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV2;
  RCC_OscInitStruct.PLL.PLLQ = 7;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV4;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV2;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_5) != HAL_OK)
  {
    Error_Handler();
  }
}

/**
  * @brief ETH Initialization Function
  * @param None
  * @retval None
  */
static void MX_ETH_Init(void)
{

  /* USER CODE BEGIN ETH_Init 0 */

  /* USER CODE END ETH_Init 0 */

   static uint8_t MACAddr[6];

  /* USER CODE BEGIN ETH_Init 1 */

  /* USER CODE END ETH_Init 1 */
  heth.Instance = ETH;
  MACAddr[0] = 0x00;
  MACAddr[1] = 0x80;
  MACAddr[2] = 0xE1;
  MACAddr[3] = 0x00;
  MACAddr[4] = 0x00;
  MACAddr[5] = 0x00;
  heth.Init.MACAddr = &MACAddr[0];
  heth.Init.MediaInterface = HAL_ETH_RMII_MODE;
  heth.Init.TxDesc = DMATxDscrTab;
  heth.Init.RxDesc = DMARxDscrTab;
  heth.Init.RxBuffLen = 1524;

  /* USER CODE BEGIN MACADDRESS */

  /* USER CODE END MACADDRESS */

  if (HAL_ETH_Init(&heth) != HAL_OK)
  {
    Error_Handler();
  }

  memset(&TxConfig, 0 , sizeof(ETH_TxPacketConfig));
  TxConfig.Attributes = ETH_TX_PACKETS_FEATURES_CSUM | ETH_TX_PACKETS_FEATURES_CRCPAD;
  TxConfig.ChecksumCtrl = ETH_CHECKSUM_IPHDR_PAYLOAD_INSERT_PHDR_CALC;
  TxConfig.CRCPadCtrl = ETH_CRC_PAD_INSERT;
  /* USER CODE BEGIN ETH_Init 2 */

  /* USER CODE END ETH_Init 2 */

}

/**
  * @brief I2C1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_I2C1_Init(void)
{

  /* USER CODE BEGIN I2C1_Init 0 */

  /* USER CODE END I2C1_Init 0 */

  /* USER CODE BEGIN I2C1_Init 1 */

  /* USER CODE END I2C1_Init 1 */
  hi2c1.Instance = I2C1;
  hi2c1.Init.ClockSpeed = 400000;
  hi2c1.Init.DutyCycle = I2C_DUTYCYCLE_2;
  hi2c1.Init.OwnAddress1 = 0;
  hi2c1.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
  hi2c1.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
  hi2c1.Init.OwnAddress2 = 0;
  hi2c1.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
  hi2c1.Init.NoStretchMode = I2C_NOSTRETCH_DISABLE;
  if (HAL_I2C_Init(&hi2c1) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN I2C1_Init 2 */

  /* USER CODE END I2C1_Init 2 */

}

/**
  * @brief RNG Initialization Function
  * @param None
  * @retval None
  */
static void MX_RNG_Init(void)
{

  /* USER CODE BEGIN RNG_Init 0 */

  /* USER CODE END RNG_Init 0 */

  /* USER CODE BEGIN RNG_Init 1 */

  /* USER CODE END RNG_Init 1 */
  hrng.Instance = RNG;
  if (HAL_RNG_Init(&hrng) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN RNG_Init 2 */

  /* USER CODE END RNG_Init 2 */

}

/**
  * @brief RTC Initialization Function
  * @param None
  * @retval None
  */
static void MX_RTC_Init(void)
{

  /* USER CODE BEGIN RTC_Init 0 */

  /* USER CODE END RTC_Init 0 */

  /* USER CODE BEGIN RTC_Init 1 */

  /* USER CODE END RTC_Init 1 */

  /** Initialize RTC Only
  */
  hrtc.Instance = RTC;
  hrtc.Init.HourFormat = RTC_HOURFORMAT_24;
  hrtc.Init.AsynchPrediv = 127;
  hrtc.Init.SynchPrediv = 255;
  hrtc.Init.OutPut = RTC_OUTPUT_DISABLE;
  hrtc.Init.OutPutPolarity = RTC_OUTPUT_POLARITY_HIGH;
  hrtc.Init.OutPutType = RTC_OUTPUT_TYPE_OPENDRAIN;
  if (HAL_RTC_Init(&hrtc) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN RTC_Init 2 */

  /* USER CODE END RTC_Init 2 */

}

/**
  * @brief SPI2 Initialization Function
  * @param None
  * @retval None
  */
static void MX_SPI2_Init(void)
{

  /* USER CODE BEGIN SPI2_Init 0 */

  /* USER CODE END SPI2_Init 0 */

  /* USER CODE BEGIN SPI2_Init 1 */

  /* USER CODE END SPI2_Init 1 */
  /* SPI2 parameter configuration*/
  hspi2.Instance = SPI2;
  hspi2.Init.Mode = SPI_MODE_MASTER;
  hspi2.Init.Direction = SPI_DIRECTION_2LINES;
  hspi2.Init.DataSize = SPI_DATASIZE_8BIT;
  hspi2.Init.CLKPolarity = SPI_POLARITY_LOW;
  hspi2.Init.CLKPhase = SPI_PHASE_1EDGE;
  hspi2.Init.NSS = SPI_NSS_SOFT;
  hspi2.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_4;
  hspi2.Init.FirstBit = SPI_FIRSTBIT_MSB;
  hspi2.Init.TIMode = SPI_TIMODE_DISABLE;
  hspi2.Init.CRCCalculation = SPI_CRCCALCULATION_DISABLE;
  hspi2.Init.CRCPolynomial = 10;
  if (HAL_SPI_Init(&hspi2) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN SPI2_Init 2 */

  /* USER CODE END SPI2_Init 2 */

}

/**
  * @brief USART1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_USART1_UART_Init(void)
{

  /* USER CODE BEGIN USART1_Init 0 */

  /* USER CODE END USART1_Init 0 */

  /* USER CODE BEGIN USART1_Init 1 */

  /* USER CODE END USART1_Init 1 */
  huart1.Instance = USART1;
  huart1.Init.BaudRate = 115200;
  huart1.Init.WordLength = UART_WORDLENGTH_8B;
  huart1.Init.StopBits = UART_STOPBITS_1;
  huart1.Init.Parity = UART_PARITY_NONE;
  huart1.Init.Mode = UART_MODE_TX_RX;
  huart1.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart1.Init.OverSampling = UART_OVERSAMPLING_16;
  if (HAL_UART_Init(&huart1) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN USART1_Init 2 */

  /* USER CODE END USART1_Init 2 */

}

/**
  * @brief USART2 Initialization Function
  * @param None
  * @retval None
  */
static void MX_USART2_UART_Init(void)
{

  /* USER CODE BEGIN USART2_Init 0 */

  /* USER CODE END USART2_Init 0 */

  /* USER CODE BEGIN USART2_Init 1 */

  /* USER CODE END USART2_Init 1 */
  huart2.Instance = USART2;
  huart2.Init.BaudRate = 115200;
  huart2.Init.WordLength = UART_WORDLENGTH_8B;
  huart2.Init.StopBits = UART_STOPBITS_1;
  huart2.Init.Parity = UART_PARITY_NONE;
  huart2.Init.Mode = UART_MODE_TX_RX;
  huart2.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart2.Init.OverSampling = UART_OVERSAMPLING_16;
  if (HAL_UART_Init(&huart2) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN USART2_Init 2 */

  /* USER CODE END USART2_Init 2 */

}

/**
  * @brief USART6 Initialization Function
  * @param None
  * @retval None
  */
static void MX_USART6_UART_Init(void)
{

  /* USER CODE BEGIN USART6_Init 0 */

  /* USER CODE END USART6_Init 0 */

  /* USER CODE BEGIN USART6_Init 1 */

  /* USER CODE END USART6_Init 1 */
  huart6.Instance = USART6;
  huart6.Init.BaudRate = 115200;
  huart6.Init.WordLength = UART_WORDLENGTH_8B;
  huart6.Init.StopBits = UART_STOPBITS_1;
  huart6.Init.Parity = UART_PARITY_NONE;
  huart6.Init.Mode = UART_MODE_TX_RX;
  huart6.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart6.Init.OverSampling = UART_OVERSAMPLING_16;
  if (HAL_UART_Init(&huart6) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN USART6_Init 2 */

  /* USER CODE END USART6_Init 2 */

}

/**
  * Enable DMA controller clock
  */
static void MX_DMA_Init(void)
{

  /* DMA controller clock enable */
  __HAL_RCC_DMA1_CLK_ENABLE();
  __HAL_RCC_DMA2_CLK_ENABLE();

  /* DMA interrupt init */
  /* DMA1_Stream0_IRQn interrupt configuration */
  HAL_NVIC_SetPriority(DMA1_Stream0_IRQn, 5, 0);
  HAL_NVIC_EnableIRQ(DMA1_Stream0_IRQn);
  /* DMA1_Stream3_IRQn interrupt configuration */
  HAL_NVIC_SetPriority(DMA1_Stream3_IRQn, 5, 0);
  HAL_NVIC_EnableIRQ(DMA1_Stream3_IRQn);
  /* DMA1_Stream4_IRQn interrupt configuration */
  HAL_NVIC_SetPriority(DMA1_Stream4_IRQn, 5, 0);
  HAL_NVIC_EnableIRQ(DMA1_Stream4_IRQn);
  /* DMA1_Stream5_IRQn interrupt configuration */
  HAL_NVIC_SetPriority(DMA1_Stream5_IRQn, 5, 0);
  HAL_NVIC_EnableIRQ(DMA1_Stream5_IRQn);
  /* DMA1_Stream6_IRQn interrupt configuration */
  HAL_NVIC_SetPriority(DMA1_Stream6_IRQn, 5, 0);
  HAL_NVIC_EnableIRQ(DMA1_Stream6_IRQn);
  /* DMA1_Stream7_IRQn interrupt configuration */
  HAL_NVIC_SetPriority(DMA1_Stream7_IRQn, 5, 0);
  HAL_NVIC_EnableIRQ(DMA1_Stream7_IRQn);
  /* DMA2_Stream1_IRQn interrupt configuration */
  HAL_NVIC_SetPriority(DMA2_Stream1_IRQn, 5, 0);
  HAL_NVIC_EnableIRQ(DMA2_Stream1_IRQn);
  /* DMA2_Stream6_IRQn interrupt configuration */
  HAL_NVIC_SetPriority(DMA2_Stream6_IRQn, 5, 0);
  HAL_NVIC_EnableIRQ(DMA2_Stream6_IRQn);

}

/**
  * @brief GPIO Initialization Function
  * @param None
  * @retval None
  */
static void MX_GPIO_Init(void)
{
  GPIO_InitTypeDef GPIO_InitStruct = {0};
  /* USER CODE BEGIN MX_GPIO_Init_1 */

  /* USER CODE END MX_GPIO_Init_1 */

  /* GPIO Ports Clock Enable */
  __HAL_RCC_GPIOE_CLK_ENABLE();
  __HAL_RCC_GPIOC_CLK_ENABLE();
  __HAL_RCC_GPIOH_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();
  __HAL_RCC_GPIOD_CLK_ENABLE();

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOE, W25Q32_CS_Pin|LoRa_CS_Pin, GPIO_PIN_SET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(Clr_WDT_GPIO_Port, Clr_WDT_Pin, GPIO_PIN_SET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOB, RS485_DIR_Pin|Enable_PLC_OUTPUT_Pin|PLC_OUTPUT_CH1_Pin|PLC_OUTPUT_RST_Pin
                          |PLC_OUTPUT_CH0_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOE, LoRa_RXEN_Pin|LoRa_TXEN_Pin|LoRa_RST_Pin|LED_Blink_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOD, On_3v3_ESP_Pin|On_3v3_Lora_Pin|PLC_OUTPUT_CH2_Pin
                          |PLC_OUTPUT_CH3_Pin, GPIO_PIN_RESET);

  /* PD15 powers the LAN8742 and must be high before MX_ETH_Init(). */
  HAL_GPIO_WritePin(On_3v3_Per_GPIO_Port, On_3v3_Per_Pin, GPIO_PIN_SET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(RST_SHT31_GPIO_Port, RST_SHT31_Pin, GPIO_PIN_SET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(eFuseON_GPIO_Port, eFuseON_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pins : W25Q32_CS_Pin LoRa_CS_Pin LoRa_RXEN_Pin LoRa_TXEN_Pin
                           LoRa_RST_Pin LED_Blink_Pin */
  GPIO_InitStruct.Pin = W25Q32_CS_Pin|LoRa_CS_Pin|LoRa_RXEN_Pin|LoRa_TXEN_Pin
                          |LoRa_RST_Pin|LED_Blink_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOE, &GPIO_InitStruct);

  /*Configure GPIO pin : Clr_WDT_Pin */
  GPIO_InitStruct.Pin = Clr_WDT_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(Clr_WDT_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pins : RS485_DIR_Pin Enable_PLC_OUTPUT_Pin PLC_OUTPUT_CH1_Pin PLC_OUTPUT_RST_Pin
                           PLC_OUTPUT_CH0_Pin */
  GPIO_InitStruct.Pin = RS485_DIR_Pin|Enable_PLC_OUTPUT_Pin|PLC_OUTPUT_CH1_Pin|PLC_OUTPUT_RST_Pin
                          |PLC_OUTPUT_CH0_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

  /*Configure GPIO pin : LoRa_BSY_Flag_Pin */
  GPIO_InitStruct.Pin = LoRa_BSY_Flag_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(LoRa_BSY_Flag_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pins : On_3v3_ESP_Pin RST_SHT31_Pin On_3v3_Lora_Pin On_3v3_Per_Pin
                           PLC_OUTPUT_CH2_Pin PLC_OUTPUT_CH3_Pin */
  GPIO_InitStruct.Pin = On_3v3_ESP_Pin|RST_SHT31_Pin|On_3v3_Lora_Pin|On_3v3_Per_Pin
                          |PLC_OUTPUT_CH2_Pin|PLC_OUTPUT_CH3_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOD, &GPIO_InitStruct);

  /*Configure GPIO pin : User_button_Pin */
  GPIO_InitStruct.Pin = User_button_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(User_button_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pins : eFuse_load_fault_Pin PLC_DriveOUT_Fault_Pin */
  GPIO_InitStruct.Pin = eFuse_load_fault_Pin|PLC_DriveOUT_Fault_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(GPIOC, &GPIO_InitStruct);

  /*Configure GPIO pin : eFuseON_Pin */
  GPIO_InitStruct.Pin = eFuseON_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(eFuseON_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pin : LoRa_EXTI_Pin */
  GPIO_InitStruct.Pin = LoRa_EXTI_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_IT_RISING;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(LoRa_EXTI_GPIO_Port, &GPIO_InitStruct);

  /* EXTI interrupt init*/
  HAL_NVIC_SetPriority(EXTI0_IRQn, 5, 0);
  HAL_NVIC_EnableIRQ(EXTI0_IRQn);

  /* USER CODE BEGIN MX_GPIO_Init_2 */

  /* USER CODE END MX_GPIO_Init_2 */
}

/* USER CODE BEGIN 4 */

void stm32f4xxEthInitGpio(NetInterface *interface)
{
  GPIO_InitTypeDef GPIO_InitStruct = {0};

  (void) interface;
  __HAL_RCC_SYSCFG_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();
  __HAL_RCC_GPIOC_CLK_ENABLE();
  SYSCFG->PMC |= SYSCFG_PMC_MII_RMII_SEL;

  GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
  GPIO_InitStruct.Alternate = GPIO_AF11_ETH;
  GPIO_InitStruct.Pin = GPIO_PIN_1 | GPIO_PIN_2 | GPIO_PIN_7;
  HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);
  GPIO_InitStruct.Pin = GPIO_PIN_11 | GPIO_PIN_12 | GPIO_PIN_13;
  HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);
  GPIO_InitStruct.Pin = GPIO_PIN_1 | GPIO_PIN_4 | GPIO_PIN_5;
  HAL_GPIO_Init(GPIOC, &GPIO_InitStruct);
}

/* USER CODE END 4 */

/* USER CODE BEGIN Header_StartDefaultTask */
/**
  * @brief  Function implementing the defaultTask thread.
  * @param  argument: Not used
  * @retval None
  */
/* USER CODE END Header_StartDefaultTask */
void StartDefaultTask(void const * argument)
{
  /* USER CODE BEGIN 5 */
  uint32_t heartbeat = 0U;
  uint32_t watchdogTick;
  uint32_t reportTick;
  char report[64];
  NetInterface *interface;

  (void) argument;
  osDelay(20U);
  if(NetworkService_Start() != NO_ERROR)
  {
    HwTest_Print("[APP] Ethernet/HTTP startup: FAIL\r\n");
    Error_Handler();
  }
  interface = NetworkService_GetInterface();
  watchdogTick = osKernelSysTick();
  reportTick = watchdogTick;
  HwTest_Print("[APP] CycloneTCP + HTTP 192.168.0.239: STARTED\r\n");

  /* Infinite loop */
  for(;;)
  {
    uint32_t now = osKernelSysTick();
    OtaStatusSnapshot ota;

    OtaService_GetStatus(&ota);
    if(ota.state == OTA_RUNTIME_BUSY)
      LedStatus_SetState(LED_STATUS_OTA_BUSY, now);
    else if(ota.state == OTA_RUNTIME_FAULT)
      LedStatus_SetState(LED_STATUS_DEGRADED, now);
    else if(!interface->linkState)
      LedStatus_SetState(LED_STATUS_NETWORK_WAIT, now);
    else
      LedStatus_SetState(LED_STATUS_RUNNING, now);
    LedStatus_Process(now);

    if((now - watchdogTick) >= 500U)
    {
      watchdogTick = now;
      HAL_GPIO_TogglePin(Clr_WDT_GPIO_Port, Clr_WDT_Pin);
    }

    if((now - reportTick) >= 5000U)
    {
      reportTick = now;
      (void) snprintf(report, sizeof(report),
          "[APP] heartbeat %lu Ethernet=%s LED=%u\r\n",
          (unsigned long) heartbeat++, interface->linkState ? "UP" : "DOWN",
          (unsigned int)LedStatus_GetState());
      HwTest_Print(report);
    }
    osDelay(50U);
  }
  /* USER CODE END 5 */
}

/**
  * @brief  Period elapsed callback in non blocking mode
  * @note   This function is called  when TIM2 interrupt took place, inside
  * HAL_TIM_IRQHandler(). It makes a direct call to HAL_IncTick() to increment
  * a global variable "uwTick" used as application time base.
  * @param  htim : TIM handle
  * @retval None
  */
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
  /* USER CODE BEGIN Callback 0 */

  /* USER CODE END Callback 0 */
  if (htim->Instance == TIM2)
  {
    HAL_IncTick();
  }
  /* USER CODE BEGIN Callback 1 */

  /* USER CODE END Callback 1 */
}

/**
  * @brief  This function is executed in case of error occurrence.
  * @retval None
  */
void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
  /* Fatal state deliberately stops external-watchdog service. Interrupts stay
     enabled so the HAL time base can drive the unmistakable PE1 pattern. */
  LedStatus_SetState(LED_STATUS_FATAL, HAL_GetTick());
  while (1)
  {
    LedStatus_Process(HAL_GetTick());
    __WFI();
  }
  /* USER CODE END Error_Handler_Debug */
}
#ifdef USE_FULL_ASSERT
/**
  * @brief  Reports the name of the source file and the source line number
  *         where the assert_param error has occurred.
  * @param  file: pointer to the source file name
  * @param  line: assert_param error line source number
  * @retval None
  */
void assert_failed(uint8_t *file, uint32_t line)
{
  /* USER CODE BEGIN 6 */
  /* User can add his own implementation to report the file name and line number,
     ex: printf("Wrong parameters value: file %s on line %d\r\n", file, line) */
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
