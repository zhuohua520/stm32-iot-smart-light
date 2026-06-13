/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Main program body - Direct TCP LED Control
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
#include "iwdg.h"
#include "usart.h"
#include "gpio.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include <string.h>
#include "ring_buffer.h"
#include "at_engine.h"
#include "wifi_manager.h"
#include "tcp_client.h"
#include "command_handler.h"
#include "led_control.h"
#include "debug_log.h"
#include "app_config.h"
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/

/* USER CODE BEGIN PV */
/* USART2 (ESP8266) ring buffer */
RingBuffer_t    g_usart2_rb;
static uint8_t  g_usart2_rx_byte;

/* AT command engine instance */
ATEngine_t      g_at_engine;

/* LED blink test state */
static uint8_t  g_blink_done = 0;
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
/* USER CODE BEGIN PFP */

/**
  * @brief  System Clock Configuration
  *         HSE = 8MHz, PLL x9 → SYSCLK = 72MHz
  *         AHB = 72MHz, APB1 = 36MHz, APB2 = 72MHz
  */
void SystemClock_Config(void)
{
    RCC_OscInitTypeDef RCC_OscInitStruct = {0};
    RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

    /* HSE + PLL configuration: 8MHz * 9 = 72MHz SYSCLK */
    RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE;
    RCC_OscInitStruct.HSEState = RCC_HSE_ON;
    RCC_OscInitStruct.HSEPredivValue = RCC_HSE_PREDIV_DIV1;
    RCC_OscInitStruct.HSIState = RCC_HSI_ON;
    RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
    RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
    RCC_OscInitStruct.PLL.PLLMUL = RCC_PLL_MUL9;
    if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK) {
        Error_Handler();
    }

    /* Clock tree: SYSCLK = PLL, AHB = 72MHz, APB1 = 36MHz, APB2 = 72MHz */
    RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK
                                | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
    RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
    RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
    RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV2;
    RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;
    if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_2) != HAL_OK) {
        Error_Handler();
    }
}

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */

/**
  * @brief  TCP data received callback
  */
static void TCP_DataReceived(const char* data, uint16_t len)
{
    CommandHandler_Process(data, len);
}

/**
  * @brief  HAL UART Rx Complete Callback (called from HAL ISR)
  */
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART2) {
        /* Feed byte to AT engine (ESP8266 on USART2) */
        AT_Engine_UART_ISR(&g_at_engine, g_usart2_rx_byte);

        /* Start next interrupt receive */
        HAL_UART_Receive_IT(&huart2, &g_usart2_rx_byte, 1);
    }
}
/* USER CODE END 0 */

/**
  * @brief  This function is executed in case of error occurrence.
  */
void Error_Handler(void)
{
    /* Disable interrupts and halt */
    __disable_irq();
    while (1) {
        /* Blink PC13 rapidly to indicate error */
        HAL_GPIO_TogglePin(LED_B_GPIO_Port, LED_B_Pin);
        for (volatile uint32_t i = 0; i < 500000; i++);
    }
}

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
  MX_IWDG_Init();
  MX_USART1_UART_Init();
  MX_USART2_UART_Init();
  /* USER CODE BEGIN 2 */
    /* Wait for ESP8266 to power up */
    HAL_Delay(500);

    /* Initialize modules */
    Debug_Log_Init();
    Debug_Log_Info("MAIN", "System starting...");

    RingBuffer_Init(&g_usart2_rb);
    AT_Engine_Init(&g_at_engine);
    LED_Init();
    CommandHandler_Init();

    
    Debug_Log_Info("MAIN", "LED blink test done");
    g_blink_done = 1;

    /* Initialize WiFi manager (handles ESP8266 AT init + WiFi connect) */
    WiFiManager_Init();

    /* Initialize TCP client (connects to local server via CIPSTART) */
    TCP_Init();
    TCP_SetDataCallback(TCP_DataReceived);

    /* Start USART2 interrupt receive */
    HAL_UART_Receive_IT(&huart2, &g_usart2_rx_byte, 1);

    Debug_Log_Info("MAIN", "Initialization complete");
  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* Process AT engine (UART data parsing, command timeout) */
    AT_Engine_Process(&g_at_engine);

    /* Process WiFi connection state machine */
    WiFiManager_Process();

    /* Process TCP connection state machine */
    TCP_Process();

    /* LED processing */
    LED_Process();

    /* Refresh watchdog timer */
    HAL_IWDG_Refresh(&hiwdg);

    /* 10ms scheduling period */
    HAL_Delay(10);
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
  }
  /* USER CODE END 3 */
}
