/**
  ******************************************************************************
  * @file    debug_log.c
  * @brief   Debug logging via USART2 implementation
  ******************************************************************************
  */

/* Includes ------------------------------------------------------------------*/
#include "debug_log.h"
#include "usart.h"
#include <stdio.h>
#include <stdarg.h>
#include <string.h>

/* Private defines ----------------------------------------------------------*/
#define DEBUG_BUF_SIZE   256

/* Private variables --------------------------------------------------------*/
static char g_log_buf[DEBUG_BUF_SIZE];
static uint8_t g_initialized = 0;

/* ---------------------------------------------------------------------------*/
void Debug_Log_Init(void)
{
    g_initialized = 1;
    Debug_Log("\r\n[DBG] Debug logger initialized\r\n");
}

/* ---------------------------------------------------------------------------*/
void Debug_Log(const char* format, ...)
{
    if (!g_initialized) return;

    va_list args;
    int len;

    /* Add timestamp */
    uint32_t tick = HAL_GetTick();
    len = snprintf(g_log_buf, DEBUG_BUF_SIZE, "[%05lu] ", (unsigned long)tick);

    if (len < 0 || len >= DEBUG_BUF_SIZE) return;

    /* Format user message */
    va_start(args, format);
    int remaining = DEBUG_BUF_SIZE - len - 2; /* Reserve for \r\n */
    int n = vsnprintf(g_log_buf + len, (size_t)remaining, format, args);
    va_end(args);

    if (n < 0) return;

    /* Ensure null termination */
    g_log_buf[DEBUG_BUF_SIZE - 2] = '\r';
    g_log_buf[DEBUG_BUF_SIZE - 1] = '\n';

    size_t msg_len = strlen(g_log_buf);
    g_log_buf[msg_len] = '\r';
    g_log_buf[msg_len + 1] = '\n';

    /* Send via USART2 (blocking, but short messages only for debug) */
    HAL_UART_Transmit(&huart1, (uint8_t*)g_log_buf, msg_len + 2, HAL_MAX_DELAY);
}

/* ---------------------------------------------------------------------------*/
void Debug_Log_String(const char* str)
{
    if (!g_initialized) return;
    size_t len = strlen(str);
    HAL_UART_Transmit(&huart1, (uint8_t*)str, len, HAL_MAX_DELAY);
    HAL_UART_Transmit(&huart1, (uint8_t*)"\r\n", 2, HAL_MAX_DELAY);
}

/* ---------------------------------------------------------------------------*/
void Debug_Log_Array(const char* prefix, const uint8_t* data, uint16_t len)
{
    if (!g_initialized) return;

    Debug_Log("%s (%u bytes):", prefix, (unsigned)len);

    for (uint16_t i = 0; i < len && i < 64; i++) {
        snprintf(g_log_buf, DEBUG_BUF_SIZE, " %02X", data[i]);
        HAL_UART_Transmit(&huart1, (uint8_t*)g_log_buf, 3, HAL_MAX_DELAY);
    }
    HAL_UART_Transmit(&huart1, (uint8_t*)"\r\n", 2, HAL_MAX_DELAY);
}

/* ---------------------------------------------------------------------------*/
void Debug_Log_Info(const char* module, const char* msg)
{
    Debug_Log("[%s] %s", module, msg);
}
