/**
  ******************************************************************************
  * @file    debug_log.h
  * @brief   Debug logging via USART2
  ******************************************************************************
  */
#ifndef __DEBUG_LOG_H
#define __DEBUG_LOG_H

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include <stdint.h>

/* Exported defines ---------------------------------------------------------*/
#define DEBUG_ENABLED   1

#if DEBUG_ENABLED
    #define DEBUG_PRINT(fmt, ...)  Debug_Log(fmt, ##__VA_ARGS__)
    #define DEBUG_RAW(str)         Debug_Log_String(str)
#else
    #define DEBUG_PRINT(fmt, ...)  ((void)0)
    #define DEBUG_RAW(str)         ((void)0)
#endif

/* Exported functions -------------------------------------------------------*/
void Debug_Log_Init(void);
void Debug_Log(const char* format, ...);
void Debug_Log_String(const char* str);
void Debug_Log_Array(const char* prefix, const uint8_t* data, uint16_t len);
void Debug_Log_Info(const char* module, const char* msg);

#ifdef __cplusplus
}
#endif

#endif /* __DEBUG_LOG_H */
